// PadLights.h - paints the 16 pads. Experimental: not part of Akai's plugin SDK, a firmware update can break it.
//
// SPDX-License-Identifier: MIT
//
// Message (Akai mpc-sdk, controller-mode-midi/docs/pads.md): F0 47 7F <model> 65 00 04 <light> <R> <G> <B> F7.
// MPCe pads (MPC XL, model 5A; MPC Live III, model 58) have four lights each: light = pad * 4 + 0..3. Other MPCs have one: light = pad.
// The port search follows driftLoop, Copyright (c) 2026 Amos Troitski, MIT licence (github.com/biomassa/mpc-plugins).
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#ifdef __linux__
#include <cerrno>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>
#include <sound/asound.h>
#endif

class PadLights
{
public:
    static uint32_t rgb(int r, int g, int b) { return (uint32_t)(r << 16 | g << 8 | b); }

    // Worker thread only. mode: 0 off, 1 MPCe pads with four lights, 2 older pads with one light.
    void paint(const uint32_t* colours, int mode, bool visible, bool padHeld, double now)
    {
        on_ = mode != 0 && visible;
        if (!on_) { forget(); setStatus(mode == 0 ? "OFF" : "WAITING FOR PAGE"); return; }
        if (mode != mode_) { mode_ = mode; forget(); }
        if (now - checkedAt_ >= 2000.0)   // the MPC app can reopen its ports
        {
            checkedAt_ = now;
            if (!isPanel(fd_, nullptr)) fd_ = find();
        }
        if (fd_ < 0) { setStatus(seenName_[0] ? std::string("NO PANEL: ") + seenName_ : std::string("NO MIDI PORT FOUND")); return; }
        if (now - fullAt_ >= 1000.0) { fullAt_ = now; forget(); }   // the MPC may have painted over us
        // The MPC flashes a pad when it is hit: while a pad is held, and shortly after, paint often.
        if (padHeld) hotUntil_ = now + 400.0;
        const bool hot = now < hotUntil_ && now - hotAt_ >= 40.0;
        if (hot) { hotAt_ = now; forget(); }
        for (int p = 0; p < 16; ++p)
        {
            if (valid_[p] && sent_[p] == colours[p]) continue;
            if (!send(p, colours[p])) { fd_ = -1; setStatus("WRITE FAILED"); return; }
            sent_[p] = colours[p]; valid_[p] = true;
        }
        setStatus(std::string("OK: ") + portName_);
    }

    // Worker thread only. When a pad is hit, the MPC lights all pads with the same note name (C, D, ...) for a moment.
    // Paints just these pads again, so it can be done every few milliseconds.
    void repaint(const uint32_t* colours, uint32_t pads)
    {
        if (fd_ < 0 || mode_ == 0 || !on_) return;
        for (int p = 0; p < 16; ++p) if (pads & (1u << p)) { if (send(p, colours[p])) { sent_[p] = colours[p]; valid_[p] = true; } }
    }

    std::string status() { std::lock_guard<std::mutex> l(m_); return status_; }

private:
    void forget() { for (bool& v : valid_) v = false; }
    void setStatus(const std::string& s) { std::lock_guard<std::mutex> l(m_); if (status_ != s) status_ = s.substr(0, 31); }

    bool send(int pad, uint32_t c)
    {
        const int per = mode_ == 1 ? 4 : 1;
        const uint8_t model = mode_ == 1 ? (std::strstr(portName_, "Live III") ? 0x58 : 0x5A) : 0x00;   // 00 is what driftLoop measured on the MPC One G2
        uint8_t m[48];
        for (int k = 0; k < per; ++k)
        {
            const uint8_t one[12] = {0xF0, 0x47, 0x7F, model, 0x65, 0x00, 0x04, (uint8_t)(pad * per + k),
                                     (uint8_t)(c >> 16 & 0x7F), (uint8_t)(c >> 8 & 0x7F), (uint8_t)(c & 0x7F), 0xF7};
            std::memcpy(m + k * 12, one, 12);
        }
        return writeAll(m, per * 12);
    }

#ifdef __linux__
    bool writeAll(const uint8_t* p, int n)
    {
        for (int tries = 0; n > 0 && tries < 50;)   // never leave half a message in the port
        {
            const ssize_t w = ::write(fd_, p, (size_t)n);
            if (w > 0) { p += w; n -= (int)w; continue; }
            if (w < 0 && errno != EAGAIN && errno != EINTR) return false;
            ++tries; ::usleep(1000);
        }
        return n == 0;
    }
    // Is this handle the MPC app's open output port to its own panel?
    static bool isPanel(int fd, char* name)
    {
        if (fd < 0) return false;
        char link[48], path[128];
        std::snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
        const ssize_t n = readlink(link, path, sizeof path - 1);
        if (n <= 0) return false;
        path[n] = 0;
        if (std::strncmp(path, "/dev/snd/midiC", 14) != 0) return false;
        const int fl = fcntl(fd, F_GETFL);
        if (fl < 0 || (fl & O_ACCMODE) == O_RDONLY) return false;
        snd_rawmidi_info inf;
        std::memset(&inf, 0, sizeof inf);
        inf.stream = SNDRV_RAWMIDI_STREAM_OUTPUT;
        if (ioctl(fd, SNDRV_RAWMIDI_IOCTL_INFO, &inf) != 0) return false;
        if (name) std::snprintf(name, 32, "%.24s/%u", (const char*)inf.name, inf.subdevice);
        return inf.stream == SNDRV_RAWMIDI_STREAM_OUTPUT && inf.subdevice == 0 && std::strstr((const char*)inf.name, "MPC") != nullptr;
    }
    int find()
    {
        seenName_[0] = 0;
        for (int fd = 3; fd < 1024; ++fd)
        {
            char name[32] = {};
            if (isPanel(fd, name)) { std::memcpy(portName_, name, sizeof name); return fd; }
            if (name[0]) std::memcpy(seenName_, name, sizeof name);
        }
        return -1;
    }
#else
    bool writeAll(const uint8_t*, int) { return false; }
    static bool isPanel(int, char*) { return false; }
    int find() { return -1; }
#endif

    int fd_ = -1, mode_ = 0;
    double checkedAt_ = -1e9, fullAt_ = -1e9, hotUntil_ = -1e9, hotAt_ = -1e9;
    uint32_t sent_[16] = {};
    bool valid_[16] = {}, on_ = false;
    char portName_[32] = {}, seenName_[32] = {};
    std::mutex m_;
    std::string status_ = "WAITING FOR PAGE";
};
