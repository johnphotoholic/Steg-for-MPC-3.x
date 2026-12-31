// RecIn.h - carries the sound to be recorded from the Steg Send effect to Steg, and what a recording needs besides.
//
// SPDX-License-Identifier: MIT
//
// The MPC gives a plugin instrument no audio input. An effect has one, so a Steg Send that is set to RECORD hands on what it
// hears, the other way round from SendBus.h. That such an effect works was shown by driftLoop In by biomassa; this code is new.
// It sits on an audio track with the input to record from, or on any other track, to record that one.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

class RecIn
{
public:
    static constexpr int kWriters = 4;
    static constexpr uint32_t kFrames = 16384, kGuard = 128;

    RecIn()
    {
        const std::string mine = "steg-rec2-" + std::to_string((long)getpid());
        removeOld(mine);
        const int fd = open(("/dev/shm/" + mine).c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0) return;
        if (ftruncate(fd, sizeof(Shared)) == 0)
        {
            void* p = mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd, 0);
            if (p != MAP_FAILED) mem_ = static_cast<Shared*>(p);
        }
        close(fd);
    }
    ~RecIn() { leave(); if (mem_) munmap(mem_, sizeof(Shared)); }
    RecIn(const RecIn&) = delete;
    RecIn& operator=(const RecIn&) = delete;

    // --- writer (Steg Send)
    bool join()
    {
        for (int w = 0; mem_ && slot_ < 0 && w < kWriters; ++w)
        {
            uint32_t none = 0;
            if (mem_->writer[w].used.compare_exchange_strong(none, 1)) { slot_ = w; mem_->writer[w].wish.store(0); }
        }
        return slot_ >= 0;
    }
    void leave() { if (mem_ && slot_ >= 0) mem_->writer[slot_].used.store(0); slot_ = -1; }
    void write(const float* l, const float* r, uint32_t n)
    {
        if (slot_ < 0) return;
        Writer& w = mem_->writer[slot_];
        const uint32_t pos = w.pos.load(std::memory_order_relaxed);
        for (uint32_t i = 0; i < n; ++i) { float* f = w.ring[(pos + i) & (kFrames - 1)]; f[0] = l[i]; f[1] = r[i]; }
        w.pos.store(pos + n, std::memory_order_release);
    }
    // Is the track heard? Steg Send says so here, and the key on Steg's page can ask for the other (0 = nothing asked, 1 = off, 2 = on).
    void tellMonitor(bool on) { if (slot_ >= 0) mem_->writer[slot_].monitor.store(on ? 1 : 0, std::memory_order_relaxed); }
    int monitorWish() { return slot_ >= 0 ? (int)mem_->writer[slot_].wish.exchange(0, std::memory_order_relaxed) : 0; }
    uint32_t readerCount() const { return mem_ ? mem_->reads.load(std::memory_order_relaxed) : 0; }

    // --- reader (Steg). Fills l and r. False = nobody writes, or not yet in step: then they are silent.
    bool read(float* l, float* r, uint32_t n)
    {
        std::memset(l, 0, sizeof(float) * n); std::memset(r, 0, sizeof(float) * n);
        if (!mem_ || n == 0 || n > kFrames / 4) return false;
        mem_->reads.fetch_add(1, std::memory_order_relaxed);
        bool moved[kWriters];
        int first = -1;
        for (int w = 0; w < kWriters; ++w)
        {
            const uint32_t pos = mem_->writer[w].pos.load(std::memory_order_acquire);
            moved[w] = mem_->writer[w].used.load(std::memory_order_relaxed) && pos != seen_[w];
            seen_[w] = pos;
            idle_[w] = moved[w] ? 0 : idle_[w] < 1000000 ? idle_[w] + (int)n : idle_[w];
            if (first < 0 && moved[w]) first = w;
        }
        if (from_ < 0 || idle_[from_] > 8192) { from_ = first; sync_ = false; }   // the one that is read stays, until it stops
        if (from_ < 0) return false;
        const uint32_t pos = seen_[from_];
        const int32_t have = (int32_t)(pos - at_);
        if (!sync_ || have < (int32_t)n || have > (int32_t)(kFrames / 2))
        {
            sync_ = moved[from_];
            if (!sync_) return false;
            at_ = pos - n - kGuard;
        }
        lag_ = (int)(pos - at_);
        const Writer& w = mem_->writer[from_];
        for (uint32_t i = 0; i < n; ++i)
        {
            const float* f = w.ring[(at_ + i) & (kFrames - 1)];
            l[i] = f[0] > -8.0f && f[0] < 8.0f ? f[0] : 0.0f;   // also no NaN
            r[i] = f[1] > -8.0f && f[1] < 8.0f ? f[1] : 0.0f;
        }
        at_ += n;
        return true;
    }
    bool monitor() const { return from_ >= 0 && mem_->writer[from_].monitor.load(std::memory_order_relaxed) != 0; }
    void askMonitor(bool on) { if (from_ >= 0) mem_->writer[from_].wish.store(on ? 2 : 1, std::memory_order_relaxed); }
    int lag() const { return lag_; }   // how much later than it was heard the sound arrives here, in frames

private:
    struct Writer { std::atomic<uint32_t> used, pos, monitor, wish; float ring[kFrames][2]; };
    struct Shared { std::atomic<uint32_t> reads; uint32_t pad; Writer writer[kWriters]; };

    static void removeOld(const std::string& mine)   // as in SendBus.h
    {
        DIR* d = opendir("/dev/shm");
        if (!d) return;
        while (dirent* e = readdir(d))
        {
            int pid = 0; char rest = 0;
            if (mine == e->d_name || std::sscanf(e->d_name, "steg-rec2-%d%c", &pid, &rest) != 1 || pid <= 0) continue;
            struct stat st;
            if (stat(("/proc/" + std::to_string(pid)).c_str(), &st) != 0) unlink((std::string("/dev/shm/") + e->d_name).c_str());
        }
        closedir(d);
    }

    Shared* mem_ = nullptr;
    int slot_ = -1, from_ = -1, lag_ = 0, idle_[kWriters] = {};
    uint32_t at_ = 0, seen_[kWriters] = {};
    bool sync_ = false;
};

// Room for one recording. Made once, when the page RECORD is opened for the first time.
struct Take
{
    static constexpr int kSeconds = 60, kPart = 512;   // the loudest value of each part of 512 frames, for the picture
    std::vector<float> l, r;
    std::unique_ptr<std::atomic<float>[]> peak;
    explicit Take(double rate) : l((size_t)(rate * kSeconds)), r(l.size()), peak(new std::atomic<float>[l.size() / kPart + 1]) {}
    size_t size() const { return l.size(); }
};

inline float peakOf(const float* l, const float* r, uint32_t n)   // r may be nullptr
{
    float top = 0.0f;
    for (uint32_t i = 0; i < n; ++i) top = std::max(top, std::max(std::fabs(l[i]), r ? std::fabs(r[i]) : 0.0f));
    return top;
}

// A limiter for a finished recording: it knows what comes, so it turns down 5 ms ahead of a peak and nothing gets past it.
// Both channels alike. What is below `top` and not next to a peak stays bit for bit.
inline void holdPeaks(float* l, float* r, uint32_t n, float top, double rate)
{
    const uint32_t ahead = std::max(1u, (uint32_t)(0.005 * rate));
    const float back = 1.0f - (float)std::exp(-1.0 / (0.08 * rate));
    std::vector<float> g(n, 1.0f);
    float e = 1.0f;
    for (uint32_t i = 0; i < n; ++i)   // what is needed at each place, let go slowly
    {
        const float a = std::max(std::fabs(l[i]), std::fabs(r[i])), need = a > top ? top / a : 1.0f;
        e += (1.0f - e) * back;
        if (e > 0.99999f) e = 1.0f;
        if (need < e) e = need;
        g[i] = e;
    }
    // The lowest of this and the next `ahead` places, then the mean of the last `ahead` of those: a smooth way down that is there in time.
    std::vector<uint32_t> q(ahead + 2);
    std::vector<float> low(n);
    size_t first = 0, count = 0;
    for (uint32_t i = n; i-- > 0;)
    {
        while (count && g[q[(first + count - 1) % q.size()]] >= g[i]) --count;
        q[(first + count) % q.size()] = i; ++count;
        while (q[first] > i + ahead) { first = (first + 1) % q.size(); --count; }
        low[i] = g[q[first]];
    }
    double sum = ahead;   // of 1 - before the beginning nothing was turned down
    for (uint32_t i = 0; i < n; ++i)
    {
        sum += (double)low[i] - (i >= ahead ? (double)low[i - ahead] : 1.0);
        const float a = std::max(std::fabs(l[i]), std::fabs(r[i]));
        float x = sum > ahead - 1e-4 ? 1.0f : (float)(sum / ahead);
        if (a * x > top) x = top / a;   // a peak in the very first moments
        l[i] *= x; r[i] *= x;
    }
}

// A WAV file with 24 bits. First under another name, so that there is never half a file. r may be nullptr (mono).
inline bool writeWav24(const std::string& path, const float* l, const float* r, uint32_t frames, uint32_t rate)
{
    const std::string fresh = path + ".new";
    FILE* f = std::fopen(fresh.c_str(), "wb");
    if (!f) return false;
    const uint32_t ch = r ? 2 : 1, data = frames * ch * 3, pad = data & 1;
    uint8_t h[44];
    auto u32 = [&](int at, uint32_t v) { for (int i = 0; i < 4; ++i) h[at + i] = (uint8_t)(v >> (8 * i)); };
    auto u16 = [&](int at, uint32_t v) { h[at] = (uint8_t)v; h[at + 1] = (uint8_t)(v >> 8); };
    std::memcpy(h, "RIFF", 4); u32(4, 36 + data + pad); std::memcpy(h + 8, "WAVEfmt ", 8); u32(16, 16);
    u16(20, 1); u16(22, ch); u32(24, rate); u32(28, rate * ch * 3); u16(32, ch * 3); u16(34, 24); std::memcpy(h + 36, "data", 4); u32(40, data);
    bool ok = std::fwrite(h, 1, 44, f) == 44;
    std::vector<uint8_t> b;
    b.reserve(65536 + 8);
    for (uint32_t i = 0; i < frames && ok; ++i)
    {
        for (uint32_t c = 0; c < ch; ++c)
        {
            const float x = c ? r[i] : l[i];
            const int32_t v = (int32_t)std::lround((x < -1.0f ? -1.0f : x > 1.0f ? 1.0f : x) * 8388607.0f);
            b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); b.push_back((uint8_t)(v >> 16));
        }
        if (b.size() >= 65536) { ok = std::fwrite(b.data(), 1, b.size(), f) == b.size(); b.clear(); }
    }
    if (pad) b.push_back(0);
    ok = ok && std::fwrite(b.data(), 1, b.size(), f) == b.size();
    ok = std::fflush(f) == 0 && fsync(fileno(f)) == 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    if (ok && std::rename(fresh.c_str(), path.c_str()) == 0) return true;
    std::remove(fresh.c_str());
    return false;
}
