// Browser.h - lists folders, kits and WAV files on the MPC's drives.
//
// SPDX-License-Identifier: MIT
//
// Used by the loader thread and the screen; everything is behind one lock. It only reads.
#pragma once

#include "mpc_resources.h"
#include "Covers.h"
#include "KitFile.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <mutex>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <utility>
#include <vector>

class Browser
{
public:
    enum Kind { Folder, Kit, Wav, Keys };   // kits come first in the list, then instruments, folders, samples
    struct Entry { Kind kind; std::string name, path; };
    static constexpr int kRows = 8;

    static bool endsWith(const std::string& s, const char* e)
    {
        const size_t n = std::strlen(e);
        return s.size() >= n && strcasecmp(s.c_str() + s.size() - n, e) == 0;
    }
    // At most 30 bytes. Kit names often differ only at the end, so the middle is what goes.
    static std::string fit(const std::string& s, size_t max = 30)
    {
        if (s.size() <= max) return s;
        size_t a = (max - 2) / 2, b = s.size() - (max - 2 - a);
        while (a > 0 && ((unsigned char)s[a] & 0xC0) == 0x80) --a;          // never cut inside a UTF-8 letter
        while (b < s.size() && ((unsigned char)s[b] & 0xC0) == 0x80) ++b;
        return s.substr(0, a) + ".." + s.substr(b);
    }

    static constexpr const char* kAll = ":expansions";   // no folder: the expansions of all drives in one list, as the MPC shows them

    void open(const std::string& path, const std::string& from = "")   // from: the folder the user comes out of; the cursor goes there
    {
        std::vector<Entry> list;
        if (path.empty()) list = roots();
        else
        {
            if (path == kAll) list = allExpansions();
            else read(path, list);
            // Whether a program is a kit or an instrument only stands in the file. A big folder must not keep the user waiting:
            // what is not known after half a second stays a kit for now, and lookOn() goes on with it.
            sort(list);
            const auto t0 = std::chrono::steady_clock::now();
            for (Entry& e : list)
                if (e.kind == Kit && (known_.count(e.path) || std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500))) e.kind = look(e.path);
            sort(list);
        }
        if (path == kAll)
        {
            std::vector<std::string> f;
            for (size_t i = list.size(); i-- > 0; ) if (list[i].kind == Folder) f.push_back(list[i].path);   // the first line comes first
            Covers::get().want(f);
        }
        std::lock_guard<std::mutex> g(m_);
        path_ = path; list_.swap(list); top_ = 0; sel_ = -1; open_ = !path.empty();   // the drives keep their order
        if (!from.empty())
            for (size_t i = 0; i < list_.size(); ++i)
                if (list_[i].kind == Folder && list_[i].path == from) { sel_ = (int)i; top_ = sel_ / kRows * kRows; break; }
        if (path == kAll || path.empty()) fromAll_ = path == kAll;
        for (const Entry& e : list_) if (e.kind == Folder) titles_[e.path] = e.name;
    }
    void changed(const std::string& folder)   // a file there is new or has another name
    {
        { std::lock_guard<std::mutex> g(m_); if (path_ != folder) return; }
        open(folder);
    }
    // Looks into one more file of the list. Returns 0 if there is nothing left to do, 2 if the list looks different now.
    int lookOn()   // loader thread, as open()
    {
        std::string next;
        {
            std::lock_guard<std::mutex> g(m_);
            if (!open_) return 0;
            for (const Entry& e : list_) if (e.kind == Kit && !known_.count(e.path)) { next = e.path; break; }
            if (next.empty())
            {
                open_ = false;
                if (sel_ >= 0 || top_ > 0) return 0;   // the user is in the list: it keeps its order until the folder is opened again
                sort(list_);
                return 2;
            }
        }
        if (look(next) == Kit) return 1;
        std::lock_guard<std::mutex> g(m_);
        for (Entry& e : list_) if (e.path == next) e.kind = Keys;
        return 2;
    }
    void up()
    {
        std::string p;
        bool all;
        {
            std::lock_guard<std::mutex> g(m_);
            p = path_; all = fromAll_;
        }
        if (p.empty()) return;
        if (p == kAll) return;
        if (all) for (const Drive& d : drives()) if (p.substr(0, p.rfind('/')) == d.path + "/Expansions") { open(kAll, p); return; }
        for (const Entry& r : roots()) if (r.path == p) { open("", p); return; }
        const size_t s = p.rfind('/');
        open(s == std::string::npos || s == 0 ? std::string() : p.substr(0, s), p);
    }
    void page(int d)
    {
        std::lock_guard<std::mutex> g(m_);
        const int t = top_ + d * kRows;
        if (t >= 0 && t < (int)list_.size()) { top_ = t; sel_ = -1; }
    }
    bool row(int r, Entry& e)
    {
        std::lock_guard<std::mutex> g(m_);
        const size_t i = (size_t)(top_ + r);
        if (i >= list_.size()) return false;
        e = list_[i]; return true;
    }
    // The cursor: set by a tap, moved by the main encoder, also from page to page.
    void pick(int r)
    {
        std::lock_guard<std::mutex> g(m_);
        if (top_ + r < (int)list_.size()) sel_ = top_ + r;
    }
    bool move(int d)
    {
        std::lock_guard<std::mutex> g(m_);
        if (list_.empty()) return false;
        const int to = std::max(0, std::min((int)list_.size() - 1, sel_ < 0 ? top_ + (d > 0 ? d - 1 : 0) : sel_ + d));
        if (to == sel_) return false;
        sel_ = to; top_ = to / kRows * kRows;
        return true;
    }
    bool picked(Entry& e)
    {
        std::lock_guard<std::mutex> g(m_);
        if (sel_ < 0) return false;
        e = list_[(size_t)sel_]; return true;
    }
    int cursorRow()   // 0 = not on this page, 1 to 8
    {
        std::lock_guard<std::mutex> g(m_);
        return sel_ >= top_ && sel_ < top_ + kRows ? sel_ - top_ + 1 : 0;
    }
    std::string rowText(int r)
    {
        Entry e;
        if (!row(r, e)) return " ";
        return fit(e.name);
    }
    int rowKind(int r)   // the picture in front of a line: 0 none, 1 folder, 2 kit, 3 sample, 4 instrument
    {
        Entry e;
        return row(r, e) && rowCover(r) == 0 ? (int)e.kind + 1 : 0;
    }
    int rowCover(int r)   // the picture of an expansion, in place of the folder: its place in the strip, 0 = none
    {
        Entry e;
        {
            std::lock_guard<std::mutex> g(m_);
            if (path_ != kAll) return 0;
        }
        return row(r, e) && e.kind == Folder ? Covers::get().frame(e.path) : 0;
    }
    bool inExpansions() { std::lock_guard<std::mutex> g(m_); return fromAll_; }
    bool empty() { std::lock_guard<std::mutex> g(m_); return list_.empty(); }
    std::string where()
    {
        std::lock_guard<std::mutex> g(m_);
        if (path_.empty()) return "DRIVES";
        if (path_ == kAll) return "Expansions";
        const auto t = titles_.find(path_);
        if (t != titles_.end()) return fit(t->second, 22);
        const size_t s = path_.rfind('/');
        return fit(s == std::string::npos || s + 1 >= path_.size() ? path_ : path_.substr(s + 1), 22);
    }
    std::string pageText()
    {
        std::lock_guard<std::mutex> g(m_);
        const int pages = std::max(1, ((int)list_.size() + kRows - 1) / kRows);
        return list_.empty() ? "NOTHING HERE" : "PAGE " + std::to_string(top_ / kRows + 1) + " / " + std::to_string(pages);
    }

#ifndef STEG_TEST
private:
#endif
    static int rank(Kind k) { return k == Kit ? 0 : k == Keys ? 1 : k == Folder ? 2 : 3; }
    static void sort(std::vector<Entry>& list)
    {
        std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) {
            if (a.kind != b.kind) return rank(a.kind) < rank(b.kind);
            const int c = strcasecmp(a.name.c_str(), b.name.c_str());
            return c != 0 ? c < 0 : a.name < b.name; });
    }
    Kind look(const std::string& path)   // a file that can't be read stays a kit; the reason comes when it is tapped
    {
        const auto k = known_.find(path);
        if (k != known_.end()) return k->second;
        if (known_.size() > 20000) known_.clear();
        return known_[path] = kit::kindOf(path) == 0 ? Keys : Kit;
    }
    static void read(const std::string& path, std::vector<Entry>& list)   // what is in one folder
    {
        const bool expansions = endsWith(path, "/Expansions");
        DIR* d = opendir(path.c_str());
        if (!d) return;
        while (dirent* e = readdir(d))
        {
            const std::string n = e->d_name, full = path == "/" ? "/" + n : path + "/" + n;
            if (n.empty() || n[0] == '.' || n == "[Previews]") continue;
            struct stat st;
            if (stat(full.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) list.push_back({Folder, expansions ? title(full, n) : n, full});
            else if (S_ISREG(st.st_mode) && (endsWith(n, ".xpm") || endsWith(n, ".xtd"))) list.push_back({Kit, n.substr(0, n.size() - 4), full});
            else if (S_ISREG(st.st_mode) && endsWith(n, ".wav")) list.push_back({Wav, n.substr(0, n.size() - 4), full});
        }
        closedir(d);
    }
    // An expansion's folder often has a technical name (com.akaipro....). The MPC shows the title from its Expansion.xml.
    static std::string title(const std::string& folder, const std::string& name)
    {
        std::FILE* f = std::fopen((folder + "/Expansion.xml").c_str(), "rb");
        if (!f) return name;
        std::string x(16384, 0);
        x.resize(std::fread(&x[0], 1, x.size(), f));
        std::fclose(f);
        const size_t a = x.find("<title>"), b = a == std::string::npos ? a : x.find("</title>", a);
        if (b == std::string::npos) return name;
        std::string t = x.substr(a + 7, b - a - 7);
        const char* const codes[][2] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&#39;", "'"}, {"&amp;", "&"}};
        for (const auto& c : codes) for (size_t i = 0; (i = t.find(c[0], i)) != std::string::npos; ++i) t.replace(i, std::strlen(c[0]), c[1]);
        for (char& c : t) if ((unsigned char)c < 32) c = ' ';
        const size_t from = t.find_first_not_of(' ');
        return from == std::string::npos ? name : t.substr(from, t.find_last_not_of(' ') - from + 1);
    }
    struct Drive { std::string name, path; };
    static std::string& base() { static std::string b; return b; }   // in front of all places, for the tests
    // The drives with the names the MPC gives them. On an MPC XL or Live III, /nvme is the user's drive ("Internal"), and
    // /synths is the drive "MPC Content" with the expansions from the factory; smaller models have /storage or /sdcard.
    static std::vector<Drive> drives()
    {
        const std::string b = base();
        std::vector<std::string> at = {b + "/nvme", b + "/storage", b + "/sdcard"};
        std::vector<std::string> media;
        if (DIR* d = opendir((b + "/media").c_str()))
        {
            while (dirent* e = readdir(d)) if (e->d_name[0] != '.' && std::strncmp(e->d_name, "acvs-", 5) != 0) media.push_back(b + "/media/" + e->d_name);
            closedir(d);
        }
        std::sort(media.begin(), media.end());
        at.insert(at.end(), media.begin(), media.end());
        std::vector<Drive> out;
        std::vector<std::pair<dev_t, ino_t>> seen;
        auto isNew = [&](const std::string& p)
        {
            struct stat st;
            if (stat(p.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return false;
            const std::pair<dev_t, ino_t> id(st.st_dev, st.st_ino);
            if (std::find(seen.begin(), seen.end(), id) != seen.end()) return false;
            seen.push_back(id); return true;
        };
        bool internal = false;
        for (const std::string& p : at)
        {
            if (!isNew(p) || unused(p)) continue;
            std::string n = p.substr(p.rfind('/') + 1);
            if (p == b + "/nvme" || p == b + "/storage" || p == b + "/sdcard")
            {
                n = !internal ? "Internal" : n == "sdcard" ? "SD card" : "Internal (" + n + ")";
                internal = true;
            }
            out.push_back({n, p});
        }
        bool content = false;
        for (const char* c : {"/synths", "/content", "/media/acvs-content", "/media/acvs-synths", "/usr/share/Akai/Content"})
        {
            const std::string p = b + c;
            struct stat st;
            if ((stat((p + "/Expansions").c_str(), &st) != 0 && stat((p + "/Demos").c_str(), &st) != 0) || !isNew(p)) continue;
            out.push_back({content ? "MPC Content (" + p.substr(p.rfind('/') + 1) + ")" : "MPC Content", p});
            content = true;
        }
        return out;
    }
    static bool unused(const std::string& p)   // an empty place where this model has no drive
    {
        struct stat st, up;
        if (stat(p.c_str(), &st) != 0 || stat(p.substr(0, std::max<size_t>(1, p.rfind('/'))).c_str(), &up) != 0 || st.st_dev != up.st_dev) return false;
        DIR* d = opendir(p.c_str());
        if (!d) return true;
        bool empty = true;
        while (dirent* e = readdir(d)) if (e->d_name[0] != '.') { empty = false; break; }
        closedir(d);
        return empty;
    }
    static std::vector<Entry> allExpansions()
    {
        std::vector<Entry> list;
        std::vector<std::string> from;   // the drive of each line
        for (const Drive& d : drives()) { read(d.path + "/Expansions", list); from.resize(list.size(), d.name); }
        std::vector<Entry> out = list;
        for (size_t i = 0; i < list.size(); ++i)   // the same expansion on two drives: say which is which
            for (size_t k = 0; k < list.size(); ++k)
                if (k != i && list[i].kind == list[k].kind && list[i].name == list[k].name) { out[i].name += " (" + from[i] + ")"; break; }
        return out;
    }
    static std::vector<Entry> roots()
    {
        std::vector<Entry> out;
        for (const Drive& d : drives()) out.push_back({Folder, d.name, d.path});
        out.push_back({Folder, "All folders of the MPC", "/"});
        return out;
    }

    std::mutex m_;
    std::string path_;
    std::vector<Entry> list_;
    int top_ = 0, sel_ = -1;
    bool fromAll_ = false;               // the user came through the list of all expansions
    std::map<std::string, std::string> titles_;   // the names shown for the folders seen so far
    bool open_ = false;                  // some files of the list may not have been looked at
    std::map<std::string, Kind> known_;  // only the loader thread uses it
};
