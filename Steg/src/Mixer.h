// The page MIXER: what the sound of the drums goes through before it leaves Steg.
// Drum > its volume > PUNCH, as much of it as its send lets in > compressor > limiter > out. Nothing here adds latency.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace mixer
{
inline float toGain(float db) { return std::pow(10.0f, db * 0.05f); }
inline float toDb(float x) { return 20.0f * std::log10(std::max(x, 1e-6f)); }
inline float pole(float ms, float sr) { return 1.0f - std::exp(-1000.0f / (std::max(ms, 0.01f) * sr)); }   // how far a follower goes in one sample

// Quick versions for each sample: the MPC's processor has other things to do. Off by less than 0.04 dB (log2, exp2) and 0.03 (soft, wave).
inline float log2q(float x)
{
    uint32_t b; std::memcpy(&b, &x, 4);
    const int e = (int)(b >> 23) - 127;
    b = (b & 0x7FFFFFu) | 0x3F800000u;
    float m; std::memcpy(&m, &b, 4);
    return (float)e + ((-0.33582878f * m + 2.0f) * m - 1.65871022f);
}
inline float exp2q(float x)
{
    x = std::max(x, -120.0f);
    const float f = std::floor(x), t = x - f;
    const uint32_t b = (uint32_t)((int)f + 127) << 23;
    float p; std::memcpy(&p, &b, 4);
    return p * (1.0f + t * (0.6951786f + t * (0.2261726f + t * 0.0786488f)));
}
inline float quickDb(float x) { return 6.0206f * log2q(std::max(x, 1e-6f)); }
inline float quickGain(float db) { return exp2q(db * 0.16609640f); }
inline float soft(float x) { x = std::min(std::max(x, -3.0f), 3.0f); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }   // as tanh
inline float wave(float turn) { const float x = 2.0f * turn - 1.0f, y = -4.0f * x * (1.0f - std::fabs(x)); return y * (0.775f + 0.225f * std::fabs(y)); }   // a sine, turn from 0 to 1

struct Low   // 6 dB per octave
{
    float z = 0.0f, a = 0.1f;
    void set(float hz, float sr) { a = 1.0f - std::exp(-6.2831853f * std::min(hz, 0.45f * sr) / sr); }
    float run(float x) { return z += a * (x - z); }
};
struct Follow   // the level of a sound: goes up at one speed, down at another
{
    float z = 0.0f, up = 0.1f, down = 0.001f;
    void set(float upMs, float downMs, float sr) { up = pole(upMs, sr); down = pole(downMs, sr); }
    float run(float x) { z += (x > z ? up : down) * (x - z); if (z < 1e-9f) z = 0.0f; return z; }
};

// ---- PUNCH: an effect that all drums share, each with its own amount
struct Punch
{
    struct Set { float attack = 0, sustain = 0, boom = 0, tune = 55, shack = 0, shift = 0, space = 0, size = 0.3f, squeeze = 0, dirt = 0, more = 0, level = 1; };   // 0 to 1, attack, sustain and shift -1 to 1

    void prepare(float rate)   // of a new one
    {
        sr = rate;
        fast.set(0.4f, 45, sr); slow.set(18, 45, sr); tail.set(0.4f, 420, sr);
        lowA.set(110, sr); lowB.set(110, sr); under.set(2, 130, sr); underSlow.set(35, 130, sr); round.set(320, sr);
        for (Low& x : bright) x.set(1800, sr);
        for (Low& x : hiss) x.set(2600, sr);
        snap.set(0.3f, 65, sr);
        for (Low& x : wetHigh) x.set(180, sr);
        for (Low& x : damp) x.set(5200, sr);
        hold.set(0.05f, 12, sr); squeezeUp = pole(4, sr); squeezeDown = pole(85, sr);
        dc = std::exp(-6.2831853f * 12.0f / sr);
    }

    void run(float* l, float* r, int n, const Set& s)
    {
        const float knock = s.attack * 1.1f, ring = s.sustain * 0.9f;
        const float drive = 1.0f + s.dirt * s.dirt * 14.0f, lean = 0.18f * s.dirt, zero = soft(lean), even = 0.3f / (soft(0.3f * drive + lean) - zero);
        const float from = -6.0f - 26.0f * s.squeeze, slope = 1.0f - 1.0f / (1.0f + 5.0f * s.squeeze), lift = -from * slope * 0.58f;
        const float push = toGain(11.0f * s.more), hz = s.shift * std::fabs(s.shift) * 450.0f;
        const float seconds = 0.12f + 1.9f * s.size * s.size;
        int len[4]; float back[4];
        for (int k = 0; k < 4; ++k)
        {
            static const float ms[4] = {13.7f, 17.9f, 23.3f, 29.3f};
            len[k] = std::min(kRoom - 1, std::max(8, (int)(ms[k] * (0.5f + 1.5f * s.size) * 0.001f * sr)));
            back[k] = std::pow(10.0f, -3.0f * (float)len[k] / (seconds * sr));
        }
        for (int i = 0; i < n; ++i)
        {
            float x[2] = {l[i], r[i]};
            const float loud = std::max(std::fabs(x[0]), std::fabs(x[1]));
            // Attack and Sustain: where a fast level is above a slow one, a hit begins; where a slow one is above, it rings out.
            const float a = fast.run(loud), b = slow.run(loud), c = tail.run(loud);
            if ((knock != 0.0f || ring != 0.0f) && a > 1e-5f)
            {
                const float hit = std::min(0.6931472f * log2q(std::max(a / std::max(b, 1e-6f), 1.0f)), 1.6f), rest = std::min(0.6931472f * log2q(std::max(c / a, 1.0f)), 1.6f);
                gain += 0.15f * (exp2q(1.442695f * std::min(std::max(knock * hit + ring * rest, -2.0f), 1.4f)) - gain);
            }
            else gain += 0.15f * (1.0f - gain);
            x[0] *= gain; x[1] *= gain;

            // Boom: a deep tone under everything that has low end. Shack: noise on everything bright.
            const float mono = 0.5f * (x[0] + x[1]);
            const float body = under.run(std::fabs(lowB.run(lowA.run(mono)))), before = underSlow.run(body);
            ++since;
            if (body > 0.004f && body > 2.0f * before && since > (int)(0.05f * sr)) { phase = 0.0f; since = 0; }   // each hit begins the tone anew
            phase += s.tune / sr; if (phase >= 1.0f) phase -= 1.0f;
            const float tone = round.run(wave(phase) * body) * 3.2f * s.boom;
            const float edge = snap.run(std::fabs(mono - bright[0].run(mono)));
            for (int k = 0; k < 2; ++k)
            {
                seed = seed * 1664525u + 1013904223u;
                const float noise = (float)(int32_t)seed * (1.0f / 2147483648.0f);
                x[k] += tone + (noise - hiss[k].run(noise)) * edge * 1.5f * s.shack;
            }
            // Shift: moves all tones by the same number of Hz, so that they are no longer in tune with each other
            if (hz != 0.0f || turned > 0.0f)
            {
                turned += 0.002f * ((hz != 0.0f ? 1.0f : 0.0f) - turned); if (hz == 0.0f && turned < 0.001f) turned = 0.0f;
                turn += hz / sr; turn -= std::floor(turn);
                const float sn = wave(turn), cs = wave(turn >= 0.75f ? turn - 0.75f : turn + 0.25f);
                for (int k = 0; k < 2; ++k) { float re, im; quad[k].run(x[k], re, im); x[k] += turned * (re * cs - im * sn - x[k]); }
            }
            // Space: a small room
            if (s.space > 0.0f || wet > 0.0f)
            {
                wet = s.space;
                float o[4];
                for (int k = 0; k < 4; ++k) o[k] = damp[k].run(room[k][(at - len[k]) & (kRoom - 1)]) * back[k];
                const float in[2] = {x[0] - wetHigh[0].run(x[0]), x[1] - wetHigh[1].run(x[1])}, p = o[0] + o[1], q = o[2] + o[3], u = o[0] - o[1], v = o[2] - o[3];
                const float mixed[4] = {p + q, u + v, p - q, u - v};
                for (int k = 0; k < 4; ++k) room[k][at] = in[k & 1] + 0.5f * mixed[k] + 1e-18f;
                at = (at + 1) & (kRoom - 1);
                x[0] += s.space * 0.8f * (o[0] + o[2]); x[1] += s.space * 0.8f * (o[1] + o[3]);
            }
            // Compress: makes loud and quiet hits more alike
            if (s.squeeze > 0.0f)
            {
                const float over = quickDb(hold.run(std::max(std::fabs(x[0]), std::fabs(x[1])))) - from, want = over > 0.0f ? over * slope : 0.0f;
                cut += (want > cut ? squeezeUp : squeezeDown) * (want - cut);
                const float g = quickGain(lift - cut);
                x[0] *= g; x[1] *= g;
            }
            // Saturate, and More: louder without getting over full level
            for (int k = 0; k < 2; ++k)
            {
                if (s.dirt > 0.0f)
                {
                    const float y = (soft(x[k] * drive + lean) - zero) * even;
                    const float w = std::min(1.0f, s.dirt * 5.0f), z = x[k] + w * (y - x[k]);
                    dcOut[k] = z - dcIn[k] + dc * dcOut[k]; dcIn[k] = z; x[k] = std::fabs(dcOut[k]) < 1e-15f ? 0.0f : dcOut[k];
                }
                if (s.more > 0.0f)
                {
                    const float y = x[k] * push, m = std::fabs(y);
                    x[k] = m <= 0.6f ? y : std::copysign(0.6f + 0.38f * soft((m - 0.6f) / 0.38f), y);
                }
            }
            l[i] = x[0] * s.level; r[i] = x[1] * s.level;
        }
    }

private:
    static constexpr int kRoom = 16384;   // a power of 2; long enough for 192 kHz
    struct Quad   // two copies of a sound a quarter turn apart (all-pass filters by Olli Niemitalo)
    {
        float x1[8] = {}, x2[8] = {}, y1[8] = {}, y2[8] = {}, late = 0.0f;
        static float pass(float x, float a, float& x1, float& x2, float& y1, float& y2) { const float y = a * (x + y2) - x2; x2 = x1; x1 = x; y2 = y1; y1 = std::fabs(y) < 1e-15f ? 0.0f : y; return y; }
        void run(float x, float& re, float& im)
        {
            static const float a[8] = {0.6923878f * 0.6923878f, 0.9360654322959f * 0.9360654322959f, 0.9882295226860f * 0.9882295226860f, 0.9987488452737f * 0.9987488452737f,
                                       0.4021921162426f * 0.4021921162426f, 0.8561710882420f * 0.8561710882420f, 0.9722909545651f * 0.9722909545651f, 0.9952884791278f * 0.9952884791278f};
            float p = x, q = x;
            for (int k = 0; k < 4; ++k) p = pass(p, a[k], x1[k], x2[k], y1[k], y2[k]);
            for (int k = 4; k < 8; ++k) q = pass(q, a[k], x1[k], x2[k], y1[k], y2[k]);
            re = late; late = p; im = q;
        }
    };
    float sr = 44100, gain = 1, phase = 0, turn = 0, turned = 0, wet = 0, cut = 0, squeezeUp = 0.01f, squeezeDown = 0.001f, dc = 0.999f, dcIn[2] = {}, dcOut[2] = {};
    Follow fast, slow, tail, under, underSlow, snap, hold;
    Low lowA, lowB, round, bright[1], hiss[2], wetHigh[2], damp[4];
    Quad quad[2];
    uint32_t seed = 1;
    int since = 1 << 20, at = 0;
    float room[4][kRoom] = {};
};

// ---- The compressor. It listens to the mix or to one drum, to all of it or only around one frequency.
struct Compressor
{
    struct Set { float threshold = -18, ratio = 4, attack = 10, release = 120, makeup = 0, mix = 1, hz = 0; };
    float cut = 0;   // dB, for the meter too
    void prepare(float rate) { *this = Compressor(); sr = rate; level.set(0.05f, 10, sr); }
    void run(float* l, float* r, const float* key, int n, const Set& s)
    {
        const float up = pole(s.attack, sr), down = pole(s.release, sr), slope = 1.0f - 1.0f / s.ratio, made = toGain(s.makeup);
        const float g = std::tan(3.1415927f * std::min(std::max(s.hz, 20.0f), 0.4f * sr) / sr), k = 1.0f, a = 1.0f / (1.0f + g * (g + k));
        for (int i = 0; i < n; ++i)
        {
            float x = key[i];
            if (s.hz > 0.0f)   // a band about 1.4 octaves wide
            {
                const float v3 = x - z2, v1 = a * z1 + g * a * v3, v2 = z2 + g * v1;
                z1 = 2.0f * v1 - z1; z2 = 2.0f * v2 - z2; x = k * v1;
                if (std::fabs(z1) < 1e-15f) z1 = 0.0f;
                if (std::fabs(z2) < 1e-15f) z2 = 0.0f;
            }
            const float over = quickDb(level.run(std::fabs(x))) - s.threshold;
            const float want = slope * (over <= -3.0f ? 0.0f : over >= 3.0f ? over : (over + 3.0f) * (over + 3.0f) / 12.0f);   // a soft knee of 6 dB
            cut += (want > cut ? up : down) * (want - cut);
            const float y = 1.0f - s.mix + s.mix * made * quickGain(-cut);
            l[i] *= y; r[i] *= y;
        }
    }
private:
    float sr = 44100, z1 = 0, z2 = 0;
    Follow level;
};

// ---- The limiter: nothing gets above the ceiling
struct Limiter
{
    float cut = 1;
    void prepare(float rate) { cut = 1; down = pole(70, rate); }
    void run(float* l, float* r, int n, float gain, float ceiling)
    {
        for (int i = 0; i < n; ++i)
        {
            l[i] *= gain; r[i] *= gain;
            const float loud = std::max(std::fabs(l[i]), std::fabs(r[i])), want = loud > ceiling ? ceiling / loud : 1.0f;
            cut = want < cut ? want : std::min(want, cut + down * (1.0f - cut));
            l[i] *= cut; r[i] *= cut;
        }
    }
private:
    float down = 0.001f;
};
}
