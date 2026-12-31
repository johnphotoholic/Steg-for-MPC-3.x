// The pad lights with a simulated panel for each MPC: Steg's own code looks for the MPC app's port, finds out the model and paints.
// The panel here does what Akai's documents say: it takes only messages with its own model ID and remembers the colours.
// It can't show how a real panel behaves, nor which names and numbers a real MPC reports.
//   g++ -std=c++17 -I<Steg>/src test_padlights.cpp -o padlights && ./padlights
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>
#include <sound/asound.h>

struct Port { int fd, card, sub; std::string name; };
static std::vector<Port> ports;                     // what the MPC app has open
static std::map<std::string, std::string> files;    // the small files Steg reads
static const Port* portOf(int fd) { for (const Port& p : ports) if (p.fd == fd) return &p; return nullptr; }
static ssize_t fakeReadlink(const char* path, char* out, size_t n)
{
    int fd = -1; std::sscanf(path, "/proc/self/fd/%d", &fd);
    const Port* p = portOf(fd);
    return p ? std::snprintf(out, n, "/dev/snd/midiC%dD0", p->card) : -1;
}
static int fakeIoctl(int fd, unsigned long, snd_rawmidi_info* i)
{
    const Port* p = portOf(fd); if (!p) return -1;
    std::snprintf((char*)i->name, sizeof i->name, "%s", p->name.c_str()); i->subdevice = p->sub; i->stream = SNDRV_RAWMIDI_STREAM_OUTPUT;
    return 0;
}
static int fakeOpen(const char* path, int)
{
    const auto f = files.find(path); if (f == files.end()) return -1;
    int p[2]; if (::pipe(p) != 0) return -1;
    if (::write(p[1], f->second.data(), f->second.size()) < 0) return -1;
    ::close(p[1]); return p[0];
}
#define readlink fakeReadlink
#define ioctl fakeIoctl
#define open fakeOpen
#include "PadLights.h"
#undef readlink
#undef ioctl
#undef open

static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL line %d (%s): %s\n", __LINE__, what.c_str(), #c); } } while (0)
static std::string what;

struct Panel
{
    int id, lights, in = -1, out = -1, foreign = 0, broken = 0; uint32_t colour[64]; std::string raw;
    Panel(int id, int lights) : id(id), lights(lights) { int p[2]; if (::pipe(p)) throw 1; in = p[0]; out = p[1]; fcntl(in, F_SETFL, O_NONBLOCK); for (uint32_t& c : colour) c = 0xFFFFFF; }
    ~Panel() { ::close(in); ::close(out); }
    void read()
    {
        raw.clear(); char b[4096]; for (ssize_t n; (n = ::read(in, b, sizeof b)) > 0;) raw.append(b, (size_t)n);
        for (size_t i = 0; i < raw.size();)
        {
            const size_t e = raw.find('\xF7', i); if (e == std::string::npos) { ++broken; break; }
            const uint8_t* m = (const uint8_t*)raw.data() + i;
            if (e - i != 11 || m[0] != 0xF0 || m[1] != 0x47 || m[2] != 0x7F || m[4] != 0x65 || m[5] != 0 || m[6] != 4 || m[7] >= 64) ++broken;
            else if (m[3] != id) ++foreign;
            else if (m[7] < lights) colour[m[7]] = (uint32_t)(m[8] << 16 | m[9] << 8 | m[10]);
            i = e + 1;
        }
    }
};
static void look(PadLights& l, uint32_t* c, int mode, double now) { l.paint(c, mode, true, false, now); }

int main()
{
    struct Case { const char* what; int id, lights; const char *name, *usb, *code; };
    const bool g2 = sizeof(void*) == 8;
    std::vector<Case> cases = {
        {"One+ by USB", 0x56, 16, "MPC One+ MIDI", "09e8:0056", "ACVA2"}, {"One+, name like the One", 0x56, 16, "MPC One MIDI", "09e8:0056", ""}, {"One+, name of the One, code", 0x56, 16, "MPC One MIDI", "", "ACVA2"}, {"One+ by name", 0x56, 16, "MPC One+ MIDI", "", ""},
        {"One+ by product code", 0x56, 16, "MPC MIDI", "", "ACVA2"}, {"One by USB", 0x46, 16, "MPC One MIDI", "09e8:0046", "ACVA"}, {"One, older name", 0x46, 16, "MPC Studio Live Public", "", "ACVA"},
        {"Live", 0x3B, 16, "MPC Live Controller", "09e8:003b", "ACV8"}, {"Live by name", 0x3B, 16, "MPC Live Controller", "", ""}, {"Live II", 0x47, 16, "MPC Live II", "09e8:0047", "ACVB"}, {"Live II by name", 0x47, 16, "MPC Live II", "", ""},
        {"X", 0x3A, 16, "MPC X Controller", "09e8:003a", "ACV5"}, {"X by name", 0x3A, 16, "MPC X Controller", "", ""}, {"X SE", 0x3A, 16, "MPC Controller", "", "ACV5S"},
        {"Key 61", 0x4B, 16, "MPC Key 61 MIDI", "09e8:004b", "ACVM"}, {"Key 37", 0x57, 16, "MPC Key 37 MIDI", "09e8:0057", "ACVR"}, {"Key 37 G2", 0x01, 16, "MPC Key 37 MIDI", "09e8:0001", ""}, {"One G2 by USB", 0x00, 16, "MPC One MIDI", "09e8:0000", ""}};
    if (g2) { cases.push_back({"One G2 by name", 0x00, 16, "MPC One MIDI", "", ""}); cases.push_back({"Key 37 G2 by name", 0x01, 16, "MPC Key 37 MIDI", "", ""}); }
    uint32_t c[16];
    for (const Case& k : cases)
        for (int mode : {1, 2})
        {
            what = std::string(k.what) + (mode == 1 ? ", MPCe" : ", Standard");
            Panel p(k.id, k.lights), other(k.id, 16);
            ports = {{other.out, 1, 1, k.name}, {p.out, 1, 0, k.name}};   // the app has a second, private port open
            files.clear(); if (*k.usb) files["/proc/asound/card1/usbid"] = std::string(k.usb) + "\n"; if (*k.code) files["/sys/firmware/devicetree/base/inmusic,product-code"] = std::string(k.code) + '\0';
            PadLights l; double now = 5000;
            for (int bar = 0; bar < 20; ++bar, now += 100)   // the running light moves on: white, all others amber or dark
            {
                for (int i = 0; i < 16; ++i) c[i] = i == bar % 16 ? PadLights::rgb(110, 110, 110) : i % 4 ? 0 : PadLights::rgb(60, 30, 0);
                look(l, c, mode, now); p.read();
                for (int i = 0; i < 16; ++i) CHECK(p.colour[i] == c[i]);
                CHECK(p.foreign == 0 && p.broken == 0);
            }
            c[3] = PadLights::rgb(1, 2, 3); l.repaint(c, 1u << 3); p.read(); CHECK(p.colour[3] == c[3]);
            other.read(); CHECK(other.raw.empty());
            if (mode == 2) std::printf("%-26s %s\n", k.what, l.status().c_str());
            l.paint(c, 0, true, false, now); p.read(); CHECK(p.raw.empty() && l.status() == "OFF");
        }
    // the four lights of the MPCe pads: byte for byte as before, in both settings, whatever else the device says
    struct Quad { const char* name; int id; int standard; };
    for (const Quad& q : {Quad{"MPC XL MIDI", 0x5A, 0x00}, Quad{"MPC XL Controller", 0x5A, 0x00}, Quad{"MPC Live III MIDI", 0x58, 0x58}})
        for (const char* usb : {"", "09e8:005a", "09e8:0058", "09e8:105a", "1d6b:0104"}) for (int mode : {1, 2})
        {
            what = std::string(q.name) + " " + usb + (mode == 1 ? ", MPCe" : ", Standard");
            Panel p(q.id, 64); ports = {{p.out, 2, 0, q.name}}; files.clear(); if (*usb) files["/proc/asound/card2/usbid"] = usb;
            for (int i = 0; i < 16; ++i) c[i] = PadLights::rgb(i, 2 * i, 3 * i);
            std::string want;
            for (int i = 0; i < 16; ++i) for (int n = 0; n < (mode == 1 ? 4 : 1); ++n)
                for (int b : {0xF0, 0x47, 0x7F, mode == 1 ? q.id : q.standard, 0x65, 0, 4, mode == 1 ? i * 4 + n : i, i, 2 * i, 3 * i, 0xF7}) want += (char)b;
            PadLights l; look(l, c, mode, 5000); p.read(); CHECK(p.raw == want); CHECK(l.status() == std::string("OK: ") + q.name + "/0");
            if (mode == 1) for (int i = 0; i < 64; ++i) CHECK(p.colour[i] == c[i / 4]);
        }
    {   what = "a connected controller";   // the MPC's own panel goes first, also when the app opened the other one before it
        Panel studio(0x4A, 16), own(0x56, 16); ports = {{studio.out, 3, 0, "MPC Studio Mk II"}, {own.out, 1, 0, "MPC One+ MIDI"}};
        files = {{"/proc/asound/card3/usbid", "09e8:004a"}, {"/proc/asound/card1/usbid", "09e8:0056"}};
        PadLights l; look(l, c, 1, 5000); studio.read(); own.read(); CHECK(studio.raw.empty() && !own.raw.empty() && own.foreign == 0);
    }
    {   what = "unknown model";   // the choice on SETUP counts as before, and the page shows the numbers
        Panel p(0x00, 16); ports = {{p.out, 1, 0, "MPC New MIDI"}}; files = {{"/proc/asound/card1/usbid", "09e8:0077"}};
        PadLights l; look(l, c, 2, 5000); p.read(); CHECK(p.foreign == 0 && !p.raw.empty()); std::printf("unknown: %s\n", l.status().c_str()); CHECK(l.status().find("0077") != std::string::npos);
    }
    {   what = "no port"; ports.clear(); files.clear(); PadLights l; look(l, c, 2, 5000); CHECK(l.status() == "NO MIDI PORT FOUND"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
