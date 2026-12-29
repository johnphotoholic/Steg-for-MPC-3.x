// SendBus.h - carries Send 1 to 3 from Steg to the Steg Send effect.
//
// SPDX-License-Identifier: MIT
//
// The MPC only plays the first stereo output of a plugin instrument, so a plugin can't feed the MPC's sends by itself.
// All plugins run inside one MPC process, though, and can share memory. Steg writes its sends here; the Steg Send
// effect, placed on a track or a return, plays them there. The idea of such a companion effect is known from Percolator
// OUT, TR-MPC Tap FX and Anginotron OUT; this code is new.
//
// Each Steg has its own ring per send. The MPC runs plugins on several threads in no fixed order, so a reader stays
// one block behind the writer. If either stops, the reader is silent and starts again cleanly.
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

class SendBus
{
public:
    static constexpr int kSends = 3, kWriters = 8;
    static constexpr uint32_t kFrames = 8192, kGuard = 128;

    SendBus()
    {
        const std::string mine = "steg-bus1-" + std::to_string((long)getpid());
        removeOld(mine);
        const int fd = open(("/dev/shm/" + mine).c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0) return;
        if (ftruncate(fd, sizeof(Shared)) == 0)   // new memory is all zero, which is a valid empty bus
        {
            void* p = mmap(nullptr, sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd, 0);
            if (p != MAP_FAILED) mem_ = static_cast<Shared*>(p);
        }
        close(fd);
    }
    ~SendBus()
    {
        leave();
        if (mem_) munmap(mem_, sizeof(Shared));
    }
    SendBus(const SendBus&) = delete;
    SendBus& operator=(const SendBus&) = delete;

    bool ok() const { return mem_ != nullptr; }

    // --- writer (Steg)
    bool join()
    {
        for (int w = 0; mem_ && slot_ < 0 && w < kWriters; ++w)
        {
            uint32_t none = 0;
            if (mem_->writer[w].used.compare_exchange_strong(none, 1)) slot_ = w;
        }
        return slot_ >= 0;
    }
    void leave() { if (mem_ && slot_ >= 0) mem_->writer[slot_].used.store(0); slot_ = -1; }
    // Call for every frame of the block with i = 0.., then publish(n).
    void put(int send, uint32_t i, float l, float r)
    {
        if (slot_ < 0) return;
        Writer& w = mem_->writer[slot_];
        float* f = w.ring[send][(w.pos.load(std::memory_order_relaxed) + i) & (kFrames - 1)];
        f[0] = l; f[1] = r;
    }
    void publish(uint32_t n) { if (slot_ >= 0) mem_->writer[slot_].pos.fetch_add(n, std::memory_order_release); }
    int writers()   // how many Stegs have written since the last call
    {
        int n = 0;
        for (int w = 0; mem_ && w < kWriters; ++w)
        {
            const uint32_t pos = mem_->writer[w].pos.load(std::memory_order_relaxed);
            if (mem_->writer[w].used.load(std::memory_order_relaxed) && pos != wrote_[w]) ++n;
            wrote_[w] = pos;
        }
        return n;
    }
    uint32_t readerCount(int send) const { return mem_ ? mem_->reads[send].load(std::memory_order_relaxed) : 0; }

    // --- reader (Steg Send): adds the send to out. Returns true if at least one Steg is writing.
    bool read(int send, float* l, float* r, uint32_t n, float gain0, float gain1)
    {
        if (!mem_ || n == 0 || n > kFrames / 4) return false;
        mem_->reads[send].fetch_add(1, std::memory_order_relaxed);
        bool any = false;
        for (int w = 0; w < kWriters; ++w)
        {
            Writer& wr = mem_->writer[w];
            Cursor& c = cursor_[w];
            const uint32_t pos = wr.pos.load(std::memory_order_acquire);
            const bool moved = pos != c.seen;
            c.seen = pos;
            if (!wr.used.load(std::memory_order_relaxed)) { c.sync = false; continue; }
            any = any || moved;
            int32_t have = (int32_t)(pos - c.at);
            if (!c.sync || have < (int32_t)n || have > (int32_t)(kFrames / 2))
            {
                c.sync = moved;
                if (!moved) continue;
                c.at = pos - n - kGuard;
            }
            for (uint32_t i = 0; i < n; ++i)
            {
                const float* f = wr.ring[send][(c.at + i) & (kFrames - 1)];
                const float g = gain0 + (gain1 - gain0) * (float)i / (float)n;
                l[i] += f[0] * g; r[i] += f[1] * g;
            }
            c.at += n;
        }
        return any;
    }

private:
    struct Writer { std::atomic<uint32_t> used, pos; float ring[kSends][kFrames][2]; };
    struct Shared { std::atomic<uint32_t> reads[kSends]; uint32_t pad; Writer writer[kWriters]; };
    struct Cursor { uint32_t at = 0, seen = 0; bool sync = false; };

    // The memory of an MPC run that has ended. Only files with exactly this name pattern, and only if that process is gone.
    static void removeOld(const std::string& mine)
    {
        DIR* d = opendir("/dev/shm");
        if (!d) return;
        while (dirent* e = readdir(d))
        {
            int pid = 0; char rest = 0;
            if (mine == e->d_name || std::sscanf(e->d_name, "steg-bus1-%d%c", &pid, &rest) != 1 || pid <= 0) continue;
            struct stat st;
            if (stat(("/proc/" + std::to_string(pid)).c_str(), &st) != 0) unlink((std::string("/dev/shm/") + e->d_name).c_str());
        }
        closedir(d);
    }

    Shared* mem_ = nullptr;
    int slot_ = -1;
    Cursor cursor_[kWriters];
    uint32_t wrote_[kWriters] = {};
};
