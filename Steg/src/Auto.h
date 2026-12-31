// The curves of the page AUTO: values between 0 and 1, four for each step, that a parameter follows while Steg plays.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace automation
{
constexpr int kLanes = 16, kDots = 4;             // curves for a pattern or a song; points for each step
constexpr uint16_t kNone = 0xFFFF;                // nothing was drawn here: the knob counts
constexpr float kTop = 65534.0f;
constexpr int kJump = 7864;                       // a larger difference between two points is a jump (12 %), a smaller one a line
inline uint16_t pack(float n) { return (uint16_t)std::lround(std::min(std::max(n, 0.0f), 1.0f) * kTop); }
inline float unpack(uint16_t v) { return (float)v / kTop; }

// What a curve moves. These numbers are saved: drum * 64 + its value, 1024 + a value of all drums, 1100 + LFO * 5 + what of it,
// 1140 + a value that several tracks share: which ones is saved behind it.
constexpr int kGlobal = 1024, kLfo = 1100, kEnd = 1140, kMany = 1140, kOwn = 30, kGlobals = 27, kGrooveAmount = 25;
enum { dSwing = 26, dGroove, dMix, dPunch };      // after the values that can be locked
inline bool valid(int t) { return (t >= 0 && t < kGlobal && t % 64 < kOwn && t % 64 != 25) || (t >= kGlobal && t < kGlobal + kGlobals) || (t >= kLfo && t < kEnd) || (t >= kMany && t - kMany < kOwn && t - kMany != 25); }   // 25: Stretch, whose copies take too long
inline bool many(int t) { return t >= kMany; }
inline int drumOf(int t) { return t < kGlobal ? t / 64 : -1; }

// -1 = nothing here. at(i) gives point i; pos is in points, of n
template <typename G> float read(G at, int n, double pos)
{
    const int i = std::min(std::max((int)pos, 0), n - 1);
    const uint16_t a = at(i);
    if (a == kNone) return -1.0f;
    const uint16_t b = i + 1 < n ? at(i + 1) : kNone;
    if (b == kNone || std::abs((int)a - (int)b) > kJump) return unpack(a);
    return ((float)a + ((float)b - (float)a) * (float)std::min(std::max(pos - (double)i, 0.0), 1.0)) / kTop;
}

struct Curve   // of a stored pattern: it never changes
{
    int target = -1; bool on = true; uint32_t tracks = 0;
    std::vector<uint16_t> v;
    uint16_t at(int i) const { return i < (int)v.size() ? v[(size_t)i] : kNone; }
};
struct Lane    // of TRACKS or the song: the audio thread writes it, others may read
{
    std::atomic<int> target{-1}, used{0};         // used: behind that, nothing was drawn
    std::atomic<bool> on{true};
    std::atomic<uint32_t> tracks{0};              // that share it, if there are several
    std::unique_ptr<std::atomic<uint16_t>[]> v;
    int room = 0;
    void make(int n) { v.reset(new std::atomic<uint16_t>[(size_t)n]); room = n; for (int i = 0; i < n; ++i) v[(size_t)i].store(kNone, std::memory_order_relaxed); }
    uint16_t at(int i) const { return i < used.load(std::memory_order_relaxed) ? v[(size_t)i].load(std::memory_order_relaxed) : kNone; }
    void put(int i, uint16_t x)
    {
        if (i < 0 || i >= room) return;
        v[(size_t)i].store(x, std::memory_order_relaxed);
        if (x != kNone && i >= used) used = i + 1;
    }
    void clear() { const int n = used; used = 0; for (int i = 0; i < n; ++i) v[(size_t)i].store(kNone, std::memory_order_relaxed); }
    void take(const Curve& c)
    {
        clear(); tracks = c.tracks; target = c.target; on = c.on;
        const int n = std::min(room, (int)c.v.size());
        for (int i = 0; i < n; ++i) v[(size_t)i].store(c.v[(size_t)i], std::memory_order_relaxed);
        used = n;
    }
    Curve give(int most) const
    {
        Curve c;
        c.target = target; c.on = on; c.tracks = tracks;
        const int n = std::min(most, used.load());
        c.v.resize((size_t)n);
        for (int i = 0; i < n; ++i) c.v[(size_t)i] = at(i);
        while (!c.v.empty() && c.v.back() == kNone) c.v.pop_back();
        return c;
    }
};

// Saved as runs: a count with the top bit for one value that repeats, or a count and as many values.
template <typename C> void write(const C& c, int n, std::vector<uint8_t>& out)
{
    auto u16 = [&](uint16_t x) { out.push_back((uint8_t)x); out.push_back((uint8_t)(x >> 8)); };
    while (n > 0 && c.at(n - 1) == kNone) --n;
    u16((uint16_t)(int)c.target); out.push_back(c.on ? 1 : 0); if (many(c.target)) u16((uint16_t)(uint32_t)c.tracks); u16((uint16_t)n);
    for (int i = 0; i < n;)
    {
        int same = 1;
        while (i + same < n && same < 32767 && c.at(i + same) == c.at(i)) ++same;
        if (same >= 3) { u16((uint16_t)(0x8000 | same)); u16(c.at(i)); i += same; continue; }
        int j = i + 1;
        while (j < n && j - i < 32767 && !(j + 2 < n && c.at(j) == c.at(j + 1) && c.at(j) == c.at(j + 2))) ++j;
        u16((uint16_t)(j - i));
        for (; i < j; ++i) u16(c.at(i));
    }
}
inline bool parse(const uint8_t* d, size_t size, size_t& p, int most, Curve& c)
{
    auto u16 = [&](int& x) { if (size - p < 2) return false; x = d[p] | d[p + 1] << 8; p += 2; return true; };
    int n = 0, head = 0, x = 0;
    if (!u16(c.target) || p >= size) return false;
    c.on = d[p++] != 0;
    if (many(c.target)) { if (!u16(x)) return false; c.tracks = (uint32_t)x; }
    if (!u16(n) || n > most) return false;
    c.v.reserve((size_t)n);
    while ((int)c.v.size() < n)
    {
        if (!u16(head)) return false;
        const int count = head & 0x7FFF;
        if (count == 0 || (int)c.v.size() + count > n) return false;
        if (head & 0x8000) { if (!u16(x)) return false; c.v.insert(c.v.end(), (size_t)count, (uint16_t)x); }
        else for (int i = 0; i < count; ++i) { if (!u16(x)) return false; c.v.push_back((uint16_t)x); }
    }
    return true;
}
}
