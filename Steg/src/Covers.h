// Covers.h - the small pictures of the expansions, in front of their lines on SOUNDS.
//
// SPDX-License-Identifier: MIT
//
// A page can only show pictures that lie in the plugin's own "Plugin Skins" folder when the MPC reads them, and the MPC reads
// them once until it restarts. So Steg keeps one strip there, covers.png, with a place for 127 pictures, and draws each new
// expansion's picture into the next free place. covers.txt says which place belongs to which expansion and in which run of
// the MPC it was drawn: a picture is shown from the next run on. Until then the line has the picture of a folder.
#pragma once

#include "mpc_resources.h"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <dirent.h>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#define STBI_MAX_DIMENSIONS 5632   // the strip itself
#include "stb_image.h"

class Covers   // one for all Stegs of the MPC
{
public:
    static constexpr int kSize = 44, kFrames = 128;   // place 0 stays empty
    static Covers& get() { static Covers c; return c; }

    // The place of an expansion's picture, 0 if there is none to show yet.
    int frame(const std::string& folder)
    {
        std::lock_guard<std::mutex> g(m_);
        read();
        for (size_t i = 0; i < items_.size(); ++i) if (items_[i].folder == folder) return items_[i].shown ? (int)i + 1 : 0;
        return 0;
    }
    // Loader thread: these expansions are in the list now.
    void want(const std::vector<std::string>& folders)
    {
        std::lock_guard<std::mutex> g(m_);
        for (const std::string& f : folders) if (std::find(todo_.begin(), todo_.end(), f) == todo_.end()) todo_.push_back(f);
    }
    // Loader thread, when it has nothing else to do: one picture. 0 = nothing to do, 1 = more to come, 2 = new pictures are ready.
    int work()
    {
        std::lock_guard<std::mutex> g(m_);
        read();
        if (todo_.empty())
        {
            if (!changed_) return 0;
            changed_ = false;
            const bool news = news_;
            news_ = false;
            return write() && news ? 2 : 0;
        }
        const std::string f = todo_.back();
        todo_.pop_back();
        if (strip_.empty()) return 1;
        const std::string file = picture(f);
        struct stat st;
        const long long stamp = !file.empty() && stat(file.c_str(), &st) == 0 ? (long long)st.st_mtime ^ (long long)st.st_size << 20 : 0;
        size_t at = 0;
        while (at < items_.size() && items_[at].folder != f) ++at;
        if (at == items_.size())   // the same expansion, but its drive has another name today
        {
            auto last = [](const std::string& p) { return p.substr(p.find_last_of('/') + 1); };
            struct stat s;
            for (size_t i = 0; i < items_.size() && at == items_.size(); ++i)
                if (last(items_[i].folder) == last(f) && stat(items_[i].folder.c_str(), &s) != 0) { items_[i].folder = f; changed_ = true; at = i; }
        }
        const bool again = at < items_.size() && !items_[at].good && stamp != 0 && items_[at].run != run_;   // it failed in an earlier run: once more
        if (at < items_.size() ? items_[at].stamp == stamp && !again : stamp == 0) return 1;   // nothing new
        if (at == items_.size() && at >= kFrames - 1)   // full: the place of an expansion that is gone
        {
            for (at = 0; at < items_.size() && stat(items_[at].folder.c_str(), &st) == 0; ) ++at;
            if (at == items_.size()) return 1;
        }
        if (at == items_.size()) items_.push_back({});
        // What the MPC has read stays on the page until it restarts, and a picture that can't be read now does not wipe the old one.
        Item& i = items_[at];
        const bool mine = i.folder == f && i.good;
        uint8_t* const place = &strip_[(at + 1) * kSize * kSize * 4];
        const std::vector<uint8_t> was(place, place + kSize * kSize * 4);
        const bool good = draw(file, (int)at + 1);
        if (mine && !good) { std::copy(was.begin(), was.end(), place); return 1; }
        const bool same = mine && std::equal(was.begin(), was.end(), place);
        i = {f, same ? i.run : run_, stamp, good, mine && i.shown};
        changed_ = true;
        news_ = news_ || !same;
        return 1;
    }

#ifndef STEG_TEST
private:
#endif
    struct Item { std::string folder, run; long long stamp = 0; bool good = false, shown = false; };   // shown: the MPC has read a picture for it

    static std::string& dir() { static std::string d = mpc::pluginFolder().empty() ? std::string() : mpc::pluginFolder() + "/Plugin Skins"; return d; }
    static std::string& home()   // the folder "Steg" beside "VST2 Plugins", as for the user's own Q-Link layout
    {
        static std::string h = [] {
            const std::string p = mpc::pluginFolder(), in = "/VST2 Plugins";
            const size_t cut = p.find_last_of('/');
            const std::string up = cut == std::string::npos ? std::string() : p.substr(0, cut);
            return up.size() > in.size() && up.compare(up.size() - in.size(), in.size(), in) == 0 ? up.substr(0, up.size() - in.size()) + "/Steg" : std::string();
        }();
        return h;
    }
    static std::string thisRun()   // the same as long as the MPC's program runs
    {
        std::string boot, stat;
        std::ifstream("/proc/sys/kernel/random/boot_id") >> boot;
        std::getline(std::ifstream("/proc/self/stat"), stat);
        const size_t e = stat.rfind(')');
        std::istringstream s(e == std::string::npos ? std::string() : stat.substr(e + 1));
        std::string w;
        for (int i = 0; i < 20 && s >> w; ++i) {}   // the time it was started
        return boot + "-" + std::to_string((long long)getpid()) + "-" + w;
    }
    static std::string picture(const std::string& folder)   // the file named in Expansion.xml
    {
        std::string x;
        if (!bytes(folder + "/Expansion.xml", x, 1 << 16, true)) return {};
        const size_t a = x.find("<img>"), b = a == std::string::npos ? a : x.find("</img>", a);
        if (b == std::string::npos || b == a + 5) return {};
        std::string n = x.substr(a + 5, b - a - 5);
        for (size_t p = 0; (p = n.find("&amp;", p)) != std::string::npos; ++p) n.replace(p, 5, "&");
        const char* const blank = " \t\r\n";
        n = n.find_first_not_of(blank) == std::string::npos ? std::string() : n.substr(n.find_first_not_of(blank), n.find_last_not_of(blank) - n.find_first_not_of(blank) + 1);
        const std::string full = folder + "/" + n;
        struct stat st;
        if (!n.empty() && n[0] != '/' && n.find("..") == std::string::npos && stat(full.c_str(), &st) == 0) return full;
        // not there under that name: the only picture beside Expansion.xml
        std::string only;
        if (DIR* d = opendir(folder.c_str()))
        {
            int count = 0;
            while (const dirent* e = readdir(d))
            {
                const std::string f = e->d_name;
                std::string end = f.substr(f.size() - std::min<size_t>(f.size(), 5));
                for (char& c : end) c = (char)std::tolower((unsigned char)c);
                if (f[0] != '.' && (end == ".jpeg" || (end.size() > 4 && (end.substr(1) == ".jpg" || end.substr(1) == ".png")))) { only = folder + "/" + f; ++count; }
            }
            closedir(d);
            if (count != 1) only.clear();
        }
        return only;
    }
    static bool bytes(const std::string& file, std::string& out, size_t most, bool part = false)
    {
        std::ifstream f(file, std::ios::binary | std::ios::ate);
        if (!f) return false;
        const std::streamoff n = f.tellg();
        if (n <= 0 || (!part && (size_t)n > most)) return false;
        out.resize(std::min((size_t)n, most));
        f.seekg(0);
        return (bool)f.read(&out[0], (std::streamsize)out.size());
    }
    bool draw(const std::string& file, int place)
    {
        uint8_t* to = &strip_[(size_t)place * kSize * kSize * 4];
        std::memset(to, 0, kSize * kSize * 4);
        std::string data;
        if (file.empty() || !bytes(file, data, 12u << 20)) return false;
        int w = 0, h = 0, n = 0;
        uint8_t* p = stbi_load_from_memory((const uint8_t*)data.data(), (int)data.size(), &w, &h, &n, 3);
        if (!p) return false;
        const int side = std::min(w, h), x0 = (w - side) / 2, y0 = (h - side) / 2;
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x)
            {
                const int xa = x0 + x * side / kSize, xb = std::max(xa + 1, x0 + (x + 1) * side / kSize), ya = y0 + y * side / kSize, yb = std::max(ya + 1, y0 + (y + 1) * side / kSize);
                long sum[3] = {}, count = 0;
                for (int v = ya; v < yb && v < h; ++v) for (int u = xa; u < xb && u < w; ++u, ++count) for (int c = 0; c < 3; ++c) sum[c] += p[((size_t)v * w + u) * 3 + c];
                const float r = 5.0f, dx = std::max(0.0f, std::max(r - (x + .5f), x + .5f - (kSize - r))), dy = std::max(0.0f, std::max(r - (y + .5f), y + .5f - (kSize - r)));
                for (int c = 0; c < 3; ++c) to[(y * kSize + x) * 4 + c] = (uint8_t)(count ? sum[c] / count : 0);
                to[(y * kSize + x) * 4 + 3] = (uint8_t)(255.0f * std::max(0.0f, std::min(1.0f, r + .5f - std::sqrt(dx * dx + dy * dy))));   // round corners
            }
        stbi_image_free(p);
        return true;
    }
    void read()
    {
        if (ready_) return;
        ready_ = true;
        run_ = thisRun();
        if (dir().empty()) return;
        std::string png, list;
        const bool there = load(dir(), strip_, items_, png);
        auto any = [](const std::vector<Item>& l) { return std::any_of(l.begin(), l.end(), [](const Item& i) { return i.good; }); };
        if (!home().empty())
        {
            std::vector<uint8_t> strip; std::vector<Item> items; std::string kept;
            const bool copy = load(home(), strip, items, kept) && any(items);
            if (copy && !any(items_))   // an update brought an empty strip along: back with the pictures, before the MPC shows a page
            {
                if (put(dir() + "/covers.png", kept) && bytes(home() + "/covers.txt", list, 1u << 20) && put(dir() + "/covers.txt", list)) { strip_.swap(strip); items_.swap(items); }
            }
            else if (!copy && there && any(items_)) keep(png);
        }
        for (Item& i : items_) i.shown = i.good && i.run != run_;
    }
    static bool load(const std::string& from, std::vector<uint8_t>& strip, std::vector<Item>& items, std::string& data)
    {
        if (!bytes(from + "/covers.png", data, 16u << 20)) return false;
        int w = 0, h = 0, n = 0;
        uint8_t* p = stbi_load_from_memory((const uint8_t*)data.data(), (int)data.size(), &w, &h, &n, 4);
        const bool fits = p && w == kSize && h == kSize * kFrames;
        if (fits) strip.assign(p, p + (size_t)w * h * 4);
        if (p) stbi_image_free(p);
        if (!fits) return false;
        std::ifstream f(from + "/covers.txt");
        std::string line;
        while (items.size() < kFrames - 1 && std::getline(f, line))
        {
            std::istringstream s(line);
            Item i;
            if (!(s >> i.run >> i.stamp >> i.good) || s.get() != ' ' || !std::getline(s, i.folder) || i.folder.empty()) break;
            const auto at = strip.begin() + (long)((items.size() + 1) * kSize * kSize * 4);
            if (i.good && std::all_of(at, at + kSize * kSize * 4, [](uint8_t v) { return v == 0; })) { i.good = false; i.stamp = -1; }   // an update brought an empty strip along and left the list: draw it again
            items.push_back(i);
        }
        return true;
    }
    void keep(const std::string& png)   // a copy beside the folder "VST2 Plugins", where an update leaves it alone
    {
        if (home().empty()) return;
        ::mkdir(home().c_str(), 0755);   // fails if it is there, which is fine
        if (put(home() + "/covers.png", png)) put(home() + "/covers.txt", lines());
    }
    std::string lines() const
    {
        std::ostringstream t;
        for (const Item& i : items_) t << i.run << ' ' << i.stamp << ' ' << i.good << ' ' << i.folder << '\n';
        return t.str();
    }
    static bool put(const std::string& file, const std::string& data)   // the old file stays until the new one is complete
    {
        const std::string part = file + ".new";
        {
            std::ofstream f(part, std::ios::binary | std::ios::trunc);
            f.write(data.data(), (std::streamsize)data.size());
            f.flush();
            if (!f) { f.close(); std::remove(part.c_str()); return false; }
        }
        return std::rename(part.c_str(), file.c_str()) == 0;
    }
    bool write()
    {
        const std::string all = png(strip_, kSize, kSize * kFrames);
        if (!put(dir() + "/covers.png", all) || !put(dir() + "/covers.txt", lines())) return false;
        keep(all);
        return true;
    }
    static std::string png(const std::vector<uint8_t>& rgba, int w, int h)   // not packed: small enough, and nothing to go wrong
    {
        static const std::vector<uint32_t> table = [] { std::vector<uint32_t> t(256); for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; } return t; }();
        auto be = [](uint32_t v) { return std::string{(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v}; };
        auto chunk = [&](const std::string& body)   // with its name in front
        {
            uint32_t c = ~0u;
            for (const char b : body) c = table[(c ^ (uint8_t)b) & 255] ^ c >> 8;
            return be((uint32_t)body.size() - 4) + body + be(~c);
        };
        std::string raw;
        raw.reserve((size_t)h * (w * 4 + 1));
        for (int y = 0; y < h; ++y) { raw += '\0'; raw.append((const char*)&rgba[(size_t)y * w * 4], (size_t)w * 4); }
        uint32_t a = 1, b = 0;
        for (const char c : raw) { a = (a + (uint8_t)c) % 65521; b = (b + a) % 65521; }
        std::string z = "IDAT\x78\x01";
        for (size_t i = 0; i < raw.size(); i += 65535)
        {
            const size_t n = std::min<size_t>(65535, raw.size() - i);
            z += (char)(i + n == raw.size());
            z += (char)n; z += (char)(n >> 8); z += (char)~n; z += (char)(~n >> 8);
            z.append(raw, i, n);
        }
        z += be(b << 16 | a);
        return std::string("\x89PNG\r\n\x1a\n", 8) + chunk("IHDR" + be((uint32_t)w) + be((uint32_t)h) + std::string("\x08\x06\0\0\0", 5)) + chunk(z) + chunk("IEND");
    }

    std::mutex m_;
    bool ready_ = false, changed_ = false, news_ = false;   // news: not only the list has changed
    std::string run_;
    std::vector<uint8_t> strip_;
    std::vector<Item> items_;            // in the order of their places, from 1
    std::vector<std::string> todo_;
};
