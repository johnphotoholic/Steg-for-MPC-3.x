// Tests for Beats.h.  g++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined test_beats.cpp -o /tmp/tb && /tmp/tb
#include "../src/Beats.h"
#include <map>
#include <random>
#include <set>
using namespace beats;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static int one(const char* n) { std::string a[16]; a[0] = n; int r[16]; rolesOf(a, r); return r[0]; }
static bool same(const Beat& a, const Beat& b) { return write(a) == write(b) && a.lines.size() == b.lines.size(); }
int main()
{
    std::set<std::string> names; int n = 0; std::map<int, int> bars;
    std::string gm[16] = {"Kick", "Snare", "Clap", "Rim", "HiHat Closed", "HiHat Open", "Ride", "Crash", "Tom Low", "Tom Mid", "Tom High", "Shaker", "Cowbell", "Conga"};
    for (const char* t : kBeats)
    {
        Beat b, c, h; ++n;
        CHECK(parse(t, b)); CHECK(parse(t, h, true) && h.name == b.name && h.lines.empty());
        CHECK(parse(write(b).c_str(), c) && same(b, c)); CHECK(write(b) == t);
        CHECK(!b.name.empty() && !b.style.empty() && names.insert(b.style + "/" + b.name).second);
        CHECK(b.steps % b.bar == 0 && b.bars() >= 1 && b.bars() <= 8); ++bars[b.bars()];
        size_t all = 0, got = 0;
        for (const Line& d : b.lines) { CHECK(d.role >= 0 && d.pad < 0); all += d.hits.size(); int was = -1; for (const Hit& x : d.hits) { CHECK(x.at > was && x.at < b.steps); was = x.at; } }
        const Fit f = fit(b, gm); CHECK(f.missing == 0 && !f.guessed);
        for (size_t i = 0; i < b.lines.size(); ++i) CHECK(f.pad[i] == b.lines[i].role);
        const Placed p = place(b, f, 4); for (auto& x : p.hits) got += x.size();
        CHECK(got == all && !p.own);
    }
    int g = 0;
    for (const char* t : kGrooves)
    {
        Groove a; ++g; CHECK(parse(t, a)); CHECK(write(a) == t); CHECK(a.name[0]);
        for (int s = 0; s < 16; ++s) { CHECK(at(a, s, 100, 0).vel == 100 && at(a, s, 100, 0).shift == 0); const Moved m = at(a, s + 16.0 * 7, 100, 1); CHECK(std::abs(m.vel - std::min(127, 100 + a.vel[s])) <= 1 && std::fabs(m.shift - a.time[s] * 0.01) < 1e-9); }
    }
    // names of sounds
    struct { const char* n; int r; } t[] = {{"Kick 01", Kick}, {"Kick-808-Deep Boom", Kick}, {"BD_Hard", Kick}, {"Bass Drum", Kick}, {"Snare Tight", Snare}, {"SD 2", Snare}, {"HiHat Closed Short", Hat}, {"HiHat Open Long", OpenHat}, {"Hi-Hat Open", OpenHat},
        {"Hat_Open_01", OpenHat}, {"HH-Closed", Hat}, {"HHat 3", Hat}, {"CHH", Hat}, {"OHH2", OpenHat}, {"OpenHat", OpenHat}, {"ClosedHat 5", Hat}, {"Clap Wide Room", Clap}, {"Rim Dry Wood", Rim}, {"Side Stick", Rim}, {"Tom Low", TomLow}, {"Tom High", TomHigh},
        {"Floor Tom", TomLow}, {"Mid Tom", TomMid}, {"Tom", TomMid}, {"Conga Slap", Perc}, {"Shaker Fast", Shaker}, {"Crash Dark", Crash}, {"Ride Bell", Ride}, {"Cymbal Ride", Ride}, {"Cowbell", Cowbell}, {"Riser Short", Unknown}, {"Vox Hey Chop", Unknown}, {"808 Sub Long", Unknown}, {"Tambourine", Shaker}, {"TR-HiHat_Closed01", Hat}};
    for (auto& x : t) { if (one(x.n) != x.r) { ++fails; std::printf("FAIL name %s: %s\n", x.n, roleName(one(x.n))); } }
    // the name of the kit is no drum
    { std::string a[16] = {"Hat Trick-Kick", "Hat Trick-Snare", "Hat Trick-OpenHat", "Hat Trick-Clap"}; int r[16]; rolesOf(a, r); CHECK(r[0] == Kick && r[1] == Snare && r[2] == OpenHat && r[3] == Clap && r[4] == Unknown); }
    // another order, and drums that are missing
    Beat b; CHECK(parse("STEG BEAT 1\nname: x\nsteps: 16\ndrum: kick\n0/100 4/90\ndrum: hat\n0/50 2/60\ndrum: openhat\n2/99+7\ndrum: crash\n0/120\n", b));
    { std::string a[16] = {"Hat", "", "", "Snare", "", "", "", "", "", "Kick"}; const Fit f = fit(b, a); CHECK(f.pad[0] == 9 && f.pad[1] == 0 && f.pad[2] == 0 && f.pad[3] == -1 && f.missing == 1u << Crash);
      const Placed p = place(b, f, 4); CHECK(p.hits[0].size() == 2 && p.hits[0][1].vel == 99 && p.hits[0][1].micro == 7 && p.hits[9].size() == 2); }
    { std::string a[16]; for (int i = 0; i < 16; ++i) a[i] = "Sample " + std::to_string(i); const Fit f = fit(b, a); CHECK(f.guessed && f.pad[0] == 0 && f.pad[1] == 2); }
    { std::string a[16]; const Fit f = fit(b, a); CHECK(f.pad[0] == -1); }
    // the user's own beat: locks, lengths, two kicks, a sound without a known name
    char dir[] = "/tmp/begXXXXXX"; CHECK(mkdtemp(dir));
    {
        Beat o; o.name = "Mein Beat: für / alle"; o.style = "Own"; o.bpm = 97; o.steps = 32; o.restart = 4;
        o.lines.resize(3); o.lines[0].role = Kick; o.lines[0].pad = 0; o.lines[0].hits = {{0, 100, 0, {{0, 40000}, {24, 1}}}, {5, 1, -50, {}}};
        o.lines[1].role = Kick; o.lines[1].pad = 7; o.lines[1].len = 12; o.lines[1].speed = 2; o.lines[1].swing = 61; o.lines[1].hits = {{3, 127, 0, {}}};
        o.lines[2].pad = 12; o.lines[2].hits = {{31, 64, 12, {}}};
        const std::string p = freePath(dir, o.name, kBeatEnd); CHECK(writeFile(p, write(o)));
        const std::string q = freePath(dir, o.name, kBeatEnd); CHECK(q != p && writeFile(q, write(o))); CHECK(filesIn(dir, kBeatEnd).size() == 2);
        std::string s; Beat r; CHECK(readFile(p, s) && parse(s.c_str(), r) && same(o, r)); CHECK(r.lines[0].hits[0].locks.size() == 2 && r.lines[1].speed == 2);
        std::string a[16]; a[0] = "Kick A"; a[7] = "Kick B"; a[12] = "Vox"; Fit f = fit(r, a); CHECK(f.pad[0] == 0 && f.pad[1] == 7 && f.pad[2] == 12); CHECK(place(r, f, 4).own && place(r, f, 4).len[7] == 12);
        std::string c[16]; c[3] = "Kick A"; c[9] = "Kick B"; f = fit(r, c); CHECK(f.pad[0] == 3 && f.pad[1] == 9);
        CHECK(!writeFile("/nowhere/x", "a")); for (auto& x : filesIn(dir, kBeatEnd)) std::remove(x.c_str()); rmdir(dir);
    }
    // damaged files never crash
    std::mt19937 rng(1); int good = 0;
    for (int i = 0; i < 20000; ++i)
    {
        std::string s = i & 1 ? kBeats[rng() % (sizeof kBeats / sizeof *kBeats)] : kGrooves[rng() % (sizeof kGrooves / sizeof *kGrooves)];
        for (int k = 0; k < 4; ++k) { const size_t at = rng() % s.size(); switch (rng() % 3) { case 0: s[at] = (char)(1 + rng() % 255); break; case 1: s.erase(at, 1 + rng() % 9); break; default: s.insert(at, std::to_string((int)rng())); } if (s.empty()) s = "x"; }
        Beat x; Groove y; if (parse(s.c_str(), x)) { ++good; place(x, fit(x, gm), 4); } parse(s.c_str(), y);
    }
    std::printf("%d beats (", n); for (auto& x : bars) std::printf(" %d x %d bars", x.second, x.first); std::printf(" ), %d grooves, %d damaged files read\n%s\n", g, good, fails ? "TESTS FAILED" : "All tests passed");
    return fails != 0;
}
