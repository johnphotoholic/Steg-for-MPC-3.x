// Browser.h - lists folders, kits and WAV files on the MPC's drives.
//
// SPDX-License-Identifier: MIT
//
// Used by the loader thread and the screen; everything is behind one lock. It only reads.
#pragma once

#include "mpc_resources.h"
#include "KitFile.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <mutex>
#include <string>
#include <strings.h>
#include <sys/stat.h>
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

    void open(const std::string& path)
    {
        std::vector<Entry> list;
        if (path.empty()) list = roots();
        else
        {
            if (DIR* d = opendir(path.c_str()))
            {
                while (dirent* e = readdir(d))
                {
                    const std::string n = e->d_name, full = path == "/" ? "/" + n : path + "/" + n;
                    if (n.empty() || n[0] == '.' || n == "[Previews]") continue;
                    struct stat st;
                    if (stat(full.c_str(), &st) != 0) continue;
                    if (S_ISDIR(st.st_mode)) list.push_back({Folder, n, full});
                    else if (S_ISREG(st.st_mode) && (endsWith(n, ".xpm") || endsWith(n, ".xtd"))) list.push_back({Kit, n.substr(0, n.size() - 4), full});
                    else if (S_ISREG(st.st_mode) && endsWith(n, ".wav")) list.push_back({Wav, n.substr(0, n.size() - 4), full});
                }
                closedir(d);
            }
            // Whether a program is a kit or an instrument only stands in the file. A big folder must not keep the user waiting:
            // what is not known after half a second stays a kit for now, and lookOn() goes on with it.
            sort(list);
            const auto t0 = std::chrono::steady_clock::now();
            for (Entry& e : list)
                if (e.kind == Kit && (known_.count(e.path) || std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(500))) e.kind = look(e.path);
            sort(list);
        }
        std::lock_guard<std::mutex> g(m_);
        path_ = path; list_.swap(list); top_ = 0; sel_ = -1; open_ = true;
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
        {
            std::lock_guard<std::mutex> g(m_);
            p = path_;
        }
        if (p.empty()) return;
        for (const Entry& r : roots()) if (r.path == p) { open(""); return; }
        const size_t s = p.rfind('/');
        open(s == std::string::npos || s == 0 ? std::string() : p.substr(0, s));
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
        return row(r, e) ? (int)e.kind + 1 : 0;
    }
    std::string where()
    {
        std::lock_guard<std::mutex> g(m_);
        if (path_.empty()) return "DRIVES";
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
    // Every drive, and each drive's Expansions folder as a shortcut.
    static std::vector<Entry> roots()
    {
        std::vector<std::string> drives = {"/nvme", "/sdcard", "/storage"};
        if (DIR* d = opendir("/media"))
        {
            while (dirent* e = readdir(d)) if (e->d_name[0] != '.') drives.push_back(std::string("/media/") + e->d_name);
            closedir(d);
        }
        std::vector<Entry> exp, out;
        std::vector<std::string> seen;
        for (const std::string& p : drives)
        {
            char real[4096];
            struct stat st;
            if (!realpath(p.c_str(), real) || stat(real, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
            if (std::find(seen.begin(), seen.end(), real) != seen.end()) continue;
            seen.push_back(real);
            const std::string n = p.substr(p.rfind('/') + 1);
            out.push_back({Folder, n == "storage" || n == "nvme" ? "Internal (" + n + ")" : n, p});
            if (stat((p + "/Expansions").c_str(), &st) == 0 && S_ISDIR(st.st_mode)) exp.push_back({Folder, "Expansions on " + n, p + "/Expansions"});
        }
        exp.insert(exp.end(), out.begin(), out.end());
        exp.push_back({Folder, "All folders of the MPC", "/"});
        return exp;
    }

    std::mutex m_;
    std::string path_;
    std::vector<Entry> list_;
    int top_ = 0, sel_ = -1;
    bool open_ = false;                  // some files of the list may not have been looked at
    std::map<std::string, Kind> known_;  // only the loader thread uses it
};
