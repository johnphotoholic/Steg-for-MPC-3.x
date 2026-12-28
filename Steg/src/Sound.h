// Sound.h - one loaded sample, ready for the audio thread.
//
// SPDX-License-Identifier: MIT
#pragma once

#include "KitFile.h"
#include "dsp/wav.h"

#include <algorithm>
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
};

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
inline Sound* loadSound(const Source& src)
{
    Sound* s = new Sound();
    if (src.path.empty()) return s;
    if (src.path == "kick") makeKick(*s);
    else
    {
        struct stat st;
        dsp::WavData w;
        // The MPC keeps its memory locked, so very long files are refused: 60 MB is about 3 minutes of 24-bit stereo.
        if (stat(src.path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > (60 << 20) || !dsp::loadWav(src.path, w)
            || w.numFrames() < 1 || !(w.sampleRate >= 1000.0 && w.sampleRate <= 400000.0))
        { delete s; return nullptr; }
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
