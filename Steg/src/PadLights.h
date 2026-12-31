// PadLights.h - paints the 16 pads. Experimental: not part of Akai's plugin SDK, a firmware update can break it.
//
// SPDX-License-Identifier: MIT
//
// Message (Akai mpc-sdk, controller-mode-midi/docs/pads.md): F0 47 7F <model> 65 00 04 <light> <R> <G> <B> F7.
// MPCe pads (MPC XL, model 5A; MPC Live III, model 58) have four lights each: light = pad * 4 + 0..3. Other MPCs have one: light = pad.
// The model ID is each MPC's own (Akai mpc-sdk, controller-mode-midi/docs/protocol.md). A panel seems to ignore the messages for other models.
// The port search follows driftLoop, Copyright (c) 2026 Amos Troitski, MIT licence (github.com/biomassa/mpc-plugins).
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
        char id[8] = "";
        if (model_ && !model_->four) std::snprintf(id, sizeof id, " (%02X)", model_->id);
        setStatus(std::string("OK: ") + (id[0] ? model_->name + std::string(id) : portName_ + (usb_[0] && !model_ ? " " + std::string(usb_) : "")));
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
        const bool one = model_ && !model_->four;   // an MPC with one light per pad: always its own message, whatever is chosen on SETUP
        const int per = mode_ == 1 && !one ? 4 : 1;
        const uint8_t model = one ? model_->id : mode_ == 1 ? (model_ ? model_->id : 0x5A) : model_ && model_->id == 0x58 ? 0x58 : 0x00;   // 00 is the MPC One G2, as driftLoop measured
        uint8_t m[48];
        for (int k = 0; k < per; ++k)
        {
            const uint8_t one[12] = {0xF0, 0x47, 0x7F, model, 0x65, 0x00, 0x04, (uint8_t)(pad * per + k),
                                     (uint8_t)(c >> 16 & 0x7F), (uint8_t)(c >> 8 & 0x7F), (uint8_t)(c & 0x7F), 0xF7};
            std::memcpy(m + k * 12, one, 12);
        }
        return writeAll(m, per * 12);
    }

    struct Model { uint8_t id; bool four; const char *name, *port, *code; };
    // port: part of the panel's name; code: Akai's product code in the device tree. The first line that fits counts, so longer names come first.
    static const Model* models(int& n)
    {
        static const bool g2 = sizeof(void*) == 8;   // the second generation runs 64 bit software
        static const Model m[] = {
            {0x58, true, "MPC Live III", "Live III", ""}, {0x5A, true, "MPC XL", "MPC XL", ""},
            {0x56, false, "MPC One+", "One+", "ACVA2"}, {0x47, false, "MPC Live II", "Live II", "ACVB"}, {0x47, false, "MPC Live II", "Live Mk II", ""},
            {0x4B, false, "MPC Key 61", "Key 61", "ACVM"}, {(uint8_t)(g2 ? 0x01 : 0x57), false, "MPC Key 37", "Key 37", ""}, {0x57, false, "MPC Key 37", "", "ACVR"}, {0x01, false, "MPC Key 37", "", ""},
            {(uint8_t)(g2 ? 0x00 : 0x46), false, "MPC One", "MPC One", ""}, {0x46, false, "MPC One", "Studio Live", "ACVA"}, {0x00, false, "MPC One", "", ""},
            {0x3A, false, "MPC X", "MPC X", "ACV5"}, {0x3A, false, "MPC X", "", "ACV5S"}, {0x3B, false, "MPC Live", "MPC Live", "ACV8"}, {0x3B, false, "MPC Live", "", "ACV8U"}};
        n = (int)(sizeof m / sizeof *m);
        return m;
    }
    // What the panel says about itself: its USB product number is the model ID on the older MPCs. Its name comes second.
    static const Model* modelOf(const char* name, const char* usb)
    {
        int n; const Model* m = models(n);
        for (int i = 0; i < n; ++i) if (m[i].four && std::strstr(name, m[i].port)) return m + i;
        unsigned vendor = 0, product = 0;
        if (std::sscanf(usb, "%x:%x", &vendor, &product) == 2 && vendor == 0x09E8)
            for (int i = 0; i < n; ++i) if (m[i].id == product) return m + i;
        for (int i = 0; i < n; ++i) if (m[i].port[0] && std::strstr(name, m[i].port)) return m + i;
        return nullptr;
    }
    static const Model* modelOfCode(const char* code)
    {
        int n; const Model* m = models(n);
        for (int i = 0; i < n; ++i) if (m[i].code[0] && std::strcmp(code, m[i].code) == 0) return m + i;
        return nullptr;
    }

#ifdef __linux__
    static void readLine(const char* path, char* out, int size)
    {
        out[0] = 0;
        const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) return;
        const ssize_t n = ::read(fd, out, (size_t)size - 1);
        ::close(fd);
        out[n > 0 ? n : 0] = 0;
        out[std::strcspn(out, "\r\n ")] = 0;
    }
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
    static bool isPanel(int fd, char* name, char* usb = nullptr)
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
        if (usb)
        {
            char file[48];
            std::snprintf(file, sizeof file, "/proc/asound/card%d/usbid", std::atoi(path + 14));
            readLine(file, usb, 16);
        }
        return inf.stream == SNDRV_RAWMIDI_STREAM_OUTPUT && inf.subdevice == 0 && std::strstr((const char*)inf.name, "MPC") != nullptr;
    }
    int find()
    {
        seenName_[0] = 0; model_ = nullptr; usb_[0] = 0;
        int found = -1;
        for (int fd = 3; fd < 1024; ++fd)
        {
            char name[32] = {}, usb[16] = {};
            if (!isPanel(fd, name, usb)) { if (name[0]) std::memcpy(seenName_, name, sizeof name); continue; }
            const Model* m = modelOf(name, usb);
            if (found >= 0 && !m) continue;   // a panel whose model is known goes before another "MPC", such as a connected controller
            found = fd; model_ = m;
            std::memcpy(portName_, name, sizeof name); std::memcpy(usb_, usb, sizeof usb);
            if (m) break;
        }
        if (found >= 0 && !(model_ && model_->four) && !modelOf("", usb_))   // no USB number: the device's product code says more than a name
        {
            char code[16];
            readLine("/sys/firmware/devicetree/base/inmusic,product-code", code, sizeof code);
            if (const Model* m = modelOfCode(code)) model_ = m;
        }
        return found;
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
    char portName_[32] = {}, seenName_[32] = {}, usb_[16] = {};
    const Model* model_ = nullptr;   // nullptr = not known, then the choice on SETUP counts alone
    std::mutex m_;
    std::string status_ = "WAITING FOR PAGE";
};
