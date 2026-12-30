// Stretch.h - makes a sample last a number of beats without changing its pitch.
//
// The stretched copies are made on a thread of their own, never while a drum starts: the audio thread only looks one up, by its
// Key, and plays the sample as it is until the copy is there. The algorithm is Signalsmith Stretch (MIT), see signalsmith-stretch.h.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include "Sound.h"
#include "signalsmith-stretch.h"

namespace stretch
{
static constexpr int kChoices = 10, kOldTop = 7;   // up to 1.1.6 the longest was 4 BARS, choice 7
inline const char* const* names() { static const char* const n[kChoices] = {"OFF", "1/2 BEAT", "1 BEAT", "2 BEATS", "3 BEATS", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS"}; return n; }
inline double beats(int choice) { static const double b[kChoices] = {0, 0.5, 1, 2, 3, 4, 8, 16, 32, 64}; return b[std::max(0, std::min(choice, kChoices - 1))]; }

// Projects and beats keep a choice as a part of the longest one. In those that have nothing longer than 4 BARS this stays as it
// was up to 1.1.6, so that both can read them.
inline int choiceOf(float n, int top = kChoices - 1) { return (int)std::lround(std::max(0.0f, std::min(n, 1.0f)) * (float)top); }
inline float fromOld(float n) { return (float)choiceOf(n, kOldTop) / (float)(kChoices - 1); }
inline float toOld(float n) { return (float)std::min(choiceOf(n), kOldTop) / (float)kOldTop; }

struct Key
{
    uint32_t sound = 0;       // Sound::id of the sample
    int choice = 0;           // how many beats
    int tune = 0;             // in 1/100 semitones: a higher sample plays faster, so its copy is longer
    int tempo = 0;            // in 1/100 BPM
    size_t from = 0, to = 0;  // the part of the sample that is stretched
    size_t whole = 0;         // so many samples become that number of beats: the part itself, or that of the drum if a step plays another one
    bool samePart(const Key& o) const { return from == o.from && to == o.to && whole == o.whole; }
    bool operator==(const Key& o) const { return sound == o.sound && choice == o.choice && tune == o.tune && tempo == o.tempo && samePart(o); }
};

// How many samples the copy has. 0 = can't be done.
inline size_t length(const Key& k, double rate)
{
    if (k.choice <= 0 || k.tempo < 500 || k.whole == 0 || k.to < k.from + 64) return 0;
    const double n = beats(k.choice) * 6000.0 / k.tempo * rate * std::pow(2.0, k.tune / 1200.0) * (double)(k.to - k.from) / (double)k.whole;
    return n < 64.0 || n > 6.0e6 ? 0 : (size_t)std::lround(n);
}

// Where something is hit: the loudness jumps up within 5 ms.
inline std::vector<size_t> attacks(const Sound& in)
{
    const size_t size = in.l.size(), frame = std::max<size_t>(16, (size_t)(in.rate * 0.005)), n = size / frame;
    std::vector<float> e(n);
    float top = 0.0f, last = 0.0f;
    for (size_t i = 0; i < n; ++i)
    {
        float sum = 0.0f;
        for (size_t j = i * frame; j < (i + 1) * frame; ++j)
        {
            const float x = in.r.empty() ? in.l[j] : 0.5f * (in.l[j] + in.r[j]), d = x - last;   // highs count more: they make the attack
            last = x;
            sum += 0.05f * x * x + d * d;
        }
        e[i] = sum; top = std::max(top, sum);
    }
    std::vector<size_t> at;
    size_t next = 0;
    for (size_t i = 0; i < n; ++i)
    {
        float before = 0.0f;
        for (size_t j = i > 4 ? i - 4 : 0; j < i; ++j) before = std::max(before, e[j]);
        if (i < next || e[i] < 1.0e-3f * top || e[i] < 3.0f * before) continue;
        // the exact sample: where it first gets a good part of the way up
        auto loud = [&](size_t j) { return std::fabs(in.r.empty() ? in.l[j] : 0.5f * (in.l[j] + in.r[j])); };
        const size_t from = i * frame - (i > 0 ? frame / 2 : 0), to = std::min(size, (i + 1) * frame);
        float rest = 0.0f, peak = 0.0f;
        for (size_t j = from > frame ? from - frame : 0; j < from; ++j) rest = std::max(rest, loud(j));
        for (size_t j = from; j < to; ++j) peak = std::max(peak, loud(j));
        size_t x = from;
        while (x < to && loud(x) < rest + 0.05f * (peak - rest)) ++x;
        at.push_back(x < to ? x : i * frame);
        next = i + 10;   // 50 ms
    }
    return at;
}

// stop() is asked now and then; true ends the work without a result.
template <typename Stop> std::unique_ptr<Sound> make(const Sound& all, const Key& key, Stop stop)
{
    const size_t out = length(key, all.rate);
    if (out == 0 || key.to > all.l.size()) return nullptr;
    Sound in;
    in.rate = all.rate; in.tune = all.tune; in.gainL = all.gainL; in.gainR = all.gainR; in.group = all.group;
    in.l.assign(all.l.begin() + (long)key.from, all.l.begin() + (long)key.to);
    if (!all.r.empty()) in.r.assign(all.r.begin() + (long)key.from, all.r.begin() + (long)key.to);
    const size_t size = in.l.size();
    const int channels = in.r.empty() ? 1 : 2;
    signalsmith::stretch::SignalsmithStretch<float> s;
    const int hop = std::max(64, (int)(in.rate * 0.0125));   // blocks of 50 ms: attacks stay short, and a deep kick still fits in
    s.configure(channels, hop * 4, hop);
    const size_t before = (size_t)s.inputLatency(), after = (size_t)s.outputLatency();

    std::unique_ptr<Sound> to(new Sound());
    to->rate = in.rate; to->tune = in.tune; to->gainL = in.gainL; to->gainR = in.gainR; to->group = in.group;
    const std::vector<float>* from[2] = {&in.l, &in.r};
    std::vector<float>* made[2] = {&to->l, &to->r};
    std::vector<float> a[2], b[2];
    for (int c = 0; c < channels; ++c) { a[c] = *from[c]; a[c].resize(size + before); b[c].resize(out + after); }
    const float* i0[2] = {a[0].data(), a[1].data()};
    s.seek(i0, (int)before, (double)size / (double)out);
    // in pieces, so that it can be stopped; the ends of the pieces are rounded, their sum is exact
    const size_t pieces = std::max<size_t>(1, out / 8192);
    size_t x = 0, y = 0;
    for (size_t p = 1; p <= pieces; ++p)
    {
        if (stop()) return nullptr;
        const size_t x1 = size * p / pieces, y1 = out * p / pieces;
        const float* i[2] = {a[0].data() + before + x, channels > 1 ? a[1].data() + before + x : nullptr};
        float* o[2] = {b[0].data() + y, channels > 1 ? b[1].data() + y : nullptr};
        s.process(i, (int)(x1 - x), o, (int)(y1 - y));
        x = x1; y = y1;
    }
    float* rest[2] = {b[0].data() + out, channels > 1 ? b[1].data() + out : nullptr};
    s.flush(rest, (int)after);
    for (int c = 0; c < channels; ++c)
    {
        b[c].erase(b[c].begin(), b[c].begin() + (long)after);   // no second copy: 16 bars are long
        *made[c] = std::move(b[c]);
        for (float& v : *made[c]) if (!(std::fabs(v) < 8.0f)) v = 0.0f;
    }
    // Stretching softens attacks. So each one is put back as it was in the sample, from 20 ms before it to 50 ms after it.
    const std::vector<size_t> hits = attacks(in);
    const double ratio = (double)out / (double)size, ms = in.rate * 0.001;
    auto place = [&](size_t h) { return (double)h * ratio; };
    for (size_t h = 0; h < hits.size(); ++h)
    {
        const double at = place(hits[h]), room = h + 1 < hits.size() ? place(hits[h + 1]) - at : (double)out - at, back = h > 0 ? at - place(hits[h - 1]) : at;
        const long pre = (long)std::min(20.0 * ms, back * 0.35), post = (long)std::min(50.0 * ms, room * 0.6), up = std::max(1L, (long)(pre * 0.5)), down = std::max(1L, (long)(post * 0.6));
        const long y0 = std::lround(at), x0 = (long)hits[h];
        for (long i = -pre; i < post; ++i)
        {
            const long y = y0 + i, x = x0 + i;
            if (y < 0 || y >= (long)out || x < 0 || x >= (long)size) continue;
            const float g = y0 < pre && i <= 0 ? 1.0f : std::min(1.0f, std::min((float)(i + pre) / (float)up, (float)(post - i) / (float)down));
            for (int c = 0; c < channels; ++c) (*made[c])[(size_t)y] += g * ((*from[c])[(size_t)x] - (*made[c])[(size_t)y]);
        }
    }
    const size_t fade = std::min<size_t>((size_t)(in.rate * 0.002), out / 4);
    for (int c = 0; c < channels; ++c) for (size_t i = 0; i < fade; ++i) (*made[c])[out - 1 - i] *= (float)i / (float)fade;
    return to;
}
}
