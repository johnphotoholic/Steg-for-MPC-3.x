// MidiOut.h - a MIDI port of the plugin's own, so that the steps can play other tracks.
//
// SPDX-License-Identifier: MIT
//
// The MPC ignores MIDI that a plugin hands back to it. But it lists every port of the Linux MIDI system (the ALSA
// sequencer), so other tracks can choose this one as their MIDI input. This is NOT part of Akai's plugin SDK. The way it
// is done, and the event layout, follow common/alsa_out.h by biomassa, Copyright (c) 2026 Amos Troitski, MIT licence.
//
// The audio thread only writes to a ring and wakes a thread, which does the system calls. Each event carries the time it
// is due, and the MIDI system's own clock sends it then.

#pragma once
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <semaphore.h>
#include <string>
#include <thread>

#ifndef STEG_ALSA
#define STEG_ALSA "libasound.so.2"
#endif

class MidiOut
{
public:
    MidiOut() { sem_init(&wake_, 0, 0); }
    ~MidiOut()
    {
        quit_ = true;
        sem_post(&wake_);
        if (thread_.joinable()) thread_.join();
        close();
        if (slot_ >= 0) used().fetch_and(~(1u << slot_));
        sem_destroy(&wake_);
    }
    MidiOut(const MidiOut&) = delete;
    MidiOut& operator=(const MidiOut&) = delete;

    static int64_t now() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    // ---- worker thread: opens the port once; it then stays until the plugin is removed, so that tracks keep their choice
    bool open()
    {
        if (ready_) return true;
        if (failed_) return false;
        if (slot_ < 0)   // a second Steg gets the name "Steg 2"
        {
            uint32_t v = used().load();
            int k;
            do k = v == ~0u ? 31 : __builtin_ctz(~v); while (!used().compare_exchange_weak(v, v | (1u << k)));
            slot_ = k;
        }
        name_ = slot_ == 0 ? "Steg" : "Steg " + std::to_string(slot_ + 1);
        if (!openPort()) { close(); failed_ = true; return false; }
        thread_ = std::thread([this] { loop(); });
        ready_ = true;
        return true;
    }
    bool ready() const { return ready_.load(std::memory_order_acquire); }
    bool failed() const { return failed_; }
    std::string name() const { return name_ + " MIDI Out"; }   // worker thread, or after ready()

    // ---- audio thread
    bool put(int channel, int note, int velocity, int64_t due)   // velocity 0 = the note ends
    {
        const uint32_t w = w_.load(std::memory_order_relaxed);
        if (w - r_.load(std::memory_order_acquire) >= kRing) return false;
        ring_[w % kRing] = {due, (uint8_t)channel, (uint8_t)note, (uint8_t)velocity};
        w_.store(w + 1, std::memory_order_release);
        return true;
    }
    void blockDone(int64_t t)   // once per audio block
    {
        alive_.store(t, std::memory_order_relaxed);
        const uint32_t w = w_.load(std::memory_order_relaxed);
        if (w != told_) { told_ = w; sem_post(&wake_); }
    }

private:
    struct Event { int64_t due; uint8_t channel, note, velocity; };
    struct SeqEvent   // snd_seq_event_t
    {
        uint8_t type, flags, tag, queue;
        uint32_t sec, nsec;
        uint8_t fromClient, fromPort, toClient, toPort;
        uint8_t channel, note, velocity, offVelocity;
        uint32_t duration, unused;
    };
    static_assert(sizeof(SeqEvent) == 28, "the size of snd_seq_event_t");
    static constexpr uint32_t kRing = 1024;

    static std::atomic<uint32_t>& used() { static std::atomic<uint32_t> u{0}; return u; }

    template <typename F> bool find(F& f, const char* n) { f = reinterpret_cast<F>(dlsym(lib_, n)); return f != nullptr; }
    bool openPort()
    {
        lib_ = dlopen(STEG_ALSA, RTLD_NOW | RTLD_LOCAL);
        if (!lib_) return false;
        int (*open)(void**, const char*, int, int) = nullptr;
        int (*setName)(void*, const char*) = nullptr;
        int (*makePort)(void*, const char*, unsigned, unsigned) = nullptr;
        int (*makeQueue)(void*) = nullptr;
        int (*control)(void*, int, int, int, void*) = nullptr;
        if (!find(open, "snd_seq_open") || !find(close_, "snd_seq_close") || !find(setName, "snd_seq_set_client_name") ||
            !find(makePort, "snd_seq_create_simple_port") || !find(output_, "snd_seq_event_output") || !find(drain_, "snd_seq_drain_output"))
            return false;
        if (open(&seq_, "default", 1 /* output */, 1 /* do not wait */) < 0) { seq_ = nullptr; return false; }
        setName(seq_, name_.c_str());
        port_ = makePort(seq_, "MIDI Out", (1u << 0) | (1u << 5) /* others may read it */, (1u << 1) | (1u << 20) /* MIDI, application */);
        if (port_ < 0) return false;
        if (find(makeQueue, "snd_seq_alloc_queue") && find(control, "snd_seq_control_queue"))   // without it, events go out at once
        {
            const int q = makeQueue(seq_);
            if (q >= 0 && control(seq_, q, 30 /* start */, 0, nullptr) >= 0) queue_ = q;
            drain_(seq_);
        }
        return true;
    }
    void close()
    {
        if (seq_ && close_) close_(seq_);
        if (lib_) dlclose(lib_);
        seq_ = lib_ = nullptr;
    }
    void send(int channel, int note, int velocity, int64_t in)
    {
        SeqEvent e;
        std::memset(&e, 0, sizeof e);
        e.type = velocity > 0 ? 6 : 7;     // note on, note off
        e.queue = 253;                     // at once
        if (queue_ >= 0 && in > 0)
        {
            e.queue = (uint8_t)queue_;
            e.flags = 1 | 2;               // real time, counted from now
            e.sec = (uint32_t)(in / 1000000000LL); e.nsec = (uint32_t)(in % 1000000000LL);
        }
        e.fromPort = (uint8_t)port_;
        e.toClient = 254; e.toPort = 253;  // to everyone who has chosen this port
        e.channel = (uint8_t)channel; e.note = (uint8_t)note; e.velocity = (uint8_t)velocity;
        output_(seq_, &e);
        uint64_t& on = sounding_[channel][note >> 6];
        const uint64_t bit = 1ull << (note & 63);
        on = velocity > 0 ? on | bit : on & ~bit;
    }
    void silence()   // nothing may hang, whatever happened to the audio thread
    {
        bool any = false;
        for (int c = 0; c < 16; ++c) for (int n = 0; n < 128; ++n) if (sounding_[c][n >> 6] >> (n & 63) & 1) { send(c, n, 0, 0); any = true; }
        if (any) drain_(seq_);
    }
    void loop()
    {
        for (;;)
        {
            timespec t;
            clock_gettime(CLOCK_REALTIME, &t);
            t.tv_nsec += 100000000;
            if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; ++t.tv_sec; }
            while (sem_timedwait(&wake_, &t) != 0 && errno == EINTR) {}
            const int64_t start = now();
            uint32_t r = r_.load(std::memory_order_relaxed);
            const uint32_t w = w_.load(std::memory_order_acquire);
            if (r != w)
            {
                for (; r != w; ++r)
                {
                    const Event& e = ring_[r % kRing];
                    send(e.channel, e.note, e.velocity, std::min<int64_t>(e.due - start, 1000000000LL));
                }
                r_.store(r, std::memory_order_release);
                drain_(seq_);
            }
            if (quit_) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); silence(); return; }   // what is still due goes first
            if (start - alive_.load(std::memory_order_relaxed) > 400000000LL) silence();   // the MPC no longer runs the plugin
        }
    }

    Event ring_[kRing] = {};
    std::atomic<uint32_t> w_{0}, r_{0};
    uint32_t told_ = 0;
    std::atomic<int64_t> alive_{0};
    std::atomic<bool> ready_{false}, failed_{false}, quit_{false};
    sem_t wake_;
    std::thread thread_;
    std::string name_ = "Steg";
    int slot_ = -1, port_ = -1, queue_ = -1;
    uint64_t sounding_[16][2] = {};
    void* lib_ = nullptr;
    void* seq_ = nullptr;
    int (*close_)(void*) = nullptr;
    int (*output_)(void*, SeqEvent*) = nullptr;
    int (*drain_)(void*) = nullptr;
};
