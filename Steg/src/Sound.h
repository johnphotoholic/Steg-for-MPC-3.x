// Sound.h - one loaded sample, ready for the audio thread.
//
// SPDX-License-Identifier: MIT
#pragma once

#include "KitFile.h"
#include "dsp/wav.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <sys/stat.h>
#include <vector>

struct Sound
{
    std::vector<float> l, r;          // r is empty for a mono sample
    double rate = 44100.0;
    float tune = 0.0f, gainL = 1.0f, gainR = 1.0f;
    int group = 0;
    const uint32_t id = next();        // never used twice, so a stretched copy knows its sample
    static uint32_t next() { static std::atomic<uint32_t> n{0}; return ++n; }
};

// The place next to `at` where the wave goes through zero: a sample that begins or ends there doesn't click. Within 25 ms, half a
// wave of 20 Hz; if there is none, `at` stays.
inline size_t zeroNear(const Sound& s, double at)
{
    const long n = (long)s.l.size(), i = std::lround(at), far = (long)(s.rate * 0.025);
    if (i <= 0) return 0;
    if (i >= n) return (size_t)n;
    auto f = [&](long j) { return s.r.empty() ? s.l[(size_t)j] : s.l[(size_t)j] + s.r[(size_t)j]; };
    auto zero = [&](long j) { return j > 0 && j < n && (f(j) == 0.0f || (f(j - 1) < 0.0f) != (f(j) < 0.0f)); };   // between j - 1 and j
    for (long d = 0; d <= far; ++d)
        for (const long j : {i - d, i + d})
            if (zero(j)) return (size_t)(std::fabs(f(j - 1)) < std::fabs(f(j)) ? j - 1 : j);
    return (size_t)i;
}
struct Cut { size_t from = 0, to = 0; };
inline Cut cutAt(const Sound& s, double from, double to)
{
    const Cut c{zeroNear(s, from), zeroNear(s, to)};
    return c.to >= c.from + 64 ? c : Cut{(size_t)std::max(0.0, from), (size_t)std::min((double)s.l.size(), std::max(to, from + 1.0))};
}
inline Cut cutOf(const Sound& s, float start, float end)   // the part from Start to End, both in percent
{
    const double size = (double)s.l.size(), from = start * 0.01 * 0.99 * size;
    return cutAt(s, from, std::max(end * 0.01 * size, from + 0.01 * size));
}

// What a project remembers about a track's sound.
struct Source
{
    std::string path;                 // "" = empty track, "kick" = the built-in kick, else a WAV file
    std::string name;
    float tune = 0.0f, gain = 1.0f, pan = 0.5f;
    double start = 0.0, end = 0.0;
    bool reverse = false;
    int group = 0;
};

inline void makeKick(Sound& s)
{
    const int n = (int)(1.2 * 44100);
    s.l.resize((size_t)n);
    double phase = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / 44100.0;
        s.l[(size_t)i] = (float)(0.9 * std::sin(6.283185307 * phase) * std::exp(-t * 5.5) * std::min(1.0, (n - i) / 400.0));
        phase += 50.0 * (1.0 + 5.0 * std::exp(-t / 0.018)) / 44100.0;
    }
}

// Loads what `src` describes. Not for the audio thread. Returns nullptr if the file is missing or can't be used.
struct LastWav { std::string path; dsp::WavData wav; };   // the pads of a chopped sample share one file: it is read once
inline Sound* loadSound(const Source& src, LastWav* last = nullptr)
{
    Sound* s = new Sound();
    if (src.path.empty()) return s;
    if (src.path == "kick") makeKick(*s);
    else
    {
        struct stat st;
        LastWav own;
        LastWav& from = last ? *last : own;
        dsp::WavData& w = from.wav;
        const bool same = !from.path.empty() && from.path == src.path;
        if (!same) { from.path.clear(); w = dsp::WavData(); }
        // The MPC keeps its memory locked, so very long files are refused: 60 MB is about 3 minutes of 24-bit stereo.
        if (!same && (stat(src.path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > (60 << 20) || !dsp::loadWav(src.path, w)
            || w.numFrames() < 1 || !(w.sampleRate >= 1000.0 && w.sampleRate <= 400000.0)))
        { delete s; return nullptr; }
        from.path = src.path;
        s->rate = w.sampleRate;
        size_t a = 0, b = w.numFrames();
        if (src.end > src.start && src.start >= 0 && src.start < (double)b) { a = (size_t)src.start; b = (size_t)std::min((double)b, src.end); }
        if (b <= a) { a = 0; b = w.numFrames(); }
        s->l.assign(w.channels[0].begin() + (long)a, w.channels[0].begin() + (long)b);
        if (w.numChannels() > 1) s->r.assign(w.channels[1].begin() + (long)a, w.channels[1].begin() + (long)b);
        for (std::vector<float>* c : {&s->l, &s->r})
        {
            for (float& v : *c) if (!(v >= -8.0f && v <= 8.0f)) v = 0.0f;   // a float file can hold NaN
            if (src.reverse) std::reverse(c->begin(), c->end());
        }
    }
    s->tune = src.tune;
    s->gainL = src.gain * std::min(1.0f, 2.0f * (1.0f - src.pan));
    s->gainR = src.gain * std::min(1.0f, 2.0f * src.pan);
    s->group = src.group;
    return s;
}
