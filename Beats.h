// Beats.h - drum beats and grooves: the ones that come with Steg, and the user's own as text files.
//
// SPDX-License-Identifier: MIT
//
// A beat knows its drums by what they are (kick, snare, hat ...), not by their pads. fit() finds the right pads in the loaded kit
// from the names of the sounds, so sounds and knobs stay as they are. The user's own beats also remember pad and locks.
// A groove is 16 steps, each with a change of the velocity and of the timing. It is applied while playing; no step is changed.
//
// Nothing here is for the audio thread, except Groove and at(), which neither allocate nor wait.
#pragma once

#include "BeatData.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace beats {

constexpr int kPads = 16, kMostSteps = 2048, kLockCount = 32;
enum Role { Kick, Snare, Clap, Rim, Hat, OpenHat, Ride, Crash, TomLow, TomMid, TomHigh, Shaker, Cowbell, Perc, kRoles, Unknown = -1 };
inline const char* roleId(int r)
{
    static const char* const n[kRoles] = {"kick", "snare", "clap", "rim", "hat", "openhat", "ride", "crash", "tomlow", "tommid", "tomhi", "shaker", "cowbell", "perc"};
    return r >= 0 && r < kRoles ? n[r] : "other";
}
inline const char* roleName(int r)
{
    static const char* const n[kRoles] = {"KICK", "SNARE", "CLAP", "RIM", "HI-HAT", "OPEN HAT", "RIDE", "CRASH", "LOW TOM", "MID TOM", "HIGH TOM", "SHAKER", "COWBELL", "PERCUSSION"};
    return r >= 0 && r < kRoles ? n[r] : "OTHER";
}

struct Lock { int k; uint16_t v; };                              // k and v as in Steg's steps
struct Hit { int at = 0, vel = 100, micro = 0; std::vector<Lock> locks; };   // micro: percent of a step, -50 .. 50
struct Line
{
    int role = Unknown, pad = -1;                                // pad: 0-15 in the user's own beats, else -1
    int len = 0, speed = -1, swing = 0;                          // 0, -1 and 0 = those of the whole beat
    std::vector<Hit> hits;
};
struct Beat
{
    std::string name, style, path;                               // path: "" = comes with Steg
    int bpm = 120, bar = 16, steps = 16, swing = 50, restart = 0;
    bool live = false;
    std::vector<Line> lines;
    int bars() const { return (steps + bar - 1) / bar; }
};
struct Groove { char name[25] = {}, style[25] = {}; int8_t vel[16] = {}, time[16] = {}; bool live = false; };   // percent, and percent of a sixteenth

// ------------------------------------------------------------------------------------------------ the groove while it plays
struct Moved { int vel; double shift; };                         // shift: in sixteenths, + = later
// where: the place of the step in the MPC's bar, in sixteenths. Between two sixteenths (drums with another speed) the values blend.
// amount: 0 .. 1. Multiply the shift by (a sixteenth / the drum's step) and add it to swing and Micro Timing.
inline Moved at(const Groove& g, double where, int vel, float amount, float timing = 1.0f)
{
    double w = std::fmod(where, 16.0);
    if (!(w >= 0)) w = w < 0 ? w + 16.0 : 0.0;
    const int a = (int)w & 15, b = (a + 1) & 15;
    const double f = w - std::floor(w);
    const double v = (g.vel[a] * (1 - f) + g.vel[b] * f) * 0.01, t = (g.time[a] * (1 - f) + g.time[b] * f) * 0.01;
    return {std::min(127, std::max(1, (int)std::lround(vel * (1.0 + v * amount)))), t * amount * timing};
}

// ------------------------------------------------------------------------------------------------ text files
inline std::string clean(const std::string& s, size_t most)      // one line of plain letters
{
    std::string o;
    for (unsigned char c : s) if (o.size() < most && c >= 32 && c != 127) o += (char)c;
    while (!o.empty() && o.back() == ' ') o.pop_back();
    while (!o.empty() && ((unsigned char)o.back() & 0xC0) == 0x80 && o.size() == most) o.pop_back();   // a letter that was cut
    if (o.size() + 1 >= most && !o.empty() && (unsigned char)o.back() >= 0xC0) o.pop_back();
    return o;
}
inline bool line(const char*& p, std::string& l)
{
    if (!*p) return false;
    const char* e = std::strchr(p, '\n');
    l.assign(p, e ? (size_t)(e - p) : std::strlen(p));
    p = e ? e + 1 : p + l.size();
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    return true;
}
inline bool field(const std::string& l, const char* key, std::string& v)
{
    const size_t n = std::strlen(key);
    if (l.compare(0, n, key) != 0 || l.size() <= n || l[n] != ':') return false;
    v = l.substr(std::min(l.size(), l.find_first_not_of(' ', n + 1)));
    return true;
}
inline int number(const std::string& v, int lo, int hi, int def)
{
    char* e = nullptr; const long x = std::strtol(v.c_str(), &e, 10);
    return e == v.c_str() || x < lo || x > hi ? def : (int)x;
}
inline bool readHits(const std::string& l, Line& to)
{
    const char* p = l.c_str(); char* e;
    while (*p)
    {
        while (*p == ' ') ++p;
        if (!*p) break;
        Hit h;
        long x = std::strtol(p, &e, 10);
        if (e == p || *e != '/' || x < 0 || x >= kMostSteps) return false;
        h.at = (int)x; p = e + 1;
        x = std::strtol(p, &e, 10);
        if (e == p || x < 1 || x > 127) return false;
        h.vel = (int)x; p = e;
        if (*p == '+' || *p == '-') { x = std::strtol(p, &e, 10); if (e == p || x < -50 || x > 50) return false; h.micro = (int)x; p = e; }
        while (*p == ',')
        {
            const long k = std::strtol(p + 1, &e, 10);
            if (e == p + 1 || *e != '=' || k < 0) return false;
            p = e + 1;
            const long v = std::strtol(p, &e, 10);
            if (e == p || v < 0 || v > 65535) return false;
            if (k < kLockCount) h.locks.push_back({(int)k, (uint16_t)v});    // a later Steg may know more
            p = e;
        }
        if (*p && *p != ' ') return false;
        to.hits.push_back(std::move(h));
    }
    return true;
}
inline bool parse(const char* p, Beat& b, bool headOnly = false)
{
    b = Beat();
    std::string l, v;
    if (!line(p, l) || l != "STEG BEAT 1") return false;
    while (line(p, l))
    {
        if (field(l, "name", v)) b.name = clean(v, 24);
        else if (field(l, "style", v)) b.style = clean(v, 24);
        else if (field(l, "bpm", v)) b.bpm = number(v, 20, 400, 120);
        else if (field(l, "bar", v)) b.bar = number(v, 1, 64, 16);
        else if (field(l, "steps", v)) b.steps = number(v, 1, kMostSteps, 16);
        else if (field(l, "swing", v)) b.swing = number(v, 50, 75, 50);
        else if (field(l, "restart", v)) b.restart = number(v, 0, 1000, 0);
        else if (field(l, "live", v)) b.live = v == "1";
        else if (field(l, "drum", v))
        {
            if (headOnly) break;
            Line d;
            const std::string id = v.substr(0, v.find(' '));
            for (int r = 0; r < kRoles; ++r) if (id == roleId(r)) d.role = r;
            auto opt = [&](const char* key, int lo, int hi, int def) { const size_t at = v.find(std::string(" ") + key + "="); return at == std::string::npos ? def : number(v.substr(at + std::strlen(key) + 2), lo, hi, def); };
            d.pad = opt("pad", 1, kPads, 0) - 1; d.len = opt("len", 1, kMostSteps, 0); d.speed = opt("speed", 0, 31, -1); d.swing = opt("swing", 50, 75, 0);
            if (!line(p, l) || !readHits(l, d)) return false;
            if (b.lines.size() < kPads) b.lines.push_back(std::move(d));
        }
    }
    if (headOnly) return true;
    for (const Line& d : b.lines) if (!d.hits.empty()) return true;
    return false;
}
inline std::string write(const Beat& b)
{
    std::string o = "STEG BEAT 1\nname: " + clean(b.name, 24) + "\nstyle: " + clean(b.style, 24) + "\nbpm: " + std::to_string(b.bpm) + "\nbar: " + std::to_string(b.bar)
                  + "\nsteps: " + std::to_string(b.steps) + "\nswing: " + std::to_string(b.swing) + "\n";
    if (b.restart) o += "restart: " + std::to_string(b.restart) + "\n";
    if (b.live) o += "live: 1\n";
    for (const Line& d : b.lines)
    {
        if (d.hits.empty()) continue;
        o += std::string("drum: ") + roleId(d.role);
        if (d.pad >= 0) o += " pad=" + std::to_string(d.pad + 1);
        if (d.len > 0) o += " len=" + std::to_string(d.len);
        if (d.speed >= 0) o += " speed=" + std::to_string(d.speed);
        if (d.swing > 0) o += " swing=" + std::to_string(d.swing);
        o += "\n";
        for (size_t i = 0; i < d.hits.size(); ++i)
        {
            const Hit& h = d.hits[i];
            char t[40];
            std::snprintf(t, sizeof t, h.micro ? "%s%d/%d%+d" : "%s%d/%d", i ? " " : "", h.at, h.vel, h.micro);
            o += t;
            for (const Lock& k : h.locks) o += "," + std::to_string(k.k) + "=" + std::to_string(k.v);
        }
        o += "\n";
    }
    return o;
}
inline bool parse(const char* p, Groove& g)
{
    g = Groove();
    std::string l, v;
    if (!line(p, l) || l != "STEG GROOVE 1") return false;
    int seen = 0;
    while (line(p, l))
    {
        if (field(l, "name", v)) std::snprintf(g.name, sizeof g.name, "%s", clean(v, 24).c_str());
        else if (field(l, "style", v)) std::snprintf(g.style, sizeof g.style, "%s", clean(v, 24).c_str());
        else if (field(l, "live", v)) g.live = v == "1";
        else for (int which = 0; which < 2; ++which)
            if (field(l, which ? "timing" : "velocity", v))
            {
                const char* q = v.c_str(); char* e;
                for (int i = 0; i < 16; ++i, q = e)
                {
                    const long x = std::strtol(q, &e, 10);
                    if (e == q) return false;
                    (which ? g.time : g.vel)[i] = (int8_t)(which ? std::min(50L, std::max(-50L, x)) : std::min(100L, std::max(-100L, x)));
                }
                seen |= 1 << which;
            }
    }
    return seen == 3;
}
inline std::string write(const Groove& g)
{
    std::string o = "STEG GROOVE 1\nname: " + clean(g.name, 24) + "\nstyle: " + clean(g.style, 24) + "\nvelocity:";
    for (int x : g.vel) o += " " + std::to_string(x);
    o += "\ntiming:";
    for (int x : g.time) o += " " + std::to_string(x);
    return o + (g.live ? "\nlive: 1\n" : "\n");
}

inline bool readFile(const std::string& path, std::string& to, size_t most = 1 << 20)
{
    struct stat s;
    if (stat(path.c_str(), &s) != 0 || !S_ISREG(s.st_mode) || s.st_size <= 0 || (size_t)s.st_size > most) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    to.resize((size_t)s.st_size);
    const size_t n = std::fread(&to[0], 1, to.size(), f);
    std::fclose(f);
    to.resize(n);
    return n > 0 && to.find('\0') == std::string::npos;
}
// Writes beside it first, so a full drive or a pulled plug never leaves half a file in place of a good one.
inline bool writeFile(const std::string& path, const std::string& text)
{
    const std::string part = path + ".part";
    FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (std::fclose(f) != 0 || !ok || std::rename(part.c_str(), path.c_str()) != 0) { std::remove(part.c_str()); return false; }
    return true;
}
inline std::string fileName(const std::string& name, const char* end)   // safe on every drive, also FAT
{
    std::string o;
    for (char c : clean(name, 24)) o += std::strchr("/\\:*?\"<>|", c) ? '-' : c;
    while (!o.empty() && (o[0] == '.' || o[0] == ' ')) o.erase(0, 1);
    while (!o.empty() && (o.back() == '.' || o.back() == ' ')) o.pop_back();
    return (o.empty() ? std::string("Beat") : o) + end;
}
// A name that is still free: "My Beat", "My Beat 2" ...
inline std::string freePath(const std::string& dir, const std::string& name, const char* end)
{
    for (int i = 1; i < 1000; ++i)
    {
        const std::string p = dir + "/" + fileName(i == 1 ? name : clean(name, 20) + " " + std::to_string(i), end);
        struct stat s;
        if (stat(p.c_str(), &s) != 0) return p;
    }
    return "";
}
inline std::vector<std::string> filesIn(const std::string& dir, const char* end)
{
    std::vector<std::string> o;
    if (DIR* d = opendir(dir.c_str()))
    {
        while (const dirent* e = readdir(d))
        {
            const size_t n = std::strlen(e->d_name), m = std::strlen(end);
            if (e->d_name[0] != '.' && n > m && strcasecmp(e->d_name + n - m, end) == 0 && o.size() < 2000) o.push_back(dir + "/" + e->d_name);
        }
        closedir(d);
    }
    const size_t m = std::strlen(end);                            // "Beat" before "Beat 2"
    std::sort(o.begin(), o.end(), [m](const std::string& a, const std::string& b) { const int c = strcasecmp(a.substr(0, a.size() - m).c_str(), b.substr(0, b.size() - m).c_str()); return c ? c < 0 : a < b; });
    return o;
}
constexpr const char* kBeatEnd = ".stegbeat";
constexpr const char* kGrooveEnd = ".steggroove";

// ------------------------------------------------------------------------------------------------ which pad is which drum
inline int roleOfWords(const std::vector<std::string>& w)
{
    auto has = [&](std::initializer_list<const char*> l) { for (const std::string& x : w) for (const char* c : l) if (x == c) return true; return false; };
    auto starts = [&](std::initializer_list<const char*> l) { for (const std::string& x : w) for (const char* c : l) if (x.compare(0, std::strlen(c), c) == 0) return true; return false; };
    const bool open = has({"open", "opened", "op", "opn", "o"}), foot = has({"foot", "pedal", "ped"});
    for (size_t i = 0; i < w.size(); ++i)       // the first word that names a drum decides
    {
        const std::string& x = w[i];
        const std::string next = i + 1 < w.size() ? w[i + 1] : "";
        auto is = [&](std::initializer_list<const char*> l) { for (const char* c : l) if (x == c) return true; return false; };
        auto begins = [&](std::initializer_list<const char*> l) { for (const char* c : l) if (x.compare(0, std::strlen(c), c) == 0) return true; return false; };
        if (is({"oh", "ohh", "openhat", "openhh", "openhihat", "hho", "hatopen", "hihatopen"})) return OpenHat;
        if (is({"ch", "chh", "closedhat", "closedhh", "closedhihat", "hhc", "hatclosed", "hihatclosed", "phh", "ph"})) return Hat;
        if (begins({"hihat", "hhat", "hat", "highhat", "hh"}) || (is({"hi", "high"}) && begins({"hi", "high"}) && next.compare(0, 3, "hat") == 0)) return open && !foot ? OpenHat : Hat;
        if (is({"closed", "cl"}) && w.size() <= 2 && next.empty()) return Hat;
        if (begins({"kick", "kik"}) || is({"bd", "kk", "kd", "kck", "bassdrum", "bdrum"}) || (x == "bass" && next.compare(0, 4, "drum") == 0)) return Kick;
        if (begins({"sidestick", "rim", "xstick", "crossstick"}) || (is({"side", "cross", "x"}) && next.compare(0, 5, "stick") == 0) || x == "rs") return Rim;
        if (begins({"snare", "snr"}) || is({"sd", "sn", "snar"})) return has({"rim", "rimshot"}) && !has({"head"}) && !starts({"snare"}) ? Rim : Snare;
        if (begins({"clap", "handclap", "snap", "fingersnap"}) || is({"cp", "clp", "hc"})) return Clap;
        if (begins({"crash", "splash", "china"}) || is({"cr", "crsh"})) return Crash;
        if (begins({"ride"}) || is({"rd"})) return Ride;
        if (begins({"cymbal", "cym"})) return has({"ride"}) ? Ride : Crash;
        if (begins({"cowbell"}) || is({"cb", "cow"})) return Cowbell;
        if (begins({"shaker", "shake", "maraca", "tambourine", "tamborine", "tamb", "cabasa", "shk"})) return Shaker;
        if (begins({"tom", "floortom"}) || is({"lt", "mt", "ht", "taiko", "timpani"}))
        {
            if (x == "ht" || has({"hi", "high", "h", "1"}) || x == "tom1") return TomHigh;
            if (x == "mt" || has({"mid", "med", "medium", "m", "2"}) || x == "tom2") return TomMid;
            return x == "lt" || x == "floortom" || has({"lo", "low", "floor", "l", "3"}) || x == "tom3" || x == "taiko" || x == "timpani" ? TomLow : TomMid;
        }
        if (begins({"perc", "conga", "bongo", "timbale", "djembe", "tabla", "wood", "block", "triangle", "clave", "agogo", "guiro", "cuica", "darabuka", "cajon", "udu", "bell"}) || is({"prc", "cga"})) return Perc;
    }
    return Unknown;
}
inline std::vector<std::string> wordsOf(const std::string& s)      // "TR-HiHat_Closed01" -> tr, hihat, closed
{
    std::vector<std::string> w; std::string x; char was = 0;
    auto put = [&] { if (!x.empty()) { w.push_back(x); x.clear(); } };
    for (size_t i = 0; i < s.size(); ++i)
    {
        const unsigned char c = (unsigned char)s[i];
        const bool up = std::isupper(c), dig = std::isdigit(c), al = std::isalpha(c);
        if (!al && !dig) { put(); was = 0; continue; }
        const bool lowNext = i + 1 < s.size() && std::islower((unsigned char)s[i + 1]);
        if (was && ((up && (std::islower((unsigned char)was) || (std::isupper((unsigned char)was) && lowNext))) || (dig != (bool)std::isdigit((unsigned char)was)))) put();
        x += (char)std::tolower(c); was = (char)c;
    }
    put();
    std::vector<std::string> o;                                   // "Hi" + "Hat", "HH" + "at": put together again
    for (size_t i = 0; i < w.size(); ++i)
    {
        if (i + 1 < w.size() && ((w[i] == "hi" && w[i + 1] == "hat") || (w[i] == "h" && w[i + 1] == "hat") || (w[i] == "clap" && w[i + 1] == "s"))) { o.push_back(w[i] + w[i + 1]); ++i; }
        else o.push_back(w[i]);
    }
    return o;
}
// The names of the 16 sounds, "" = no sound. Words that all of them share (the name of the kit) say nothing about the drum.
inline void rolesOf(const std::string (&name)[kPads], int (&role)[kPads])
{
    std::vector<std::string> w[kPads];
    int there = 0; size_t same = 0;
    const std::vector<std::string>* first = nullptr;
    for (int i = 0; i < kPads; ++i) if (!name[i].empty()) { w[i] = wordsOf(name[i]); ++there; if (!first) first = &w[i]; }
    if (there >= 3)
        for (bool all = true; all && same < first->size(); same += all)
            for (int i = 0; i < kPads; ++i) if (!name[i].empty() && (w[i].size() <= same + 1 || w[i][same] != (*first)[same])) all = false;
    for (int i = 0; i < kPads; ++i)
        role[i] = name[i].empty() ? (int)Unknown : roleOfWords(std::vector<std::string>(w[i].begin() + (long)same, w[i].end()));
}

struct Fit { int pad[kPads]; bool guessed = false; uint32_t missing = 0; };   // for each line its pad or -1; missing: bits of the roles that found none
// Finds a pad for each line of the beat. If there is no such drum, a close one takes its part.
inline Fit fit(const Beat& b, const std::string (&name)[kPads])
{
    static const int8_t close[kRoles][5] = {
        {-1}, {Clap, Rim, -1}, {Snare, Rim, -1}, {Snare, Clap, -1}, {Shaker, Ride, OpenHat, -1}, {Hat, Ride, Crash, -1}, {Hat, OpenHat, -1}, {Ride, OpenHat, -1},
        {TomMid, TomHigh, Perc, Kick, -1}, {TomLow, TomHigh, Perc, Snare, -1}, {TomMid, TomLow, Perc, Snare, -1}, {Perc, Hat, -1}, {Perc, Rim, -1}, {TomHigh, TomMid, Rim, -1}};
    // Only for sounds whose names say nothing, and told to the user: a common order of drum kits.
    static const int8_t place[kRoles] = {0, 1, 4, 5, 2, 3, 10, 9, 6, 7, 8, 11, 12, 13};
    Fit f;
    int role[kPads];
    rolesOf(name, role);
    auto nth = [&](int r, int n) { int last = -1; for (int i = 0; i < kPads; ++i) if (role[i] == r) { last = i; if (n-- == 0) return i; } return last; };   // n beyond the end: the last one
    int count[kRoles] = {};
    std::fill(f.pad, f.pad + kPads, -1);
    for (size_t i = 0; i < b.lines.size() && i < kPads; ++i)
    {
        const Line& d = b.lines[i];
        const int r = d.role, n = r >= 0 ? count[r]++ : 0;
        if (d.pad >= 0 && role[d.pad] == r) { f.pad[i] = d.pad; continue; }         // the user's own beat on the same kind of kit
        if (r < 0) { if (d.pad >= 0) f.pad[i] = d.pad; continue; }
        int p = nth(r, n);
        if (p < 0 && role[place[r]] == Unknown && !name[place[r]].empty()) { p = place[r]; f.guessed = true; }
        for (const int8_t* c = close[r]; p < 0 && *c >= 0; ++c) p = nth(*c, 0);
        if (p < 0 && d.pad >= 0 && role[d.pad] == Unknown) p = d.pad;
        if (p < 0) f.missing |= 1u << r;
        f.pad[i] = p;
    }
    return f;
}
struct Placed                                                     // ready to be put into a pattern of Steg
{
    int len[kPads], speed[kPads], swing[kPads], restart = 0;
    bool own = false;                                             // the drums differ in length
    std::vector<Hit> hits[kPads];                                 // in order, at most one per step
};
inline Placed place(const Beat& b, const Fit& f, int normalSpeed)
{
    Placed o;
    o.restart = b.restart;
    std::fill(o.len, o.len + kPads, b.steps); std::fill(o.speed, o.speed + kPads, normalSpeed); std::fill(o.swing, o.swing + kPads, b.swing);
    bool used[kPads] = {};
    for (size_t i = 0; i < b.lines.size() && i < kPads; ++i)
    {
        const int p = f.pad[i];
        if (p < 0) continue;
        const Line& d = b.lines[i];
        const int len = d.len > 0 ? d.len : b.steps, speed = d.speed >= 0 ? d.speed : normalSpeed, swing = d.swing > 0 ? d.swing : b.swing;
        if (used[p] && (len != o.len[p] || speed != o.speed[p])) continue;        // two lines on one pad only if they run alike
        used[p] = true; o.len[p] = len; o.speed[p] = speed; o.swing[p] = swing;
        for (const Hit& h : d.hits)
        {
            if (h.at >= len) continue;
            auto it = std::lower_bound(o.hits[p].begin(), o.hits[p].end(), h.at, [](const Hit& a, int at) { return a.at < at; });
            if (it == o.hits[p].end() || it->at != h.at) o.hits[p].insert(it, h);
            else if (h.vel > it->vel) *it = h;                                    // two drums on one pad: the louder one
        }
    }
    for (int p = 0; p < kPads; ++p) o.own = o.own || o.len[p] != b.steps;
    return o;
}

}  // namespace beats
