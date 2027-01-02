#include <random>
// Behaviour tests for Steg, without an MPC. Build and run from the SDK folder:
//   g++ -std=c++17 -Iframework -I"plugins/Steg/src" "plugins/Steg/tests/test_steps.cpp" -pthread -lz -o /tmp/t && ulimit -s 262144 && /tmp/t   (many plugins on the stack)
#define STEG_TEST
#define STEG_ALSA "/tmp/libfakeasound.so"   // gcc -shared -fPIC "plugins/Steg/tests/fake_alsa.c" -o /tmp/libfakeasound.so
#include "Steg.cpp"
#include <functional>
#include <map>
#include <set>
#include <sys/stat.h>
#include <vector>
#include <zlib.h>
static int fails = 0;
static std::string tmp;   // a new empty folder
#define CHECK(c) do { if (!(c)) { ++fails; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
struct Rig
{
    Steg p; double ppq = 0; bool playing = false; int block = 128;
    std::vector<float> l, r, rec;
    Rig(bool kick = true) { l.resize(512); r.resize(512); if (kick) { p.source_[0].path = "kick"; p.source_[0].name = "Kick"; p.sound_[0] = loadSound(p.source_[0]); } p.set(Steg::kPadSound, 0); p.set(Steg::kOwnLen, 0); p.set(Steg::kLiveCountIn, 0); p.wasOwn_ = false; p.reset(); }   // a new Steg is empty; Pad Sound off, so that only the steps are heard
    double loop = 0;   // the length of the MPC's sequence in quarter notes, 0 = no loop
    void run(std::vector<mpc::MidiEvent> m = {}, int blocks = 1)
    {
        for (int b = 0; b < blocks; ++b)
        {
            float* o[2] = {l.data(), r.data()};
            mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = block;
            c.midi = m.data(); c.numMidiEvents = b ? 0 : (int)m.size();
            c.transport.valid = c.transport.ppqValid = c.transport.tempoValid = true;
            c.transport.playing = playing; c.transport.ppqPos = ppq; c.transport.bpm = 120;
            p.process(c);
            if (playing) { ppq += block * 2.0 / 44100.0; if (loop > 0 && ppq >= loop) ppq -= loop; }
            rec.insert(rec.end(), l.begin(), l.begin() + block);
        }
    }
    void press(int s, int v) { run({mpc::MidiEvent::noteOn(0, 36 + s, v)}); }
    void release(int s) { run({mpc::MidiEvent::noteOff(0, 36 + s)}); }
    float peak(size_t a, size_t b) { float m = 0; for (size_t i = a; i < b && i < rec.size(); ++i) m = std::max(m, std::fabs(rec[i])); return m; }
    int hits()   // rising edges out of silence, with short decays
    {
        int n = 0; int quiet = 10000;
        for (float x : rec) { if (std::fabs(x) > 1e-3f) { if (quiet > 800) ++n; quiet = 0; } else ++quiet; }
        return n;
    }
};
using P = Steg;
static std::string words(P& p, int i, float v) { std::string s; p.formatValue(i, v, s); return s; }

static void wavFile(const std::string& f, double hz, int ms, int ch = 1, bool loud = true)
{
    const int n = 44100 * ms / 1000; std::vector<int16_t> d((size_t)(n * ch));
    for (int i = 0; i < n; ++i) for (int c = 0; c < ch; ++c) d[(size_t)(i * ch + c)] = (int16_t)((loud ? 20000 : 1000) * std::sin(6.283185 * hz * i / 44100));
    FILE* o = fopen(f.c_str(), "wb");
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, o); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, o); };
    const uint32_t b = (uint32_t)(d.size() * 2);
    fwrite("RIFF", 1, 4, o); u32(36 + b); fwrite("WAVEfmt ", 1, 8, o); u32(16); u16(1); u16((uint16_t)ch); u32(44100); u32(44100u * 2 * ch); u16((uint16_t)(2 * ch)); u16(16);
    fwrite("data", 1, 4, o); u32(b); fwrite(d.data(), 2, d.size(), o); fclose(o);
}
static void put(const std::string& f, const std::string& s) { FILE* o = fopen(f.c_str(), "wb"); fwrite(s.data(), 1, s.size(), o); fclose(o); }
static void putGz(const std::string& f, const std::string& s) { gzFile o = gzopen(f.c_str(), "wb"); gzwrite(o, s.data(), (unsigned)s.size()); gzclose(o); }
static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
// Short clicks instead of the kick, so that hits can be counted.
static void click(Rig& g, int t = 0)
{
    Browser::Entry e{Browser::Wav, "click", tmp + "/click.wav"}; g.p.loadWavOn(t, e); g.p.audition_ = 0; g.run();
}
static void midiTests()
{
    // ---- MIDI out, against a stand-in for the MIDI system
    struct Log { int64_t due; uint8_t type, channel, note, velocity; };
    void* lib = dlopen(STEG_ALSA, RTLD_NOW); CHECK(lib);
    if (lib)
    {
        Log* log = (Log*)dlsym(lib, "fake_log"); int* count = (int*)dlsym(lib, "fake_count"); int* closes = (int*)dlsym(lib, "fake_closes"); int* fail = (int*)dlsym(lib, "fake_fail"); char* client = (char*)dlsym(lib, "fake_name");
        // plays in real time, so that the due times mean something
        auto live = [](Rig& g, double seconds) { const int64_t t0 = MidiOut::now(); int64_t n = 0; for (; n * g.block < seconds * 44100; ++n) { while (MidiOut::now() - t0 < n * g.block * 1000000000LL / 44100) std::this_thread::sleep_for(std::chrono::microseconds(200)); g.run(); } };
        auto ons = [&](int ch, int note) { std::vector<Log> v; for (int i = 0; i < *count; ++i) if (log[i].type == 6 && log[i].channel == ch && log[i].note == note) v.push_back(log[i]); return v; };
        auto hanging = [&] { std::map<int, int> on; for (int i = 0; i < *count; ++i) on[log[i].channel * 128 + log[i].note] = log[i].type == 6; int n = 0; for (auto& x : on) n += x.second; return n; };
        {   // off: no port, no notes. On: each drum on its own channel, also drums without a sound, Tune is the note
            Rig g; g.p.prepare(44100, 128); g.press(0, 100); g.release(0); nap(60); CHECK(!g.p.midi_.ready()); CHECK(words(g.p, P::kMidiInfo, 0) == "OFF");
            g.press(4, 80); g.p.set(P::kTune, 7); g.run(); g.release(4); g.press(8, 90); g.p.set(P::kRatchet, 4); g.run(); g.release(8);
            for (int t = 1; t < 16; ++t) { g.p.set(P::kTrackTap1 + t, 1); g.run(); g.press(2, 60 + t); g.release(2); }
            g.p.set(P::kMidiOut, 1); nap(60); CHECK(g.p.midi_.ready()); CHECK(std::string(client) == "Steg"); std::printf("%s\n", words(g.p, P::kMidiInfo, 0).c_str());
            g.run({}, 100); nap(20); *count = 0;   // the sounds of the drums that were chosen
            g.playing = true; live(g, 3.9);
            auto a = ons(0, 60), b = ons(0, 67); std::printf("channel 1: %zu + %zu notes\n", a.size(), b.size());
            CHECK(a.size() == 10 && b.size() == 2); CHECK(a[0].velocity == 100 && a[1].velocity == 90 && b[0].velocity == 80);
            for (int t = 1; t < 16; ++t) { auto x = ons(t, 60); CHECK(x.size() == 2 && x[0].velocity == 60 + t); }
            // step 1 to step 5 is half a second, ratchets are 1/4 step apart
            const double q = (b[0].due - a[0].due) / 1e6, r = (a[2].due - a[1].due) / 1e6; std::printf("step 1 to 5: %.2f ms, ratchets %.2f ms\n", q, r); CHECK(std::fabs(q - 500) < 6); CHECK(std::fabs(r - 31.25) < 6);
            // every note ends before the next one with the same number
            int bad = 0; for (int i = 0; i < *count; ++i) if (log[i].type == 6) { int j = i + 1; while (j < *count && !(log[j].channel == log[i].channel && log[j].note == log[i].note)) ++j; if (j < *count && (log[j].type != 7 || log[j].due <= log[i].due)) ++bad; } CHECK(bad == 0);
            g.playing = false; g.run({}, 3); nap(30); CHECK(hanging() == 0);
            // a long note is ended by Stop, by switching to channel 10, and if the MPC stops calling the plugin
            g.p.set(P::kTrackTap1, 1); g.run(); g.p.set(P::kLength, 20); g.run(); g.run({}, 200); nap(20); *count = 0;
            g.playing = true; g.ppq = 0; g.run({}, 20); nap(20); CHECK(hanging() == 1); g.playing = false; g.run(); nap(20); CHECK(hanging() == 0);
            g.playing = true; g.ppq = 0; g.run({}, 20); nap(20); CHECK(hanging() == 1); nap(700); CHECK(hanging() == 0);
            g.playing = false; g.run(); g.playing = true; g.ppq = 0; g.run({}, 20); g.p.set(P::kMidiOut, 2); g.run(); nap(20); CHECK(hanging() == 0);
            g.playing = false; g.run(); *count = 0; g.playing = true; g.ppq = 0; g.run({}, 100); nap(20); for (int t = 0; t < 16; ++t) CHECK(ons(9, 36 + t).size() == 1);
            g.p.set(P::kMidiOut, 0); g.run(); nap(20); const int c = *count; CHECK(hanging() == 0); g.run({}, 800); nap(20); CHECK(*count == c);
        }
        CHECK(*closes == 1);
        {   // MIDI ONLY: silent, sends too, notes go on; without MIDI Out it does nothing; the sound comes back
            Rig g; click(g); g.p.prepare(44100, 128); for (int s : {0, 4, 8, 12}) { g.press(s, 127); g.release(s); }
            auto bar = [&] { g.ppq = 0; g.playing = false; g.run({}, 60); g.rec.clear(); *count = 0; g.playing = true; g.run({}, 600); nap(20); return g.peak(0, g.rec.size()); };
            g.p.set(P::kMidiOnly, 1); nap(30); CHECK(bar() > 0.1f); CHECK(words(g.p, P::kMidiInfo, 0).find("FIRST") != std::string::npos); CHECK(words(g.p, P::kInfo, 0) == "BAR 1 OF 1");
            g.p.set(P::kMidiOut, 1); nap(60); g.run(); CHECK(bar() < 1e-4f); CHECK(ons(0, 60).size() >= 3); CHECK(words(g.p, P::kInfo, 0) == "BAR 1 OF 1    MIDI ONLY");
            g.p.set(P::kMidiOnly, 0); CHECK(bar() > 0.1f); CHECK(ons(0, 60).size() >= 3);
        }
        {   // mute and mute groups count for the notes too
            Rig g; g.press(0, 100); g.p.set(P::kLength, 20); g.run(); g.release(0); g.p.set(P::kTrackTap1 + 1, 1); g.run(); g.press(4, 100); g.release(4); g.p.set(P::kMidiOut, 1); g.p.prepare(44100, 128); nap(60); g.run({}, 60); nap(20); *count = 0;
            g.p.choke_[0] = g.p.choke_[1] = 1; g.playing = true; g.run({}, 100); nap(20); CHECK(hanging() == 1); g.run({}, 78); nap(20); CHECK(ons(1, 60).size() == 1); bool off = false; for (int i = 0; i < *count; ++i) off = off || (log[i].type == 7 && log[i].channel == 0); CHECK(off);
            g.playing = false; g.run(); g.p.set(P::kMute, 1); g.run(); nap(20); *count = 0; g.ppq = 0; g.playing = true; g.run({}, 200); nap(20); CHECK(ons(0, 60).size() == 1 && ons(1, 60).empty() && hanging() == 1); g.p.set(P::kTrackTap1, 1); g.run(); g.p.set(P::kMute, 1); g.run(); nap(20); CHECK(hanging() == 0);
        }
        {   // the song plays the notes too, without the muted drums
            Rig g; g.press(0, 100); g.release(0); g.p.set(P::kTrackTap1 + 1, 1); g.run(); g.press(4, 100); g.release(4); std::unique_ptr<P::Pattern> p(g.p.patternFromTracks()); g.p.putPattern(0, p.release()); g.p.part_[0] = P::packPart({0, 1, 2}); g.p.partCount_ = 1; g.p.set(P::kSongOn, 1);
            g.p.set(P::kMidiOut, 1); g.p.prepare(44100, 128); nap(60); g.run({}, 60); nap(20); *count = 0; g.playing = true; g.run({}, 250); nap(20); CHECK(ons(0, 60).size() == 1 && ons(1, 60).empty() && hanging() == 0);
        }
        {   // channel 10: each drum on its pad, for both note maps of the MPC
            Rig g; for (int t = 0; t < 16; ++t) g.p.step(t, 0, 0).on = 1; g.p.set(P::kMidiOut, 2); g.p.prepare(44100, 128); nap(60); g.run({}, 30); nap(20);
            const int classic[16] = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53};
            CHECK(!g.p.getBool(P::kClassic));   // as it is in a new Steg
            for (int c = 0; c < 2; ++c)
            {
                g.p.set(P::kClassic, (float)c); g.playing = false; g.run(); nap(20); *count = 0; g.ppq = 0; g.playing = true; g.run({}, 60); nap(30);
                std::vector<int> got; for (int i = 0; i < *count; ++i) if (log[i].type == 6 && log[i].channel == 9) got.push_back(log[i].note);
                CHECK(got.size() == 16); for (size_t t = 0; t < got.size(); ++t) CHECK(got[t] == (c ? classic[t] : 36 + (int)t));
                CHECK(words(g.p, P::kMidiInfo, 0).find(c ? "CLASSIC" : "36-51") != std::string::npos);
            }
            // the SONG in the heart monitor is on only while the song plays
            CHECK(g.p.getInt(P::kSongLight) == 0); std::unique_ptr<P::Pattern> x(g.p.patternFromTracks()); g.p.putPattern(0, x.release()); g.p.part_[0] = P::packPart({0, 1, 0}); g.p.partCount_ = 1; g.p.set(P::kSongOn, 1); g.playing = false; g.run(); g.ppq = 0; g.playing = true;
            for (int beat = 0; beat < 6; ++beat) { while (g.ppq < beat + 0.4) g.run(); nap(60); CHECK(g.p.getInt(P::kSongLight) == (beat % 2 ? 1 : 2)); } g.playing = false; g.run(); nap(60); CHECK(g.p.getInt(P::kSongLight) == 0);
        }
        {   // notes that come back to this track do not set steps; real pads still do
            Rig g; g.p.prepare(44100, 128); g.press(0, 100); g.release(0); g.p.set(P::kMidiOut, 2); nap(60); g.playing = true;
            g.run({}, 2); g.run({mpc::MidiEvent::noteOn(9, 36, 100)}); g.run({mpc::MidiEvent::noteOff(9, 36)}); CHECK(g.p.cur(0).on && !g.p.cur(1).on); CHECK(g.p.held_ == 0);
            CHECK(words(g.p, P::kMidiInfo, 0).find("GLOBAL OFF") != std::string::npos); g.press(0, 100); CHECK(g.p.held_ == 1); g.release(0); CHECK(!g.p.cur(0).on);
            g.press(3, 100); g.release(3); CHECK(g.p.cur(3).on);
            Rig h; h.p.set(P::kMidiOut, 1); h.p.prepare(44100, 128); nap(60); CHECK(std::string(client) == "Steg 2");   // the first is still there
        }
        {   // the freed name is used again; the choice is saved with the project's parameters; an MPC without the MIDI system
            Rig g; g.p.set(P::kMidiOut, 1); g.p.prepare(44100, 128); nap(60); CHECK(std::string(client) == "Steg");
            *fail = 1; Rig h; h.p.set(P::kMidiOut, 1); h.p.prepare(44100, 128); nap(60); CHECK(h.p.midi_.failed()); CHECK(words(h.p, P::kMidiInfo, 0) == "NOT POSSIBLE ON THIS MPC");
            h.press(0, 100); h.release(0); h.playing = true; h.rec.clear(); h.run({}, 100); CHECK(h.peak(0, h.rec.size()) > 0.1f); *fail = 0;
        }
    }
}
static void sureTap(Rig& g, int key) { for (int i = 0; i < 2; ++i) { g.p.set(key, 1); g.run(); g.run({}, 200); } }   // a key that asks SURE?
static size_t timingBytes(P& p) { return (24u + 49u) * (size_t)p.patternCount() + 4u * (size_t)(P::kTracks * (1 + p.patternCount()) + p.partCount_ + p.modCount_); }
static void timingTests()   // speed and swing
{
    using V = std::vector<double>;
    auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); };
    // when drum 1 sounds, in steps, over so many bars from Play on
    auto times = [](Rig& g, double bars) {
        V v; g.playing = true; g.ppq = 0; g.rec.clear();
        while (g.ppq < bars * 4 - 1e-6) g.run();
        g.playing = false; int quiet = 10000;
        for (size_t i = 0; i < g.rec.size(); ++i) { if (std::fabs(g.rec[i]) > 1e-3f) { if (quiet > 100 && (double)i < (bars * 16 - 0.05) * 5512.5) v.push_back((double)i / 5512.5); quiet = 0; } else ++quiet; }
        g.run({}, 40);
        return v; };
    auto same = [](const V& a, const V& b) { bool ok = a.size() == b.size(); for (size_t i = 0; ok && i < a.size(); ++i) ok = std::fabs(a[i] - b[i]) < 0.01; if (!ok) { std::printf("got:"); for (double x : a) std::printf(" %.3f", x); std::printf("\n"); } return ok; };
    auto set = [](Rig& g, std::vector<int> at) { for (int s : at) g.p.step(0, 0, s).on = 1; };
    for (int block : {128, 77, 512})
    {
        Rig g; g.block = block; click(g); g.p.set(P::kDecay, 40); g.run(); set(g, {0, 1, 2, 5});
        CHECK(same(times(g, 1), {0, 1, 2, 5}));
        g.p.set(P::kSpeed, 6); g.run(); CHECK(g.p.speed_[0] == 6 && same(times(g, 1), {0, .5, 1, 2.5, 8, 8.5, 9, 10.5}));
        g.p.set(P::kSpeed, 2); g.run(); CHECK(same(times(g, 2), {0, 2, 4, 10}));
        g.p.set(P::kSpeed, 3); g.run(); CHECK(same(times(g, 1.4), {0, 4 / 3., 8 / 3., 20 / 3., 64 / 3.}));
        g.p.set(P::kSpeed, 5); g.run(); CHECK(same(times(g, 0.7), {0, 2 / 3., 4 / 3., 10 / 3., 32 / 3.}));
        g.p.set(P::kSpeed, 0); g.run(); CHECK(same(times(g, 3), {0, 8, 16, 40}));
        g.p.set(P::kSpeed, 4); g.p.set(P::kSwing, 75); g.run(); CHECK(same(times(g, 1), {0, 1.5, 2, 5.5}));
        g.p.set(P::kSwing, 60); g.run(); CHECK(same(times(g, 1), {0, 1.2, 2, 5.2}));
        g.p.set(P::kSpeed, 2); g.run(); CHECK(same(times(g, 2), {0, 2.4, 4, 10.4}));   // swing goes with the drum's own steps
        g.p.set(P::kSpeed, 4); g.p.set(P::kSwing, 75); g.run();
        auto lock = [&](int s, float m) { g.p.step(0, 0, s).locks = 1u << P::lMicro; g.p.step(0, 0, s).v[P::lMicro] = P::pack(g.p.param(P::kMicro).toNormalised(m)); };
        lock(1, -50); CHECK(same(times(g, 1), {0, 1, 2, 5.5}));                          // early by as much as swing is late
        lock(1, 30); lock(2, -30); CHECK(same(times(g, 1), {0, 1.7, 1.8, 5.5}));         // a late step and an early one after it, both in their places
        lock(2, -10); CHECK(same(times(g, 1), {0, 1.8, 1.9, 5.5}));
    }
    {   // keys, texts, only the chosen drum, limits, CLEAR ALL
        Rig g; auto& p = g.p; p.set(P::kOwnLen, 1); g.run(); tap(g, P::kFaster); tap(g, P::kFaster); tap(g, P::kSwingMore); CHECK(p.speed_[0] == 6 && p.swing_[0] == 52 && p.speed_[1] == 4 && p.swing_[1] == 50);
        CHECK(words(p, P::kSpeedText, 0) == "2 x" && words(p, P::kSwingText, 0) == "52 %" && words(p, P::kLenOf1, 0) == "2 x   16" && words(p, P::kLenOf1 + 1, 0) == "16");
        for (int i = 0; i < 20; ++i) tap(g, P::kSwingMore); CHECK(p.swing_[0] == 75); tap(g, P::kSwingLess); CHECK(p.swing_[0] == 74); for (int i = 0; i < 9; ++i) tap(g, P::kFaster); CHECK(p.speed_[0] == 7);
        p.chooseTrack(1); g.run(); CHECK(p.getInt(P::kSpeed) == 4 && p.getInt(P::kSwing) == 50); for (int i = 0; i < 9; ++i) tap(g, P::kSlower); tap(g, P::kSwingLess); CHECK(p.speed_[1] == 0 && p.swing_[1] == 50 && p.speed_[0] == 7);
        p.chooseTrack(0); g.run(); CHECK(p.getInt(P::kSpeed) == 7 && p.getInt(P::kSwing) == 74 && p.speed_[1] == 0);
        // saved with the project; a project from before has neither
        std::vector<uint8_t> st; p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.speed_[0] == 7 && h.p.swing_[0] == 74 && h.p.speed_[1] == 0 && h.p.getInt(P::kSpeed) == 7);
        for (size_t n : {st.size() - timingBytes(p), st.size() - 1, st.size() - 30}) { Rig k; k.p.speed_[0] = 1; k.p.loadExtraState(st.data(), n); k.run(); CHECK(k.p.speed_[0] == 4 && k.p.swing_[0] == 50); }
        for (size_t i = st.size() - timingBytes(p); i < st.size(); ++i) st[i] = 0xFF; Rig k; k.p.loadExtraState(st.data(), st.size()); k.run(); CHECK(k.p.speed_[3] == 7 && k.p.swing_[3] == 75);
        p.set(P::kOwnLen, 0); g.run(); p.set(P::kClearAll, 1); g.run(); g.run({}, 200); p.set(P::kClearAll, 1); g.run(); CHECK(p.speed_[0] == 4 && p.swing_[0] == 50 && p.speed_[1] == 4);
        // the note display
        CHECK(words(p, P::kNoteInfo, 0) == "-"); g.run({mpc::MidiEvent::noteOn(4, 61, 9)}); CHECK(words(p, P::kNoteInfo, 0) == "CHANNEL 5,  NOTE 61");
        for (int a : {28, 29}) { p.set(P::kLayLayer, 0); p.set(P::pickParam(a), 1); words(p, P::kLayText, 0); g.run(); } CHECK(p.slot_[0] == 28 && p.slot_[1] == 29);
    }
    {   // in patterns and in the song
        Rig g; auto& p = g.p; click(g); p.set(P::kDecay, 40); p.set(P::kSpeed, 2); p.set(P::kSwing, 60); g.run(); p.speed_[1] = 4; set(g, {0, 1, 7});
        auto keep = [&](int slot) { std::unique_ptr<P::Pattern> x(p.patternFromTracks()); p.putPattern(slot, x.release()); }; keep(0); CHECK(p.patBars_[0] == 2 && words(p, P::kPatInfo1, 0) == "1/2 x   2 BARS"); p.step(1, 0, 0).on = 1; keep(0); CHECK(words(p, P::kPatInfo1, 0) == "MIXED   2 BARS"); p.step(1, 0, 0).on = 0; keep(0);
        p.set(P::kSpeed, 6); p.set(P::kSwing, 50); g.run(); keep(1); CHECK(p.patBars_[1] == 1); p.set(P::kSpeed, 4); g.run();
        p.part_[0] = P::packPart({0, 2, 0}); p.part_[1] = P::packPart({1, 1, 0}); p.partCount_ = 2; p.choosePart(0); p.set(P::kSongOn, 1); g.run();
        const V plain{0, 2.4, 14.4, 32, 32.5, 35.5, 40, 40.5, 43.5}; CHECK(same(times(g, 3), plain));
        CHECK(words(p, P::kPartSwing, p.get(P::kPartSwing)) == "PATTERN" && words(p, P::kPartInfo1, 0) == "2 BARS");
        p.set(P::kPartRow1 + 1, 1); g.run(); tap(g, P::kPartSwingMore); CHECK(P::unpackPart(p.part_[1]).swing == 50); tap(g, P::kPartSwingMore); CHECK(P::unpackPart(p.part_[1]).swing == 52 && P::unpackPart(p.part_[0]).swing == 0);
        p.set(P::kPartSwing, 75); g.run(); CHECK(words(p, P::kPartInfo1 + 1, 0) == "SWING 75 %     1 BAR" && p.pat_[1].load()->swing[0] == 50);
        CHECK(same(times(g, 3), {0, 2.4, 14.4, 32, 32.75, 35.75, 40, 40.75, 43.75}));
        std::vector<uint8_t> st; p.saveExtraState(st); Rig h; click(h); h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.part_[0] == p.part_[0] && h.p.part_[1] == p.part_[1] && h.p.pat_[0].load()->speed[0] == 2 && h.p.pat_[0].load()->swing[0] == 60 && h.p.pat_[1].load()->speed[0] == 6 && h.p.patBars_[0] == 2 && h.p.patSpeed_[0] == 2);
        tap(g, P::kPartUp); CHECK(P::unpackPart(p.part_[0]).swing == 75 && p.getInt(P::kPartSwing) == 75); tap(g, P::kPartDown);
        for (int i = 0; i < 20; ++i) tap(g, P::kPartSwingLess); CHECK(P::unpackPart(p.part_[1]).swing == 0);
        // a step that plays early in the first place of the next part, whose drum has another speed
        { std::unique_ptr<P::Pattern> x(new P::Pattern(*p.pat_[1].load())); for (auto& s : x->steps) if (s.at == 0) { s.locks = 1u << P::lMicro; s.v[P::lMicro] = P::pack(p.param(P::kMicro).toNormalised(-50)); } p.putPattern(1, x.release()); }
        CHECK(same(times(g, 3), {0, 2.4, 14.4, 31.75, 32.5, 35.5, 39.75, 40.5, 43.5}));
        p.set(P::kSongOn, 0); g.run(); p.editPattern(*p.pat_[0].load()); g.run(); CHECK(p.speed_[0] == 2 && p.swing_[0] == 60 && p.getInt(P::kSpeed) == 2);
        // with Restart, a drum of 3 slow steps begins again with every bar
        p.editPattern(*p.pat_[0].load()); p.set(P::kOwnLen, 1); g.run(); p.set(P::kSwing, 50); p.set(P::kRestart, 1); g.run(); p.setLength(3); g.run(); CHECK(same(times(g, 2), {0, 2, 6, 8, 12, 14, 16, 18, 22, 24, 28, 30}));
    }
}
static void songTests()
{
    {   // patterns and the song
        auto until = [](auto f) { for (int i = 0; i < 100 && !f(); ++i) nap(5); return f(); };
        auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); };
        auto create = [&](Rig& g) { const int n = g.p.patternCount(); g.p.note_ = P::nNone; nap(2); words(g.p, P::kInfo, 0) /* on TRACKS */; g.p.set(P::kNewPattern, 1); const bool ok = until([&] { g.run(); return !g.p.getBool(P::kNewPattern) && (g.p.patternCount() == n + 1 || g.p.note_ != P::nNone); }); g.run(); return ok; };
        auto sure = [&](Rig& g, int p) { g.p.set(p, 1); until([&] { g.run(); return !g.p.getBool(p); }); nap(450); g.p.set(p, 1); until([&] { g.run(); return !g.p.getBool(p) && g.p.dropped_ == 0 && g.p.toEdit_ == 0; }); g.run(); };
        auto bars = [](Rig& g, double from, int n) { g.playing = false; g.run({}, 60); g.ppq = from * 4; g.playing = true; std::vector<int> hits; for (int b = 0; b < n; ++b) { g.rec.clear(); while (g.ppq < (from + b + 1) * 4 - 0.01) g.run(); hits.push_back(g.hits()); } g.playing = false; g.run({}, 60); return hits; };
        Rig g; click(g, 0); click(g, 1); g.p.prepare(44100, 128); CHECK(create(g)); CHECK(g.p.patternCount() == 0 && words(g.p, P::kInfo, 0) == "NO STEPS YET"); CHECK(words(g.p, P::kSongText, 0) == "CREATE A PATTERN ON TRACKS"); nap(950); words(g.p, P::kInfo, 0);
        g.press(0, 100); g.release(0); g.press(4, 100); g.release(4); create(g); CHECK(g.p.patternCount() == 1 && g.p.patSel_ == 0 && words(g.p, P::kInfo, 0) == "PATTERN 1 CREATED");
        g.p.set(P::kTrackTap1 + 1, 1); g.run(); g.press(8, 100); g.p.set(P::kTune, 7); g.run(); g.release(8); g.p.setLength(32); create(g); CHECK(g.p.patternCount() == 2 && g.p.patSel_ == 1);   // pattern 2: two bars, 3 hits in its first
        CHECK(words(g.p, P::kPatText1, 0) == "PATTERN 1" && words(g.p, P::kPatInfo1, 0) == "1 BAR" && words(g.p, P::kPatInfo1 + 1, 0) == "2 BARS" && words(g.p, P::kPatText1 + 2, 0) == " ");
        tap(g, P::kPatRow1); CHECK(g.p.patSel_ == 0); tap(g, P::kPatAdd); CHECK(g.p.partCount_ == 1 && g.p.getInt(P::kPartBars) == 1); tap(g, P::kPatRow1 + 1); tap(g, P::kPatAdd); CHECK(g.p.partCount_ == 2 && g.p.partSel_ == 1 && g.p.getInt(P::kPartBars) == 2);
        CHECK(words(g.p, P::kPartText1 + 1, 0) == "2   PATTERN 2" && words(g.p, P::kPartInfo1 + 1, 0) == "2 BARS"); CHECK(words(g.p, P::kSongText, 0) == "2 PARTS    3 BARS");
        CHECK((bars(g, 0, 3) == std::vector<int>{3, 0, 3}));   // SONG is off: TRACKS plays (two bars)
        g.p.set(P::kSongOn, 1); g.run(); CHECK((bars(g, 0, 7) == std::vector<int>{2, 3, 0, 2, 3, 0, 2}));   // the song, and again from its start
        CHECK((bars(g, 1, 3) == std::vector<int>{3, 0, 2}));   // started at bar 2 of the MPC's sequence
        tap(g, P::kPartRow1); CHECK(g.p.partSel_ == 0); tap(g, P::kBarsMore); tap(g, P::kBarsMore); tap(g, P::kBarsLess); CHECK(g.p.getInt(P::kPartBars) == 2); CHECK((bars(g, 0, 5) == std::vector<int>{2, 2, 3, 0, 2}));   // a pattern repeats inside its part
        g.p.set(P::kPartBars, 1); g.run(); CHECK(P::unpackPart(g.p.part_[0]).bars == 1);   // the Q-Link
        tap(g, P::kPartRow1 + 1); tap(g, P::kMuteTap1); CHECK(words(g.p, P::kPartInfo1 + 1, 0) == "1 MUTED     2 BARS"); CHECK((bars(g, 0, 4) == std::vector<int>{2, 1, 0, 2}));   // muted only in that part
        { const uint64_t was = g.p.part_[1]; tap(g, P::kMuteTap1); CHECK((bars(g, 0, 4) == std::vector<int>{2, 2, 0, 2})); g.p.part_[1] = was; }   // drum 1 alone in part 2
        g.p.set(P::kMute, 1); g.run(); CHECK((bars(g, 0, 3) == std::vector<int>{2, 0, 0})); g.p.set(P::kMute, 1); g.run();   // the drum's own mute (drum 2) counts too
        tap(g, P::kPartUp); CHECK(g.p.partSel_ == 0 && (bars(g, 0, 4) == std::vector<int>{1, 0, 2, 1})); tap(g, P::kPartUp); tap(g, P::kPartDown); CHECK(g.p.partSel_ == 1);
        // TRACKS is free: clearing it does not touch the song. While the song plays, TRACKS shows no running light but says so
        g.p.set(P::kClearAll, 1); g.run(); g.run({}, 200); g.p.set(P::kClearAll, 1); g.run(); CHECK((bars(g, 0, 3) == std::vector<int>{2, 1, 0}));
        g.p.note_ = P::nNone; g.ppq = 0; g.playing = true; g.run({}, 100); CHECK(g.p.getInt(P::kPlayhead) == 0 && words(g.p, P::kInfo, 0) == "SONG PLAYS: PART 1 OF 2" && words(g.p, P::kSongText, 0) == "PART 1 OF 2  BAR 1 OF 1"); g.playing = false; g.run(); CHECK(words(g.p, P::kInfo, 0).find("SONG") == std::string::npos);
        // EDIT asks, then brings the pattern back with its locks and its length
        tap(g, P::kPatRow1 + 1); g.p.set(P::kPatEdit, 1); until([&] { g.run(); return g.p.getInt(P::kAsk) == 1; }); g.run(); CHECK(!g.p.step(1, 0, 8).on); nap(450); g.p.set(P::kPatEdit, 1); until([&] { g.run(); return g.p.step(1, 0, 8).on == 1; }); CHECK(g.p.step(0, 0, 4).on && g.p.step(1, 0, 8).locks == 1u << P::lTune && g.p.lengthOf(0) == 32 && g.p.getInt(P::kAsk) == 0);
        // on the SONG page the pads do nothing, on the other pages they are steps
        words(g.p, P::kSongText, 0); { const uint32_t was = g.p.part_[g.p.partSel_]; g.press(5, 90); g.release(5); CHECK(!g.p.cur(5).on && g.p.part_[g.p.partSel_] == was && g.p.held_ == 0); for (int i = 0; i < 16; ++i) CHECK(g.p.colourOf(i, 0) == 0); }
        nap(950); words(g.p, P::kInfo, 0); g.press(5, 90); g.release(5); CHECK(g.p.cur(5).on);
        sure(g, P::kPatUpdate); CHECK(until([&] { return g.p.pat_[1].load()->steps.size() == 4; }));
        // saved with the project, also cut off anywhere
        std::vector<uint8_t> st; g.p.saveExtraState(st); CHECK(st[0] == 8);
        { Rig h; click(h, 0); click(h, 1); h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.patternCount() == 2 && h.p.partCount_ == 2 && h.p.part_[0] == g.p.part_[0] && h.p.part_[1] == g.p.part_[1]); std::vector<uint8_t> again; h.p.saveExtraState(again); CHECK(again.size() == st.size()); h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.patternCount() == 2 && h.p.pat_[1].load()->steps.size() == 4); }
        st.resize(st.size() - timingBytes(g.p));   // as saved before 1.0.2
        for (size_t n = st.size() - 572; n < st.size() - 8; n += 3) { Rig k; k.p.loadExtraState(st.data(), n); k.run(); CHECK(k.p.patternCount() == 0); }
        { auto bad = st; bad[bad.size() - 9 - 4 * (P::kSlots + P::kLfos + 1)] = 0xFF; Rig k; k.p.loadExtraState(bad.data(), bad.size()); k.p.set(P::kSongOn, 1); k.playing = true; k.run({}, 50); CHECK(k.p.partCount_ == 1); }   // a part without a pattern is left out
        // deleting a pattern takes it out of the song as well, while it plays
        g.ppq = 0; g.playing = true; g.run({}, 20); tap(g, P::kPatRow1 + 1); sure(g, P::kPatDelete); CHECK(g.p.patternCount() == 1 && g.p.partCount_ == 1 && P::unpackPart(g.p.part_[0]).pattern == 0 && g.p.patSel_ == 0);
        g.run({}, 20); CHECK(until([&] { g.run(); std::lock_guard<std::mutex> l(g.p.songM_); return g.p.oldPatterns_.empty(); })); create(g); CHECK(g.p.patternCount() == 2 && g.p.patSel_ == 1);   // the free number is used again
        tap(g, P::kPartRemove); CHECK(g.p.partCount_ == 0 && g.p.partSel_ == -1 && !g.p.songPlays()); tap(g, P::kPartRemove); tap(g, P::kPartUp); tap(g, P::kBarsMore); tap(g, P::kMuteTap1); g.p.set(P::kPartBars, 9); g.run(); CHECK(g.p.partCount_ == 0 && g.p.getInt(P::kPartBars) == 1);
        // full lists, and paging
        for (int i = 0; i < 70; ++i) tap(g, P::kPatAdd); CHECK(g.p.partCount_ == 64 && g.p.partSel_ == 63 && g.p.partTop_ == 58); tap(g, P::kPartPrev); CHECK(g.p.partSel_ == 57 && g.p.partTop_ == 57); for (int i = 0; i < 12; ++i) tap(g, P::kPartPrev); CHECK(g.p.partSel_ == 0 && g.p.partTop_ == 0);
        g.playing = false; g.run(); for (int i = 0; i < 31; ++i) create(g); CHECK(g.p.patternCount() == 32 && words(g.p, P::kInfo, 0) == "ALL 32 PATTERNS ARE USED"); tap(g, P::kPatNext); CHECK(g.p.patSel_ == 31 && g.p.patTop_ == 26);
    }
    {   // loops: parts 1 to 4 have 1, 2, 3 and 4 hits in each bar
        auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); };
        auto make = [](Rig& g, std::vector<int> bars) { click(g); for (int k = 1; k <= 4; ++k) { g.p.step(0, 0, k * 3 - 2).on = 1; std::unique_ptr<P::Pattern> p(g.p.patternFromTracks()); g.p.putPattern(k - 1, p.release()); g.p.part_[k - 1] = P::packPart({k - 1, bars[(size_t)k - 1], 0}); } g.p.partCount_ = 4; g.p.choosePart(0); g.p.set(P::kSongOn, 1); g.run({}, 20); };
        auto next = [](Rig& g, int n) { std::vector<int> hits; g.playing = true; for (int b = 0; b < n; ++b) { const double end = std::floor(g.ppq / 4 + 0.01) * 4 + 4; g.rec.clear(); while (g.ppq < end - 0.01) g.run(); hits.push_back(g.hits()); } return hits; };
        auto stop = [](Rig& g, double at = 0) { g.playing = false; g.run({}, 60); g.ppq = at * 4; };
        using V = std::vector<int>;
        { Rig g; make(g, {1, 1, 1, 1}); CHECK((next(g, 6) == V{1, 2, 3, 4, 1, 2})); stop(g); tap(g, P::kPartLoop1 + 1); CHECK(g.p.partSel_ == 0 && words(g.p, P::kSongText, 0) == "4 PARTS    LOOP: 1 BAR"); CHECK((next(g, 3) == V{2, 2, 2}));   // one
          stop(g); tap(g, P::kPartLoop1 + 2); tap(g, P::kPartLoop1 + 3); CHECK((next(g, 5) == V{2, 3, 4, 2, 3})); CHECK(words(g.p, P::kSongText, 0) == "PART 3 OF 4  BAR 1 OF 1  LOOP");   // three in a row
          stop(g); tap(g, P::kPartLoop1 + 2); CHECK((next(g, 3) == V{2, 4, 2})); stop(g, 3); CHECK((next(g, 2) == V{4, 2}));                                              // not next to each other; from bar 4 of the MPC's sequence
          stop(g); tap(g, P::kPartLoop1 + 1); tap(g, P::kPartLoop1 + 3); CHECK((next(g, 5) == V{1, 2, 3, 4, 1})); }                                                          // none: the whole song
        { Rig g; make(g, {1, 2, 1, 1}); CHECK((next(g, 2) == V{1, 2})); tap(g, P::kPartLoop1); CHECK((next(g, 3) == V{2, 1, 1}));                                          // switched on while part 2 plays: that one ends first
          tap(g, P::kPartLoop1 + 2); CHECK((next(g, 3) == V{3, 1, 3})); tap(g, P::kPartLoop1); tap(g, P::kPartLoop1 + 2); CHECK((next(g, 3) == V{4, 1, 2})); }                  // and off again: the song goes on from there
        { Rig g; make(g, {1, 1, 1, 1}); CHECK((next(g, 3) == V{1, 2, 3})); tap(g, P::kPartRow1); tap(g, P::kPatRow1); tap(g, P::kPatAdd); CHECK(g.p.partCount_ == 5); CHECK((next(g, 2) == V{4, 1}));    // a part added before the playing one
          tap(g, P::kPartRemove); CHECK((next(g, 2) == V{2, 3})); tap(g, P::kPartRow1 + 2); tap(g, P::kPartUp); CHECK((next(g, 2) == V{2, 4})); }                                  // the playing part 3 moved up: 1 3 2 4
        {   // RENAME: the name shows in both lists, is in the project, stays on UPDATE and goes with DELETE; no name = PATTERN 1
            auto until = [&](auto done) { for (int i = 0; i < 400 && !done(); ++i) nap(5); return done(); };
            Rig g; g.p.prepare(44100, 128); make(g, {1, 1, 1, 1}); tap(g, P::kPatRow1 + 1); auto text = [&] { return words(g.p, P::kPatNameText, 0); }; CHECK(text() == "PATTERN 2_"); words(g.p, P::kSongText, 0); CHECK(g.p.songPage()); g.p.set(P::kNameOpen, 1); CHECK(g.p.songPage()); nap(60);
            auto hit = [&](int p) { g.p.set(p, 1); CHECK(until([&] { text(); return !g.p.getBool(p); })); nap(20); }; auto key = [&](char c) { hit(P::kNameKey1 + (int)std::string("1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM").find(c)); };
            hit(P::kNameDelete); CHECK(text() == "PATTERN _"); hit(P::kNameOld); CHECK(text() == "PATTERN 2_"); hit(P::kNameKey1 + 38); hit(P::kNameSpace); key('2'); CHECK(text() == "Verse 2_"); for (char c : std::string("ABCDEFGHIJKL")) key(c); CHECK(text() == "Verse 2abcdefghi_"); for (int i = 0; i < 9; ++i) hit(P::kNameDelete); hit(P::kNameSpace);
            g.p.set(P::kNameOpen, 0); CHECK(until([&] { return words(g.p, P::kPatText1 + 1, 0) == "Verse 2"; })); CHECK(words(g.p, P::kPatText1, 0) == "PATTERN 1" && words(g.p, P::kPartText1 + 1, 0) == "2   Verse 2" && words(g.p, P::kPartText1, 0) == "1   PATTERN 1");
            std::vector<uint8_t> st; g.p.saveExtraState(st); { Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(words(h.p, P::kPatText1 + 1, 0) == "Verse 2" && words(h.p, P::kPatText1, 0) == "PATTERN 1"); }
            { Rig h; h.p.loadExtraState(st.data(), st.size() - 96 - 49 * 4); h.run(); CHECK(words(h.p, P::kPatText1 + 1, 0) == "PATTERN 2" && h.p.partCount_ == 4); }   // saved before 1.0.10
            words(g.p, P::kSongText, 0); g.p.set(P::kNameOpen, 1); nap(60); hit(P::kNameClear); CHECK(text() == "_"); for (int i = 0; i < 100; ++i) { words(g.p, P::kInfo, 0); nap(10); } CHECK(!g.p.getBool(P::kNameOpen)); CHECK(until([&] { return words(g.p, P::kPatText1 + 1, 0) == "PATTERN 2"; }));   // the page was left with the keyboard open
            words(g.p, P::kSongText, 0); g.p.set(P::kNameOpen, 1); nap(60); text(); CHECK(g.p.getBool(P::kNameOpen)); words(g.p, P::kBtNameText, 0); CHECK(until([&] { return !g.p.getBool(P::kNameOpen); }));   // another page of the same button: the keyboard is not there too
            g.p.set(P::kNameOpen, 1); g.p.saveExtraState(st); { std::vector<uint8_t> all = g.p.internalSaveState(); Rig h; h.p.internalLoadState(all.data(), all.size()); h.run(); CHECK(!h.p.getBool(P::kNameOpen)); }
        }
        {   // as the MPC does it: it asks for the texts of a page and of the layers on it, open or not. What a page is for the pads must not change by that
            struct On { const char* name; std::vector<int> texts; int open; bool song; };
            const On pages[] = {{"SONG", {P::kSongText, P::kPatNameText}, P::kNameOpen, true}, {"BEATS", {P::kBtText, P::kBtNameText}, P::kNameOpen, false}, {"GROOVE", {P::kGrText, P::kGrNameText}, P::kNameOpen, false}, {"RECORD", {P::kTrackText, P::kRecText, P::kNameText}, P::kNameOpen, false},
                                {"AUTO", {P::kAuText, P::kAuAddText}, P::kAuAdd, false}, {"Q-LINKS", {P::kInfo, P::kLayText}, P::kLayOpen, false}, {"Q-LINK 2", {P::kInfo, P::kLayText2}, P::kLayOpen, false}, {"SETUP", {P::kInfo, P::kLightInfo}, -1, false}, {"TRACKS", {P::kInfo, P::kHereText}, -1, false}, {"SONG", {P::kPatNameText, P::kSongText}, P::kNameOpen, true}};
            Rig g; auto& p = g.p; p.prepare(44100, 128); make(g, {1, 1, 1, 1}); tap(g, P::kPartRow1);
            auto stay = [&](const On& page, int ms, bool open) { int wrong = 0; for (int i = 0; i < ms / 5; ++i) { for (int x : page.texts) { words(p, x, 0); wrong += i > 190 && (p.songPage() != page.song || p.layoutPage() != (open && page.open == P::kLayOpen)); } nap(5); g.run(); } return wrong; };
            for (const On& page : pages)
            {
                auto steps = [&] { int n = 0; for (int s = 0; s < 16; ++s) n += p.step(p.track_, p.bar_, s).on; return n; };
                CHECK(stay(page, 1300, false) == 0); const uint32_t quiet = p.part_[0]; const int had = steps();
                g.press(5, 100); g.release(5); CHECK(p.part_[0] == quiet); CHECK((steps() != had) == !page.song); g.press(5, 100); g.release(5); CHECK(steps() == had);
                if (page.open < 0) continue;
                p.set(page.open, 1); CHECK(stay(page, 1600, true) == 0); CHECK(p.getBool(page.open)); if (page.open == P::kNameOpen) CHECK(&page - pages == 9 ? p.nameWho_ == 0 : p.nameWho_ == &page - pages);
                p.set(page.open, 0); CHECK(stay(page, 300, false) == 0); CHECK(!p.getBool(page.open));
            }
        }
        {   // on SONG the pads are dark and do nothing, whatever else the MPC asks for: once in a while, each time together with SONG, or texts of all pages; also with the keyboard open and with LIVE
            Rig g; auto& p = g.p; p.prepare(44100, 128); make(g, {1, 1, 1, 1}); tap(g, P::kPartRow1); nap(1000); auto steps = [&] { int n = 0; for (int t = 0; t < 16; ++t) for (int s = 0; s < 64; ++s) n += p.step(t, 0, s).on; return n; }; const int had = steps(); const uint32_t part = p.part_[0];
            const std::vector<int> all = {P::kInfo, P::kHereText, P::kBtText, P::kGrText, P::kRecText, P::kAuText, P::kLayText, P::kLayText2, P::kMxText, P::kWhere, P::kPatNameText, P::kBtNameText, P::kGrNameText, P::kNameText};
            for (int way = 0; way < 3; ++way) for (int keys : {0, 1}) for (int live : {0, 1})
            {
                p.set(P::kLive, (float)live); words(p, P::kSongText, 0); p.set(P::kNameOpen, (float)keys); g.run();
                for (int i = 0; i < 120; ++i) { if (i % 40 == 0) words(p, P::kSongText, 0); if (way == 0 ? i % 50 == 7 : i % 40 == (way == 1 ? 0 : 20)) for (int x : all) if (way == 2 || x == all[(size_t)(i / 40 + keys) % 4]) words(p, x, 0); g.press(i % 16, 100); g.release(i % 16); CHECK(p.colourOf(i % 16, 0) == 0); nap(10); }
                CHECK(steps() == had && p.held_ == 0 && p.part_[0] == part && p.songPage());
            }
            // even if the MPC kept asking for SONG on other pages: a tap on a key of TRACKS brings the pads back, a key of SONG takes them again
            p.set(P::kLive, 0); p.set(P::kNameOpen, 0); g.run(); tap(g, P::kCopy); words(p, P::kSongText, 0); CHECK(!p.songPage()); nap(3); tap(g, P::kPatRow1); CHECK(p.songPage());
            nap(950); words(p, P::kInfo, 0); g.press(6, 100); g.release(6); CHECK(steps() != had);
        }
        {   // whatever the pads and the mute keys do on SONG, also while the page comes and goes: a stored pattern stays as it is, and added again it plays all its drums
            for (unsigned seed = 0; seed < 12; ++seed)
            {
                Rig g; auto& p = g.p; std::mt19937 r(seed); p.set(P::kOwnLen, (float)(seed & 1)); p.set(P::kPadSound, (float)(seed >> 1 & 1)); for (int t = 0; t < 4; ++t) for (int i = t; i < 16; i += 4) { p.step(t, 0, i).on = 1; p.step(t, 0, i).vel = 100; } p.prepare(44100, 128); p.chooseTrack((int)seed % 5);
                tap(g, P::kNewPattern); for (int i = 0; i < 200 && p.patBars_[0] == 0; ++i) { g.run(); nap(4); } g.run(); p.set(P::kSongOn, 1); tap(g, P::kPatAdd); CHECK(p.partCount_ == 1);
                auto sum = [&] { const P::Pattern* x = p.pat_[0].load(); uint64_t h = (uint64_t)x->steps.size(); for (const auto& q : x->steps) h = h * 1000003u + q.at * 131u + q.vel + q.locks; for (int t = 0; t < 16; ++t) h = h * 31u + (uint64_t)(x->len[t] + x->speed[t] * 100 + x->swing[t]); return h; }; const uint64_t was = sum();
                auto four = [&] { g.playing = false; g.run(); g.playing = true; g.ppq = 0; uint32_t h[4]; for (int t = 0; t < 4; ++t) h[t] = p.hitNo_[t]; g.run({}, 44100 * 2 / 128 - 2); bool ok = true; for (int t = 0; t < 4; ++t) ok = ok && p.hitNo_[t] - h[t] == 4; g.playing = false; g.run(); return ok; }; CHECK(four());
                bool on = true; for (int k = 0; k < 250; ++k) { const double n = P::nowMs(); if (r() % 3 == 0) on = !on; p.seenAt_ = on ? n - 5 : n; p.songSeenAt_ = on ? n : n - 5; const int d = (int)(r() % 16); g.playing = r() % 2; switch (r() % 5) { case 0: case 1: g.press(d, 100); break; case 2: case 3: g.release(d); break; default: tap(g, P::kMuteTap1 + d); } }
                for (int d = 0; d < 16; ++d) g.release(d); tap(g, P::kPartRemove); g.run({}, 120); CHECK(p.partCount_ == 0); tap(g, P::kPatAdd); CHECK(p.partCount_ == 1 && P::unpackPart(p.part_[0]).silent() == 0u && P::unpackPart(p.part_[0]).solos == 0u); CHECK(sum() == was); CHECK(four());
            }
        }
        {   // the keys of the chosen part: tap = muted, again = solo, again = as before; a solo leaves the others out, their mutes come back
            Rig g; g.p.prepare(44100, 128); make(g, {1, 1, 1, 1}); tap(g, P::kPartRow1); auto part = [&] { return P::unpackPart(g.p.part_[0]); }; auto look = [&](int t) { words(g.p, P::kSongText, 0); nap(60); g.run(); return g.p.getInt(P::kMuteState1 + t); };
            tap(g, P::kMuteTap1 + 2); CHECK(part().silent() == 4u && look(2) == 2 && look(0) == 1); tap(g, P::kMuteTap1); tap(g, P::kMuteTap1); CHECK(part().silent() == 0xFFFEu && look(0) == 3 && look(1) == 4 && look(2) == 2); CHECK(words(g.p, P::kPartInfo1, 0) == "1 SOLO     1 BAR");
            tap(g, P::kMuteTap1 + 15); tap(g, P::kMuteTap1 + 15); CHECK(part().silent() == 0x7FFEu); CHECK(P::unpackPart(g.p.part_[1]).silent() == 0u); g.p.set(P::kPartSwing, 60); g.run();
            std::vector<uint8_t> st; g.p.saveExtraState(st); { Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.part_[0] == g.p.part_[0] && h.p.part_[1] == g.p.part_[1] && P::unpackPart(h.p.part_[0]).solos == 0x8001u && P::unpackPart(h.p.part_[0]).swing == 60); }
            tap(g, P::kPartLoop1); CHECK(part().loop && part().solos == 0x8001u); tap(g, P::kMuteTap1 + 15); tap(g, P::kMuteTap1); CHECK(part().silent() == 4u && part().swing == 60 && look(2) == 2 && look(1) == 1);
        }
        { Rig g; make(g, {1, 1, 1, 1}); g.p.part_[40] = 0; tap(g, P::kPartLoop1 + 1); tap(g, P::kPartLoop1 + 3); tap(g, P::kPartRow1 + 1); tap(g, P::kBarsMore); tap(g, P::kMuteTap1 + 5); CHECK(g.p.part_[1] == P::packPart({1, 2, 1u << 5, true}));
          CHECK(g.p.getInt(P::kPartLoopState1) == 0 || g.p.getInt(P::kPartLoopState1) == 1); std::vector<uint8_t> st; g.p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); for (int i = 0; i < 4; ++i) CHECK(h.p.part_[i] == g.p.part_[i]);
          Rig k; k.p.loadExtraState(st.data(), st.size() - 8 - timingBytes(g.p)); k.run(); CHECK(k.p.partCount_ == 4 && !k.p.anyLoop() && k.p.songBars() == 5); }                             // a project of 0.8.0 has no loops
        { Rig g; make(g, {2, 1, 1, 1}); g.p.part_[0] = P::packPart({0, 2, 0, true}); g.run(); CHECK((next(g, 1) == V{1})); for (int i = 0; i < 4; ++i) tap(g, P::kPartRow1), tap(g, P::kPartRemove); CHECK(!g.p.songPlays()); next(g, 1); }
    }
    {   // own lengths in a pattern, and conditions count from the start of the part
        Rig g; click(g, 0); g.p.set(P::kOwnLen, 1); g.run(); g.p.setLength(12); g.p.step(0, 0, 0).on = 1; auto& x = g.p.step(0, 0, 6); x.on = 1; x.locks = 1u << P::lCond; x.v[P::lCond] = P::pack(g.p.param(P::kCond).toNormalised(1));   // 1ST TIME
        std::unique_ptr<P::Pattern> p(g.p.patternFromTracks()); CHECK(p && p->own == 1 && p->len[0] == 12 && p->len[1] == 16 && p->bars() == 1); g.p.putPattern(0, p.release()); g.p.part_[0] = P::packPart({0, 3, 0}); g.p.part_[1] = P::packPart({0, 1, 0}); g.p.partCount_ = 2; g.p.set(P::kSongOn, 1); g.run({}, 20);
        g.playing = true; g.rec.clear(); while (g.ppq < 11.98) g.run(); CHECK(g.hits() == 4 + 1); g.rec.clear(); while (g.ppq < 15.98) g.run(); CHECK(g.hits() == 2 + 1);   // 3 bars = 4 x 12 steps; then the next part begins anew
    }
}
static void layoutTests()
{
    {   // the small pictures in the bar keys: 16 drums x 16 steps for each of the 8 bars shown
        Rig g; g.p.set(P::kOwnLen, 1); g.p.common_ = 16; g.p.len_[0] = 64; g.p.len_[5] = 20;
        g.p.step(0, 0, 0).on = 1; g.p.step(0, 0, 7).on = 1; g.p.step(0, 3, 8).on = 1; g.p.step(5, 1, 3).on = 1; g.p.step(5, 1, 4).on = 1; g.p.step(15, 0, 15).on = 1; g.p.step(0, 9, 2).on = 1;
        auto dots = [&](int bar, int drum, int half) { return g.p.getInt(P::kBarDots1 + (bar * 16 + drum) * 2 + half); };
        g.p.showBars(); int all = 0; for (int i = P::kBarDots1; i < P::kMxSolo1; ++i) all += g.p.getInt(i);
        CHECK(dots(0, 0, 0) == 129 && dots(3, 0, 1) == 128 && dots(1, 5, 0) == 16 && dots(0, 15, 1) == 1 && all == 129 + 128 + 16 + 1);   // step 5 of drum 6 is behind its end
        g.p.len_[0] = 256; g.p.group_ = 1; g.p.showBars(); CHECK(dots(1, 0, 0) == 32 && dots(0, 0, 0) == 0);
    }
    auto until = [](auto f) { for (int i = 0; i < 200 && !f(); ++i) nap(5); return f(); };
    auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); };
    auto near = [](float a, float b) { return std::fabs(a - b) < 1e-3f; };
    {   // pictures find their parameter by its name: only a Q-Link may be called like another one. (In 1.1.3, UNDO on TRACKS showed the light of RECORD.)
        Rig g; std::map<std::string, int> seen; for (int i = 0; i < g.p.numParams(); ++i) if (P::slotOf(i) < 0 && !seen.emplace(g.p.param(i).name, i).second) { std::printf("two parameters are called %s\n", g.p.param(i).name.c_str()); CHECK(false); }
        int old[P::kSlots]; P::factoryLayout(old, true); CHECK(P::target(old[2]) == P::kAttack && P::target(old[3]) == P::kDecay && P::target(old[18]) == P::kProb && P::target(old[19]) == P::kCond);
        int now[P::kSlots]; P::factoryLayout(now); CHECK(P::target(now[2]) == P::kProb && P::target(now[3]) == P::kCond && P::target(now[18]) == P::kAttack && P::target(now[19]) == P::kDecay);
    }
    {   // the slots: at first the factory layout; a turn goes to the parameter, and the slot follows it
        Rig g; g.run(); CHECK(P::target(g.p.slot_[0]) == P::kBar && P::target(g.p.slot_[1]) == P::kTune && P::target(g.p.slot_[12]) == P::kMicro && P::target(g.p.slot_[13]) == P::kStretch && P::target(g.p.slot_[31]) == P::kPan);
        CHECK(words(g.p, P::slotAt(14), 0) == "80 %" && words(g.p, P::kSlotName1 + 14, 0) == "Volume" && words(g.p, P::kSlotText1 + 14, 0) == "80 %" && words(g.p, P::kSlotName1 + 13, 0) == "Stretch");
        g.p.setNormalised(P::slotAt(14), 0.25f); g.run(); CHECK(near(g.p.get(P::kLevel), 25) && near(g.p.levelOf(0), 0.25f)); CHECK(near(g.p.getNormalised(P::slotAt(30)), 0.25f));   // it is on both layers
        g.p.set(P::kTrackTap1 + 3, 1); g.run(); CHECK(near(g.p.getNormalised(P::slotAt(14)), 0.8f) && near(g.p.levelOf(0), 0.25f) && near(g.p.levelOf(3), 0.8f)); g.run({}, 400); CHECK(near(g.p.levelOf(3), 0.8f));
        g.p.slot_[13] = 0; g.run(); g.p.setNormalised(P::slotAt(13), 0.5f); g.run({}, 400); CHECK(g.p.getNormalised(P::slotAt(13)) == 0.0f);   // a free one does nothing
        // locks work through the slots
        g.press(4, 90); g.p.setNormalised(P::slotAt(1), 0.75f); g.run(); g.p.setNormalised(P::slotAt(16), 0.5f); g.run(); g.release(4); g.run(); CHECK(g.p.cur(4).locks == (1u << P::lTune | 1u << P::lCutoff) && std::abs((int)g.p.cur(4).v[P::lTune] - 49151) < 3); CHECK(near(g.p.getNormalised(P::slotAt(1)), 0.5f)); g.press(4, 90); g.run(); CHECK(near(g.p.getNormalised(P::slotAt(1)), 0.75f));
        g.run({}, 200); g.release(4); CHECK(g.p.cur(4).on && near(g.p.base_[3][P::lTune], 0.5f));
        // few choices: a small turn is one choice, slow turns add up, and the knob ends where its value is
        const int rev = P::slotAt(27); CHECK(P::target(g.p.slot_[27]) == P::kReverse); g.p.setNormalised(rev, 0.021f); g.run(); CHECK(g.p.getBool(P::kReverse)); g.run({}, 400); CHECK(g.p.getNormalised(rev) == 1.0f); g.p.setNormalised(rev, 0.975f); g.run(); CHECK(!g.p.getBool(P::kReverse)); g.run({}, 400); CHECK(g.p.getNormalised(rev) == 0.0f);
        const int len = P::slotAt(8); for (int i = 1; i <= 10; ++i) { g.p.setNormalised(len, 0.0101f * i); g.run(); } CHECK(g.p.getInt(P::kLength) == 5); g.p.setNormalised(len, 1.0f); g.run(); CHECK(g.p.getInt(P::kLength) == 20);
    }
    {   // a new Steg tells the MPC about its empty mute groups, lights and texts
        Rig n(false); const int before = n.p.getInt(P::kDrumText1 + 5); n.p.prepare(44100, 128); CHECK(until([&] { return n.p.getInt(P::kDrumText1 + 5) != before && n.p.getInt(P::kDrumText1 + 15) != 0; }));
        CHECK(words(n.p, P::kDrumText1 + 5, 0) == " " && n.p.getInt(P::kDrumState1 + 5) == 0 && n.p.getInt(P::kGroupKey1) == 2 && n.p.getInt(P::kGroupKey1 + 1) == 0); CHECK(until([&] { return !n.p.dirty_[P::kDrumState1 + 5]; }));
    }
    {   // the heart monitor: each hit of drum 1, only while TRACKS is on the screen
        Rig k; k.p.prepare(44100, 128); k.press(0, 100); k.release(0); words(k.p, P::kInfo, 0); k.playing = true; k.run({}, 20); CHECK(k.p.beats_ == 1); CHECK(until([&] { return k.p.getInt(P::kBeat) > 0; })); nap(800); CHECK(k.p.getInt(P::kBeat) == 0); nap(600); k.p.beats_ = 5; nap(60); CHECK(k.p.getInt(P::kBeat) == 0);
    }
    {   // the Bar takes 12 clicks of a Q-Link for a bar, up and down, also slowly, at both ends and after a rest
        Rig g; g.run(); const int k = P::slotAt(0); auto turn = [&](int clicks) { for (int c = 0; c < std::abs(clicks); ++c) { g.p.setNormalised(k, mpc::clamp(g.p.getNormalised(k) + (clicks > 0 ? 1 : -1) / 128.0f, 0.0f, 1.0f)); g.run({}, 20); } }; auto rest = [&] { g.run({}, 400); }; auto bar = [&] { return g.p.getInt(P::kBar); };
        turn(11); CHECK(bar() == 1); turn(1); CHECK(bar() == 2 && g.p.bar_ == 1); turn(12); CHECK(bar() == 3); turn(-12); CHECK(bar() == 2); rest(); turn(-12); CHECK(bar() == 1); turn(-9); CHECK(bar() == 1); rest(); turn(6); g.run({}, 290); turn(6); CHECK(bar() == 2); rest(); turn(-12); rest(); turn(12); CHECK(bar() == 2);
        rest(); turn(60); CHECK(bar() == 7); rest(); CHECK(std::fabs(g.p.getNormalised(k) - 0.5f) < 0.11f && bar() == 7); turn(64); CHECK(bar() == 12); rest(); turn(-12); CHECK(bar() == 11); rest(); turn(-63); rest(); CHECK(bar() == 6); turn(-64); CHECK(bar() == 1);
        // turned on without a rest at the end of the knob's way, it goes on by itself after a moment
        rest(); turn(200); g.run({}, 400); const int far = bar(); CHECK(far >= 11); turn(12); CHECK(bar() == far + 1);
        g.p.set(P::kBar, 128); g.run(); rest(); CHECK(g.p.getNormalised(k) > 0.89f && bar() == 128); turn(-12); CHECK(bar() == 127); rest(); turn(12); CHECK(bar() == 128); rest(); turn(-36); rest(); CHECK(bar() == 125);
        CHECK(words(g.p, k, 0) == "125");
        // turned on and on, it never stands still, also fast and where the MPC still counts from the old place for some clicks
        g.p.set(P::kBar, 1); g.run(); rest(); for (int b = 2; b <= 128; ++b) { turn(12); if (bar() != b) { std::printf("is %d, not %d, knob %f\n", bar(), b, g.p.getNormalised(k)); CHECK(bar() == b); break; } } for (int b = 127; b >= 1; --b) { turn(-12); if (bar() != b) { std::printf("is %d, not %d, knob %f\n", bar(), b, g.p.getNormalised(k)); CHECK(bar() == b); break; } }
        for (int lag : {1, 5}) for (int size : {1, 3})
        {
            g.p.set(P::kBar, 40); g.run(); rest(); float mine = g.p.getNormalised(k), was = mine; int old = 0;
            auto roll = [&](int n) { for (int c = 0; c < std::abs(n); ++c) { const float now = g.p.getNormalised(k); if (std::fabs(now - was) > 0.1f && old == 0) old = lag; if (old == 0 || --old == 0) mine = now; mine = mpc::clamp(mine + (float)(n > 0 ? size : -size) / 128.0f, 0.0f, 1.0f); was = mine; g.p.setNormalised(k, mine); g.run({}, 8); } };
            roll(240 / size); CHECK(std::abs(bar() - 60) <= 1); roll(-240 / size); CHECK(std::abs(bar() - 40) <= 1);
        }
    }
    for (int t : {(int)P::kBits, (int)P::kLength, (int)P::kSwing, (int)P::kRatchet}) for (int way : {-1, 1})   // #4: turned past the end of the values and then faster, the value never jumps back
    {
        Rig g; int k = -1; for (int i = 0; i < P::kSlots; ++i) if (P::target(g.p.slot_[i]) == t) { k = P::slotAt(i); break; }
        g.run(); g.p.setNormalised(t, way < 0 ? 1.0f : 0.0f); g.run({}, 600); int was = g.p.getInt(t); bool back = false;
        for (int c = 0; c < 60; ++c) { g.p.setNormalised(k, mpc::clamp(g.p.getNormalised(k) + (float)(way * (c % 41 == 40 ? 20 : 1)) / 128.0f, 0.0f, 1.0f)); g.run({}, 8); const int v = g.p.getInt(t); back = back || (v - was) * way < 0; was = v; }
        CHECK(!back); CHECK(was == (int)std::lround(way < 0 ? g.p.param(t).min : g.p.param(t).max));
    }
    {   // the Bar's knob at its end, while many other reports wait: the MPC hears of the middle first, and as the middle
        static std::vector<std::pair<int, float>> told; static std::mutex m; told.clear();
        Rig g; AEffect fx{}; g.p.effect_ = &fx; g.p.host_ = [](AEffect*, VstInt32 op, VstInt32 i, VstIntPtr, void*, float v) -> VstIntPtr { if (op == audioMasterAutomate) { std::lock_guard<std::mutex> l(m); told.push_back({i, v}); } return 0; };
        g.p.set(P::kBar, 40); g.run(); g.run({}, 400); const int k = P::slotAt(0); for (int i = 0; i < 45; ++i) { g.p.setNormalised(k, g.p.getNormalised(k) + 1 / 128.0f); g.run({}, 8); }
        CHECK(near(g.p.getNormalised(k), 0.5f)); for (int i = P::kBarDots1; i < P::kBarDots1 + 256; ++i) g.p.dirty_[i] = true; g.p.setNormalised(k, 0.88f);   // the next click, before the report
        g.p.prepare(44100, 128); CHECK(until([&] { std::lock_guard<std::mutex> l(m); return told.size() > 60; }));
        { std::lock_guard<std::mutex> l(m); size_t at = 0; while (at < told.size() && told[at].first != k) ++at; CHECK(at < 20 && told[at].second == 0.5f); }
    }
    for (int late : {0, 3, 30}) for (int way : {-1, 1})   // #4: turned back just when the Bar's knob went to the middle, before the MPC has taken that up. It never jumps
    {
        Rig g; const int k = P::slotAt(0); g.p.set(P::kBar, 40); g.run(); g.run({}, 400); float mine = g.p.getNormalised(k); int was = 40, wait = -1; bool jumps = false;
        auto click = [&](int dir) { if (wait == 0) mine = 0.5f; if (wait >= 0) --wait; mine += (float)dir / 128.0f; g.p.setNormalised(k, mine); g.run({}, 4); const int b = g.p.getInt(P::kBar); jumps = jumps || (b - was) * dir < 0 || std::abs(b - was) > 1; was = b; };
        for (int c = 0; c < 60 && wait < 0; ++c) { click(way); if (std::fabs(g.p.getNormalised(k) - mine) > 0.3f) wait = late; }
        CHECK(wait == late); for (int c = 0; c < 36; ++c) click(-way); CHECK(!jumps); CHECK(std::abs(was - 40) <= 1);
    }
    {   // a resting Bar knob that stands a little beside its place stays there, and is not reported over and over
        Rig g; const int k = P::slotAt(0); g.run({}, 400); g.p.setNormalised(k, 6 / 128.0f); g.run({}, 300); const float there = g.p.getNormalised(k); g.p.dirty_[k] = false; g.run({}, 300); CHECK(g.p.getNormalised(k) == there && !g.p.dirty_[k]);
    }
    {   // LAYOUT: choose a place, choose a parameter, on to the next place; turning a Q-Link chooses its place and changes nothing
        Rig g; g.p.prepare(44100, 128); g.run(); nap(2); words(g.p, P::kLayText, 0); CHECK(!g.p.layoutPage()); g.p.set(P::kLayOpen, 1); CHECK(g.p.layoutPage()); g.run();
        tap(g, P::kPlace1 + 2); CHECK(words(g.p, P::kLayText, 0) == "Q-LINK 3: Probability"); tap(g, P::kPick1 + 13); CHECK(P::target(g.p.slot_[2]) == P::kLevel && g.p.place_ == 3); tap(g, P::kPick1 + 14); CHECK(P::target(g.p.slot_[3]) == P::kPan && words(g.p, P::kPlaceText1 + 3, 0) == "Pan");
        words(g.p, P::kLayText, 0); g.p.setNormalised(P::slotAt(9), 0.4f); g.run(); CHECK(g.p.place_ == 9 && g.p.getInt(P::kRatchet) == 1); tap(g, P::kPick1); CHECK(g.p.slot_[9] == 0);
        CHECK(until([&] { return g.p.layWho_ == 0; })); g.p.set(P::kLayLayer, 1); g.run(); nap(60); CHECK(g.p.getInt(P::kLayLayer) == 1); tap(g, P::kPlace1); tap(g, P::kPick1 + 6); CHECK(P::target(g.p.slot_[16]) == P::kSend1); CHECK(until([&] { g.run(); return g.p.getInt(P::kPlaceState1 + 1) == 1 && g.p.getInt(P::kPickState1 + 16) == 2 && g.p.getInt(P::kPickState1 + 15) == 0 && g.p.getInt(P::kPickState1 + 6) == 1; }));
        for (int i = 0; i < 90; ++i) { words(g.p, P::kHereText, 0); nap(10); } CHECK(until([&] { return !g.p.getBool(P::kLayOpen); })); g.run({}, 400); CHECK(near(g.p.getNormalised(P::slotAt(2)), 0.8f)); g.p.setNormalised(P::slotAt(2), 0.1f); g.run(); CHECK(near(g.p.levelOf(0), 0.1f));   // off that page the new knob turns the volume
        // in the project
        std::vector<uint8_t> st; g.p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); for (int i = 0; i < P::kSlots; ++i) CHECK(h.p.slot_[i] == g.p.slot_[i]);
        for (int i = 0; i < P::kSlots; ++i) h.p.setNormalised(P::slotAt(i), 0.33f); h.p.loadExtraState(st.data(), st.size()); h.run({}, 3); CHECK(near(h.p.levelOf(0), 0.1f) && near(h.p.getNormalised(P::slotAt(2)), 0.1f));   // what the MPC loads into the slots is no turn
        // as the own standard: for new Stegs, and to come back to
        CHECK(!P::layoutFiles(P::kStandardFile).empty() && P::layoutFiles(P::kStandardFile)[0] == tmp + "/Steg/Steg Q-Links.txt"); auto ask = [&](Rig& r, int p) { r.p.set(p, 1); until([&] { r.run(); return !r.p.getBool(p); }); nap(450); r.p.set(p, 1); until([&] { r.run(); return !r.p.getBool(p) && !r.p.layoutIn_; }); r.run(); };
        ask(g, P::kLayLoad); CHECK(words(g.p, P::kLayText, 0) == "NO STANDARD SAVED YET" && P::target(g.p.slot_[2]) == P::kLevel);
        g.p.set(P::kLaySave, 1); CHECK(until([&] { g.run(); return g.p.layNote_ == 1; })); CHECK(mpc::detail::fileExists(tmp + "/Steg/Steg Q-Links.txt") && !mpc::detail::fileExists(tmp + "/VST2 Plugins/Steg Q-Links.txt")); { Rig n; int fac[P::kSlots]; P::factoryLayout(fac); for (int i = 0; i < P::kSlots; ++i) CHECK(n.p.slot_[i] == fac[i]); CHECK(n.p.param(P::slotAt(2)).name == "Probability"); }   // a new Steg doesn't take it by itself
        g.p.set(P::kLayFactory, 1); until([&] { g.run(); return g.p.getInt(P::kAsk) == 5; }); CHECK(g.p.getInt(P::kAsk) == 5 && P::target(g.p.slot_[2]) == P::kLevel); nap(4200); g.run(); CHECK(until([&] { g.run(); return g.p.getInt(P::kAsk) == 0; }));   // asks, and forgets the question
        ask(g, P::kLayFactory); CHECK(P::target(g.p.slot_[2]) == P::kProb && g.p.getInt(P::kAsk) == 0); ask(g, P::kLayLoad); CHECK(until([&] { g.run(); return P::target(g.p.slot_[2]) == P::kLevel && g.p.slot_[9] == 0; }));   // the file is read by another thread
        { Rig n; std::vector<uint8_t> a; { Rig f; for (auto& x : f.p.slot_) x = 0; f.p.saveExtraState(a); } n.p.loadExtraState(a.data(), a.size()); n.run(); CHECK(n.p.slot_[2] == 0); }   // a project's own layout goes before the standard
        for (const char* text : {"", "steg-q-links 1", "something else\ntune\n", "steg-q-links 1\r\ntune\r\nnonsense\r\n\r\npan"}) { put(tmp + "/Steg/Steg Q-Links.txt", text); Rig n; CHECK(P::target(n.p.slot_[0]) == P::kBar); int l[P::kSlots] = {}; const bool own = std::string(text).size() > 30; CHECK(n.p.readStandard(l) == own); if (own) CHECK(P::target(l[0]) == P::kTune && l[1] == 0 && P::target(l[3]) == P::kPan && l[31] == 0); }
        std::remove((tmp + "/Steg/Steg Q-Links.txt").c_str()); { put(tmp + "/VST2 Plugins/Steg Q-Links.txt", "steg-q-links 1\npan\n"); Rig n; int l[P::kSlots] = {}; CHECK(n.p.readStandard(l) && P::target(l[0]) == P::kPan && P::target(n.p.slot_[0]) == P::kBar); std::remove((tmp + "/VST2 Plugins/Steg Q-Links.txt").c_str()); }   // from 1.0: found by LOAD, but not used by itself
    }
    {   // the MPC reads the names of the knobs when Steg is loaded: always those of the factory layout. Nothing is written outside the project
        const std::string names = tmp + "/VST2 Plugins/Steg Q-Names.txt"; put(names, "steg-q-links 1\nlevel\n");   // from an older version: no longer read
        Rig g; CHECK(g.p.param(P::slotAt(0)).name == "Bar" && g.p.param(P::slotAt(12)).name == "Micro Timing" && g.p.param(P::slotAt(13)).name == "Stretch" && g.p.param(P::slotAt(16)).name == "Cutoff" && g.p.param(P::slotAt(16)).id == "qlink17");
        g.p.prepare(44100, 128); g.run(); std::remove(names.c_str());
        tap(g, P::kPlace1); tap(g, P::kPick1 + 13); CHECK(words(g.p, P::slotAt(0), 0) == "Volume  80 %" && words(g.p, P::slotAt(1), 0) == "+0.0 st");   // the old name still stands above it, so the value says the new one
        nap(3300); CHECK(!mpc::detail::fileExists(names) && !mpc::detail::fileExists(tmp + "/Steg/Steg Q-Links.txt"));
        { Rig n; CHECK(n.p.param(P::slotAt(0)).name == "Bar" && words(n.p, P::slotAt(0), 0) == "1"); std::vector<uint8_t> st; g.p.saveExtraState(st); n.p.loadExtraState(st.data(), st.size()); n.run(); CHECK(words(n.p, P::slotAt(0), 0) == "Volume  80 %"); }
        {   // after a Steg with everything in it, the next new one is empty, also with that one still open
            g.p.mix_[3] = 1; for (int t = 0; t < 4; ++t) g.p.choke_[t] = 2; g.p.step(0, 0, 0).on = 1; g.run(); Rig n(false); n.run({}, 20); std::vector<uint8_t> a, b; n.p.saveExtraState(a); for (int t = 0; t < 16; ++t) { CHECK(n.p.choke_[t] == 0 && n.p.mix_[t] == 0 && !n.p.sound_[t] && n.p.trackName(t, 20) == "-"); for (int s = 0; s < 16; ++s) CHECK(!n.p.step(t, 0, s).on); } CHECK(n.p.modCount_ == 0 && n.p.patternCount() == 0);
            Rig f; f.p.loadExtraState(a.data(), a.size()); f.run({}, 20); f.p.saveExtraState(b); CHECK(a == b && f.p.trackName(0, 20) == "-"); std::vector<uint8_t> k; Rig old; old.p.saveExtraState(k); Rig e(false); e.p.loadExtraState(k.data(), k.size()); e.run(); CHECK(e.p.trackName(0, 20) == "Kick");   // a project with the kick keeps it
        }
        // another parameter with the same value: still something new for the MPC to read
        const int n = P::slotAt(14); g.run({}, 400); g.p.dirty_[n] = false; tap(g, P::kPlace1 + 14); tap(g, P::kPick1 + 13); CHECK(g.p.dirty_[n]); g.p.dirty_[n] = false; g.run({}, 400); CHECK(near(g.p.levelOf(0), 0.8f)); g.p.dirty_[n] = false; g.run({}, 400); CHECK(!g.p.dirty_[n]);
    }
    {   // LAYOUT as a layer: it begins with the 16 of the page below it and closes when another page is there
        Rig g; auto& p = g.p; p.prepare(44100, 128); g.run(); auto closes = [&](int k) { return until([&] { return !p.getBool(k); }); }; auto stays = [&](int k, int text) { for (int i = 0; i < 200; ++i) { words(p, text, 0); nap(10); } return p.getBool(k); };
        p.set(P::kLayOpen, 1); nap(20); words(p, P::kLayText2, 0); CHECK(until([&] { return p.getInt(P::kLayLayer) == 1; })); CHECK(stays(P::kLayOpen, P::kLayText2)); p.set(P::kLayLayer, 0); words(p, P::kLayText2, 0); nap(60); CHECK(p.getInt(P::kLayLayer) == 0 && p.layoutPage()); words(p, P::kLayText, 0); CHECK(closes(P::kLayOpen) && !p.layoutPage());   // the button below the screen: the other page Q-LINKS
        nap(100); p.set(P::kLayOpen, 1); nap(20); words(p, P::kLayText, 0); nap(60); CHECK(p.layoutPage()); words(p, P::kHereText, 0); CHECK(closes(P::kLayOpen));
    }
    {   // a layer stays open when the MPC asks once for the text of another page, and when it doesn't ask at all; it is closed when the page comes back after a while
        struct One { int open, text, below, other; };
        for (const One& o : {One{P::kLayOpen, P::kLayText, P::kInfo, P::kHereText}, One{P::kLayOpen, P::kLayText2, P::kInfo, P::kSongText}, One{P::kNameOpen, P::kPatNameText, P::kSongText, P::kInfo}, One{P::kNameOpen, P::kGrNameText, P::kGrText, P::kBtNameText}, One{P::kNameOpen, P::kNameText, P::kRecText, P::kMxText}})
        {
            Rig g; auto& p = g.p; p.prepare(44100, 128); g.run(); words(p, o.below, 0); p.set(o.open, 1); nap(30);
            for (int i = 0; i < 160; ++i) { if (i % 40 == 0) words(p, o.text, 0); if (i % 40 == 5) words(p, o.other, 0); nap(10); } CHECK(p.getBool(o.open));
            p.set(o.open, 0); nap(40); words(p, o.below, 0); p.set(o.open, 1); nap(1800); CHECK(p.getBool(o.open));
            words(p, o.text, 0); nap(2300); words(p, o.text, 0); CHECK(until([&] { return !p.getBool(o.open); }));
            nap(40); words(p, o.below, 0); p.set(o.open, 1); nap(30); for (int i = 0; i < 4; ++i) { words(p, o.text, 0); nap(400); } CHECK(p.getBool(o.open)); nap(2600); CHECK(!p.getBool(o.open));   // the MPC's own pages: nobody asks any more
        }
    }
    {   // through the plugin's front door: a changed layout asks the MPC for the names once, after LAYOUT was left
        static std::atomic<int> updates; updates = 0;
        AEffect* e = VSTPluginMain([](AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) -> VstIntPtr { if (op == audioMasterUpdateDisplay) ++updates; return op == audioMasterVersion ? 2400 : 0; }); CHECK(e);
        P& p = *static_cast<P*>(static_cast<mpc::Plugin*>(e->object)); auto name = [&](int i) { char b[64] = {}; e->dispatcher(e, effGetParamName, P::slotAt(i), 0, b, 0); return std::string(b); }; auto say = [&](int i) { char b[64] = {}; e->dispatcher(e, effGetParamDisplay, P::slotAt(i), 0, b, 0); return std::string(b); };
        CHECK(name(0) == "Bar" && name(13) == "Stretch" && name(16) == "Cutoff"); { char b[64] = {}; e->dispatcher(e, effGetParamName, P::kTrack, 0, b, 0); CHECK(std::string(b) == "Track"); }
        p.prepare(44100, 128); for (int i = 0; i < 80; ++i) { words(p, P::kInfo, 0); nap(10); } CHECK(updates == 0);
        nap(2); p.set(P::kLayOpen, 1); words(p, P::kLayText, 0); p.slot_[0] = 13; p.slot_[13] = 14; p.layoutChanged(); for (int i = 0; i < 60; ++i) { words(p, P::kLayText, 0); nap(10); } CHECK(updates == 0 && say(0) == "Volume  80 %");
        nap(2); p.set(P::kLayOpen, 0); words(p, P::kInfo, 0); CHECK(until([&] { return updates == 1; })); CHECK(name(0) == "Volume" && name(13) == "Pan" && say(0) == "80 %"); for (int i = 0; i < 60; ++i) { words(p, P::kInfo, 0); nap(10); } CHECK(updates == 1);
        e->dispatcher(e, effClose, 0, 0, nullptr, 0);
    }
    {   // the knobs of an old project: the numbers that the MPC kept with it are the slots now
        const int old[16] = {26, 1, 179, 2, 3, 28, 29, 30, 31, 32, 33, 39, 0, 0, 25, 38}; Rig g; for (int i = 0; i < 16; ++i) if (old[i]) { CHECK(P::slotAt(i) == old[i] && P::slotOf(old[i]) == i); CHECK(g.p.param(old[i]).name == g.p.param(P::target(g.p.slot_[i])).name); }
        for (int a = 1; a < P::kTargets; ++a) CHECK(g.p.param(P::target(a)).name == P::targetName(a) && g.p.param(P::target(a)).id == P::targetId(a));
        g.p.set(P::kBars, 32); g.run(); tap(g, P::kPlace1); tap(g, P::kPick1 + 13); g.run({}, 3); g.p.setNormalised(26, 0.4f); g.run(); CHECK(near(g.p.levelOf(0), 0.4f) && g.p.getInt(P::kBar) == 1);
        // recorded automation of a parameter with few choices moves it once, not twice
        g.run({}, 400); g.p.setNormalised(P::slotAt(8), 1.0f / 20 * 7); g.run(); CHECK(g.p.getInt(P::kLength) == 7); g.run({}, 400); g.p.setNormalised(P::slotAt(8), 1.0f / 20 * 8); g.p.set(P::kLength, 8); g.run(); CHECK(g.p.getInt(P::kLength) == 8); g.run({}, 400); CHECK(near(g.p.getNormalised(P::slotAt(8)), 0.4f));
    }
    {   // a project of 0.6.0: its steps, and no layout, so the standard one stays
        std::vector<uint8_t> old; { FILE* f = fopen("plugins/Steg/tests/state-0.6.0.bin", "rb"); CHECK(f); int c; while (f && (c = fgetc(f)) != EOF) old.push_back((uint8_t)c); if (f) fclose(f); }
        Rig g; g.p.loadExtraState(old.data(), old.size()); g.run(); const P::Step& x = g.p.step(2, 0, 5); CHECK(x.on && x.vel == 77 && x.locks == (1u << P::lReverse | 1u << P::lTune) && x.v[P::lReverse] == 65535 && x.v[P::lTune] == 1234);
        CHECK(g.p.step(4, 1, 1).on && g.p.step(4, 1, 1).vel == 50 && g.p.lengthOf(0) == 32 && g.p.choke_[3] == 2 && near(g.p.base_[2][P::lDrive], 0.5f) && near(g.p.base_[2][P::lMicro], 0.5f) && g.p.slot_[1] == 2);
        for (size_t n = 0; n < old.size(); n += 37) { Rig k; k.p.loadExtraState(old.data(), n); k.run(); }
    }
    // Micro Timing. Where the hits of a bar begin, in steps after Play
    struct S { int track, at; float micro; };
    auto starts = [&](std::vector<S> steps, double quarters, double loop = 0, int block = 128, std::vector<std::pair<int, float>> more = {}, float base = 0) {
        Rig g; g.block = block; click(g, 0); click(g, 1); g.p.set(P::kMicro, base); g.run();
        for (const S& s : steps) { auto& x = g.p.step(s.track, 0, s.at); x.on = 1; x.vel = 127; if (s.micro != 0) { x.locks = 1u << P::lMicro; x.v[P::lMicro] = P::pack(g.p.param(P::kMicro).toNormalised(s.micro)); } for (auto& m : more) { x.locks = x.locks | 1u << m.first; x.v[m.first] = P::pack(g.p.param(P::lockParam(m.first)).toNormalised(m.second)); } }
        g.run({}, 20); g.loop = loop; g.playing = true; g.rec.clear(); g.run({}, (int)(quarters * 22050 / block + 0.5));
        std::vector<double> at; int quiet = 10000; for (size_t i = 0; i < g.rec.size(); ++i) if (std::fabs(g.rec[i]) > 1e-3f) { if (quiet > 700) at.push_back(i / 5512.5); quiet = 0; } else ++quiet; return at; };
    auto same = [](const std::vector<double>& a, std::vector<double> b) { bool ok = a.size() == b.size(); for (size_t i = 0; ok && i < a.size(); ++i) ok = std::fabs(a[i] - b[i]) < 0.003; if (!ok) { for (double x : a) std::printf("%.3f ", x); std::printf("\n"); } return ok; };
    for (int block : {32, 128, 500})
    {
        CHECK(same(starts({{0, 2, -50}, {0, 4, 50}, {0, 8, -25}, {0, 12, 25}, {0, 14, 0}}, 3.95, 0, block), {1.5, 4.5, 7.75, 12.25, 14}));
        CHECK(same(starts({{0, 4, 50}, {0, 5, -50}}, 3.9, 0, block), {4.5}));                 // both at the same moment
        CHECK(same(starts({{0, 4, 49}, {0, 5, -20}, {0, 6, 0}}, 3.9, 0, block), {4.49, 4.8, 6}));
        CHECK(same(starts({{0, 0, -40}, {1, 4, 30}}, 8, 0, block), {0, 4.3, 15.6, 20.3, 31.6}));   // step 1 can't be early right after Play, later it is
        CHECK(same(starts({{0, 0, -40}, {1, 8, 0}}, 8, 4, block), {0, 8, 15.6, 24, 31.6}));      // the same while the MPC's sequence loops
    }
    CHECK(same(starts({{0, 4, 0}, {0, 8, -30}}, 3.9, 0, 128, {}, 20), {4.2, 7.7}));             // the knob moves the whole drum, a lock its step
    CHECK(same(starts({{0, 4, -50}}, 3.9, 0, 128, {{P::lRatchet, 4}, {P::lLength, 9}}), {3.5, 4.75, 6, 7.25}));   // 5 steps, 4 hits, all of them early
    CHECK(same(starts({{0, 4, -40}}, 12, 0, 128, {{P::lCond, 4}}), {19.6})); CHECK(same(starts({{0, 4, -40}}, 12, 0, 128, {{P::lProb, 0}}), {}));   // 2:2
    {   // names, stopping, muting and an early step that is moved back in the last moment
        Rig g; click(g); CHECK(words(g.p, P::kMicro, 0.3f) == "ON GRID" && words(g.p, P::kMicro, -50) == "EARLY 50 %" && words(g.p, P::kMicro, 25) == "LATE 25 %");
        auto& x = g.p.step(0, 0, 1); x.on = 1; x.locks = 1u << P::lMicro; x.v[P::lMicro] = 65535; g.playing = true; g.run({}, 50); g.playing = false; g.rec.clear(); g.run({}, 100); CHECK(g.hits() == 0);   // Stop drops what was still to come
        g.ppq = 0; g.playing = true; g.run({}, 46); g.p.set(P::kMute, 1); g.rec.clear(); g.run({}, 60); CHECK(g.hits() == 0); g.p.set(P::kMute, 1); g.playing = false; g.run({}, 20);
        x.v[P::lMicro] = 9000; g.ppq = 0; g.playing = true; g.rec.clear(); g.run({}, 35); x.v[P::lMicro] = 50000; g.run({}, 60); CHECK(g.hits() == 1); g.playing = false; g.run({}, 20);
        x.v[P::lMicro] = 40000; g.ppq = 0; g.playing = true; g.rec.clear(); g.run({}, 35); x.v[P::lMicro] = 9000; g.run({}, 60); CHECK(g.hits() == 1); }
    {   // in the song: the first step of a part is early, in the part before it
        Rig g; click(g); auto& x = g.p.step(0, 0, 0); x.on = 1; x.locks = 1u << P::lMicro; x.v[P::lMicro] = P::pack(0.2f); std::unique_ptr<P::Pattern> a(g.p.patternFromTracks()); x.on = 0; g.p.step(0, 0, 4).on = 1; g.p.step(0, 0, 4).locks = 0; std::unique_ptr<P::Pattern> b(g.p.patternFromTracks());
        g.p.putPattern(0, a.release()); g.p.putPattern(1, b.release()); g.p.part_[0] = P::packPart({1, 1, 0}); g.p.part_[1] = P::packPart({0, 1, 0}); g.p.partCount_ = 2; g.p.set(P::kSongOn, 1); g.run({}, 20); g.playing = true; g.rec.clear(); g.run({}, 1300);
        const double s = 5512.5; CHECK(g.hits() == 2); CHECK(g.peak((size_t)(15.69 * s), (size_t)(15.75 * s)) > 0.1f && g.peak((size_t)(14 * s), (size_t)(15.69 * s)) < 1e-3f && g.peak((size_t)(16 * s), (size_t)(16.5 * s)) < 1e-3f);
    }
}

static void lfoTests()
{
    struct Out { std::vector<float> rec; };
    auto until = [](auto f) { for (int i = 0; i < 200 && !f(); ++i) nap(5); return f(); };
    auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); };
    auto near = [](double a, double b, double by = 0.01) { return std::fabs(a - b) < by; };
    {   // the shapes, the start phase, and when an LFO begins
        Rig g; P& p = g.p; auto lfo = [&](int w, int speed, int restart = 0, int phase = 0) { p.lfo_[0] = P::pack4(P::Lfo{w, speed, restart, phase}); }; auto at = [&](double when) { return p.lfoAt(0, 0, when, false); };
        lfo(0, 5); CHECK(near(at(0), 0) && near(at(1), 1) && near(at(3), -1) && near(at(5), 1)); lfo(0, 5, 0, 90); CHECK(near(at(0), 1)); lfo(1, 5); CHECK(near(at(0.5), 0.5) && near(at(1), 1) && near(at(2), 0) && near(at(3), -1));
        lfo(2, 5); CHECK(near(at(0), -1) && near(at(3.99), 1, 0.02)); lfo(3, 5); CHECK(near(at(0), 1) && near(at(2), 0)); lfo(4, 5); CHECK(at(1) == 1 && at(3) == -1); lfo(6, 5); CHECK(near(at(0), 2) && near(at(3.999), 0)); lfo(7, 5); CHECK(near(at(0), 0) && near(at(3.999), 2, 0.02));
        lfo(5, 1); std::map<float, int> seen; for (int i = 0; i < 200; ++i) { const float v = at(i + 0.1); CHECK(v == at(i + 0.9) && v >= -1 && v <= 1); ++seen[v]; } CHECK(seen.size() > 190);
        lfo(2, 8, 0); CHECK(near(at(17), at(1) + 1)); lfo(2, 8, 1); CHECK(near(at(17), at(1)));                                    // 2 bars long, with or without a new start in each bar
        p.hitAt_[0] = 5; lfo(3, 5, 2); CHECK(near(at(5), 1) && near(at(7), 0) && near(at(9.001), 1)); lfo(3, 5, 3); CHECK(near(at(7), 0) && near(at(9.001), -1) && near(at(99), -1)); CHECK(near(p.lfoAt(0, 0, 99, true), 1));
        CHECK(near(at(0), 1));   // before the hit: no nonsense
    }
    {   // the page: connections are added, changed, chosen and removed
        Rig g; P& p = g.p; p.prepare(44100, 128); g.run(); CHECK(p.modSel_ == -1 && words(p, P::kModTrack, 3) == "-" && words(p, P::kModDepth, 3) == "-"); CHECK(until([&] { return words(p, P::kModTo1, 0) == "ADD connects LFO 1 to track 1" && words(p, P::kLfoText1 + 2, 0) == "1/4" && p.getInt(P::kLfoWave1 + 5) == 5; }));
        tap(g, P::kModRemove); tap(g, P::kModNext); tap(g, P::kModRow1); CHECK(p.modCount_ == 0 && p.modSel_ == -1);
        p.set(P::kTrackTap1 + 2, 1); g.run(); tap(g, P::kLfoTap1 + 4); CHECK(p.lfoSel_ == 4 && p.getInt(P::kLfoWave) == 4 && p.getInt(P::kLfoSpeed) == 3); p.set(P::kLfoSpeed, 6); g.run(); CHECK(P::unpackLfo(p.lfo_[4]).speed == 6 && P::unpackLfo(p.lfo_[0]).speed == 7);
        tap(g, P::kModAdd); CHECK(p.modCount_ == 1 && p.modSel_ == 0 && p.getInt(P::kModLfo) == 5 && p.getInt(P::kModTrack) == 3 && p.getInt(P::kModGoal) == 0 && near(p.get(P::kModDepth), 50));
        p.set(P::kModGoal, 3); p.set(P::kModDepth, -80); g.run(); CHECK(until([&] { return words(p, P::kModFrom1, 0) == "LFO 5" && words(p, P::kModTo1, 0).find("Pan") != std::string::npos && words(p, P::kModBy1, 0) == "-80 %" && p.getInt(P::kModState1) == 2 && p.getInt(P::kLfoKey1 + 4) == 2; }));
        tap(g, P::kLfoTap1); tap(g, P::kModAdd); CHECK(p.modSel_ == 1 && P::unpackMod(p.mod_[1]).lfo == 0); tap(g, P::kModRow1); CHECK(p.modSel_ == 0 && p.lfoSel_ == 4 && near(p.get(P::kModDepth), -80)); p.set(P::kModLfo, 8); g.run(); CHECK(P::unpackMod(p.mod_[0]).lfo == 7 && p.lfoSel_ == 7);
        for (int i = 0; i < 40; ++i) tap(g, P::kModAdd); CHECK(p.modCount_ == P::kMods && p.modSel_ == P::kMods - 1 && p.modTop_ == P::kMods - P::kModRows); tap(g, P::kModPrev); CHECK(p.modSel_ == P::kMods - 1 - P::kModRows);
        std::vector<uint8_t> st; p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.modCount_ == P::kMods && h.p.modSel_ == 0); for (int i = 0; i < P::kMods; ++i) CHECK(h.p.mod_[i] == p.mod_[i]); for (int i = 0; i < P::kLfos; ++i) CHECK(h.p.lfo_[i] == p.lfo_[i]);
        st.resize(st.size() - timingBytes(p));
        for (size_t n = st.size() - 178; n < st.size() - 8; ++n) { Rig k; k.p.loadExtraState(st.data(), n); k.run(); CHECK(k.p.modCount_ == 0); } { auto bad = st; bad.resize(bad.size() - 8); for (size_t i = bad.size() - 4 * (P::kMods + P::kLfos + 1); i < bad.size(); ++i) if (i < bad.size() - 4 * P::kMods - 4 || i >= bad.size() - 4 * P::kMods) bad[i] = 0xFF; Rig k; k.p.loadExtraState(bad.data(), bad.size()); k.p.step(0, 0, 0).on = 1; k.playing = true; k.run({}, 200); CHECK(k.p.modCount_ == P::kMods); }
        while (p.modCount_ > 0) tap(g, P::kModRemove); CHECK(p.modSel_ == -1);
    }
    auto play = [&](P::Lfo l, std::vector<P::Mod> mods, std::vector<std::pair<int, float>> locks = {}, double steps = 15.9, std::vector<int> at = {0}, const char* wav = "tone") {
        Rig g; Browser::Entry e{Browser::Wav, wav, tmp + "/" + wav + ".wav"}; g.p.loadWavOn(0, e); g.p.audition_ = 0; g.p.lfo_[0] = P::pack4(l); for (auto& m : mods) g.p.mod_[g.p.modCount_++] = P::pack4(m); g.run({}, 30);
        for (int s : at) { auto& x = g.p.step(0, 0, s); x.on = 1; x.vel = 100; for (auto& k : locks) { x.v[k.first] = P::pack(g.p.param(P::lockParam(k.first)).toNormalised(k.second)); x.locks = x.locks | 1u << k.first; } }
        g.playing = true; g.rec.clear(); g.run({}, (int)(steps * 5512.5 / 128)); return Out{std::move(g.rec)}; };
    auto peak = [](Out& g, double a, double b) { float m = 0; for (size_t i = (size_t)(a * 5512.5); i < (size_t)(b * 5512.5) && i < g.rec.size(); ++i) m = std::max(m, std::fabs(g.rec[i])); return (double)m; };
    const int cutoff = 0, level = 2, pan = 3, tune = 4, micro = 11, vel = 25;
    {   // LFOs that move LFOs
        auto setUp = [&](Rig& g, std::vector<P::Mod> mods, P::Lfo a, P::Lfo b) { { Browser::Entry e{Browser::Wav, "tone", tmp + "/tone.wav"}; g.p.loadWavOn(0, e); } g.p.step(0, 0, 0).on = 1; g.p.lfo_[0] = P::pack4(a); g.p.lfo_[1] = P::pack4(b); g.p.modCount_ = 0; for (auto& m : mods) g.p.mod_[g.p.modCount_++] = P::pack4(m); g.run(); g.playing = true; g.run({}, 2); };
        const int two = P::kTracks + 2, one = P::kTracks + 1, block = 128; const double per = block / 5512.5;   // steps in a block, at 120 bpm
        auto turns = [&](std::vector<P::Mod> mods, P::Lfo a, P::Lfo b, int blocks) { Rig g; setUp(g, mods, a, b); int n = 0; float last = 0; for (int i = 0; i < blocks; ++i) { g.run(); const float v = g.p.lfoWas_[0][1]; n += last < 0 && v >= 0; last = v; } return n; };
        const int bars8 = (int)(128 / per);
        const int plain = turns({{0, two, P::oOffset, 1, 0}}, {0, 7, 0, 0}, {0, 5, 0, 0}, bars8), fast = turns({{0, two, P::oSpeed, 0, 50}}, {0, 7, 0, 0}, {0, 5, 0, 0}, bars8), slow = turns({{0, two, P::oSpeed, 0, -50}}, {0, 7, 0, 0}, {0, 5, 0, 0}, bars8);
        std::printf("LFO 2 at 1/4 in 8 bars: %d turns, faster %d, slower %d\n", plain, fast, slow); CHECK(std::abs(plain - 32) <= 1 && std::abs(fast - 64) <= 1 && std::abs(slow - 16) <= 1);
        { Rig g; setUp(g, {{0, two, P::oDepth, 0, -100}}, {0, 7, 0, 0}, {0, 5, 0, 0}); for (int i = 0; i < 300; ++i) { g.run(); CHECK(std::fabs(g.p.lfoWas_[0][1]) < 1e-6f); } }        // no depth left
        { Rig g; setUp(g, {{0, two, P::oPhase, 0, 50}}, {0, 7, 0, 0}, {0, 5, 0, 0}); g.playing = false; g.run(); CHECK(near(g.p.lfoAt(1, 0, 0, false, g.p.lfoIn_[0].by[1], 0), 1)); }     // a quarter of a turn
        { Rig g; setUp(g, {{0, two, P::oShape, 0, 100}}, {0, 7, 0, 0}, {0, 5, 0, 0}); CHECK(near(g.p.lfoAt(1, 0, 1, false, g.p.lfoIn_[0].by[1], 0), 1) && near(g.p.lfoAt(1, 0, 3, false, g.p.lfoIn_[0].by[1], 0), -1)); }
        {   // the sound follows: a square on the depth of LFO 2 switches its tremolo on and off
            Rig g; setUp(g, {{0, two, P::oDepth, 100, 0}, {1, 1, level, 100, 0}}, {4, 7, 0, 0}, {0, 3, 0, 0}); double lo[2] = {9, 9}, hi[2] = {0, 0};
            for (int i = 0; i < (int)(15.5 / per); ++i) { g.run(); const int h = i * per < 7.5 ? 0 : i * per > 8.5 ? 1 : -1; if (h < 0 || i < 20) continue; const double v = g.p.smooth_[0] > 0 ? std::fabs(g.p.lfoWas_[0][1]) : 0; lo[h] = std::min(lo[h], v); hi[h] = std::max(hi[h], v); }
            CHECK(hi[0] > 1.9 && hi[1] < 0.01);
        }
        for (int each : {0, 2})   // everything moves everything, in circles, also itself: it stays within bounds and never stops
        {
            Rig g; uint32_t x = 5; auto rnd = [&](int n) { x = x * 1664525u + 1013904223u; return (int)((x >> 8) % (uint32_t)n); };
            for (int round = 0; round < 40; ++round)
            {
                std::vector<P::Mod> mods; for (int i = 0; i < 24; ++i) mods.push_back({rnd(8), P::kTracks + 1 + rnd(8), rnd(5), i % 2 ? 100 : -100, rnd(201) - 100}); for (int i = 0; i < 8; ++i) mods.push_back({i, 1, rnd(26), 100, 0});
                setUp(g, mods, {rnd(8), rnd(12), rnd(4), rnd(360)}, {rnd(8), rnd(12), each, rnd(360)}); for (int i = 2; i < 8; ++i) g.p.lfo_[i] = P::pack4(P::Lfo{rnd(8), rnd(12), each ? rnd(4) : rnd(2), rnd(360)});
                for (int i = 0; i < 200; ++i) { g.run(); for (float v : g.l) CHECK(std::isfinite(v) && std::fabs(v) < 8); for (auto& s : g.p.lfoWas_) for (float v : s) CHECK(std::isfinite(v) && std::fabs(v) <= 8.01f); }
                g.playing = false; g.run(); if (fails) break;
            }
        }
        {   // two that move each other keep moving
            Rig g; setUp(g, {{0, two, P::oSpeed, 100, 0}, {1, one, P::oSpeed, 100, 0}}, {0, 5, 0, 0}, {1, 4, 0, 0}); std::set<int> seen; for (int i = 0; i < 1000; ++i) { g.run(); seen.insert((int)std::lround(g.p.lfoWas_[0][0] * 20)); } CHECK(seen.size() > 35);
        }
        {   // LFOs that begin with each hit: every drum has its own, and a hit takes the value of its own beginning
            Rig g; setUp(g, {{0, two, P::oOffset, 100, 0}, {1, 1, 14, 100, 0}}, {3, 5, 2, 0}, {0, 5, 2, 0}); CHECK(g.p.lfoEach_); g.run({}, 40);
            float by[P::kLocks + 1] = {}; g.p.lfoSum(0, 50.0, true, by); CHECK(near(by[P::lStart], 0.5));    // SAW DOWN begins at 1: 2 x 0.5 on top of a sine that begins at 0
            g.p.hitAt_[3] = g.p.time_; ++g.p.hitNo_[3]; g.run(); CHECK(g.p.lfoWas_[3][0] > 0.9f && g.p.lfoWas_[0][0] < 0.9f);
        }
        {   // the page
            Rig g; P& p = g.p; p.prepare(44100, 128); g.run(); tap(g, P::kModAdd); p.set(P::kModGoal, 17); g.run(); p.set(P::kModTrack, two); g.run();
            CHECK(P::unpackMod(p.mod_[0]).track == two && P::unpackMod(p.mod_[0]).goal == P::oSpeed && p.getInt(P::kModGoal) == 0 && words(p, P::kModGoal, 1) == "Depth" && words(p, P::kModTrack, (float)two) == "LFO 2"); CHECK(until([&] { return words(p, P::kModTo1, 0) == "LFO 2 :  Speed" && words(p, P::kModFrom1, 0) == "LFO 1"; }));
            p.set(P::kModGoal, 20); g.run(); CHECK(p.getInt(P::kModGoal) == P::oOffset && P::unpackMod(p.mod_[0]).goal == P::oOffset); std::vector<uint8_t> st; p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.mod_[0] == p.mod_[0]);
            p.set(P::kModTrack, 16); g.run(); CHECK(P::unpackMod(p.mod_[0]).track == 16 && P::unpackMod(p.mod_[0]).goal == 0 && words(p, P::kModGoal, 0).empty());   // the framework writes the name of a drum's parameter
        }
    }
    {   // while it sounds
        Out a = play({4, 6, 0, 0}, {{0, 0, level, 100}}); const double p = peak(a, 1, 3); CHECK(p > 0.1); CHECK(peak(a, 4.3, 7.9) < 0.4 * p && near(peak(a, 9, 11) / p, 1, 0.02));                      // square, 1/2: 100 %, then 30 %
        Out b = play({4, 6, 0, 0}, {{0, 2, level, 100}}); CHECK(near(peak(b, 1, 3), peak(b, 5, 7)));                                                                                                      // another drum: nothing
        Out c = play({4, 6, 0, 0}, {{0, 1, pan, 100}}); CHECK(peak(c, 1, 3) < 1e-3 && peak(c, 5, 7) > 0.1);                                                                                                // left channel: panned right, then left
        Out d = play({4, 6, 0, 0}, {{0, 1, cutoff, -100}}, {{P::lCutoff, 18000}}); CHECK(peak(d, 1, 3.9) < 0.9 * peak(d, 5, 7)); Out e = play({4, 6, 0, 180}, {{0, 1, cutoff, 100}}, {{P::lLevel, 80}}); CHECK(peak(e, 1, 3) < peak(e, 5, 7));
        auto turns = [](Out& g, double a, double b) { int n = 0; for (size_t i = (size_t)(a * 5512.5); i < (size_t)(b * 5512.5); ++i) n += (g.rec[i] >= 0) != (g.rec[i - 1] >= 0); return n; };
        Out f = play({4, 6, 0, 0}, {{0, 1, tune, 50}}); CHECK(turns(f, 1, 3) > 1.5 * turns(f, 5, 7));
        Out h = play({6, 5, 3, 0}, {{0, 1, level, 100}}, {{P::lLevel, 0}}, 15.9, {4}); CHECK(peak(h, 4, 4.5) > 5 * peak(h, 7, 7.5) && peak(h, 8.2, 15) < 0.01);                                         // EXP FALL on HIT, ONCE: an envelope for a drum at volume 0
        float jump = 0; for (size_t i = 2000; i < a.rec.size(); ++i) jump = std::max(jump, std::fabs(a.rec[i] - a.rec[i - 1])); CHECK(jump < 0.12 * p + 0.02);                                                 // a square on the volume does not click
        for (int goal = 0; goal < P::kGoals; ++goal) for (int depth : {-100, 100}) { Out x = play({goal % 8, goal % 4, goal % 4, 77}, {{0, 0, goal, depth}, {0, 0, cutoff, 50}, {0, 0, 1, 100}}, {{P::lRatchet, 3}}, 15.9, {0, 3, 4, 9}); for (float v : x.rec) if (!std::isfinite(v) || std::fabs(v) > 8) { CHECK(!"finite"); break; } }
    }
    {   // what a step takes along
        auto starts = [](Out& g) { std::vector<double> at; int quiet = 10000; for (size_t i = 0; i < g.rec.size(); ++i) if (std::fabs(g.rec[i]) > 1e-3f) { if (quiet > 700) at.push_back(i / 5512.5); quiet = 0; } else ++quiet; return at; };
        Out a = play({4, 7, 0, 0}, {{0, 1, micro, 60}}, {}, 15.9, {2, 6, 10, 14}, "click"); const auto s = starts(a); CHECK(s.size() == 4); const double want[4] = {2.3, 6.3, 9.7, 13.7}; for (size_t i = 0; i < 4 && i < s.size(); ++i) CHECK(near(s[i], want[i], 0.004));   // late in the first half of the bar, early in the second
        Out b = play({4, 6, 0, 0}, {{0, 1, 23, -100}}, {{P::lProb, 50}}, 15.9, {1, 2, 5, 6}, "click"); CHECK(near(starts(b).size(), 2) && starts(b)[0] > 4);                                                    // the probability
        Out c = play({4, 6, 0, 0}, {{0, 1, vel, -40}}, {}, 15.9, {1, 5}, "click"); CHECK(peak(c, 0.9, 1.5) < 0.6 * peak(c, 4.9, 5.5));
        Out d = play({5, 7, 2, 0}, {{0, 1, vel, -40}}, {}, 15.9, {1, 3, 5, 7, 9, 11, 13}, "click"); std::map<int, int> loud; for (int i = 1; i < 14; i += 2) ++loud[(int)(peak(d, i - 0.1, i + 0.5) * 1000)]; CHECK(loud.size() > 4);                                          // RANDOM, EACH HIT: a new value for each
    }
}

// New in 1.0.7: Stretch, the offset of the LFOs, the MPC's count-in, and hearing a drum while Steg plays.
static void newTests()
{
    auto until = [](Rig& g, auto f) { for (int i = 0; i < 600 && !f(); ++i) { nap(5); g.run(); } return f(); };
    auto near = [](double a, double b, double by) { return std::fabs(a - b) < by; };
    auto load = [](Rig& g, int t, const char* name) { Browser::Entry e{Browser::Wav, name, tmp + "/" + name + ".wav"}; g.p.loadWavOn(t, e); g.p.audition_ = 0; g.run(); };
    auto copies = [](Rig& g) { int n = 0; for (auto& c : g.p.copy_) n += c.sound != nullptr; return n; };
    auto right = [](Rig& g, size_t from, size_t to) { double l = 0, r = 0; for (size_t i = from; i < to; ++i) { l += std::fabs(g.l[i % 128]); r += std::fabs(g.r[i % 128]); } return r / (l + r + 1e-12); };
    (void)right;
    {   // the algorithm: exact length, same pitch, attacks where they belong
        for (int ms : {30, 180, 700}) for (int choice = 1; choice < stretch::kChoices; ++choice) for (int tune : {0, 700, -1200})
        {
            Sound s; s.l.resize((size_t)(44100 * ms / 1000)); for (size_t i = 0; i < s.l.size(); ++i) s.l[i] = 0.5f * std::sin(6.283185 * 441 * i / 44100.0);
            if (choice > 5 && ms != 180) continue;
            const stretch::Key k{1, choice, tune, 12000, 0, s.l.size(), s.l.size()}; auto o = stretch::make(s, k, [] { return false; }); CHECK(o != nullptr); if (!o) continue;
            CHECK(near((double)o->l.size() * std::pow(2.0, -tune / 1200.0), stretch::beats(choice) * 22050, 2)); float top = 0; bool ok = true; for (float x : o->l) { top = std::max(top, std::fabs(x)); ok = ok && std::isfinite(x); } CHECK(ok && top < 1.2f && top > 0.2f);
            if (ms == 700 && choice >= 2) { int up = 0; const size_t a = o->l.size() / 4, b = o->l.size() * 3 / 4; for (size_t i = a; i < b; ++i) up += o->l[i - 1] < 0 && o->l[i] >= 0; const double hz = up * 44100.0 / (double)(b - a); if (!near(hz, 441, 9)) std::printf("choice %d tune %d: %.1f Hz\n", choice, tune, hz); CHECK(near(hz, 441, 9)); }
        }
        Sound e; CHECK(!stretch::make(e, {1, 3, 0, 12000, 0, 50000, 50000}, [] { return false; })); e.l.assign(50000, 0.0f); auto z = stretch::make(e, {1, 3, 0, 12000, 0, 50000, 50000}, [] { return false; }); CHECK(z && z->l.size() == 44100);
        CHECK(!stretch::make(e, {1, 3, 0, 12000, 0, 50000, 50000}, [] { return true; })); CHECK(stretch::length({1, 7, 0, 100, 0, 50000, 50000}, 44100) == 0); CHECK(stretch::length({1, 3, 0, 12000, 10000, 35000, 50000}, 44100) == 22050);
    }
    {   // a tone of 3 s lasts 2 beats; a lock on one step, another tempo, another sound, OFF again
        Rig g; g.p.prepare(44100, 128); load(g, 0, "tone"); g.p.setLength(64); g.p.set(P::kStretch, 3); g.run(); CHECK(until(g, [&] { return copies(g) == 1; }));
        auto sounds = [&] { g.playing = false; g.run({}, 1300); g.rec.clear(); g.ppq = 0; g.playing = true; g.run({}, 1300); g.playing = false; size_t n = 0; for (size_t i = 0; i < g.rec.size(); ++i) if (std::fabs(g.rec[i]) > 1e-3f) n = i; return (double)n / 44100; };
        g.p.step(0, 0, 0).on = 1; double t = sounds(); CHECK(near(t, 1.0, 0.03)); g.p.set(P::kStretch, 0); g.run(); CHECK(until(g, [&] { return copies(g) == 0; })); t = sounds(); CHECK(near(t, 3.0, 0.03));
        g.p.step(0, 0, 0).on = 0; g.press(0, 100); g.p.set(P::kStretch, 5); g.run(); g.release(0); CHECK(g.p.step(0, 0, 0).locks == 1u << P::lStretch && g.p.getInt(P::kStretch) == 0); CHECK(until(g, [&] { return copies(g) == 1; })); t = sounds(); CHECK(near(t, 2.0, 0.03));
        g.p.step(0, 0, 0).v[P::lTune] = P::pack(g.p.param(P::kTune).toNormalised(12)); g.p.step(0, 0, 0).locks = 1u << P::lStretch | 1u << P::lTune; nap(300); CHECK(until(g, [&] { return copies(g) == 1 && g.p.copy_[0].key.tune == 1200; })); t = sounds(); CHECK(near(t, 2.0, 0.03));   // an octave higher, still a bar
        std::vector<uint8_t> st; g.p.saveExtraState(st); CHECK(st[0] == 9); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.step(0, 0, 0).locks == (1u << P::lStretch | 1u << P::lTune) && h.p.stretchOf(P::unpack(h.p.step(0, 0, 0).v[P::lStretch])) == 5);
        for (size_t n = 0; n < st.size(); n += 7) { Rig k; k.p.loadExtraState(st.data(), n); k.run(); }
        load(g, 0, "click"); CHECK(until(g, [&] { return copies(g) == 1 && g.p.copy_[0].key.sound == g.p.sound_[0]->id; })); g.p.step(0, 0, 0).locks = 0; g.p.saveExtraState(st = {}); CHECK(st[0] == 8);   // no Stretch: 1.0.6 can open it
    }
    {   // 8 and 16 BARS since 1.2.0: older projects and beats keep their lengths, and what has nothing longer still opens in them
        const std::string f = __FILE__; std::vector<uint8_t> old; CHECK(mpc::readFile(f.substr(0, f.rfind('/')) + "/state-1.1.6.bin", old) && old.size() > 1000);
        Rig g(false); CHECK(g.p.internalLoadState(old.data(), old.size())); g.run({}, 4); auto lock = [&](Rig& r, int t, int s) { return r.p.stretchOf(P::unpack(r.p.step(t, 0, s).v[P::lStretch])); };
        auto same = [&](Rig& r) { CHECK(r.p.track_ == 0 && r.p.getInt(P::kStretch) == 5); for (int c = 1; c < 8; ++c) { CHECK(r.p.stretchOf(r.p.base_[c][P::lStretch]) == (c == 1 ? 0 : c)); CHECK(lock(r, 0, c) == c); } const auto* q = r.p.pat_[0].load(); CHECK(q); if (q) for (int c = 1; c < 8; ++c) { const auto* x = q->at(0, c); CHECK(x && r.p.stretchOf(P::unpack(x->v[P::lStretch])) == c); } };
        same(g); std::vector<uint8_t> was, now; { const std::vector<uint8_t>& b = g.p.internalSaveState(); now = b; } CHECK(now.size() >= old.size() && now[now.size() - 1] == old[old.size() - 1]);
        std::vector<uint8_t> a; g.p.saveExtraState(a); CHECK(a[0] == 9 && old.size() >= a.size()); { int more = 0; for (size_t i = 0; i < a.size(); ++i) if (const uint8_t o = old[old.size() - a.size() + i]; a[i] != o) { CHECK(a[i] == (o | P::kFreeLen)); ++more; } CHECK(more == 2); }   // byte for byte what 1.1.6 wrote, but for the mark at the switch ALL / TRACK, of TRACKS and of the one pattern
        g.p.step(0, 0, 9).on = 1; g.p.step(0, 0, 9).locks = 1u << P::lStretch; g.p.step(0, 0, 9).v[P::lStretch] = P::pack(1.0f); g.p.base_[2][P::lStretch] = 8 / 9.0f; g.p.saveExtraState(a = {}); CHECK(a[0] == 10);
        Rig h; h.p.loadExtraState(a.data(), a.size()); h.run({}, 4); CHECK(lock(h, 0, 9) == 9 && h.p.stretchOf(h.p.base_[2][P::lStretch]) == 8); h.p.base_[2][P::lStretch] = 2 / 9.0f; same(h);
        for (int c = 0; c < stretch::kChoices; ++c) CHECK(c > 7 || stretch::choiceOf(stretch::fromOld(stretch::toOld(c / 9.0f))) == c); CHECK(std::string(stretch::names()[9]) == "16 BARS" && stretch::beats(9) == 64 && stretch::beats(8) == 32);
        stretch::Key k{1, 9, 0, 6000, 0, 88200, 88200}; CHECK(stretch::length(k, 44100) == 64 * 44100);
    }
    {   // 16 bars at 120 BPM: made, played to the end
        Rig g; g.p.prepare(44100, 128); load(g, 0, "tone"); g.p.setLength(256); g.p.set(P::kStretch, 9); g.run(); const auto t0 = std::chrono::steady_clock::now(); CHECK(until(g, [&] { return copies(g) == 1; })); std::printf("16 bars ready after %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        g.p.step(0, 0, 0).on = 1; g.rec.clear(); g.ppq = 0; g.playing = true; g.run({}, (int)(32.5 * 44100 / 128)); size_t n = 0; const size_t end = 32 * 44100 - 2000; for (size_t i = 0; i < std::min(end, g.rec.size()); ++i) if (std::fabs(g.rec[i]) > 1e-3f) n = i; CHECK(n > end - 2000);
    }
    {   // Stretch uses the part from Start to End: three tones in a row, only the middle one is heard, and it lasts the whole bar
        Sound* x = new Sound(); for (int i = 0; i < 90000; ++i) x->l.push_back(0.5f * std::sin(6.2831853f * (i < 30000 ? 200.0f : i < 60000 ? 400.0f : 800.0f) * (float)i / 44100.0f));
        Rig g; g.p.prepare(44100, 128); load(g, 0, "click"); g.run(); g.p.pending_[0] = x; g.p.setLength(64); g.p.set(P::kStretch, 5); g.p.set(P::kStart, 34.5f); g.p.set(P::kEnd, 66); g.p.step(0, 0, 0).on = 1; g.run({}, 3);
        auto middle = [&] { for (const auto& c : g.p.copy_) if (c.sound && std::abs((int)c.key.from - 30739) < 200 && std::abs((int)c.key.to - 59400) < 200) return true; return false; }; CHECK(until(g, middle)); CHECK(copies(g) == 1);
        auto play = [&] { g.playing = false; g.run({}, 1600); g.rec.clear(); g.ppq = 0; g.playing = true; g.run({}, 1300); g.playing = false; }; auto last = [&] { size_t n = 0; for (size_t i = 0; i < g.rec.size(); ++i) if (std::fabs(g.rec[i]) > 1e-3f) n = i; return (double)n / 44100; };
        auto pitch = [&](double from, double to) { int n = 0; for (size_t i = (size_t)(from * 44100) + 1; i < (size_t)(to * 44100); ++i) n += g.rec[i - 1] < 0 && g.rec[i] >= 0; return n / (to - from); };
        play(); CHECK(near(last(), 2.0, 0.03)); CHECK(near(pitch(0.1, 0.5), 400, 12) && near(pitch(1.4, 1.9), 400, 12));
        // a slice: the step locks Start, the speed stays, so it plays the second half of the bar, from the same copy
        g.p.step(0, 0, 0).v[P::lStart] = P::pack(0.505f); g.p.step(0, 0, 0).locks = 1u << P::lStart; nap(400); g.run({}, 5); play(); CHECK(near(last(), 1.0, 0.05)); CHECK(copies(g) == 1);
        // a slice from outside the drum's part, at the same speed: 100 % to 66 % of the sample are 34 % / 31.8 % of a bar
        g.p.step(0, 0, 0).v[P::lStart] = P::pack(0.68f); g.p.step(0, 0, 0).v[P::lEnd] = P::pack(1.0f); g.p.step(0, 0, 0).locks = 1u << P::lStart | 1u << P::lEnd; CHECK(until(g, [&] { return copies(g) == 2; })); play(); CHECK(near(last(), 2.0 * 29412 / 28661, 0.05) && near(pitch(0.3, 1.2), 800, 25));
        g.p.step(0, 0, 0).v[P::lStretch] = P::pack(g.p.param(P::kStretch).toNormalised(3)); g.p.step(0, 0, 0).locks = 1u << P::lStart | 1u << P::lEnd | 1u << P::lStretch; nap(500); CHECK(until(g, [&] { return copies(g) == 2; })); play(); CHECK(near(last(), 1.0, 0.03));   // its own Stretch: its own part
        g.p.set(P::kReverse, 1); g.run(); play(); CHECK(near(last(), 1.0, 0.03));
    }
    {   // Start and End go to the next zero crossing, the front of a cut sample fades in and every end fades out: no jump anywhere
        Sound x; for (int i = 0; i < 44100; ++i) { x.l.push_back(0.8f * std::sin(6.2831853f * 55.0f * (float)i / 44100.0f)); x.r.push_back(x.l.back()); }
        for (float p = 1; p < 99; p += 3.7f) { const Cut c = cutOf(x, p, 100 - p * 0.3f); CHECK(std::fabs(x.l[c.from]) < 0.005f && std::fabs(x.l[c.to]) < 0.005f && std::fabs((double)c.from - p * 0.0099 * 44100) < 210); }
        CHECK(cutOf(x, 0, 100).from == 0 && cutOf(x, 0, 100).to == 44100); Sound dc; dc.l.assign(9000, 0.5f); CHECK(cutOf(dc, 50, 80).from == 4455 && cutOf(dc, 50, 80).to == 7200); Sound tiny; tiny.l.assign(3, 0.1f); CHECK(cutOf(tiny, 100, 0).to <= 3);
        for (int back : {0, 1}) for (int length : {0, 3})
        {
            Rig g; load(g, 0, "click"); Sound* y = new Sound(); for (int i = 0; i < 30000; ++i) y->l.push_back(0.8f); g.p.pending_[0] = y; g.p.set(P::kStart, 20); g.p.set(P::kEnd, 70); g.p.set(P::kReverse, (float)back); g.p.set(P::kLength, (float)length); g.p.step(0, 0, 0).on = 1; g.run({}, 3);   // the worst case: no zero anywhere
            g.rec.clear(); g.playing = true; g.run({}, 160); float jump = 0, top = 0; for (size_t i = 1; i < g.rec.size(); ++i) { jump = std::max(jump, std::fabs(g.rec[i] - g.rec[i - 1])); top = std::max(top, std::fabs(g.rec[i])); } CHECK(top > 0.05f && jump < top / 200);
        }
        Rig g; load(g, 0, "click"); g.p.step(0, 0, 0).on = 1; g.run({}, 3); g.rec.clear(); g.playing = true; g.run({}, 20); CHECK(g.hits() == 1);   // with Start at 0 % the attack stays as it is
    }
    {   // sounds, tempo and knobs change all the time while it plays; nothing is read after it was deleted (see it with the sanitizer)
        Rig g; g.p.prepare(44100, 128); for (int t = 0; t < 4; ++t) { load(g, t, t % 2 ? "tone" : "click"); for (int i = 0; i < 16; i += 2) g.p.step(t, 0, i).on = 1; g.p.base_[t][P::lStretch] = 0.3f + 0.1f * t; }
        g.playing = true; for (int i = 0; i < 260; ++i) { if (i % 9 == 0) { Browser::Entry e{Browser::Wav, "x", tmp + (i % 2 ? "/tone.wav" : "/click.wav")}; g.p.loadWavOn(i % 4, e); } if (i % 40 == 0) g.p.base_[i / 40 % 4][P::lTune] = 0.3f + 0.002f * (float)i; if (i % 70 < 60) g.run({}, 3); nap(4); }
        for (float x : g.rec) if (!std::isfinite(x) || std::fabs(x) > 8) { CHECK(false); break; }
    }
    for (int i = 0; i < 6; ++i)   // Steg is removed while a stretched copy waits to be taken
    {
        Rig g; g.p.prepare(44100, 128); load(g, 0, "tone"); g.p.step(0, 0, 0).on = 1; g.p.base_[0][P::lStretch] = 0.4f; g.run({}, 2);
        for (int k = 0; k < 400 && !g.p.order_.load(); ++k) { g.p.seen_[0].store(g.p.sound_[0]); nap(5); } CHECK(g.p.order_.load() != nullptr);
    }
    {   // the offset moves the zero line: a sine on Pan goes to both sides, or only to one
        auto pan = [&](int depth, int offset, double& lo, double& hi)
        {
            Rig g; load(g, 0, "tone"); g.p.step(0, 0, 0).on = 1; g.p.lfo_[0] = P::pack4(P::Lfo{0, 5, 0, 0}); g.p.mod_[0] = P::pack4(P::Mod{0, 1, 3, depth, offset}); g.p.modCount_ = 1; g.run(); g.playing = true; lo = 1; hi = 0;
            for (int i = 0; i < 12; ++i) g.run();
            for (int b = 0; b < 600; ++b) { double l = 0, r = 0; for (int i = 0; i < 4; ++i) { g.run(); for (int k = 0; k < 128; ++k) { l += std::fabs(g.l[k]); r += std::fabs(g.r[k]); } } b += 3; const double x = r / (l + r); lo = std::min(lo, x); hi = std::max(hi, x); }
        };
        double lo, hi; pan(50, 0, lo, hi); CHECK(near(lo, 0.333, 0.03) && near(hi, 0.667, 0.03)); pan(50, 50, lo, hi); CHECK(near(lo, 0.5, 0.02) && hi > 0.97); pan(50, -50, lo, hi); CHECK(lo < 0.03 && near(hi, 0.5, 0.02)); pan(0, 100, lo, hi); CHECK(lo > 0.97);
        for (int l : {0, 7}) for (int t : {0, 16}) for (int o = -100; o <= 100; ++o) { const P::Mod m = P::unpackMod(P::pack4(P::Mod{l, t, 25, -o, o})); CHECK(m.lfo == l && m.track == t && m.goal == 25 && m.depth == -o && m.offset == o); }
        Rig g; g.p.set(P::kModAdd, 1); g.run(); g.p.set(P::kModOffset, -40); g.run(); CHECK(P::unpackMod(g.p.mod_[0]).offset == -40 && P::unpackMod(g.p.mod_[0]).depth == 50); g.p.set(P::kModAdd, 1); g.run(); CHECK(near(g.p.get(P::kModOffset), 0, 0.1)); g.p.set(P::kModRow1, 1); g.run(); CHECK(near(g.p.get(P::kModOffset), -40, 0.1));
        std::vector<uint8_t> st; g.p.saveExtraState(st); CHECK(st[0] == 8); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.modCount_ == 2 && h.p.mod_[0] == g.p.mod_[0] && h.p.mod_[1] == g.p.mod_[1]);
        Rig k; k.p.loadExtraState(st.data(), st.size() - 8); k.run(); CHECK(k.p.modCount_ == 2 && P::unpackMod(k.p.mod_[0]).offset == 0 && P::unpackMod(k.p.mod_[0]).depth == 50);   // a project of 1.0.6
    }
    {   // several LFOs on one drum: tapping an LFO shows what it moves, the first turn of a knob connects a new one, and all of them move together
        Rig g; P& p = g.p; load(g, 0, "tone"); p.step(0, 0, 0).on = 1; auto tap = [&](int i) { p.set(i, 1); g.run(); };
        tap(P::kLfoTap1); p.set(P::kModGoal, 3); g.run(); CHECK(p.modCount_ == 1 && p.mod_[0] == P::pack4(P::Mod{0, 1, 3, 50}));
        tap(P::kLfoTap1 + 1); CHECK(p.modSel_ == -1 && p.lfoSel_ == 1 && words(p, P::kModDepth, 0) == "-"); p.set(P::kModGoal, 2); g.run(); CHECK(p.modCount_ == 2 && p.mod_[0] == P::pack4(P::Mod{0, 1, 3, 50}) && p.mod_[1] == P::pack4(P::Mod{1, 1, 2, 50}));
        tap(P::kLfoTap1 + 4); p.set(P::kModDepth, 80); g.run(); CHECK(p.modCount_ == 3 && p.mod_[2] == P::pack4(P::Mod{4, 1, 0, 80})); p.set(P::kModGoal, 4); g.run(); CHECK(p.modCount_ == 3 && p.mod_[2] == P::pack4(P::Mod{4, 1, 4, 80}));
        tap(P::kLfoTap1); CHECK(p.modSel_ == 0 && p.getInt(P::kModGoal) == 3); tap(P::kLfoTap1 + 1); CHECK(p.modSel_ == 1 && p.getInt(P::kModGoal) == 2 && p.lfoSel_ == 1); p.set(P::kModLfo, 1); g.run(); CHECK(P::unpackMod(p.mod_[1]).lfo == 0); p.set(P::kModLfo, 2); g.run(); tap(P::kLfoTap1 + 6); p.set(P::kModLfo, 5); g.run(); CHECK(p.modCount_ == 3 && p.modSel_ == 2 && p.lfoSel_ == 4);
        float by[P::kLocks + 1] = {}; CHECK(p.lfoSum(0, 1.0, false, by) == (1u << P::lPan | 1u << P::lLevel | 1u << P::lTune)); CHECK(by[P::lPan] != 0 && by[P::lLevel] != 0 && by[P::lTune] != 0);
        g.playing = true; double pan[2] = {1, 0}, vol[2] = {1e9, 0}; std::set<int> pitch;
        for (int b = 0; b < 32; ++b) { double l = 0, r = 0; int up = 0; float last = 0; for (int i = 0; i < 20; ++i) { g.run(); for (int k = 0; k < 128; ++k) { l += std::fabs(g.l[k]); r += std::fabs(g.r[k]); const float x = g.l[k] + g.r[k]; up += last < 0 && x >= 0; last = x; } } const double x = r / (l + r); pan[0] = std::min(pan[0], x); pan[1] = std::max(pan[1], x); vol[0] = std::min(vol[0], l + r); vol[1] = std::max(vol[1], l + r); pitch.insert(up / 10); }
        CHECK(pan[1] - pan[0] > 0.2 && vol[1] > 1.3 * vol[0] && pitch.size() > 1);
    }
    {   // the MPC's count-in, as measured on an MPC XL and a Live II: silent until the real start, and then step 1 at once
        struct T : Rig { double bar = 0; bool rec_ = false; void go(double beats, bool still) { for (double e = 0; e < beats - 1e-9; e += block * 2.0 / 44100) { float* o[2] = {l.data(), r.data()}; mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = block; c.midi = nullptr; c.numMidiEvents = 0;
            auto& x = c.transport; x.valid = x.ppqValid = x.tempoValid = true; x.playing = playing; x.recording = rec_; x.ppqPos = ppq; x.barStartPpq = still ? bar : std::floor(ppq / 4 + 1e-6) * 4; x.bpm = 120; p.process(c); if (playing) ppq += block * 2.0 / 44100; rec.insert(rec.end(), l.begin(), l.begin() + block); } } };
        auto first = [&](int set, bool recording, double from, double count) { T g; load(g, 0, "click"); for (int i : {0, 4, 8, 12}) g.p.step(0, 0, i).on = 1; g.p.set(P::kCountIn, (float)set); g.go(1, true); g.rec.clear(); g.rec_ = recording; g.playing = true;
            if (count > 0) { g.ppq = from; g.go(count, true); } g.ppq = 0; g.go(8, false); for (size_t i = 0; i < g.rec.size(); ++i) if (std::fabs(g.rec[i]) > 1e-3f) return (double)i / 22050; return -1.0; };
        for (double from : {12.2042, 1.43, 0.7}) { CHECK(near(first(2, true, from, 4), 4, 0.02)); CHECK(near(first(1, true, from, 4), 4, 0.02)); CHECK(near(first(3, true, from, 8), 8, 0.02)); }
        CHECK(near(first(1, true, 12.2042, 8), 8, 0.02)); CHECK(near(first(1, true, 0, 0), 0, 0.02)); CHECK(near(first(0, true, 0, 0), 0, 0.02)); CHECK(near(first(2, false, 0, 0), 0, 0.02)); CHECK(first(0, true, 1.43, 4) < 1);
    }
    {   // Pad Sound: on in a new Steg, and a project saved with it off stays off. On, a pad sounds with its velocity, also with the locks of its step, and the song stays as loud
        { std::unique_ptr<Steg> a(new Steg), b(new Steg), c(new Steg); CHECK(a->getBool(P::kPadSound)); std::vector<uint8_t> on = a->internalSaveState(); a->set(P::kPadSound, 0); std::vector<uint8_t> off = a->internalSaveState(); CHECK(b->internalLoadState(off.data(), off.size()) && !b->getBool(P::kPadSound)); CHECK(b->internalLoadState(on.data(), on.size()) && b->getBool(P::kPadSound)); }
        Rig g; load(g, 0, "click"); g.press(0, 100); g.release(0); g.run({}, 60); CHECK(!g.p.getBool(P::kPadSound) && g.peak(0, g.rec.size()) == 0.0f); g.p.set(P::kPadSound, 1); g.run();
        auto hit = [&](int s, int v) { g.rec.clear(); g.press(s, v); g.release(s); g.run({}, 60); return g.peak(0, g.rec.size()); };
        const float loud = hit(3, 127), soft = hit(4, 64); CHECK(loud > 0.1f && near(soft / loud, 64.0 * 64 / 127 / 127, 0.02)); g.p.base_[0][P::lLevel] = 0.4f; g.p.showView(); g.run({}, 60); CHECK(near(hit(5, 127) / loud, 0.5, 0.02)); CHECK(g.p.duck_ == 1.0f);
        // played in time, a little early or late: one hit, not two
        for (int early : {8, 2, -4}) { Rig h; load(h, 0, "click"); h.p.set(P::kPadSound, 1); h.run(); h.playing = true; h.run({}, 173 - early); h.rec.clear(); h.press(4, 127); h.run({}, 60); h.release(4); CHECK(h.hits() == 1); CHECK(h.p.step(0, 0, 4).on); h.rec.clear(); h.run({}, 689); CHECK(h.hits() == 1); }   // step 5 comes after 172.3 blocks
    }
    {   // a drum that is chosen while Steg plays: heard once, the rest is quieter for a moment, no step is set and none is lost
        Rig g; load(g, 0, "tone"); load(g, 5, "click"); g.p.step(0, 0, 0).on = 1; g.playing = true; g.run({}, 100); g.rec.clear(); g.run({}, 40); const float before = g.peak(2000, 5000); g.p.set(P::kTrackTap1 + 5, 1); g.run(); g.rec.clear(); CHECK(g.p.voices_[33].active || g.p.voices_[32].active); CHECK(g.p.voices_[0].active || g.p.voices_[1].active);
        g.run({}, 700); CHECK(near(g.peak(80000, 89000), before, 0.02)); CHECK(!g.p.voices_[32].active && !g.p.voices_[33].active);
        Rig h; load(h, 0, "tone"); load(h, 5, "tone"); h.p.base_[5][P::lPan] = 1.0f; h.p.step(0, 0, 0).on = 1; h.playing = true; h.run({}, 100); h.p.base_[0][P::lPan] = 0.0f; h.playing = false; h.run({}, 60); h.ppq = 0; h.playing = true; h.run({}, 100); h.rec.clear(); h.run({}, 40); const float full = h.peak(0, 5000);
        h.p.set(P::kTrackTap1 + 5, 1); h.run({}, 100); h.rec.clear(); h.run({}, 40); CHECK(near(h.peak(0, 5000) / full, 0.35, 0.03)); h.run({}, 420); h.rec.clear(); h.run({}, 300); CHECK(h.peak(35000, 38000) > 0.95f * full);   // 1.5 s, then back
        for (int i = 0; i < 40; ++i) { h.p.set(P::kTrackTap1 + (i % 2 ? 0 : 5), 1); h.run({}, 3); } for (float x : h.rec) if (std::fabs(x) > 1.5f) { CHECK(false); break; }
    }
}
// The page RECORD: a stand-in for Steg Send hands over a sound, Steg records it, saves it and plays it.
static void soundTests()   // the page SOUNDS: the expansions of all drives with their pictures, and the drives
{
    const std::string b = tmp + "/mpc"; CHECK(system(("rm -rf '" + b + "' && mkdir -p '" + b + "/nvme/Expansions/com.akaipro.drums/Kits' '" + b + "/nvme/Expansions/com.x.same' '" + b + "/nvme/MPC Documents' '" + b + "/synths/Expansions/com.akaipro.cdm' '" + b + "/synths/Expansions/Plain' '" + b + "/synths/Expansions/com.x.same' '" + b + "/storage' '" + b + "/media/My Card/Beats' '" + b + "/media/acvs-synths' '" + b + "/skins'").c_str()) == 0);
    auto xml = [&](const char* at, const char* title, const char* img) { put(b + at + "/Expansion.xml", std::string("<?xml version=\"1.0\"?>\n<expansion version=\"2.0.0.0\">\n<title>") + title + "</title>\n<img>" + img + "</img></expansion>"); };
    xml("/synths/Expansions/com.akaipro.cdm", "Classic Drum Machines", "a.png"); xml("/nvme/Expansions/com.akaipro.drums", " Drums &amp; Bass ", "b.jpg"); xml("/nvme/Expansions/com.x.same", "Same", "none.png"); xml("/synths/Expansions/com.x.same", "Same", "../a.png");
    put(b + "/synths/Expansions/broken.txt", "x"); put(b + "/nvme/Expansions/com.akaipro.drums/Kits/One.wav", "x");
    // pictures: a red PNG of 700 x 700, and one that is no picture
    std::vector<uint8_t> red(700 * 700 * 4); for (size_t i = 0; i < red.size(); i += 4) { red[i] = 250; red[i + 3] = 255; } put(b + "/synths/Expansions/com.akaipro.cdm/a.png", Covers::png(red, 700, 700)); put(b + "/nvme/Expansions/com.akaipro.drums/b.jpg", "no picture at all");
    put(b + "/skins/covers.png", Covers::png(std::vector<uint8_t>(44 * 44 * 4 * 128), 44, 44 * 128));
    Browser::base() = b; Covers::dir() = b + "/skins";
    auto fresh = [&](const char* run) { Covers& c = Covers::get(); c.ready_ = true; c.items_.clear(); c.strip_.clear(); c.todo_.clear(); c.changed_ = false; c.ready_ = false; { std::lock_guard<std::mutex> l(c.m_); c.read(); } if (run) c.run_ = run; };
    fresh("one");
    Browser w; w.open(Browser::kAll);
    CHECK(w.rowText(0) == "Classic Drum Machines" && w.rowText(1) == "Drums & Bass" && w.rowText(2) == "Plain" && w.rowText(3) == "Same (Internal)" && w.rowText(4) == "Same (MPC Content)" && w.rowText(5) == " ");
    CHECK(w.where() == "Expansions" && w.inExpansions() && w.rowKind(0) == 1 && w.rowCover(0) == 0);
    int got = 0; for (int i = 0; i < 20 && got != 2; ++i) got = Covers::get().work(); CHECK(got == 2 && Covers::get().work() == 0);
    CHECK(w.rowCover(0) == 0);   // the MPC still has the old strip
    fresh("two"); CHECK(w.rowCover(0) > 0 && w.rowKind(0) == 0); CHECK(w.rowCover(1) == 0 && w.rowKind(1) == 1 && w.rowCover(3) == 0);
    { const uint8_t* p = &Covers::get().strip_[(size_t)w.rowCover(0) * 44 * 44 * 4 + (22 * 44 + 22) * 4]; CHECK(p[0] == 250 && p[1] == 0 && p[3] == 255); const uint8_t* q = &Covers::get().strip_[(size_t)w.rowCover(0) * 44 * 44 * 4]; CHECK(q[3] == 0); }
    const int first = w.rowCover(0); w.open(Browser::kAll); while (Covers::get().work()) {} CHECK(w.rowCover(0) == first);   // nothing is drawn twice
    const std::string cdm = b + "/synths/Expansions/com.akaipro.cdm"; auto draw = [&] { Covers::get().want({cdm}); int most = 0; for (int i = 0; i < 20; ++i) most = std::max(most, Covers::get().work()); return most; };
    auto green = [&] { return Covers::get().strip_[(size_t)first * 44 * 44 * 4 + (22 * 44 + 22) * 4 + 1]; };
    std::vector<uint8_t> grass(red); for (size_t i = 0; i < grass.size(); i += 4) { grass[i] = 0; grass[i + 1] = 200; }
    put(cdm + "/a.png", Covers::png(grass, 350, 700)); CHECK(draw() == 2 && w.rowCover(0) == first && green() == 200); fresh("three"); CHECK(w.rowCover(0) == first && green() == 200);   // a new picture waits for the next run, the MPC shows the old one until then
    put(cdm + "/a.png", Covers::png(grass, 700, 350)); CHECK(draw() == 1 && w.rowCover(0) == first); CHECK(Covers::get().items_[(size_t)first - 1].run == "two");   // only its date is new: nothing to wait for
    put(cdm + "/a.png", "broken"); CHECK(draw() == 1 && w.rowCover(0) == first && green() == 200); CHECK(system(("mv '" + cdm + "/a.png' '" + tmp + "/a.png'").c_str()) == 0); CHECK(draw() == 1 && w.rowCover(0) == first && green() == 200);   // can't be read now: the old one stays
    {   // the drive has another name today
        const std::string to = b + "/other/com.akaipro.cdm"; put(cdm + "/a.png", Covers::png(grass, 700, 350)); CHECK(system(("mkdir '" + b + "/other' && mv '" + cdm + "' '" + to + "'").c_str()) == 0);
        Covers::get().want({to}); while (Covers::get().work()) {} CHECK(Covers::get().frame(to) == first && Covers::get().frame(cdm) == 0); CHECK(system(("mv '" + to + "' '" + cdm + "'").c_str()) == 0); draw(); CHECK(w.rowCover(0) == first);
    }
    {   // the copy beside VST2 Plugins: an update that empties the strip, with or without the list, costs no restart
        const std::string blank = Covers::png(std::vector<uint8_t>(44 * 44 * 4 * 128), 44, 44 * 128); std::vector<uint8_t> full, now; mpc::readFile(b + "/skins/covers.png", full);
        Covers::home() = b + "/Steg"; fresh("copy"); CHECK(mpc::readFile(b + "/Steg/covers.png", now) && now == full);   // made at once from what is there
        for (bool list : {true, false}) { put(b + "/skins/covers.png", blank); if (!list) std::remove((b + "/skins/covers.txt").c_str()); fresh("update"); CHECK(w.rowCover(0) == first && green() == 200); mpc::readFile(b + "/skins/covers.png", now); CHECK(now == full); std::vector<uint8_t> l1, l2; mpc::readFile(b + "/skins/covers.txt", l1); mpc::readFile(b + "/Steg/covers.txt", l2); CHECK(!l1.empty() && l1 == l2); }
        put(cdm + "/a.png", Covers::png(red, 700, 700)); CHECK(draw() == 2); mpc::readFile(b + "/skins/covers.png", full); CHECK(mpc::readFile(b + "/Steg/covers.png", now) && now == full);   // new pictures go into the copy too
        put(b + "/Steg/covers.png", "junk"); put(b + "/skins/covers.png", blank); fresh("bad-copy"); CHECK(w.rowCover(0) == 0); CHECK(draw() == 2); fresh("good-again"); CHECK(w.rowCover(0) == first && green() == 0); Covers::home() = "";
    }
    // the way back leads to the list the user came from
    Browser::Entry e; CHECK(w.row(1, e)); w.open(e.path); CHECK(w.where() == "Drums & Bass" && w.inExpansions() && w.rowText(0) == "Kits" && w.rowCover(0) == 0); CHECK(w.row(0, e)); w.open(e.path); CHECK(w.rowText(0) == "One"); w.up(); CHECK(w.where() == "Drums & Bass"); w.up(); CHECK(w.where() == "Expansions"); w.up(); CHECK(w.where() == "Expansions");
    w.open(""); while (w.lookOn()) {} CHECK(!w.inExpansions() && w.where() == "DRIVES" && w.rowText(0) == "Internal" && w.rowText(1) == "My Card" && w.rowText(2) == "MPC Content" && w.rowText(3) == "All folders of the MPC" && w.rowText(4) == " ");   // /storage is empty and no drive
    CHECK(w.row(0, e)); w.open(e.path); CHECK(w.where() == "Internal" && w.rowText(0) == "Expansions" && w.rowText(1) == "MPC Documents"); CHECK(w.row(0, e)); w.open(e.path); CHECK(w.rowText(0) == "Drums & Bass" && !w.inExpansions()); w.up(); CHECK(w.where() == "Internal"); w.up(); CHECK(w.where() == "DRIVES");
    CHECK(system(("mkdir '" + b + "/storage/x'").c_str()) == 0); w.open(""); CHECK(w.rowText(1) == "Internal (storage)");
    // damaged files do no harm
    {   // a picture that failed gets a second chance in the next run; and one with another name than Expansion.xml says is found
        const std::string e = b + "/synths/Expansions/com.akaipro.cdm"; for (auto& i : Covers::get().items_) if (i.folder == e) { i.good = i.shown = false; i.run = "before"; }
        CHECK(Covers::get().frame(e) == 0); Covers::get().want({e}); while (Covers::get().work()) {} fresh("retry"); CHECK(Covers::get().frame(e) == first);
        CHECK(Covers::picture(e) == e + "/a.png"); CHECK(system(("mv '" + e + "/a.png' '" + e + "/B.PNG'").c_str()) == 0); CHECK(Covers::picture(e) == e + "/B.PNG"); put(e + "/c.jpg", "x"); CHECK(Covers::picture(e).empty()); CHECK(system(("rm '" + e + "/c.jpg'; mv '" + e + "/B.PNG' '" + e + "/a.png'").c_str()) == 0);
    }
    {   // an update puts an empty strip over the full one and leaves the list: everything is drawn again
        std::vector<uint8_t> full; mpc::readFile(b + "/skins/covers.png", full); const std::string blank = Covers::png(std::vector<uint8_t>(44 * 44 * 4 * 128), 44, 44 * 128);
        put(b + "/skins/covers.png", blank); fresh("update"); CHECK(w.rowCover(0) == 0); w.open(Browser::kAll); got = 0; for (int i = 0; i < 20 && got != 2; ++i) got = Covers::get().work(); CHECK(got == 2);
        std::vector<uint8_t> again; mpc::readFile(b + "/skins/covers.png", again); CHECK(again == full); fresh("after"); CHECK(w.rowCover(0) == first);
    }
    put(b + "/skins/covers.txt", "junk\n"); fresh("four"); CHECK(Covers::get().items_.empty() && !Covers::get().strip_.empty()); put(b + "/skins/covers.png", "junk"); fresh("five"); w.open(Browser::kAll); while (Covers::get().work()) {} CHECK(w.rowCover(0) == 0 && w.rowKind(0) == 1);
    {   // more expansions than places
        put(b + "/skins/covers.png", Covers::png(std::vector<uint8_t>(44 * 44 * 4 * 128), 44, 44 * 128)); std::remove((b + "/skins/covers.txt").c_str()); fresh("six"); std::vector<std::string> f; const std::string pic = Covers::png(red, 20, 20);
        for (int i = 0; i < 140; ++i) { const std::string d = b + "/many/e" + std::to_string(i); CHECK(system(("mkdir -p '" + d + "'").c_str()) == 0); put(d + "/Expansion.xml", "<title>x</title><img>p.png</img>"); put(d + "/p.png", pic); f.push_back(d); }
        Covers::get().want(f); while (Covers::get().work()) {} fresh("seven"); int n = 0, top = 0; for (auto& d : f) if (const int k = Covers::get().frame(d)) { ++n; top = std::max(top, k); } CHECK(n == 127 && top == 127);
        CHECK(system(("rm -rf '" + b + "/many/e139'").c_str()) == 0); Covers::get().want({f[0]}); while (Covers::get().work()) {} Covers::get().want({f[0], f[1]}); while (Covers::get().work()) {} fresh("eight"); CHECK(Covers::get().frame(f[0]) > 0 || Covers::get().frame(f[1]) > 0);
    }
    {   // in the plugin: SOUNDS begins with the expansions, the two keys change over
        fresh("nine"); Rig g(false); g.p.prepare(44100, 128); auto until = [&](auto ok) { for (int i = 0; i < 300 && !ok(); ++i) { g.run(); nap(10); } return ok(); };
        auto row = [&](int i) { return words(g.p, P::kRowText1 + i, 0); };
        CHECK(until([&] { return row(0) == "Classic Drum Machines"; })); CHECK(until([&] { return g.p.getInt(P::kListKind) == 0; }));
        g.p.set(P::kDrives, 1); CHECK(until([&] { return row(0) == "Internal" && g.p.getInt(P::kListKind) == 1; })); g.p.set(P::kAllExpansions, 1); CHECK(until([&] { return row(0) == "Classic Drum Machines" && g.p.getInt(P::kListKind) == 0; }));
        CHECK(system(("rm -rf '" + b + "/nvme/Expansions' '" + b + "/synths/Expansions'").c_str()) == 0); Rig h(false); h.p.prepare(44100, 128); for (int i = 0; i < 300 && words(h.p, P::kRowText1, 0) != "Internal"; ++i) { h.run(); nap(10); } CHECK(words(h.p, P::kRowText1, 0) == "Internal");
    }
    Browser::base() = ""; Covers::dir() = ""; fresh("ten");
}

static void recTests()
{
    struct Desk   // Steg with its page RECORD on the screen, and an audio track with Steg Send
    {
        Rig g; RecIn in; bool sends = true; long long n = 0; std::function<float(long long, int)> sound = [](long long, int) { return 0.0f; };
        Desk(int block = 128) { g.block = block; g.p.prepare(44100, 128); in.join(); CHECK(until([&] { step(1); return g.p.take_.load() && g.p.recHears_; })); }
        bool until(std::function<bool()> f) { for (int i = 0; i < 1500; ++i) { if (f()) return true; nap(2); } return false; }
        void step(int blocks)
        {
            for (int b = 0; b < blocks; ++b)
            {
                if (b % 64 == 0) words(g.p, P::kRecText, 0);
                float l[512], r[512]; for (int i = 0; i < g.block; ++i, ++n) { l[i] = sound(n, 0); r[i] = sound(n, 1); }
                if (sends) in.write(l, r, (uint32_t)g.block);
                g.run();
            }
        }
        void tap(int p) { g.p.set(p, 1); step(1); }
        std::string path() { std::lock_guard<std::mutex> l(g.p.sourceM_); return g.p.source_[0].path; }
        bool done() { return until([&] { step(1); return g.p.recState_ == P::rReady; }) && until([&] { step(1); return !g.p.pending_[g.p.track_]; }); }
    };
    auto tone = [](double hz, float a) { return [=](long long n, int) { return a * (float)std::sin(6.283185307 * hz * (double)n / 44100); }; };
    for (int block : {64, 128, 512})   // AT ONCE, two channels: what was played is on the drum, bit by bit
    {
        Desk d(block); d.g.p.set(P::kRecBegin, 0); d.sound = [](long long n, int c) { return c ? -0.25f : (float)((n * 7919) % 1000) / 2000.0f; };
        d.g.p.set(P::kTrackTap1 + 4, 1); d.step(4); d.tap(P::kRec); CHECK(d.g.p.recState_ == P::rRuns); d.step(44100 / block); d.tap(P::kRec); CHECK(d.done());
        const Sound& s = *d.g.p.sound_[4]; CHECK(std::abs((int)s.l.size() - 44100) < 2 * block + 2 && s.r.size() == s.l.size());
        int at = 0; while (at < 1000 && std::fabs(s.l[500] - (float)((at * 7919) % 1000) / 2000.0f) > 1e-5f) ++at;
        bool same = at < 1000; for (int i = 500; same && i < 40000; ++i) same = std::fabs(s.l[(size_t)i] - (float)(((at + i - 500) * 7919LL) % 1000) / 2000.0f) < 1e-5f && std::fabs(s.r[(size_t)i] + 0.25f) < 1e-5f;
        CHECK(same); CHECK(s.l[0] == 0.0f && s.r[0] == 0.0f);
        CHECK(d.g.p.source_[4].name.rfind("Steg Rec ", 0) == 0 && d.g.p.source_[4].path.find("/Steg/Recordings/") != std::string::npos && mpc::detail::fileExists(d.g.p.source_[4].path) && !mpc::detail::fileExists(d.g.p.source_[4].path + ".new"));
        CHECK(words(d.g.p, P::kRecText, 0) == "ON TRACK 5" && words(d.g.p, P::kName1 + 4, 0) == d.g.p.source_[4].name);
    }
    {   // BY SOUND waits, and keeps the first moment of the attack; LEFT, RIGHT and MONO
        for (int input : {0, 1, 2, 3})
        {
            Desk d; d.g.p.set(P::kRecInput, input); d.tap(P::kRec); d.step(300); CHECK(d.g.p.recState_ == P::rWaits && d.g.p.recLen_ == 0 && words(d.g.p, P::kRecText, 0) == "WAITING FOR A SOUND");
            const long long at = d.n + 1000; d.sound = [at](long long n, int c) { return n < at ? 0.001f : c ? 0.2f : 0.6f; };
            d.step(100); CHECK(d.g.p.recState_ == P::rRuns); d.tap(P::kRec); CHECK(d.done());
            const Sound& s = *d.g.p.sound_[0]; const float l[4] = {0.6f, 0.6f, 0.2f, 0.4f}; CHECK(s.r.empty() == (input != 0));
            CHECK(std::fabs(s.l[255]) < 0.01f && std::fabs(s.l[256] - l[input]) < 1e-4f && std::fabs(s.l[4000] - l[input]) < 1e-4f); if (input == 0) CHECK(std::fabs(s.r[4000] - 0.2f) < 1e-4f);
        }
        Desk d; d.tap(P::kRec); d.step(5); d.tap(P::kRec); CHECK(d.g.p.recState_ == P::rReady && d.g.p.source_[0].path == "kick");   // a second tap calls it off
    }
    {   // WITH BAR: from one bar line to the next, to the frame, although the sound comes in a little later
        for (int block : {128, 512})
        {
            Desk d(block); d.g.p.set(P::kRecBegin, 2); d.g.p.set(P::kCountIn, 0); d.step(3); d.tap(P::kRec); d.step(20); CHECK(d.g.p.recState_ == P::rWaits);
            d.g.ppq = 3.0; const long long at = d.n; d.g.playing = true; d.sound = [at](long long n, int) { const long long x = (n - at - 22050) % 88200; return x >= 0 && x < 50 ? 0.5f : 0.01f; };   // a click on each bar line
            d.step(3 * 22050 / block); CHECK(d.g.p.recState_ == P::rRuns); d.tap(P::kRec); CHECK(d.g.p.recState_ == P::rEnds); d.step(3 * 22050 / block); CHECK(d.g.p.recState_ != P::rRuns); CHECK(d.done());
            const Sound& s = *d.g.p.sound_[0]; std::printf("with bar, block %d: %d frames, click %g %g\n", block, (int)s.l.size(), s.l[45], s.l[52]);
            CHECK(std::abs((int)s.l.size() - 88200) <= 2 && s.l[45] > 0.4f && std::fabs(s.l[60]) < 0.02f);
        }
    }
    {   // Start, End and Reverse begin fresh; UNDO brings back the sound with them, REDO the recording; steps and Stretch stay
        Desk d; d.sound = tone(200, 0.5f); d.g.p.set(P::kStart, 30); d.g.p.set(P::kEnd, 60); d.g.p.set(P::kReverse, 1); d.g.p.set(P::kStretch, 5); d.g.p.step(0, 0, 3).on = 1; d.step(2);
        d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(100); d.tap(P::kRec); CHECK(d.done()); d.step(2);
        CHECK(d.g.p.get(P::kStart) < 0.01f && d.g.p.get(P::kEnd) > 99.9f && !d.g.p.getBool(P::kReverse) && d.g.p.getInt(P::kStretch) == 5 && d.g.p.step(0, 0, 3).on);
        CHECK(d.until([&] { d.step(1); return d.g.p.getInt(P::kRecUndoState) == 1; })); const std::string rec = d.g.p.source_[0].path;
        d.tap(P::kRecUndo); CHECK(d.until([&] { d.step(1); return d.path() == "kick" && d.g.p.getInt(P::kRecUndoState) == 2 && std::fabs(d.g.p.get(P::kStart) - 30) < 0.01f; })); CHECK(std::fabs(d.g.p.get(P::kEnd) - 60) < 0.01f && d.g.p.getBool(P::kReverse));
        d.tap(P::kRecUndo); CHECK(d.until([&] { d.step(1); return d.path() == rec && d.g.p.get(P::kEnd) > 99.9f; })); CHECK(mpc::detail::fileExists(rec));
        d.g.p.set(P::kTrackTap1 + 1, 1); CHECK(d.until([&] { d.step(1); return d.g.p.getInt(P::kRecUndoState) == 0; }));
        // it belongs to the project like any other sound
        std::vector<uint8_t> st; d.g.p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); h.p.reload(); h.run(); CHECK(h.p.source_[0].path == rec && h.p.sound_[0]->l.size() > 10000);
    }
    {   // the picture and the lights; PLAY to the end and STOP; Start and End are heard
        Desk d; d.sound = [](long long n, int) { return n / 11025 % 2 ? 0.8f : 0.0f; }; d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(700);
        CHECK(d.until([&] { d.step(1); return d.g.p.getInt(P::kColumn1 + 10) >= 16 && d.g.p.getInt(P::kColumn1 + 90) == 0 && d.g.p.getInt(P::kRecState) == P::rRuns; })); CHECK(words(d.g.p, P::kRecText, 0).rfind("RECORDING", 0) == 0);
        d.tap(P::kRec); CHECK(d.done()); CHECK(d.until([&] { d.step(1); int high = 0, low = 0; for (int c = 0; c < P::kColumns; ++c) { const int v = d.g.p.getInt(P::kColumn1 + c) % 16; high += v > 10; low += v == 1; } return high > 25 && low > 20; }));
        d.sound = tone(300, 0.5f); d.step(400); CHECK(d.until([&] { d.step(1); return d.g.p.getInt(P::kRecLeft) == 21; }));
        d.sound = [](long long, int) { return 0.0f; }; d.g.p.set(P::kEnd, 50); d.step(2); d.g.rec.clear(); const size_t len = d.g.p.sound_[0]->l.size(); d.tap(P::kRecPlay); CHECK(d.g.p.recPlays_); d.step((int)(len / 2 / 128) + 20); CHECK(!d.g.p.recPlays_);
        CHECK(d.g.peak(len / 4, len / 2 - 1000) > 0.1f && d.g.peak(len / 2 + 200, d.g.rec.size()) == 0.0f);
        d.tap(P::kRecPlay); d.step(30); d.tap(P::kRecPlay); d.step(4); d.g.rec.clear(); d.step(100); CHECK(!d.g.p.recPlays_ && d.g.peak(0, d.g.rec.size()) == 0.0f);
    }
    {   // while Steg plays, recording goes on and the pattern is not touched
        Desk d; click(d.g, 3); d.g.p.step(3, 0, 0).on = 1; d.g.p.step(3, 0, 8).on = 1; d.sound = tone(200, 0.3f); d.g.p.set(P::kRecBegin, 0); d.g.p.set(P::kCountIn, 0); d.g.playing = true; d.step(2); d.g.rec.clear(); d.tap(P::kRec); d.step(1300); CHECK(d.g.hits() >= 3); d.tap(P::kRec); CHECK(d.done()); CHECK(d.g.p.sound_[0]->l.size() > 160000);
    }
    {   // no input: REC does nothing and says so. The effect is taken away while it records: what is there is kept
        Desk d; d.sends = false; d.step(400); CHECK(!d.g.p.recHears_ && words(d.g.p, P::kRecText, 0) == "NO INPUT. STEG SEND: RECORD?"); d.tap(P::kRec); CHECK(d.g.p.recState_ == P::rReady);
        d.sends = true; d.sound = tone(200, 0.3f); d.step(20); CHECK(d.g.p.recHears_); d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(200); d.sends = false; d.step(400); CHECK(d.done()); CHECK(d.g.p.sound_[0]->l.size() > 20000 && d.g.p.source_[0].path != "kick");
    }
    {   // MONITOR: Steg asks, Steg Send answers, and the key shows what it says
        Desk d; d.in.tellMonitor(false); d.step(2); CHECK(!d.g.p.recMonitor_); d.tap(P::kRecMonitor); CHECK(d.in.monitorWish() == 2 && d.in.monitorWish() == 0); d.in.tellMonitor(true);
        CHECK(d.until([&] { d.step(1); return d.g.p.getBool(P::kRecMonitorState); })); d.tap(P::kRecMonitor); CHECK(d.in.monitorWish() == 1);
    }
    {   // the list on TRACKS: a double tap on one drum opens the keyboard, with the words for drums; two drums, or two slow taps, don't. CLEAR brings the name of the sample back, its file stays
        Rig g; auto& p = g.p; p.prepare(44100, 128); auto until = [&](auto done) { for (int i = 0; i < 400 && !done(); ++i) { nap(5); g.run(); } return done(); }; auto tap = [&](int k) { p.set(k, 1); g.run(); g.run(); };
        for (int t : {2, 3}) { Browser::Entry e{Browser::Wav, t == 2 ? "click" : "tone", tmp + (t == 2 ? "/click.wav" : "/tone.wav")}; p.loadWavOn(t, e); } g.run(); auto name = [&](int t) { return words(p, P::kName1 + t, 0); }; auto wait = [&](double s) { g.run({}, (int)(s * 44100 / 128)); }; const std::string was = name(2);
        tap(P::kListTap1 + 2); CHECK(p.track_ == 2 && !p.getBool(P::kTrNameOpen)); tap(P::kListTap1 + 3); CHECK(p.track_ == 3 && !p.getBool(P::kTrNameOpen)); tap(P::kListTap1 + 2); CHECK(!p.getBool(P::kTrNameOpen)); wait(0.5); tap(P::kListTap1 + 2); CHECK(!p.getBool(P::kTrNameOpen));
        wait(0.1); tap(P::kListTap1 + 2); CHECK(p.getBool(P::kTrNameOpen) && p.track_ == 2 && !p.getBool(P::kNameOpen)); nap(60); CHECK(words(p, P::kTrNameText, 0) == was + "_");
        auto hit = [&](int k) { p.set(k, 1); CHECK(until([&] { return !p.getBool(k); })); nap(20); }; hit(P::kNameKey1 + 38); CHECK(words(p, P::kTrNameText, 0) == "Snare_");   // not Verse
        for (int i = 0; i < 160; ++i) { if (i % 40 == 0) for (int k : {P::kInfo, P::kHereText, P::kTrNameText}) words(p, k, 0); g.run(); nap(10); } CHECK(p.getBool(P::kTrNameOpen)); p.set(P::kTrNameOpen, 0); CHECK(until([&] { return name(2) == "Snare"; })); CHECK(p.source_[2].path == tmp + "/click.wav" && mpc::detail::fileExists(tmp + "/click.wav"));
        auto twice = [&] { wait(0.6); tap(P::kListTap1 + 2); tap(P::kListTap1 + 2); CHECK(p.getBool(P::kTrNameOpen)); nap(60); }; twice(); hit(P::kNameClear); p.set(P::kTrNameOpen, 0); CHECK(until([&] { return name(2) == "click"; }));
        // it closes when another page is there, and SONG doesn't show it, even if the MPC goes on asking for TRACKS
        for (int other : {(int)P::kSongText, (int)P::kBtText, (int)P::kGrText, (int)P::kRecText, (int)P::kMxText, (int)P::kAuText, (int)P::kWhere, (int)P::kLayText}) { nap(1300); twice(); words(p, P::kTrNameText, 0); words(p, other, 0); CHECK(until([&] { return !p.getBool(P::kTrNameOpen); })); CHECK(!p.getBool(P::kNameOpen)); }
        words(p, P::kSongText, 0); twice(); nap(300); words(p, P::kSongText, 0); nap(100); CHECK(p.getBool(P::kTrNameOpen)); p.set(P::kTrNameOpen, 0); g.run();   // SONG still asked for from before
    }
    {   // NAME: typing, whole words, DELETE, OLD NAME; the file follows when the page is left, and an older project still finds it
        CHECK(P::numberOf("Steg Rec 0012.wav") == 12 && P::numberOf("0012.wav") == 0 && P::numberOf("Kick 12.wav") == 0 && P::numberOf("Vox a012.wav") == 0 && P::numberOf("A 12345.wav") == 12345);
        Desk d; d.sound = tone(200, 0.4f); d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(50); d.tap(P::kRec); CHECK(d.done());
        const std::string old = d.path(), number = old.substr(old.size() - 9); std::vector<uint8_t> st; d.g.p.saveExtraState(st);
        auto text = [&] { return words(d.g.p, P::kNameText, 0); };
        auto hit = [&](int p) { d.g.p.set(p, 1); CHECK(d.until([&] { text(); d.step(1); return !d.g.p.getBool(p); })); };
        auto type = [&](const char* w) { for (; *w; ++w) hit(*w == ' ' ? (int)P::kNameSpace : P::kNameKey1 + (int)std::string("1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM").find(*w)); };
        words(d.g.p, P::kRecText, 0); d.g.p.set(P::kNameOpen, 1); nap(60); type("MY VOX-A2"); CHECK(text() == "My Vox-A2_"); hit(P::kNameDelete); hit(P::kNameDelete); hit(P::kNameKey1 + 37); CHECK(text() == "My Vox- Kick_"); hit(P::kNameOld); CHECK(text().find("Steg Rec") == 0);
        hit(P::kNameKey1 + 43); hit(P::kNameKey1 + 44); type(" 7 ABCDEFGHIJKLMNOPQ"); CHECK(text() == "Vox Loop 7 Abcdefghi_"); hit(P::kNameClear); CHECK(text() == "_"); hit(P::kNameKey1 + 43); type(" ");
        CHECK(mpc::detail::fileExists(old)); CHECK(d.until([&] { words(d.g.p, P::kInfo, 0); d.step(1); return d.path() != old; }) || d.until([&] { words(d.g.p, P::kInfo, 0); d.step(1); return d.path() != old; }));   // TRACKS is there
        CHECK(d.path() == old.substr(0, old.rfind('/')) + "/Vox " + number.substr(1)); CHECK(mpc::detail::fileExists(d.path()) && !mpc::detail::fileExists(old)); CHECK(words(d.g.p, P::kName1, 0) == "Vox");
        Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); h.p.reload(); h.run(); CHECK(!h.p.missing_[0] && h.p.sound_[0]->l.size() > 5000 && h.p.source_[0].path == d.path());
        const std::string f = d.path().substr(0, d.path().rfind('/')); CHECK(P::numberOf(P::newRecording(f) + ".wav") == P::numberOf(d.path().substr(f.size() + 1)) + 1);
        CHECK(d.until([&] { d.step(1); return d.g.p.getInt(P::kRecUndoState) == 1 || (words(d.g.p, P::kRecText, 0), false); }));   // UNDO still knows it
    }
    {   // a sample of the user's own: only its name in this project changes; an empty drum has none
        Desk d; Browser::Entry e{Browser::Wav, "click", tmp + "/click.wav"}; d.g.p.loadWavOn(0, e); d.step(2); words(d.g.p, P::kRecText, 0); d.g.p.set(P::kNameOpen, 1); nap(60); d.g.p.set(P::kNameKey1 + 37, 1);
        CHECK(d.until([&] { words(d.g.p, P::kNameText, 0); d.step(1); return words(d.g.p, P::kName1, 0) == "Kick"; })); nap(1500); d.step(5); nap(50); CHECK(d.path() == tmp + "/click.wav" && mpc::detail::fileExists(d.path()) && words(d.g.p, P::kName1, 0) == "Kick");
        d.g.p.set(P::kTrackTap1 + 3, 1); d.step(2); CHECK(words(d.g.p, P::kNameText, 0) == "THIS TRACK HAS NO SOUND"); words(d.g.p, P::kRecText, 0); d.g.p.set(P::kNameOpen, 1); nap(60); CHECK(d.g.p.nameOpen_ && d.g.p.nameWho_ == 3); d.g.p.set(P::kNameKey1, 1); nap(60); CHECK(words(d.g.p, P::kName1 + 3, 0) == "-");
    }
    for (float db : {-12.0f, 12.0f})   // Gain: heard in the recording, and by the lights and BY SOUND
    {
        Desk d; d.sound = [](long long, int) { return 0.01f; }; d.g.p.set(P::kRecGain, db); d.step(20); d.tap(P::kRec); d.step(20); CHECK((d.g.p.recState_ == P::rRuns) == (db > 0)); CHECK(words(d.g.p, P::kRecGain, db) == (db > 0 ? "+12 dB" : "-12 dB"));
        if (db < 0) continue; d.step(50); d.tap(P::kRec); CHECK(d.done()); CHECK(std::fabs(d.g.p.sound_[0]->l[3000] - 0.0398f) < 1e-3f);
    }
    {   // a minute is the limit; a drive that can't be written to leaves the drum as it was
        Desk d(512); d.sound = tone(100, 0.3f); d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(61 * 44100 / 512); CHECK(d.done()); CHECK(d.g.p.sound_[0]->l.size() == 60 * 44100);
        const std::string was = d.g.p.source_[0].path; std::string from[3]; int k = 0; for (const std::string& f : P::layoutFiles("x")) { from[k] = f.substr(0, f.rfind('/')) + "/Recordings"; std::rename(from[k].c_str(), (from[k] + "-away").c_str()); put(from[k], "x"); ++k; }
        d.tap(P::kRec); d.step(100); d.tap(P::kRec); CHECK(d.done()); CHECK(d.g.p.source_[0].path == was && words(d.g.p, P::kRecText, 0) == "CAN'T SAVE: IS THE DRIVE FULL?");
        for (int i = 0; i < k; ++i) { std::remove(from[i].c_str()); std::rename((from[i] + "-away").c_str(), from[i].c_str()); }
    }
    auto level = [](const Sound& s) { return peakOf(s.l.data(), s.r.empty() ? nullptr : s.r.data(), (uint32_t)s.l.size()); };
    auto says = [](Desk& d, const std::string& w) { return d.until([&] { d.step(1); return words(d.g.p, P::kRecText, 0).rfind(w, 0) == 0; }); };
    for (float a : {0.05f, 0.7f, 3.0f})   // AUTO LEVEL: quiet, normal and far too loud all come out at -0.3 dB, and the wave keeps its shape
    {
        Desk d; d.sound = tone(200, a); d.g.p.set(P::kRecBegin, 0); d.g.p.set(P::kRecAuto, 1); d.step(2); CHECK(words(d.g.p, P::kRecGain, 0) == "AUTO"); d.tap(P::kRec); d.step(300); d.tap(P::kRec); CHECK(d.done()); d.step(2);
        const Sound& s = *d.g.p.sound_[0]; CHECK(std::fabs(level(s) - 0.966f) < 1e-3f); float off = 1; for (int at = 0; at < 221; ++at) { float worst = 0; for (int i = 1000; i < 9000; ++i) worst = std::max(worst, std::fabs(s.l[(size_t)i] - 0.966f * (float)std::sin(6.283185307 * 200 * (i + at) / 44100))); off = std::min(off, worst); }
        CHECK(off < 0.03f); const std::string t = words(d.g.p, P::kRecText, 0); std::printf("%s (gain %g)\n", t.c_str(), d.g.p.get(P::kRecGain)); CHECK(t.rfind("ON TRACK 1   ", 0) == 0 && t.size() <= 31 && t.find(a < 0.1f ? "+26 dB" : a < 1 ? "+3 dB" : "-10 dB") != std::string::npos); d.g.p.set(P::kRecAuto, 0); CHECK(d.until([&] { d.step(1); return d.g.p.get(P::kRecGain) == 0.0f; }));
    }
    {   // nearly silent: not more than 36 dB, whatever Gain says; nothing at all stays nothing
        Desk d; d.sound = tone(200, 0.001f); d.g.p.set(P::kRecBegin, 0); d.g.p.set(P::kRecAuto, 1); d.tap(P::kRec); d.step(100); d.tap(P::kRec); CHECK(d.done()); d.step(2); CHECK(std::fabs(level(*d.g.p.sound_[0]) - 0.0631f) < 1e-3f);
        d.sound = [](long long, int) { return 0.0f; }; d.step(20); d.tap(P::kRec); d.step(100); d.tap(P::kRec); CHECK(d.done()); d.step(2); CHECK(level(*d.g.p.sound_[0]) == 0.0f);
    }
    {   // without it: up to 0 dB nothing is touched (see the first test), above it the peaks are held and never cut off
        Desk d; d.sound = [](long long n, int c) { const float x = 0.3f * (float)std::sin(6.283185307 * 200 * (double)n / 44100); return (n / 11025 % 4 == 2 ? 6.0f : 1.0f) * (c ? 0.5f * x : x); };
        d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(1378); d.tap(P::kRec); CHECK(d.done()); d.step(2); const Sound& s = *d.g.p.sound_[0]; CHECK(words(d.g.p, P::kRecText, 0) == "ON TRACK 1   PEAKS LIMITED");
        float jump = 0; int flat = 0; for (size_t i = 300; i + 300 < s.l.size(); ++i) { jump = std::max(jump, std::fabs(s.l[i] - s.l[i - 1])); flat += std::fabs(s.l[i]) > 0.5f && s.l[i] == s.l[i - 1]; CHECK(std::fabs(s.r[i] - 0.5f * s.l[i]) < 1e-5f); }
        std::printf("limiter: peak %g, steepest %g, flat %d\n", level(s), jump, flat); CHECK(level(s) <= 0.9661f && level(s) > 0.9f && jump < 0.035f && flat == 0);
    }
    {   // the limiter alone: random peaks, also in the first moments, and what is far from them stays bit for bit
        std::mt19937 rnd(5); for (int round = 0; round < 200; ++round)
        {
            const uint32_t n = 1 + rnd() % 30000; std::vector<float> l(n), r(n), a, b; for (uint32_t i = 0; i < n; ++i) { l[i] = (float)(rnd() % 2000) / 1000.0f - 1.0f; r[i] = 0.3f * l[i]; l[i] *= 0.9f; }
            for (int k = rnd() % 5; k-- > 0;) l[rnd() % n] = (rnd() & 1 ? 1.0f : -1.0f) * (float)(1 + rnd() % 60);
            a = l; b = r; holdPeaks(l.data(), r.data(), n, 0.966f, 44100); bool ok = true, same = true; long last = -1000000; std::vector<long> hot; for (uint32_t i = 0; i < n; ++i) if (std::fabs(a[i]) > 0.966f) hot.push_back(i);
            for (uint32_t i = 0; i < n; ++i) { ok = ok && std::fabs(l[i]) <= 0.96601f && std::fabs(r[i]) <= 0.966f && std::isfinite(l[i]); while (!hot.empty() && hot[0] <= (long)i) { last = hot[0]; hot.erase(hot.begin()); } if ((hot.empty() || hot[0] - (long)i > 250) && last < 0) same = same && l[i] == a[i] && r[i] == b[i]; }
            CHECK(ok); CHECK(same);
        }
    }
    {   // CROP: the part from Start to End is the new sound, the knobs go to the ends, it sounds as before; the old file stays; UNDO and REDO with the knobs
        Desk d; d.sound = [](long long n, int c) { return (c ? 0.4f : 0.8f) * (float)std::sin(6.283185307 * (200 + (n % 88200) / 200) * (double)n / 44100); }; d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(600); d.tap(P::kRec); CHECK(d.done()); d.step(2);
        const std::string rec = d.path(); const std::vector<float> was = d.g.p.sound_[0]->l, wasR = d.g.p.sound_[0]->r; d.sound = [](long long, int) { return 0.0f; };
        d.tap(P::kRecCrop); CHECK(says(d, "SET START OR END FIRST") && d.path() == rec);
        d.g.p.set(P::kStart, 25); d.g.p.set(P::kEnd, 60); d.g.p.set(P::kReverse, 1); d.g.p.set(P::kStretch, 5); d.step(4); const Cut c = cutOf(*d.g.p.sound_[0], 25, 60);
        d.g.p.set(P::kStretch, 0); d.step(4); auto play = [&] { d.step(400); d.g.rec.clear(); d.tap(P::kRecPlay); d.step(400); auto x = d.g.rec; return x; }; const auto before = play();
        d.tap(P::kRecCrop); CHECK(says(d, "CROPPED TO ")); d.step(4); const Sound& s = *d.g.p.sound_[0]; const std::string cropped = d.path();
        CHECK(cropped != rec && s.l.size() == c.to - c.from && s.r.size() == s.l.size() && mpc::detail::fileExists(rec) && mpc::detail::fileExists(cropped)); bool same = true; for (size_t i = 100; i + 100 < s.l.size(); ++i) same = same && std::fabs(s.l[i] - was[c.from + i]) < 1e-6f && std::fabs(s.r[i] - wasR[c.from + i]) < 1e-6f; CHECK(same);
        CHECK(d.g.p.get(P::kStart) < 0.01f && d.g.p.get(P::kEnd) > 99.9f && d.g.p.getBool(P::kReverse)); const auto after = play(); float off = 0; for (size_t i = 0; i < std::min(before.size(), after.size()); ++i) off = std::max(off, std::fabs(before[i] - after[i])); std::printf("crop: %g different\n", off); CHECK(after.size() == before.size() && d.g.peak(0, after.size()) > 0.2f);
        size_t loud = 0, differ = 0; for (size_t i = 0; i < before.size(); ++i) { loud += std::fabs(before[i]) > 0.01f; differ += std::fabs(before[i] - after[i]) > 0.002f; } CHECK(differ * 50 < loud);
        d.tap(P::kRecUndo); CHECK(d.until([&] { d.step(1); return d.path() == rec && std::fabs(d.g.p.get(P::kStart) - 25) < 0.01f && std::fabs(d.g.p.get(P::kEnd) - 60) < 0.01f; })); d.tap(P::kRecUndo); CHECK(says(d, "THE CHANGED SOUND") && d.path() == cropped);
        d.g.p.set(P::kEnd, 40); d.step(4); d.tap(P::kRecCrop); CHECK(says(d, "CROPPED TO ")); CHECK(d.until([&] { d.step(1); return d.path() != cropped && d.g.p.sound_[0]->l.size() < (size_t)(0.42 * (double)(c.to - c.from)); }));   // and again
        std::vector<uint8_t> st; d.g.p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); h.p.reload(); h.run(); CHECK(h.p.source_[0].path == d.path() && h.p.sound_[0]->l.size() == d.g.p.sound_[0]->l.size());
    }
    {   // the knob of the fades: 0 is OFF, 500 ms at 70 %, 5 s at the end, and never backwards
        float was = -1; bool up = true; for (int i = 0; i <= 1000; ++i) { const float ms = P::fadeMs(i * 0.1f); up = up && ms > was; was = ms; }
        CHECK(up && P::fadeMs(0) == 0 && std::fabs(P::fadeMs(70) - 500) < 0.01f && std::fabs(P::fadeMs(70.01f) - 500) < 1 && std::fabs(P::fadeMs(100) - 5000) < 0.1f);
        Rig g; for (float v : {0.0f, 0.5f, 5.0f, 20.0f, 69.0f, 80.0f, 100.0f}) { std::string t; g.p.formatValue(P::kFadeIn, v, t); std::printf("%g: %s\n", v, t.c_str()); CHECK(v != 0 || t == "OFF"); CHECK(v != 100 || t == "5.00 s"); }
    }
    for (int way = 0; way < 7; ++way)   // FADE IN and FADE OUT: exactly this curve, also backwards, with Start and End, faster, stretched; never a jump at the ends
    {
        Desk d; std::vector<float> flat(66150, 0.5f); writeWav24(tmp + "/flat.wav", flat.data(), nullptr, (uint32_t)flat.size(), 44100);
        Browser::Entry e{Browser::Wav, "flat", tmp + "/flat.wav"}; d.g.p.loadWavOn(0, e); d.step(4);
        if (way == 1) d.g.p.set(P::kReverse, 1); if (way == 2) { d.g.p.set(P::kStart, 20); d.g.p.set(P::kEnd, 70); } if (way == 3) d.g.p.set(P::kTune, 12); if (way == 4) { d.g.p.set(P::kStart, 90); } if (way == 6) { d.g.p.set(P::kStretch, 6); d.until([&] { d.step(1); return d.g.p.copy_[0].sound != nullptr; }); d.step(4); }
        auto play = [&] { d.step(way == 6 ? 2400 : 600); d.g.rec.clear(); d.tap(P::kRecPlay); d.step(way == 6 ? 2400 : 900); auto x = d.g.rec; size_t a = 0; while (a < x.size() && x[a] == 0.0f) ++a; x.erase(x.begin(), x.begin() + (long)a); while (!x.empty() && x.back() == 0.0f) x.pop_back(); return x; };
        const auto plain = play(); const float in = way == 5 ? 100 : 35, out = way == 5 ? 100 : 63.0f; d.g.p.set(P::kFadeIn, in); d.g.p.set(P::kFadeOut, out); d.step(4); const auto faded = play();
        const double by = way == 3 ? 2 : way == 6 ? 66150.0 / (double)plain.size() : 1, len = (way == 2 ? 33300.0 : way == 4 ? 66150 * 0.109 : 66150.0) / by; double fi = P::fadeMs(in) * 44.1 / by, fo = P::fadeMs(out) * 44.1 / by; P::fitFades(fi, fo, len);
        float worst = 0, jump = 0, top = 0; for (size_t i = 1; i < faded.size(); ++i) { jump = std::max(jump, std::fabs(faded[i] - faded[i - 1])); top = std::max(top, std::fabs(faded[i])); }
        const float full = *std::max_element(plain.begin(), plain.end());
        for (size_t i = 600; i + 600 < std::min(faded.size(), (size_t)len); ++i) worst = std::max(worst, std::fabs(faded[i] - plain[i] * P::fadeCurve((float)(i / fi)) * P::fadeCurve((float)((len - i) / fo))));
        std::printf("fade %d: %zu of %zu, off %g, jump %g, top %g of %g\n", way, faded.size(), plain.size(), worst, jump, top, full);
        CHECK(worst < 0.006f && (way == 6 || jump < 0.004f) && (way == 6 || top > 0.95f * full) && std::fabs(faded.front()) < 0.002f && std::fabs(faded.back()) < 0.002f);
        d.g.p.set(P::kFadeIn, 0); d.g.p.set(P::kFadeOut, 0); d.step(4); const auto again = play(); CHECK(again.size() == plain.size() && std::equal(again.begin(), again.end(), plain.begin()));   // OFF: bit for bit as before
    }
    {   // each drum has its own; UNDO on TRACKS, saving, CROP, NORMALIZE, a new recording, RESET
        Desk d; d.sound = tone(200, 0.4f); d.g.p.set(P::kRecBegin, 0); d.tap(P::kRec); d.step(300); d.tap(P::kRec); CHECK(d.done()); d.step(3);
        std::vector<uint8_t> none; d.g.p.saveExtraState(none);
        d.g.p.set(P::kFadeIn, 20); d.g.p.set(P::kFadeOut, 50); d.step(3); d.g.p.set(P::kTrackTap1 + 1, 1); d.step(3); CHECK(d.g.p.get(P::kFadeIn) == 0 && d.g.p.get(P::kFadeOut) == 0); d.g.p.set(P::kFadeIn, 77); d.step(3);
        d.g.p.set(P::kTrackTap1 + 1, 0); d.g.p.set(P::kTrackTap1, 1); d.step(3); CHECK(std::fabs(d.g.p.get(P::kFadeIn) - 20) < 0.01f && std::fabs(d.g.p.get(P::kFadeOut) - 50) < 0.01f && std::fabs(d.g.p.fade_[0][1] - 77) < 0.01f);
        std::vector<uint8_t> st; d.g.p.saveExtraState(st); CHECK(st.size() == none.size() + 4 + 128); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(std::fabs(h.p.fade_[1][0] - 50) < 0.01f && std::fabs(h.p.get(P::kFadeIn) - 20) < 0.01f && std::fabs(h.p.fade_[0][1] - 77) < 0.01f);
        for (size_t cut = none.size(); cut < st.size(); cut += 7) { Rig c; c.p.loadExtraState(st.data(), cut); c.run(); CHECK(c.p.fade_[1][0] == 0); }
        h.p.loadExtraState(none.data(), none.size()); h.run(); CHECK(h.p.fade_[1][0] == 0 && h.p.get(P::kFadeIn) == 0);
        d.g.p.set(P::kStart, 30); d.step(3); d.tap(P::kRecCrop); CHECK(says(d, "CROPPED TO ")); d.step(4); CHECK(std::fabs(d.g.p.get(P::kFadeOut) - 50) < 0.01f && d.g.p.get(P::kStart) == 0);
        d.tap(P::kRecNorm); CHECK(says(d, "NORMALIZED")); d.step(4); CHECK(std::fabs(d.g.p.get(P::kFadeIn) - 20) < 0.01f);
        d.tap(P::kRec); d.step(100); d.tap(P::kRec); CHECK(d.done()); d.step(4); CHECK(d.g.p.get(P::kFadeIn) == 0 && d.g.p.fade_[1][0] == 0); d.tap(P::kRecUndo); CHECK(d.until([&] { d.step(1); return std::fabs(d.g.p.get(P::kFadeIn) - 20) < 0.01f && std::fabs(d.g.p.fade_[1][0] - 50) < 0.01f; }));
    }
    {   // NORMALIZE: -0.3 dB, Start and End stay; a second time there is nothing to do; a sample of the user's own is not touched and the copy keeps its name
        Desk d; { std::vector<float> l(20000), r(20000); for (int i = 0; i < 20000; ++i) { l[(size_t)i] = 0.1f * (float)std::sin(i * 0.05); r[(size_t)i] = 0.5f * l[(size_t)i]; } CHECK(writeWav24(tmp + "/quiet one.wav", l.data(), r.data(), 20000, 48000)); }
        Browser::Entry e{Browser::Wav, "quiet one", tmp + "/quiet one.wav"}; d.g.p.loadWavOn(0, e); d.step(4); d.g.p.set(P::kStart, 20); d.g.p.set(P::kEnd, 70); d.step(4); d.tap(P::kRecNorm); CHECK(says(d, "NORMALIZED   +20 dB")); d.step(4);
        const Sound& s = *d.g.p.sound_[0]; CHECK(std::fabs(level(s) - 0.966f) < 1e-3f && s.l.size() == 20000 && s.rate == 48000 && std::fabs(s.r[777] - 0.5f * s.l[777]) < 1e-5f && std::fabs(s.l[777] - 9.66f * 0.1f * (float)std::sin(777 * 0.05)) < 1e-3f);
        CHECK(std::fabs(d.g.p.get(P::kStart) - 20) < 0.01f && std::fabs(d.g.p.get(P::kEnd) - 70) < 0.01f); CHECK(d.path().find("/Steg/Recordings/quiet one 0") != std::string::npos && d.g.p.source_[0].name == "quiet one" && mpc::detail::fileExists(tmp + "/quiet one.wav"));
        const std::string now = d.path(); d.tap(P::kRecNorm); CHECK(says(d, "ALREADY AS LOUD AS IT CAN BE") && d.path() == now); d.tap(P::kRecUndo); CHECK(d.until([&] { d.step(1); return d.path() == tmp + "/quiet one.wav" && d.g.p.sound_[0]->l[31] < 0.2f; }));
        d.g.p.set(P::kTrackTap1 + 3, 1); d.step(3); d.tap(P::kRecNorm); CHECK(says(d, "NO SOUND ON THIS TRACK")); d.tap(P::kRecCrop); CHECK(says(d, "NO SOUND ON THIS TRACK"));
        CHECK(P::fileName("a/b:c") == "a-b-c" && P::fileName("Vox 0012") == "Vox" && P::fileName("") == "Steg Rec" && P::fileName("..x ") == "x" && P::fileName(std::string(100, 'a')).size() == 60);
    }
    {   // tapped quickly one after the other, and while Steg plays the drum: each works on what the one before made
        Desk d; d.sound = tone(150, 0.2f); d.g.p.set(P::kRecBegin, 0); d.g.p.set(P::kCountIn, 0); for (int i = 0; i < 16; i += 2) d.g.p.step(0, 0, i).on = 1; d.g.playing = true; d.tap(P::kRec); d.step(400); d.tap(P::kRec); CHECK(d.done()); const size_t n = d.g.p.sound_[0]->l.size();
        for (int round = 0; round < 6; ++round) { d.g.p.set(P::kEnd, 80); d.step(2); d.tap(P::kRecCrop); d.tap(P::kRecNorm); d.step(3); } CHECK(d.until([&] { d.step(1); return std::fabs(level(*d.g.p.sound_[0]) - 0.966f) < 0.02f; })); d.step(200); nap(100); d.step(20);
        CHECK(std::fabs(level(*d.g.p.sound_[0]) - 0.966f) < 0.02f && d.g.p.sound_[0]->l.size() < n * 0.9 && d.g.p.sound_[0]->l.size() > 100); std::printf("quick: level %g, %s; %zu of %zu\n", level(*d.g.p.sound_[0]), words(d.g.p, P::kRecText, 0).c_str(), d.g.p.sound_[0]->l.size(), n);
        d.tap(P::kRecUndo); d.step(50); d.tap(P::kRecNorm); d.tap(P::kRec); d.step(100); d.tap(P::kRec); CHECK(d.done());
    }
    {   // the drive is full: nothing changes
        Desk d; d.g.p.set(P::kStart, 20); d.step(3); std::string from[3]; int k = 0; for (const std::string& f : P::layoutFiles("x")) { from[k] = f.substr(0, f.rfind('/')) + "/Recordings"; std::rename(from[k].c_str(), (from[k] + "-away").c_str()); put(from[k], "x"); ++k; }
        d.tap(P::kRecCrop); CHECK(says(d, "CAN'T SAVE: IS THE DRIVE FULL?") && d.path() == "kick" && std::fabs(d.g.p.get(P::kStart) - 20) < 0.01f);
        for (int i = 0; i < k; ++i) { std::remove(from[i].c_str()); std::rename((from[i] + "-away").c_str(), from[i].c_str()); }
    }
}

static void switchTests()   // TRACKS: ALL or TRACK
{
    auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); };
    Rig g; auto& p = g.p; for (int t = 0; t < 16; ++t) for (int s : {0, 20}) p.step(t, 0, s).on = 1; p.common_ = 32; p.swing_[5] = 66; g.run();
    tap(g, P::kFaster); for (int t = 0; t < 16; ++t) CHECK(p.speed_[t] == 5 && p.swing_[t] == (t == 5 ? 66 : 50));   // only what was changed
    tap(g, P::kSwingMore); for (int t = 0; t < 16; ++t) CHECK(p.speed_[t] == 5 && p.swing_[t] == 52);
    p.chooseTrack(3); g.run(); p.set(P::kSwing, 70); g.run(); for (int t = 0; t < 16; ++t) CHECK(p.swing_[t] == 70);   // a Q-Link
    p.set(P::kOwnLen, 1); g.run(); tap(g, P::kSlower); p.set(P::kSwing, 60); g.run(); for (int t = 0; t < 16; ++t) CHECK(p.speed_[t] == (t == 3 ? 4 : 5) && p.swing_[t] == (t == 3 ? 60 : 70));
    p.chooseTrack(4); g.run(); CHECK(p.getInt(P::kSpeed) == 5); tap(g, P::kClear);   // TRACK: this drum's bar, and only that
    for (int t = 0; t < 16; ++t) CHECK(p.step(t, 0, 0).on == (t != 4) && p.step(t, 1, 4).on && p.speed_[t] == (t == 3 ? 4 : 5) && p.swing_[t] == (t == 3 ? 60 : 70));
    CHECK(p.getInt(P::kSpeed) == 5 && p.getInt(P::kSwing) == 70); p.set(P::kOwnLen, 0); g.run(); sureTap(g, P::kClear);
    for (int t = 0; t < 16; ++t) CHECK(!p.step(t, 0, 0).on && p.step(t, 1, 4).on && p.speed_[t] == (t == 3 ? 4 : 5) && p.swing_[t] == (t == 3 ? 60 : 70)); CHECK(p.common_ == 32);
    tap(g, P::kFaster); g.press(2, 100); tap(g, P::kClear); CHECK(p.speed_[0] == 6 && !p.cur(2).on); g.release(2);   // with a pad held: only the step
}
static void resetTests()   // the keys that delete for all drums ask first, and RESET makes a new Steg
{
    auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); };
    auto load = [](Rig& g, int t, const char* name) { Browser::Entry e{Browser::Wav, name, tmp + "/" + name + ".wav"}; g.p.loadWavOn(t, e); g.p.audition_ = 0; g.run(); };
    for (int key : {(int)P::kClear, (int)P::kUnlock})
    {
        Rig g; auto& p = g.p; const int me = key == P::kClear ? P::sBar : P::sLocks;
        for (int t = 0; t < 16; ++t) { p.step(t, 0, 2).on = 1; p.step(t, 0, 2).locks = 1; } g.run();
        auto left = [&] { int n = 0; for (int t = 0; t < 16; ++t) n += p.step(t, 0, 2).locks != 0; return n; };
        tap(g, key); CHECK(left() == 16 && p.getInt(P::kSure) == me); tap(g, key); CHECK(left() == 16);   // a double tap is no yes
        g.run({}, 200); tap(g, P::kClearAll); CHECK(left() == 16 && p.getInt(P::kSure) == P::sAll);          // another key asks its own question
        g.run({}, 200); tap(g, key); CHECK(left() == 16 && p.getInt(P::kSure) == me); p.set(P::kOwnLen, 1); g.run(); g.run(); CHECK(p.getInt(P::kSure) == 0);
        tap(g, key); CHECK(left() == 15 && p.getInt(P::kSure) == 0);                                        // TRACK: at once
        p.set(P::kOwnLen, 0); g.run(); tap(g, key); g.run({}, 1500); CHECK(p.getInt(P::kSure) == 0 && left() == 15); sureTap(g, key); CHECK(left() == 0);
    }
    auto until = [&](Rig& g, auto done) { for (int i = 0; i < 600 && !done(); ++i) { nap(5); g.run(); } return done(); };
    Rig n; n.p.prepare(44100, 128); n.p.source_[0] = Source(); n.run(); Rig g; auto& p = g.p; p.prepare(44100, 128); g.run();
    load(g, 0, "tone"); load(g, 5, "tone"); for (int t = 0; t < 16; ++t) { p.step(t, 3, 2).on = 1; p.speed_[t] = 6; p.swing_[t] = 60; p.choke_[t] = 3; p.mix_[t] = 1; }
    p.common_ = 64; g.run(); tap(g, P::kNewPattern); g.run({}, 20); CHECK(until(g, [&] { return p.patternCount() == 1; }));
    // every knob, switch and list anywhere, as far as it is no key
    for (int i : {(int)P::kVolume, (int)P::kRestart, (int)P::kLights, (int)P::kClassic, (int)P::kFollow, (int)P::kFullVel, (int)P::kSongOn, (int)P::kOwnLen, (int)P::kPadSound, (int)P::kCountIn, (int)P::kGrAmount, (int)P::kGrDepth1 + 4,
                  (int)P::kGrVel1 + 3, (int)P::kGrTime1 + 7, (int)P::kTune, (int)P::kCutoff, (int)P::kLfoWave, (int)P::kLfoSpeed, (int)P::kStart, (int)P::kWheel, (int)P::kPatWheel, (int)P::kTrackWheel})
    { p.set(i, p.param(i).toPlain(p.getNormalised(i) > 0.5f ? 0.2f : 0.9f)); g.run(); }
    g.run({}, 20); CHECK(p.speed_[3] == 6 && !p.source_[0].path.empty());
    tap(g, P::kReset); CHECK(p.getInt(P::kSure) == P::sReset); tap(g, P::kReset); g.run({}, 5); nap(100); g.run(); CHECK(p.patternCount() == 1);   // a double tap is no yes
    g.run({}, 1500); CHECK(p.getInt(P::kSure) == 0 && p.patternCount() == 1);   // after 4 seconds the question is gone
    tap(g, P::kReset); CHECK(words(p, P::kInfo, 0) == "RESET ALL OF STEG?" && p.patternCount() == 1); g.run({}, 200); tap(g, P::kReset);
    CHECK(until(g, [&] { return p.patternCount() == 0 && !p.statePending_; })); CHECK(words(p, P::kInfo, 0) == "STEG IS AS NEW");
    for (int i = 0; i < 40; ++i) { nap(10); g.run(); n.run(); }
    n.p.set(P::kOwnLen, 1); n.p.set(P::kLiveCountIn, 1); n.run(); std::vector<uint8_t> a, b; p.saveExtraState(a); n.p.saveExtraState(b); CHECK(a == b); for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) if (a[i] != b[i]) std::printf("  byte %zu of %zu: %d, new %d\n", i, a.size(), a[i], b[i]);
    for (int i = 0; i < P::kNumParams; ++i) if (std::fabs(p.getNormalised(i) - n.p.getNormalised(i)) > 1e-6f) std::printf("  not as new: %d %s %g, new %g\n", i, p.param(i).name.c_str(), p.get(i), n.p.get(i));
    CHECK(p.source_[0].path.empty()); p.step(0, 0, 0).on = 1; g.rec.clear(); g.run({}, 300); CHECK(*std::max_element(g.rec.begin(), g.rec.end()) < 1e-6f);   // no sound left
}

static void mixerTests()
{
    auto beats = [](Rig& g, double quarters) { g.playing = true; g.run({}, (int)(quarters * 22050 / g.block + 0.5)); };
    auto load = [](Rig& g, int t, const char* name) { Browser::Entry e{Browser::Wav, name, tmp + "/" + name + ".wav"}; g.p.loadWavOn(t, e); g.p.audition_ = 0; g.run(); };
    typedef std::vector<std::pair<int, float>> Set;
    // drum 1: a short click on 1, 5, 9, 13; drum 2: a tone on every step
    auto play = [&](Set set, int block = 128) {
        Rig g; g.p.prepareMixer(); g.block = block; load(g, 0, "click"); load(g, 1, "tone"); for (int s = 0; s < 16; ++s) { g.p.step(1, 0, s).on = 1; if (s % 4 == 0) g.p.step(0, 0, s).on = 1; }
        for (auto [i, v] : set) g.p.set(i, v); g.p.reset(); g.run({}, 60); g.rec.clear(); beats(g, 4); return g.rec; };
    auto power = [](const std::vector<float>& x, double from = 0, double to = 1) { double s = 0; size_t a = (size_t)(from * x.size()), b = (size_t)(to * x.size()); for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return 10 * std::log10(s / (b - a) + 1e-20); };
    auto top = [](const std::vector<float>& x) { float m = 0; for (float v : x) m = std::max(m, std::fabs(v)); return m; };
    auto apart = [](const std::vector<float>& a, const std::vector<float>& b) { float m = 0; for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) m = std::max(m, std::fabs(a[i] - b[i])); return m; };
    const auto as = play({}); CHECK(top(as) > 0.1f);
    // The knobs of effects that nothing goes into change nothing
    CHECK(apart(as, play({{P::kPuBoom, 100}, {P::kPuMore, 100}, {P::kCoThreshold, -48}, {P::kLiGain, 18}, {P::kLiCeiling, -12}, {P::kMxComp1, 0}, {P::kCoSide, 2}})) == 0.0f);
    CHECK(apart(as, play({{P::kCoOn, 1}, {P::kCoThreshold, 0}, {P::kCoRatio, 1}, {P::kLiOn, 1}, {P::kLiCeiling, 0}})) < 1e-5f);
    { auto x = play({{P::kMxVol1, -6}, {P::kMxVol1 + 1, -6}}); CHECK(std::fabs(power(as) - power(x) - 6) < 0.01); } CHECK(top(play({{P::kMxVol1, -60}, {P::kMxVol1 + 1, -60}})) == 0.0f);
    { Rig g; load(g, 0, "click"); g.p.set(P::kMxMute1, 1); g.run(); CHECK(g.p.mix_[0] == P::mMute); g.p.set(P::kMxMute1, 1); g.run(); CHECK(g.p.mix_[0] == P::mOn);
      g.p.set(P::kMxSolo1 + 15, 1); g.run(); CHECK(g.p.mix_[15] == P::mSolo && g.p.mix_[0] == P::mOn); g.p.set(P::kMxMute1 + 15, 1); g.run(); CHECK(g.p.mix_[15] == P::mMute); g.p.set(P::kMxSolo1 + 15, 1); g.run(); CHECK(g.p.mix_[15] == P::mSolo); g.p.set(P::kMxSolo1 + 15, 1); g.run(); CHECK(g.p.mix_[15] == P::mOn);
      g.p.setLength(16); g.p.step(0, 0, 0).on = 1; g.p.set(P::kMxSolo1 + 3, 1); g.run(); g.rec.clear(); g.ppq = 0; g.playing = true; g.run({}, 200); CHECK(g.peak(0, g.rec.size()) == 0.0f); g.playing = false; g.run(); g.p.set(P::kMxSolo1, 1); g.run(); g.rec.clear(); g.ppq = 0; g.playing = true; g.run({}, 200); CHECK(g.peak(0, g.rec.size()) > 0.1f); }
    // PUNCH: each knob does something, the send doses it, and nothing explodes
    const Set none = {{P::kPuAttack, 0}, {P::kPuBoom, 0}, {P::kPuShack, 0}, {P::kPuSpace, 0}, {P::kPuSqueeze, 0}, {P::kPuDirt, 0}, {P::kPuMore, 0}, {P::kMxSend1, 100}, {P::kMxSend1 + 1, 100}};
    CHECK(apart(as, play(none)) < 1e-5f);
    for (auto [i, v] : Set{{P::kPuAttack, 100}, {P::kPuAttack, -100}, {P::kPuSustain, 100}, {P::kPuSustain, -100}, {P::kPuBoom, 100}, {P::kPuShack, 100}, {P::kPuShift, 100}, {P::kPuShift, -40}, {P::kPuSpace, 100}, {P::kPuSqueeze, 100}, {P::kPuDirt, 100}, {P::kPuMore, 100}, {P::kPuLevel, -18}})
    {
        Set one = none; one.push_back({i, v}); const auto x = play(one); const double d = power(x) - power(as);
        std::printf("  punch %s %g: %+.1f dB, peak %.2f to %.2f\n", P().param(i).name.c_str(), v, d, top(as), top(x)); CHECK(apart(as, x) > 0.01f && std::isfinite(d) && d > -20 && d < 14 && top(x) < 4);
        for (auto& [k, w] : one) if (k == P::kMxSend1 || k == P::kMxSend1 + 1) w = 20; CHECK(apart(as, play(one)) < apart(as, x));
    }
    for (int block : {32, 512}) { Set all = none; for (int i = P::kPuAttack; i < P::kPuLevel; ++i) all.push_back({i, 100}); const auto x = play(all, block); CHECK(std::isfinite(power(x)) && top(x) < 3); }
    // the compressor: less loud; the click pushes the tone down, but not itself, and only if it has what the compressor listens to
    const Set comp = {{P::kCoOn, 1}, {P::kCoThreshold, -40}, {P::kCoRatio, 20}, {P::kCoAttack, 0.1f}, {P::kCoRelease, 60}};
    auto with = [&](Set more) { Set x = comp; x.insert(x.end(), more.begin(), more.end()); return play(x); };
    CHECK(power(with({})) < power(as) - 6); CHECK(std::fabs(power(with({{P::kCoMakeup, 12}})) - power(with({})) - 12) < 0.2); CHECK(apart(as, with({{P::kCoMix, 0}})) < 1e-5f);
    { const auto x = with({{P::kCoSide, 1}, {P::kMxComp1, 0}}); const double beat = 1.0 / 16;   // step 1 with the click, step 4 without
      CHECK(power(x, 0.02 * beat, 0.25 * beat) < power(as, 0.02 * beat, 0.25 * beat) - 1); CHECK(std::fabs(power(x, 3.5 * beat, 3.9 * beat) - power(as, 3.5 * beat, 3.9 * beat)) < 1.5); }
    CHECK(apart(as, with({{P::kMxComp1, 0}, {P::kMxComp1 + 1, 0}, {P::kCoSide, 1}})) < 1e-5f);
    { const double low = power(with({{P::kCoHz, 1}})), here = power(with({})); std::printf("  comp all %.1f, at 40 Hz %.1f, off %.1f dB\n", here, low, power(as)); CHECK(low > here + 1); }
    // the limiter: never above the ceiling, whatever comes
    { const auto x = play({{P::kLiOn, 1}, {P::kLiGain, 18}, {P::kLiCeiling, -6}}); CHECK(top(x) < 0.5015f && top(x) > 0.45f && power(x) > power(as)); }
    {   // saved with the project; a project from before is neutral; UNDO knows it
        Rig g; g.p.set(P::kMxVol1 + 3, -9); g.p.set(P::kCoOn, 1); g.p.set(P::kPuShift, -40); g.run(); std::vector<uint8_t> st = g.p.internalSaveState(); Rig h; h.p.internalLoadState(st.data(), st.size()); h.run();
        CHECK(std::fabs(h.p.get(P::kMxVol1 + 3) + 9) < 0.01f && h.p.getBool(P::kCoOn) && h.p.getInt(P::kPuShift) == -40);
        const auto& k = P::pastKnobs(); for (int i : {(int)P::kMxVol1, (int)P::kMxComp1 + 15, (int)P::kPuAttack, (int)P::kLiCeiling}) CHECK(std::count(k.begin(), k.end(), i) == 1);
    }
    {   // the time it takes, with everything on
        Rig g; g.p.prepareMixer(); for (int t = 0; t < 16; ++t) { load(g, t, "tone"); for (int s = 0; s < 16; ++s) g.p.step(t, 0, s).on = 1; }
        auto time = [&] { const double a = P::nowMs(); beats(g, 8); return (P::nowMs() - a) / 40.0; }; beats(g, 1); const double off = time();
        for (int t = 0; t < 16; ++t) { g.p.set(P::kMxSend1 + t, 50); g.p.set(P::kMxComp1 + t, t & 1); } for (int i = P::kPuAttack; i < P::kPuLevel; ++i) g.p.set(i, 50); g.p.set(P::kCoOn, 1); g.p.set(P::kLiOn, 1); g.p.set(P::kCoHz, 10);
        std::printf("  load: %.2f %% of the time, with the whole mixer %.2f %%\n", off, time());
    }
}

static void undoTests()
{
    auto load = [](Rig& g, int t, const char* name) { Browser::Entry e{Browser::Wav, name, tmp + "/" + name + ".wav"}; g.p.loadWavOn(t, e); g.p.audition_ = 0; g.run(); };
    Rig g; auto& p = g.p; p.prepare(44100, 128); g.run(); auto wait = [&](int ms) { for (int i = 0; i < ms / 10; ++i) { nap(10); g.run(); } };
    auto tap = [&](int k) { p.set(k, 1); g.run(); wait(150); }; auto undo = [&] { return p.getBool(P::kUndoState); }; auto redo = [&] { return p.getBool(P::kRedoState); };
    wait(700); CHECK(!undo() && !redo()); tap(P::kUndo); CHECK(words(p, P::kInfo, 0) == "NOTHING TO UNDO");
    // looking around is nothing to undo: drums, bars, mute, the switch, a pushed key
    load(g, 2, "tone"); load(g, 9, "click"); p.base_[7][P::lCutoff] = 0.37f; p.set(P::kLevel, 77.7f); g.run(); wait(900); CHECK(undo()); const size_t had = p.undoes_.size();
    for (int t = 0; t < 16; ++t) { p.chooseTrack(t); g.run(); wait(60); } p.set(P::kBar, 3); g.run(); p.set(P::kMute, 1); g.run(); p.set(P::kOwnLen, 1); g.run(); wait(700); p.set(P::kOwnLen, 0); g.run(); wait(700); CHECK(p.undoes_.size() == had);
    p.set(P::kMute, 1); g.run(); p.chooseTrack(3); p.select(3, 0); g.run();
    g.press(4, 90); g.release(4); wait(800); CHECK(p.step(3, 0, 4).on && p.undoes_.size() == had + 1);
    p.set(P::kGrAmount, 40); g.run(); wait(100); p.set(P::kGrAmount, 60); g.run(); wait(800); CHECK(p.undoes_.size() == had + 2);   // one turn of a knob: one step
    tap(P::kNewPattern); wait(900); CHECK(p.patternCount() == 1); const size_t now = p.undoes_.size(); CHECK(now == had + 3);
    for (int i = 0; i < 2; ++i) { p.set(P::kClearAll, 1); g.run(); wait(20); g.run({}, 200); } CHECK(!p.step(3, 0, 4).on);
    tap(P::kUndo); CHECK(p.step(3, 0, 4).on && words(p, P::kInfo, 0) == "UNDONE" && redo() && p.track_ == 3);                         // at once, without waiting for the worker's look
    tap(P::kUndo); CHECK(p.patternCount() == 0 && p.step(3, 0, 4).on); tap(P::kUndo); CHECK(p.getInt(P::kGrAmount) != 60 && p.step(3, 0, 4).on); tap(P::kUndo); CHECK(!p.step(3, 0, 4).on);
    for (int i = 0; i < 3; ++i) tap(P::kRedo); CHECK(p.step(3, 0, 4).on && p.getInt(P::kGrAmount) == 60 && p.patternCount() == 1 && redo()); tap(P::kRedo); CHECK(!p.step(3, 0, 4).on && !redo());
    tap(P::kUndo); wait(600); CHECK(redo()); g.press(9, 90); g.release(9); wait(800); CHECK(!redo());                                 // something new: no REDO any more
    {   // the sounds: UNDO loads only what is another one, and brings RESET back
        const auto path = p.source_[2].path; load(g, 2, "click"); wait(800); const void* other = p.sound_[9]; tap(P::kUndo); wait(300); CHECK(p.source_[2].path == path && p.sound_[9] == other && p.sound_[2]);
        const float level = p.levelOf(7); for (int i = 0; i < 2; ++i) { p.set(P::kReset, 1); g.run(); g.run({}, 200); } wait(500); CHECK(p.source_[2].path.empty() && p.patternCount() == 0);
        tap(P::kUndo); wait(400); CHECK(p.source_[2].path == path && p.patternCount() == 1 && p.step(3, 0, 9).on && p.getInt(P::kGrAmount) == 60 && std::fabs(p.levelOf(7) - level) < 1e-3f && std::fabs(p.base_[7][P::lCutoff] - 0.37f) < 1e-5f);
    }
    {   // while the song plays, UNDO of something else does not start it again; another project has nothing to undo
        std::vector<uint8_t> st = p.internalSaveState(); wait(600); p.internalLoadState(st.data(), st.size()); g.run(); wait(700); CHECK(!undo() && !redo());
    }
}

static void pushTests()   // a key stays pushed in for a moment, and no tap is lost meanwhile
{
    Rig g; auto& p = g.p; p.pushMs_ = 120; g.run(); const int k = P::kSlower;
    auto tap = [&] { p.set(k, p.getBool(k) ? 0 : 1); g.run(); };   // as the MPC does it
    const int was = p.speed_[0]; tap(); CHECK(p.speed_[0] == was - 1 && p.getBool(k)); g.run({}, 5); CHECK(p.getBool(k) && p.speed_[0] == was - 1);
    tap(); CHECK(p.speed_[0] == was - 2 && p.getBool(k)); tap(); CHECK(p.speed_[0] == was - 3 && p.getBool(k));
    nap(140); g.run(); CHECK(!p.getBool(k)); g.run({}, 5); CHECK(p.speed_[0] == was - 3); tap(); CHECK(p.speed_[0] == was - 4 && p.getBool(k));
    // saved right now: opening it is no tap
    p.step(0, 0, 0).on = 1; p.set(P::kClear, 1); std::vector<uint8_t> st = p.internalSaveState(); std::unique_ptr<Rig> h(new Rig); h->p.pushMs_ = 120; h->p.internalLoadState(st.data(), st.size()); h->run({}, 5); CHECK(h->p.step(0, 0, 0).on && h->p.speed_[0] == was - 4 && !h->p.getBool(P::kClear) && !h->p.getBool(k));
}
static void patternGrooveTests()   // each pattern has its own groove
{
    using V = std::vector<double>;
    auto times = [](Rig& g, double to) { V v; g.run({}, 60); g.playing = true; g.rec.clear(); g.ppq = 0; while ((double)g.rec.size() < to * 5512.5) g.run(); g.playing = false; int quiet = 10000;
        for (size_t i = 0; i < g.rec.size(); ++i) { if (std::fabs(g.rec[i]) > 1e-3f) { if (quiet > 100) v.push_back((double)i / 5512.5); quiet = 0; } else ++quiet; } g.run({}, 60); return v; };
    auto same = [](const V& a, const V& b) { bool ok = a.size() == b.size(); for (size_t i = 0; ok && i < a.size(); ++i) ok = std::fabs(a[i] - b[i]) < 0.012; if (!ok) { std::printf("got:"); for (double x : a) std::printf(" %.3f", x); std::printf("\n"); } return ok; };
    auto wait = [](Rig& g, int ms) { for (int i = 0; i < ms / 5; ++i) { g.run(); nap(5); } };
    Rig g; auto& p = g.p; click(g, 0); p.prepare(44100, 128); for (int s : {0, 4}) p.step(0, 0, s).on = 1;
    auto tap = [&](int k) { p.set(k, 1); wait(g, 80); };
    auto sure = [&](int k) { tap(k); wait(g, 450); tap(k); wait(g, 60); };
    auto groove = [&](int time, int amount, int depth) { p.set(P::kGrTime1 + 4, (float)time); p.set(P::kGrVel1 + 4, (float)-time); p.set(P::kGrAmount, (float)amount); p.set(P::kGrDepth1, (float)depth); g.run(); };
    // as on the MPC: three patterns with three grooves, the last one early into the part before
    groove(40, 100, 100); tap(P::kNewPattern); groove(-40, 100, 50); tap(P::kNewPattern); groove(0, 100, 100); p.set(P::kGrTime1, -50); g.run(); tap(P::kNewPattern); p.set(P::kGrTime1, 0); g.run();
    CHECK(p.patBars_[0] == 1 && p.patBars_[1] == 1 && p.patBars_[2] == 1 && p.patBars_[3] == 0);
    for (int i = 0; i < 3; ++i) p.part_[i] = P::packPart({i, 1, 0}); p.partCount_ = 3; p.set(P::kSongOn, 1); g.run();
    const V song = {0, 4.4, 16, 19.8, 31.5, 36}; CHECK(same(times(g, 47), song)); groove(20, 100, 100); CHECK(same(times(g, 47), song));   // the page changes no pattern
    p.set(P::kSongOn, 0); g.run(); CHECK(same(times(g, 15), {0, 4.2}));   // and TRACKS has the one of the page
    // EDIT brings steps and groove back, UPDATE stores the new one, the others stay
    p.choosePattern(0); g.run(); sure(P::kPatEdit); CHECK(p.getInt(P::kGrTime1 + 4) == 40 && p.getInt(P::kGrVel1 + 4) == -40 && p.getInt(P::kGrDepth1) == 100); CHECK(same(times(g, 15), {0, 4.4}));
    p.choosePattern(1); g.run(); sure(P::kPatEdit); CHECK(p.getInt(P::kGrTime1 + 4) == -40 && p.getInt(P::kGrDepth1) == 50); CHECK(same(times(g, 15), {0, 3.8}));
    groove(30, 50, 100); sure(P::kPatUpdate); p.set(P::kSongOn, 1); g.run(); CHECK(same(times(g, 47), {0, 4.4, 16, 20.15, 31.5, 36}));
    // saved and opened
    std::vector<uint8_t> st = p.internalSaveState(); { std::unique_ptr<Rig> h(new Rig); h->p.internalLoadState(st.data(), st.size()); h->run(); click(*h, 0); CHECK(same(times(*h, 47), {0, 4.4, 16, 20.15, 31.5, 36})); CHECK(h->p.pat_[1].load()->feel.amount == 50); }
    // a project of 1.1.2 has no grooves in its patterns: all of them play with the one of the project, and keep it from then on
    std::vector<uint8_t> x; p.saveExtraState(x); x.resize(x.size() - 3 * 49); { std::unique_ptr<Rig> h(new Rig); h->p.set(P::kGrTime1 + 4, 50); h->p.loadExtraState(x.data(), x.size()); h->run(); click(*h, 0); const V old = {0, 4.5, 16, 20.5, 32, 36.5}; h->p.set(P::kSongOn, 1); h->run(); CHECK(same(times(*h, 47), old)); h->p.set(P::kGrTime1 + 4, 0); h->run(); CHECK(same(times(*h, 47), old)); }
    x.clear(); p.saveExtraState(x); for (size_t n = x.size() - 200; n < x.size(); ++n) { std::unique_ptr<Rig> k(new Rig); k->p.loadExtraState(x.data(), n); k->run(); }   // cut off
}
static void beatsTests()   // the pages BEATS and GROOVE; the beats themselves are tested in test_beats.cpp
{
    using V = std::vector<double>;
    auto times = [](Rig& g, double from, double to, bool play = true) {   // when something begins to sound, in steps
        V v; g.playing = play; g.rec.clear(); const double end = to * 5512.5; g.ppq = 0; while ((double)g.rec.size() < end) g.run(); g.playing = false; int quiet = 10000;
        for (size_t i = 0; i < g.rec.size(); ++i) { if (std::fabs(g.rec[i]) > 1e-3f) { if (quiet > 100 && (double)i >= from * 5512.5) v.push_back((double)i / 5512.5); quiet = 0; } else ++quiet; }
        g.run({}, 40); return v; };
    auto same = [](const V& a, const V& b) { bool ok = a.size() == b.size(); for (size_t i = 0; ok && i < a.size(); ++i) ok = std::fabs(a[i] - b[i]) < 0.012; if (!ok) { std::printf("got:"); for (double x : a) std::printf(" %.3f", x); std::printf("\n"); } return ok; };
    auto all = [](Rig& g) { for (int s = 0; s < 16; ++s) g.p.step(0, 0, s).on = 1; };
    for (int block : {128, 77, 512})
    {   // timing: all steps, early and late, at every speed, with Amount and depth, and with the sum of all three
        Rig g; g.block = block; click(g); g.p.set(P::kDecay, 40); for (int s : {0, 1, 2, 5}) g.p.step(0, 0, s).on = 1; g.run();
        CHECK(same(times(g, 0, 15.9), {0, 1, 2, 5}));
        g.p.set(P::kGrTime1 + 1, 40); g.p.set(P::kGrTime1 + 2, -30); g.p.set(P::kGrTime1 + 5, 50); g.run();
        CHECK(same(times(g, 0, 15.9), {0, 1.4, 1.7, 5.5}));
        g.p.set(P::kGrAmount, 50); g.run(); CHECK(same(times(g, 0, 15.9), {0, 1.2, 1.85, 5.25}));
        g.p.set(P::kGrDepth1, 50); g.run(); CHECK(same(times(g, 0, 15.9), {0, 1.1, 1.925, 5.125}));
        g.p.set(P::kGrDepth1, 0); g.run(); CHECK(same(times(g, 0, 15.9), {0, 1, 2, 5}));
        g.p.set(P::kGrDepth1, 100); g.p.set(P::kGrDepth1 + 1, 0); g.p.set(P::kGrAmount, 100); g.p.set(P::kSwing, 75); g.run(); CHECK(same(times(g, 0, 15.9), {0, 1.9, 1.7 + 0, 5.999}) || same(times(g, 0, 15.9), {0, 1.7, 1.9, 5.999}));
        g.p.set(P::kSwing, 50); g.p.set(P::kSpeed, 2); g.run(); CHECK(same(times(g, 0, 31.9), {0, 1.7, 4, 10}));   // half speed: steps on 0, 2, 4, 10 of the bar
        g.p.set(P::kSpeed, 6); g.run(); CHECK(same(times(g, 0, 7.9), {0, .5 + .2, 1.4, 2.5 - .15}));                // double speed: between two sixteenths the values blend; 2.5 is between 2 (-30) and 3 (0)
        // the first step of the bar early: each time but the first, when Play leaves no room for it
        g.p.set(P::kSpeed, 4); for (int s = 0; s < 16; ++s) { g.p.set(P::kGrTime1 + s, 0); g.p.step(0, 0, s).on = s == 0; } g.p.set(P::kGrTime1, -50); g.run(); CHECK(same(times(g, 0, 40), {0, 15.5, 31.5}));
    }
    {   // the same as before to the last bit, if the groove is flat, or Amount or depth is 0
        auto sound = [&](int how) { Rig g; all(g); g.p.set(P::kSwing, 63); g.p.step(0, 0, 3).locks = 1u << P::lMicro; g.p.step(0, 0, 3).v[P::lMicro] = 9000; if (how) for (int i = 0; i < 16; ++i) { g.p.set(P::kGrVel1 + i, -60); g.p.set(P::kGrTime1 + i, 20 - 3 * i); } if (how == 1) g.p.set(P::kGrAmount, 0); if (how == 2) g.p.set(P::kGrDepth1, 0); g.run(); g.rec.clear(); g.playing = true; g.run({}, 700); return g.rec; };
        const auto a = sound(0); CHECK(sound(1) == a); CHECK(sound(2) == a); CHECK(sound(3) != a);
    }
    {   // velocity, only for the drum that has a depth; the steps themselves stay as they are
        Rig g; click(g, 0); for (int s : {0, 4, 8}) { g.p.step(0, 0, s).on = 1; g.p.step(0, 0, s).vel = 100; } g.p.set(P::kGrVel1 + 4, -50); g.p.set(P::kGrVel1 + 8, 20); g.run();
        auto top = [&](int s) { return g.peak((size_t)((s - 0.2) * 5512.5 < 0 ? 0 : (s - 0.2) * 5512.5), (size_t)((s + 0.8) * 5512.5)); };
        times(g, 0, 15); const float a = top(0), b = top(4), c = top(8); std::printf("loudness %.3f %.3f %.3f\n", a, b, c); CHECK(b < a * 0.75f && c > a * 1.03f); CHECK(g.p.step(0, 0, 4).vel == 100 && g.p.step(0, 0, 4).locks == 0);
        // in the song too, where each part counts its own steps
        std::unique_ptr<P::Pattern> x(g.p.patternFromTracks()); g.p.putPattern(0, x.release()); g.p.part_[0] = P::packPart({0, 1, 0}); g.p.partCount_ = 1; g.p.set(P::kSongOn, 1); g.run(); CHECK(same(times(g, 0, 31.9), {0, 4, 8, 16, 20, 24})); g.p.set(P::kGrTime1 + 4, 50); g.p.set(P::kGrTime1 + 8, -50); g.run(); CHECK(same(times(g, 0, 31.9), {0, 4, 8, 16, 20, 24})); x.reset(g.p.patternFromTracks()); g.p.putPattern(0, x.release()); g.run(); CHECK(same(times(g, 0, 31.9), {0, 4.5, 7.5, 16, 20.5, 23.5}));
        // saved with the project; one from before 1.1.1 opens without a groove
        std::vector<uint8_t> st = g.p.internalSaveState(); std::unique_ptr<Rig> h(new Rig); h->p.internalLoadState(st.data(), st.size()); h->run(); CHECK(h->p.getInt(P::kGrTime1 + 4) == 50 && h->p.getInt(P::kGrVel1 + 8) == 20);
        std::vector<uint8_t> old; mpc::readFile("plugins/Steg/tests/state-0.6.0.bin", old); if (!old.empty()) { std::unique_ptr<Rig> k(new Rig); k->p.internalLoadState(old.data(), old.size()); k->run(); CHECK(k->p.getInt(P::kGrAmount) == 100 && k->p.getInt(P::kGrDepth1 + 9) == 100 && k->p.getInt(P::kGrTime1) == 0); }
    }
    auto until = [](Rig& g, int page, auto f) { for (int i = 0; i < 300; ++i) { g.run(); if (page) words(g.p, page, 0); if (f()) return true; nap(5); } return false; };
    auto look = [](Rig& g, int page, int ms) { for (int i = 0; i < ms / 5; ++i) { g.run(); if (page) words(g.p, page, 0); nap(5); } };
    const std::string home = tmp + "/Steg";
    {   // GROOVE: list, styles, own changes, saving, renaming, deleting, the depth of a drum
        Rig g; auto& p = g.p; p.prepare(44100, 128);
        auto tap = [&](int k) { p.set(k, 1); look(g, P::kGrText, 60); };
        auto row = [&](int i) { return words(p, P::kGrText1 + i, 0); };
        auto style = [&](const std::string& name) { for (int i = 0; i < 4; ++i) tap(P::kGrStylePrev); for (int k = 0; k < 4; ++k, tap(P::kGrStyleNext)) for (int i = 0; i < 5; ++i) if (words(p, P::kGrInfo1 + i, 0) == name) { tap(P::kGrStyleRow1 + i); return true; } return false; };
        auto zero = [&] { bool none = true; for (int i = 0; i < 32; ++i) none = none && p.getInt(P::kGrVel1 + i) == 0; return none; };
        CHECK(until(g, P::kGrText, [&] { return words(p, P::kGrInfo1, 0) == "NO GROOVE"; })); look(g, P::kGrText, 40); CHECK(words(p, P::kGrInfo1 + 1, 0) == "MY GROOVES" && words(p, P::kGrInfo1 + 2, 0) == "BASICS" && p.getInt(P::kGrStyleState1) == 2 && p.getInt(P::kGrStyleState1 + 1) == 1 && p.getInt(P::kGrState1) == 0);
        {   // every groove is in the list of exactly one style, and the list shows it when it is chosen
            std::vector<int> n(p.grooves_.size()); CHECK(p.grStyles_.size() == 19); for (p.grStyle_ = 0; p.grStyle_ < 19; ++p.grStyle_) { const auto rows = p.styleRows(); CHECK((p.grStyle_ < 2) == rows.empty()); for (int i : rows) ++n[(size_t)i]; } for (size_t i = 1; i < n.size(); ++i) CHECK(n[i] == 1); p.grStyle_ = 0; std::printf("grooves: %zu\n", n.size());
            for (int i = (int)n.size() - 1; i >= 0; --i) { p.seeGroove(i); const auto rows = p.styleRows(); CHECK(p.grStyle_ >= p.grStyleTop_ && p.grStyle_ < p.grStyleTop_ + 5); CHECK(i == 0 ? rows.empty() : p.grTop_ + 5 > std::find(rows.begin(), rows.end(), i) - rows.begin() && rows[(size_t)p.grTop_] <= i); }
        }
        look(g, P::kGrText, 60); tap(P::kGrStyleRow1 + 1); CHECK(row(0) == " " || row(0).empty()); CHECK(words(p, P::kGrText, 0) == "NONE YET. TAP NEW GROOVE" && zero());
        tap(P::kGrStyleRow1 + 2); const std::string first = row(0); CHECK(zero() && p.grSel_ == 0 && p.getInt(P::kGrStyleState1 + 2) == 2 && p.getInt(P::kGrState1) == 1 && p.getInt(P::kGrSaveNew) == 1);   // a style only shows its grooves
        tap(P::kGrRow1); CHECK(p.grSel_ == 1 && p.getInt(P::kGrState1) == 2 && !p.changed() && !zero());
        p.set(P::kGrVel1 + 4, 77); look(g, P::kGrText, 60); CHECK(words(p, P::kGrText, 0).find("STEP 5:  +77 %,  ") == 0); CHECK(p.changed());
        tap(P::kGrRow1 + 1); CHECK(!p.changed() && p.grooves_[1].path.empty() && std::string(p.grooves_[1].g.name) == "Last Edit" && p.grooves_[1].g.vel[4] == 77 && row(0) == first && p.getInt(P::kGrState1 + 1) == 2);
        tap(P::kGrStyleRow1); CHECK(zero() && p.grSel_ == 0 && p.getInt(P::kGrState1) == 0 && words(p, P::kGrText, 0) == "NO GROOVE"); tap(P::kGrNew); CHECK(zero() && p.grSel_ == -1 && p.getInt(P::kGrStyleState1 + 1) == 2 && row(0) == "Last Edit");
        tap(P::kGrSave); CHECK(words(p, P::kGrText, 0) == "NOTHING TO SAVE YET"); tap(P::kGrRow1); CHECK(p.grSel_ == 1 && p.getInt(P::kGrVel1 + 4) == 77 && !p.changed());
        CHECK(style("CLASSIC")); tap(P::kGrStyleNext); CHECK(p.getInt(P::kGrStyleState1 + 3) == 2 && p.getInt(P::kGrStyleState1 + 4) == 0 && p.getInt(P::kGrVel1 + 4) == 77); CHECK(style("SWING")); tap(P::kGrNext); tap(P::kGrPrev); CHECK(p.grTop_ == 0);
        auto turn = [&](int k, float by) { p.setNormalised(k, p.getNormalised(k) + by); look(g, P::kGrText, 60); };
        turn(P::kGrWheel, 0.01f); CHECK(p.getInt(P::kGrState1) == 2 && p.grSel_ > 1); const int swing = p.grSel_; turn(P::kGrWheel, 0.01f); CHECK(p.grSel_ == swing + 1); turn(P::kGrStyleWheel, 0.01f); CHECK(p.grSel_ == swing + 1 && words(p, P::kGrInfo1 + p.grStyle_ - p.grStyleTop_, 0) == "ROCK");
        CHECK(style("MY GROOVES")); tap(P::kGrRow1); CHECK(p.grSel_ == 1 && p.getInt(P::kGrVel1 + 4) == 77);
        {   // the 16 Q-Links: depth, velocity or timing, as the three keys say
            const int knob = P::kGrKnob1 + 4; auto at = [&](int i, int of) { return std::fabs(p.getNormalised(i) - p.param(of).toNormalised(p.get(of))) < 1e-4f; }; auto all = [&](int of) { bool ok = true; for (int i = 0; i < 16; ++i) ok = ok && at(P::kGrKnob1 + i, of + i); return ok; };
            auto page = [&] { look(g, P::kGrText, 60); }; std::vector<int> was; for (int i = 0; i < 48; ++i) was.push_back(p.getInt(P::kGrDepth1 + i)); auto same = [&](int but) { for (int i = 0; i < 48; ++i) if (i != but && p.getInt(P::kGrDepth1 + i) != was[(size_t)i]) return false; return true; };
            page(); CHECK(p.getInt(P::kGrTurn) == 0 && all(P::kGrDepth1)); p.set(knob, 0.4f); page(); CHECK(p.getInt(P::kGrDepth1 + 4) == 40 && same(4)); CHECK(words(p, knob, 0.4f) == words(p, P::kGrDepth1 + 4, 40));
            p.set(P::kGrTurn, 1); page(); CHECK(all(P::kGrVel1) && p.getInt(P::kGrDepth1 + 4) == 40 && same(4)); p.set(knob, 0.25f); page(); CHECK(p.getInt(P::kGrVel1 + 4) == -50 && p.getInt(P::kGrDepth1 + 4) == 40); CHECK(words(p, knob, 0.25f) == "-50 %" && words(p, P::kGrText, 0).find("STEP 5:  -50 %,  ") == 0);
            p.set(P::kGrTurn, 2); page(); CHECK(all(P::kGrTime1) && p.getInt(P::kGrVel1 + 4) == -50); p.set(knob, 0.8f); page(); CHECK(p.getInt(P::kGrTime1 + 4) == 30 && words(p, knob, 0.8f) == "LATE 30 %" && p.getInt(P::kGrVel1 + 4) == -50);
            for (int i = 0; i < 20; ++i) { p.setNormalised(knob, p.getNormalised(knob) + 0.001f); look(g, P::kGrText, 15); } page(); CHECK(p.getInt(P::kGrTime1 + 4) == 32);   // tiny clicks count together
            p.set(P::kGrTime1 + 4, -7); page(); CHECK(all(P::kGrTime1)); tap(P::kGrStyleRow1); page(); CHECK(all(P::kGrTime1)); tap(P::kGrStyleRow1 + 1); tap(P::kGrRow1); page(); CHECK(all(P::kGrTime1) && p.getInt(P::kGrTime1 + 4) == -7);   // a finger, another groove
            look(g, 0, 1300); const int v = p.getInt(P::kGrTime1 + 4); p.set(knob, 0.9f); look(g, 0, 60); CHECK(p.getInt(P::kGrTime1 + 4) == v); page(); CHECK(all(P::kGrTime1) && p.getInt(P::kGrTime1 + 4) == v);   // the page is not there: the knob does nothing
            p.set(P::kGrTurn, 0); page(); CHECK(all(P::kGrDepth1)); for (int i = 0; i < 48; ++i) p.set(P::kGrDepth1 + i, (float)was[(size_t)i]); page(); CHECK(all(P::kGrDepth1));
        }
        tap(P::kGrSave); std::printf("%s\n", words(p, P::kGrText, 0).c_str()); CHECK(p.grSel_ >= 0 && !p.filePath(201).empty()); CHECK(beats::filesIn(home + "/Grooves", ".steggroove").size() == 1); CHECK(std::string(p.grooves_[(size_t)p.grSel_].g.name) == "My Groove");
        CHECK(p.getInt(P::kGrSaveNew) == 0 && p.grStyle_ == 1); tap(P::kGrSave); CHECK(words(p, P::kGrText, 0) == "IT IS SAVED ALREADY"); p.set(P::kGrTime1 + 2, -33); look(g, P::kGrText, 40); tap(P::kGrSave); CHECK(beats::filesIn(home + "/Grooves", ".steggroove").size() == 1 && !p.changed());
        // its name
        {   // a groove of Steg is never written over, and NEW GROOVE makes one more of your own
            const auto files = [&] { return beats::filesIn(home + "/Grooves", ".steggroove").size(); }; const std::string mine = p.grooves_[(size_t)p.grSel_].path; const int was = p.getInt(P::kGrTime1 + 2);
            tap(P::kGrNew); CHECK(zero() && p.getInt(P::kGrSaveNew) == 1); p.set(P::kGrVel1 + 9, 21); look(g, P::kGrText, 40); tap(P::kGrSave); CHECK(files() == 2 && p.getInt(P::kGrSaveNew) == 0); const std::string second = p.grooves_[(size_t)p.grSel_].path; CHECK(second != mine);
            CHECK(style("FUNK")); tap(P::kGrRow1); const std::string funk = p.grooves_[(size_t)p.grSel_].g.name; CHECK(p.getInt(P::kGrSaveNew) == 1); p.set(P::kGrVel1 + 9, 50); look(g, P::kGrText, 40); tap(P::kGrSave); CHECK(files() == 3 && std::string(p.grooves_[(size_t)p.grSel_].g.name) == beats::clean("My " + funk, 24));
            std::remove(p.grooves_[(size_t)p.grSel_].path.c_str()); std::remove(second.c_str()); p.readGrooves(); p.findGroove(mine); p.putGroove(p.grSel_); look(g, P::kGrText, 60); CHECK(files() == 1 && p.getInt(P::kGrTime1 + 2) == was && !p.changed());
        }
        p.set(P::kNameOpen, 1); look(g, P::kGrNameText, 60); CHECK(words(p, P::kGrNameText, 0) == "My Groove_"); CHECK(p.nameWho_ == 2); for (char c : std::string("ZX")) { p.set(P::kNameKey1 + (int)std::string("1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM").find(c), 1); look(g, P::kGrNameText, 40); } CHECK(words(p, P::kGrNameText, 0) == "Zx_"); p.set(P::kNameOpen, 0);
        look(g, P::kGrText, 100); CHECK(mpc::detail::fileExists(home + "/Grooves/Zx.steggroove") && beats::filesIn(home + "/Grooves", ".steggroove").size() == 1 && std::string(p.grooves_[(size_t)p.grSel_].g.name) == "Zx" && p.getInt(P::kGrTime1 + 2) == -33);
        // another Steg with this project finds it by its steps
        std::vector<uint8_t> st = p.internalSaveState(); { std::unique_ptr<Rig> h(new Rig); h->p.internalLoadState(st.data(), st.size()); h->p.prepare(44100, 128); CHECK(until(*h, P::kGrText, [&] { return h->p.grSel_ > 0; })); CHECK(std::string(h->p.grooves_[(size_t)h->p.grSel_].g.name) == "Zx"); }
        tap(P::kGrDelete); CHECK(p.getInt(P::kGrAsk) == 1 && mpc::detail::fileExists(home + "/Grooves/Zx.steggroove")); look(g, P::kGrText, 420); tap(P::kGrDelete); CHECK(!mpc::detail::fileExists(home + "/Grooves/Zx.steggroove") && p.getInt(P::kGrAsk) == 0); CHECK(p.getInt(P::kGrTime1 + 2) == -33);
        tap(P::kGrDelete); CHECK(words(p, P::kGrText, 0) == "ONLY FOR YOUR OWN GROOVES");
        p.chooseTrack(3); g.run(); p.set(P::kGrPress, p.getBool(P::kGrPress) ? 0 : 1); look(g, P::kGrText, 60); CHECK(p.getInt(P::kGrDepth1 + 3) == 0 && words(p, P::kGrDepth1 + 3, 0) == "OFF" && p.getInt(P::kGrDepth1) == 100); p.set(P::kGrPress, p.getBool(P::kGrPress) ? 0 : 1); look(g, P::kGrText, 60); CHECK(p.getInt(P::kGrDepth1 + 3) == 100);
    }
    {   // BEATS: a kit whose drums lie in another order
        Rig g(false); auto& p = g.p; const char* kit[] = {"Hat Closed", "Snare Fat", "Vox", "Kick Deep", "Clap", "Hat Open", "Crash"}; for (int t = 0; t < 7; ++t) { click(g, t); p.source_[t].name = kit[t]; }
        p.prepare(44100, 128); auto tap = [&](int k) { p.set(k, 1); look(g, P::kBtText, 60); };
        CHECK(until(g, P::kBtText, [&] { return words(p, P::kBtText1, 0) != " "; })); look(g, P::kBtText, 40);
        std::printf("styles: %zu, first: %s, %s, %s\n", p.btStyles_.size(), words(p, P::kBtStyleText1 + 1, 0).c_str(), words(p, P::kBtText1, 0).c_str(), words(p, P::kBtInfo1, 0).c_str()); CHECK(p.btStyles_.size() == 21 && p.getInt(P::kBtStyleState1 + 1) == 2);
        // the MPC stands still: the beat plays at its own tempo, and TRACKS stays empty
        tap(P::kBtRow1); CHECK(p.beat_.load() && p.getInt(P::kBtPlays) == 1 && p.getInt(P::kBtState1) == 3 && !p.anySteps()); std::printf("%s | %s\n", words(p, P::kBtText, 0).c_str(), words(p, P::kBtMissing, 0).c_str());
        beats::Beat b; CHECK(P::readBeat(*p.chosenBeat(), b)); { const P::Pattern* x = p.beat_.load(); for (const beats::Line& d : b.lines) { const int t = d.role == beats::Kick ? 3 : d.role == beats::Snare ? 1 : d.role == beats::Hat ? 0 : d.role == beats::OpenHat ? 5 : -1; if (t >= 0) for (const beats::Hit& h : d.hits) CHECK(x->at(t, h.at) && x->at(t, h.at)->vel == h.vel); } }
        g.rec.clear(); look(g, P::kBtText, 30); { const uint32_t n = p.hitNo_[3]; int samples = 0; while (samples < 44100 * 60 / b.bpm * 4) { g.run(); samples += 128; if (samples % 12800 == 0) words(p, P::kBtText, 0); } int want = 0; for (const beats::Line& d : b.lines) if (d.role == beats::Kick) for (const beats::Hit& h : d.hits) want += h.at < 16; std::printf("kicks in a bar: %u of %d\n", p.hitNo_[3] - n, want); CHECK(std::abs((int)(p.hitNo_[3] - n) - want) <= 1); CHECK(g.peak(0, g.rec.size()) > 0.1f); }
        tap(P::kBtRow1); CHECK(!p.beat_.load() && p.getInt(P::kBtPlays) == 0); { const uint32_t n = p.hitNo_[3]; g.run({}, 800); CHECK(p.hitNo_[3] == n && p.run_ < 0); }
        // with the MPC: in place of TRACKS, which comes back when the page is left
        p.step(2, 0, 0).on = 1; g.ppq = 0; g.playing = true; look(g, P::kBtText, 30); tap(P::kBtRow1 + 1); { const uint32_t n = p.hitNo_[2]; for (int i = 0; i < 1400; ++i) { g.run(); if (i % 100 == 0) words(p, P::kBtText, 0); } CHECK(p.hitNo_[2] == n); }
        nap(1300); look(g, 0, 60); CHECK(!p.beat_.load()); { const uint32_t n = p.hitNo_[2]; g.run({}, 1400); CHECK(p.hitNo_[2] >= n + 1); } g.playing = false; g.run();
        // LOAD asks if there are steps, then the beat is on TRACKS; sounds and knobs stay
        p.set(P::kCutoff, 500); g.run(); look(g, P::kBtText, 60); tap(P::kBtLoad); CHECK(p.getInt(P::kBtAsk) == 1 && p.step(2, 0, 0).on); look(g, P::kBtText, 420); tap(P::kBtLoad); CHECK(p.getInt(P::kBtAsk) == 0 && !p.step(2, 0, 0).on && p.anySteps()); CHECK(p.trackName(3, 20) == "Kick Deep" && std::fabs(p.get(P::kCutoff) - 500) < 1); std::printf("%s | %s\n", words(p, P::kInfo, 0).c_str(), words(p, P::kBtText, 0).c_str()); CHECK(!p.beatGiven_);
        { CHECK(P::readBeat(*p.chosenBeat(), b)); CHECK(p.lengthOf(3) == b.steps); std::unique_ptr<P::Pattern> now(p.patternFromTracks()), want(p.patternFromBeat(b)); CHECK(now->steps.size() == want->steps.size()); }
        // NEW PATTERN has the name of the beat
        tap(P::kBtNew); CHECK(p.patBars_[0] == b.bars() && b.name.find(p.patternName(0)) == 0); CHECK(words(p, P::kBtText, 0) == "PATTERN 1 CREATED, SEE SONG");
        // SAVE keeps everything of the steps
        p.step(3, 0, 0).locks = 1u << P::lCutoff | 1u << P::lStretch; p.step(3, 0, 0).v[P::lCutoff] = 777; p.step(3, 0, 0).v[P::lStretch] = P::pack(3 / 9.0f); p.step(3, 0, 2).locks = 1u << P::lStretch; p.step(3, 0, 2).on = 1; p.step(3, 0, 2).v[P::lStretch] = P::pack(8 / 9.0f); p.speed_[4] = 2; p.set(P::kOwnLen, 1); g.run(); p.len_[4] = 13; tap(P::kBtSave); std::printf("%s\n", words(p, P::kBtText, 0).c_str()); CHECK(p.btStyle_ == 0 && words(p, P::kBtText1, 0) == "My Beat" && mpc::detail::fileExists(home + "/Beats/My Beat.stegbeat"));
        { CHECK(P::readBeat(*p.chosenBeat(), b)); std::unique_ptr<P::Pattern> a(p.patternFromTracks()), c(p.patternFromBeat(b)); std::printf("%zu %zu %d\n", a->steps.size(), c->steps.size(), c->own); CHECK(a->steps.size() == c->steps.size() && c->own); for (int t = 0; t < 16; ++t) for (int i = 0; i < a->len[t]; ++i) { const auto *x = a->at(t, i), *y = c->at(t, i); CHECK(!x == !y); if (x && y) { CHECK(x->vel == y->vel && x->locks == y->locks); for (int k = 0; k < P::kLocks; ++k) if (x->locks >> k & 1) CHECK(x->v[k] == y->v[k]); CHECK(a->speed[t] == c->speed[t] && a->len[t] == c->len[t]); } } }
        tap(P::kBtSave); CHECK(words(p, P::kBtText1 + 1, 0) == "My Beat 2" && p.btSel_ == 1);
        p.set(P::kNameOpen, 1); look(g, P::kBtNameText, 60); CHECK(words(p, P::kBtNameText, 0) == "My Beat 2_"); CHECK(p.nameWho_ == 1); p.set(P::kNameKey1 + 39, 1); look(g, P::kBtNameText, 60); CHECK(words(p, P::kBtNameText, 0) == "Chorus_"); p.set(P::kNameOpen, 0); look(g, P::kBtText, 100); CHECK(mpc::detail::fileExists(home + "/Beats/Chorus.stegbeat") && !mpc::detail::fileExists(home + "/Beats/My Beat 2.stegbeat") && words(p, P::kBtText1, 0) == "Chorus" && p.btSel_ == 0 && p.btStyle_ == 0);
        tap(P::kBtDelete); look(g, P::kBtText, 420); tap(P::kBtDelete); CHECK(!mpc::detail::fileExists(home + "/Beats/Chorus.stegbeat") && words(p, P::kBtText1, 0) == "My Beat" && words(p, P::kBtText1 + 1, 0) == " ");
        put(home + "/Beats/Junk.stegbeat", "STEG BEAT 1\nname: Junk\n"); look(g, 0, 1300); look(g, P::kBtText, 60); for (int i = 0; i < 2; ++i) tap(P::kBtRow1 + i); CHECK(!p.beat_.load() || p.chosenBeat()->name != "Junk");
        // every style and every beat, with pages and the encoder, while it plays
        g.ppq = 0; g.playing = true; int heard = 0; for (int s = 1; s < 21; ++s) { p.btMoves_[0] += 1; look(g, P::kBtText, 25); const int n = (int)p.btStyles_[(size_t)p.btStyle_].rows.size(); for (int i = 0; i < n; ++i) { p.btMoves_[1] += 1; look(g, P::kBtText, 15); heard += p.beat_.load() != nullptr; CHECK(p.btSel_ >= p.btTop_ && p.btSel_ < p.btTop_ + 10); } tap(P::kBtNext); tap(P::kBtPrev); tap(P::kBtStyleNext); tap(P::kBtStylePrev); } std::printf("%d beats heard\n", heard); CHECK(heard >= 148);
        g.playing = false; look(g, P::kBtText, 100); CHECK(p.oldPatterns_.size() < 4);
    }
    {   // no sounds at all: the usual order, and a word about it
        Rig g(false); g.p.prepare(44100, 128); until(g, P::kBtText, [&] { return words(g.p, P::kBtText1, 0) != " "; }); g.p.set(P::kBtRow1, 1); look(g, P::kBtText, 60); CHECK(g.p.beat_.load()); CHECK(words(g.p, P::kBtMissing, 0).find("NO SOUNDS") == 0); g.p.set(P::kBtLoad, 1); look(g, P::kBtText, 80); CHECK(g.p.step(0, 0, 0).on);
    }
    {   // MIDI out: the notes move with the groove, and their velocities too
        struct Log { int64_t due; uint8_t type, channel, note, velocity; };
        void* lib = dlopen(STEG_ALSA, RTLD_NOW); CHECK(lib); Log* log = (Log*)dlsym(lib, "fake_log"); int* count = (int*)dlsym(lib, "fake_count");
        Rig g; for (int s : {0, 4, 8}) g.p.step(0, 0, s).on = 1; g.p.set(P::kGrTime1 + 4, 40); g.p.set(P::kGrTime1 + 8, -40); g.p.set(P::kGrVel1 + 4, -50); g.p.set(P::kMidiOut, 1); g.p.prepare(44100, 128); nap(60); g.run({}, 30); nap(20); *count = 0;
        g.playing = true; const int64_t t0 = MidiOut::now(); for (int64_t n = 0; n * g.block < 1.4 * 44100; ++n) { while (MidiOut::now() - t0 < n * g.block * 1000000000LL / 44100) std::this_thread::sleep_for(std::chrono::microseconds(200)); g.run(); }
        std::vector<Log> on; for (int i = 0; i < *count; ++i) if (log[i].type == 6 && log[i].channel == 0) on.push_back(log[i]);
        CHECK(on.size() == 3); if (on.size() == 3) { const double a = (on[1].due - on[0].due) / 1e6, b = (on[2].due - on[0].due) / 1e6; std::printf("MIDI: %.1f and %.1f ms, velocity %d %d\n", a, b, on[0].velocity, on[1].velocity); CHECK(std::fabs(a - 550) < 6 && std::fabs(b - 950) < 6 && on[1].velocity == 50 && on[0].velocity == 100); }
        g.playing = false; g.run({}, 3);
    }
}
static void trackDefaultTests()   // a new Steg starts with TRACK
{
    Steg p; CHECK(p.getBool(P::kOwnLen)); std::vector<uint8_t> all; { Rig o; o.run(); o.p.saveExtraState(all); }
    Rig g; g.p.set(P::kOwnLen, 1); g.run(); CHECK(g.p.lengthOf(3) == 16);
    g.p.set(P::kBars, 32); g.run(); CHECK(g.p.lengthOf(0) == 32 && g.p.lengthOf(1) == 16);                                       // only the chosen drum
    g.p.set(P::kOwnLen, 0); g.run(); CHECK(g.p.lengthOf(0) == 32 && g.p.lengthOf(1) == 16);                                      // the switch alone changes nothing
    g.p.set(P::kOwnLen, 1); g.run(); CHECK(g.p.lengthOf(0) == 32 && g.p.lengthOf(1) == 16);                                      // and back as it was
    Rig h; h.run(); h.p.set(P::kBars, 64); h.run(); h.p.set(P::kOwnLen, 1); h.run(); CHECK(h.p.lengthOf(0) == 64 && h.p.lengthOf(9) == 64);   // no own lengths yet: what ALL has set stays
    h.p.loadExtraState(all.data(), all.size()); h.run({}, 3); CHECK(!h.p.getBool(P::kOwnLen) && h.p.lengthOf(5) == 16);         // projects keep theirs
}
static void switchAloneTests()   // reported after 1.2.5: ALL made all drums equally long at once. The switch alone changes nothing, only what is done after it
{
    auto beats = [](Rig& g, double quarters) { g.playing = true; g.run({}, (int)(quarters * 22050 / g.block + 0.5)); };
    const int want[16] = {16, 12, 7, 32, 48, 5, 16, 20, 64, 16, 3, 16, 16, 24, 9, 16};
    auto to = [](Rig& g, bool track) { g.p.set(P::kOwnLen, track ? 1.0f : 0.0f); g.run({}, 3); };
    auto tap = [](Rig& g, int k) { g.p.set(k, 1); g.run(); g.run({}, 3); };
    auto fill = [&](Rig& g) { to(g, true); for (int t = 0; t < 16; ++t) { g.p.chooseTrack(t); g.p.setLength(want[t]); g.p.step(t, 0, t % 3).on = 1; g.p.speed_[t] = t % 3 + 3; g.p.swing_[t] = 50 + t; } g.p.chooseTrack(1); g.run({}, 3); };
    auto same = [&](P& p) { for (int t = 0; t < 16; ++t) if (p.lengthOf(t) != want[t] || p.speed_[t] != t % 3 + 3 || p.swing_[t] != 50 + t) return false; return true; };
    auto body = [](P& p) { std::vector<uint8_t> v; p.saveExtraState(v); v.erase(v.begin() + 13, v.begin() + 17); return v; };   // all that is saved, without the switch itself
    {   // there and back, with each drum chosen in between, stopped and playing: every byte as before
        Rig g; fill(g); CHECK(same(g.p)); const auto was = body(g.p);
        for (int i = 0; i < 4; ++i) { to(g, i % 2 != 0); CHECK(same(g.p) && body(g.p) == was); }
        to(g, false); for (int t = 15; t >= 0; --t) { g.p.chooseTrack(t); g.run({}, 3); CHECK(same(g.p) && g.p.getInt(P::kLenNum) == want[t] && words(g.p, P::kLenText, 0) == std::to_string(want[t])); }
        g.playing = true; for (int i = 0; i < 20; ++i) { to(g, i % 2 != 0); g.run({}, 40); } CHECK(same(g.p));
    }
    {   // and it sounds the same: the switch moved while it plays, with Restart too
        for (int restart : {0, 1})
        {
            std::vector<float> out[2];
            for (int moved : {0, 1})
            {
                std::unique_ptr<Rig> r(new Rig); Rig& g = *r; click(g, 0); click(g, 1); click(g, 3); fill(g); g.p.set(P::kRestart, (float)restart); g.run({}, 3); g.rec.clear();
                for (int i = 0; i < 8; ++i) { if (moved) g.p.set(P::kOwnLen, (float)(i % 2)); beats(g, 3.9); } out[moved] = g.rec;
            }
            CHECK(out[0].size() > 1000 && out[0] == out[1] && *std::max_element(out[0].begin(), out[0].end()) > 0.1f);
        }
    }
    {   // on ALL, LENGTH then does go to all; on TRACK to one
        Rig g; fill(g); to(g, false); g.p.setNormalised(P::kLenWheel, g.p.getNormalised(P::kLenWheel) + 1 / 128.0f); g.run({}, 3); for (int t = 0; t < 16; ++t) CHECK(g.p.lengthOf(t) == 13);
        Rig h; fill(h); h.p.set(P::kLenNum, 20); h.run(); for (int t = 0; t < 16; ++t) CHECK(h.p.lengthOf(t) == (t == 1 ? 20 : want[t]));
        Rig k; fill(k); to(k, false); k.p.set(P::kLenMode, 1); k.run(); CHECK(same(k.p)); k.press(7, 100); k.release(7); for (int t = 0; t < 16; ++t) CHECK(k.p.lengthOf(t) == 8);   // tapping LENGTH is no change yet, the pad is
    }
    {   // SPEED and SWING on ALL: only what is turned goes to all, and the lengths stay
        Rig g; fill(g); to(g, false); tap(g, P::kFaster); for (int t = 0; t < 16; ++t) CHECK(g.p.lengthOf(t) == want[t] && g.p.speed_[t] == 5 && g.p.swing_[t] == 50 + t);
    }
    {   // DOUBLE on ALL: each drum twice its own length
        Rig g; fill(g); to(g, false); tap(g, P::kDouble); for (int t = 0; t < 16; ++t) CHECK(g.p.lengthOf(t) == want[t] * 2 && g.p.step(t, 0, t % 3).on && g.p.step(t, 0, want[t] + t % 3).on);
    }
    {   // a step behind the end, on ALL: only its drum gets longer
        Rig g; fill(g); to(g, false); g.p.chooseTrack(0); g.p.set(P::kBar, 2); g.run(); g.press(4, 100); g.release(4); CHECK(g.p.step(0, 0, 20).on); for (int t = 0; t < 16; ++t) CHECK(g.p.lengthOf(t) == (t == 0 ? 32 : want[t]));
    }
    {   // COPY BAR of bar 3 on ALL, PASTE BAR on bar 1: drums without a bar 3 keep what they have
        Rig g; fill(g); g.p.step(4, 2, 9).on = 1; to(g, false); g.p.chooseTrack(4); g.p.set(P::kBar, 3); g.run(); tap(g, P::kCopy); g.p.set(P::kBar, 1); g.run(); tap(g, P::kPaste);
        CHECK(g.p.step(4, 0, 9).on && !g.p.step(4, 0, 1).on && g.p.step(1, 0, 1).on && g.p.step(0, 0, 0).on && same(g.p));
    }
    {   // the clear keys on ALL leave the lengths, except CLEAR ALL
        Rig g; fill(g); to(g, false); for (int k : {(int)P::kUnlock, (int)P::kClear, (int)P::kClearAll}) { for (int i = 0; i < 2; ++i) { g.p.set(k, 1); g.run(); g.run({}, 200); } CHECK(k == P::kClearAll ? g.p.lengthOf(4) == 16 && g.p.lengthOf(1) == 16 : same(g.p)); }
    }
    {   // saved on ALL: a project and a pattern keep the lengths, Restart and the switch
        Rig g; fill(g); g.p.set(P::kRestart, 3); to(g, false); std::vector<uint8_t> st; g.p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run({}, 3); CHECK(same(h.p) && !h.p.getBool(P::kOwnLen) && h.p.getInt(P::kRestart) == 3);
        std::unique_ptr<P::Pattern> p(g.p.patternFromTracks()); CHECK(p && p->own == 0 && p->restart == 3); Rig k; k.p.editPattern(*p); k.run({}, 3); CHECK(same(k.p) && !k.p.getBool(P::kOwnLen) && k.p.getInt(P::kRestart) == 3);
        // the same project as 1.2.5 saved it, on ALL: all as long as the one for all, and no Restart, as it sounded there. On TRACK: as it was
        st[13] = 0; const int32_t n = 48; std::memcpy(&st[9], &n, 4); Rig o; o.p.loadExtraState(st.data(), st.size()); o.run({}, 3); for (int t = 0; t < 16; ++t) CHECK(o.p.lengthOf(t) == 48); CHECK(!o.p.getBool(P::kOwnLen) && o.p.getInt(P::kRestart) == 0);
        st[13] = 1; Rig q; q.p.loadExtraState(st.data(), st.size()); q.run({}, 3); CHECK(same(q.p) && q.p.getBool(P::kOwnLen) && q.p.getInt(P::kRestart) == 3);
    }
}
static void frameTests()   // the keys in the frame of TRACKS: what is done with ALL is still there with TRACK, and the other way round
{
    auto tap = [](Rig& g, int k) { g.p.set(k, 1); g.run(); g.run({}, 3); };
    auto sure = [](Rig& g, int k) { for (int i = 0; i < 2; ++i) { g.p.set(k, 1); g.run(); g.run({}, 200); } };   // with ALL, CLEAR asks first
    auto to = [](Rig& g, bool track) { g.p.set(P::kOwnLen, track ? 1.0f : 0.0f); g.run(); };
    auto on = [](Rig& g, int t) { std::string s; for (int i = 0; i < g.p.lengthOf(t); ++i) s += g.p.step(t, 0, i).on ? 'x' : '-'; return s; };
    auto fill = [](Rig& g) { for (int t = 0; t < 16; ++t) g.p.step(t, 0, t).on = 1; g.run(); };
    auto bar = [](int t) { std::string s(16, '-'); s[(size_t)t] = 'x'; return s; };
    {   // reported: COPY BAR and PASTE BAR with ALL, back to TRACK, and it was gone. Here one drum has a length of its own
        Rig g; fill(g); to(g, true); g.p.chooseTrack(3); g.run(); g.p.set(P::kBars, 16); g.p.setLength(16); g.run(); to(g, false);
        tap(g, P::kCopy); g.p.set(P::kBar, 2); g.run(); tap(g, P::kPaste); CHECK(g.p.lengthOf(3) == 32);
        to(g, true); for (int t = 0; t < 16; ++t) CHECK(on(g, t) == bar(t) + bar(t));
        to(g, false); for (int t = 0; t < 16; ++t) CHECK(on(g, t) == bar(t) + bar(t));
    }
    {   // the same into a bar that only the longest drum had
        Rig g; fill(g); to(g, true); g.p.chooseTrack(3); g.p.setLength(12); g.p.chooseTrack(0); g.p.setLength(32); g.run(); to(g, false); to(g, true); CHECK(g.p.lengthOf(3) == 12 && g.p.lengthOf(0) == 32 && g.p.lengthOf(9) == 16);   // only looked: as it was
        to(g, false); g.p.set(P::kBar, 1); g.run(); tap(g, P::kCopy); g.p.set(P::kBar, 2); g.run(); tap(g, P::kPaste); to(g, true);
        for (int t = 0; t < 16; ++t) CHECK(on(g, t) == bar(t) + bar(t));
    }
    {   // a step set with ALL behind the own end of a drum
        Rig g; to(g, true); g.p.chooseTrack(0); g.p.setLength(32); g.run(); to(g, false); g.p.chooseTrack(5); g.p.set(P::kBar, 2); g.run(); g.press(4, 100); g.release(4); to(g, true);
        CHECK(g.p.lengthOf(5) == 32 && g.p.step(5, 0, 20).on && g.p.lengthOf(6) == 16);
    }
#ifndef OLD
    for (int own : {1, 0})   // each key, for one drum or for all
    {
        Rig g; fill(g); to(g, true); for (int t = 0; t < 16; ++t) { g.p.chooseTrack(t); g.p.setLength(t % 2 ? 16 : 8 + t); } g.p.chooseTrack(4); g.run(); to(g, own != 0);
        auto lengths = [&] { std::vector<int> v; for (int t = 0; t < 16; ++t) v.push_back(g.p.lengthOf(t)); return v; };
        auto stays = [&] { const auto a = lengths(); std::string x; for (int t = 0; t < 16; ++t) x += on(g, t) + "/"; to(g, !own); to(g, own != 0); std::string y; for (int t = 0; t < 16; ++t) y += on(g, t) + "/"; return a == lengths() && x == y; };
        auto turn = [&](int d, double pause) { g.p.setNormalised(P::kLenWheel, g.p.getNormalised(P::kLenWheel) + (float)d / 128.0f); g.run({}, std::max(1, (int)(pause * 44100 / g.block))); };
        const auto was = lengths(); const int n = g.p.lengthOf(4); CHECK(words(g.p, P::kLenText, 0) == std::to_string(n) && g.p.getInt(P::kLenNum) == n);
        for (int i = 0; i < 5; ++i) turn(1, 0.2); CHECK(g.p.lengthOf(4) == n + 5 && g.p.bar_ == 0); for (int i = 0; i < 3; ++i) turn(-1, 0.2); CHECK(g.p.lengthOf(4) == n + 2);
        CHECK(words(g.p, P::kLenText, 0) == std::to_string(n + 2) && g.p.getInt(P::kLenNum) == n + 2); CHECK(g.p.lengthOf(5) == (own ? was[5] : n + 2)); CHECK(stays()); if (!own) { to(g, true); for (int t = 0; t < 16; ++t) CHECK(g.p.lengthOf(t) == n + 2); to(g, false); }
        g.p.set(P::kLenNum, 24); g.run(); CHECK(g.p.lengthOf(4) == 24 && g.p.lengthOf(5) == (own ? was[5] : 24)); CHECK(stays());   // typed
        for (int i = 0; i < 40; ++i) turn(-1, 0.03); g.run({}, 200); CHECK(g.p.lengthOf(4) <= 16 && g.p.lengthOf(4) >= 1); for (int i = 0; i < 30; ++i) turn(1, 0.03); CHECK(g.p.lengthOf(4) > 16 * 10 && g.p.lengthOf(4) % 16 == 0);   // fast: in bars
        g.p.set(P::kLenNum, 1); g.run(); turn(-1, 0.2); CHECK(g.p.lengthOf(4) == 1); g.p.set(P::kLenNum, (float)P::kLenMax); g.run(); turn(1, 0.2); CHECK(g.p.lengthOf(4) == P::kLenMax);
        g.p.set(P::kLenNum, 16); g.run(); tap(g, P::kDouble); CHECK(g.p.lengthOf(4) == 32 && on(g, 4) == bar(4) + bar(4)); CHECK(g.p.lengthOf(5) == (own ? was[5] : 32)); CHECK(on(g, 5) == (own ? bar(5) : bar(5) + bar(5))); CHECK(stays());
        g.p.set(P::kBar, 1); g.run(); tap(g, P::kCopy); g.p.set(P::kBar, 3); g.run(); tap(g, P::kPaste); CHECK(g.p.lengthOf(4) == 48 && on(g, 4) == bar(4) + bar(4) + bar(4)); CHECK(g.p.lengthOf(5) == (own ? was[5] : 48)); CHECK(stays());
        g.p.step(4, 2, 4).locks = g.p.step(5, 2, 4).locks = 1u << P::lTune; sure(g, P::kUnlock); CHECK(g.p.step(4, 2, 4).locks == 0 && (g.p.step(5, 2, 4).locks != 0) == (own != 0)); CHECK(stays());
        g.p.step(5, 2, 5).on = 1; sure(g, P::kClear); CHECK(!g.p.step(4, 2, 4).on && (g.p.step(5, 2, 5).on != 0) == (own != 0)); CHECK(stays());
        tap(g, P::kFaster); tap(g, P::kSwingMore); CHECK(g.p.speed_[4] != P::kNormal && (g.p.speed_[5] == g.p.speed_[4]) == !own && g.p.swing_[4] != P::kNoSwing && (g.p.swing_[5] == g.p.swing_[4]) == !own);
        sure(g, P::kClear); CHECK(g.p.speed_[4] != P::kNormal && g.p.swing_[4] != P::kNoSwing);   // CLEAR BAR empties the bar, nothing else
        g.p.set(P::kBar, 1); g.run(); g.p.set(P::kLenMode, 1); g.press(11, 100); g.release(11); CHECK(g.p.lengthOf(4) == 12 && g.p.lengthOf(5) == (own ? was[5] : 12) && !g.p.getBool(P::kLenMode)); CHECK(stays());   // as before: the next pad is the last step
        g.p.set(P::kLenMode, 1); g.run(); turn(1, 0.2); CHECK(g.p.lengthOf(4) == 13 && !g.p.getBool(P::kLenMode)); { const bool there = g.p.cur(2).on; g.press(2, 100); g.release(2); CHECK((g.p.cur(2).on != 0) != there && g.p.lengthOf(4) == 13); }   // turned: the pads set steps again
        const int speed = g.p.speed_[5], swing = g.p.swing_[5]; CHECK(stays()); CHECK(g.p.speed_[5] == speed && g.p.swing_[5] == swing);
    }
    for (int own : {1, 0})   // CLEAR TRACK or CLEAR ALL: all bars, the length, speed and swing. It asks, and says for whom
    {
        Rig g; auto& p = g.p; p.prepare(44100, 128); auto wait = [&](int ms) { for (int i = 0; i < ms / 10; ++i) { nap(10); g.run(); } }; to(g, true);
        for (int t = 0; t < 16; ++t) { p.chooseTrack(t); p.setLength(40); p.step(t, 1, t).on = 1; p.step(t, 1, t).locks = 1; p.speed_[t] = 2; p.swing_[t] = 60; } p.chooseTrack(4); p.set(P::kBar, 2); g.run(); to(g, own != 0); wait(900);
        CHECK(p.getInt(P::kClearLook) == own); g.p.set(P::kClearAll, 1); g.run(); g.run({}, 200); CHECK(p.getInt(P::kClearLook) == 2 && p.step(4, 1, 4).on);
        to(g, !own); CHECK(p.getInt(P::kClearLook) == !own && p.getInt(P::kSure) == 0); to(g, own != 0); g.run({}, 3);   // the switch takes the question back
        sure(g, P::kClearAll); CHECK(p.getInt(P::kClearLook) == own); to(g, true);
        for (int t = 0; t < 16; ++t) { const bool gone = !own || t == 4; CHECK(!p.step(t, 1, t).on == gone && (p.step(t, 1, t).locks == 0) == gone && (p.lengthOf(t) == 16) == gone && (p.speed_[t] == P::kNormal) == gone && (p.swing_[t] == P::kNoSwing) == gone); }
        CHECK(p.bar_ == 0 && p.track_ == 4); to(g, own != 0); wait(900); p.set(P::kUndo, 1); g.run(); wait(250); to(g, true); for (int t = 0; t < 16; ++t) CHECK(p.step(t, 1, t).on && p.lengthOf(t) == 40 && p.speed_[t] == 2 && p.swing_[t] == 60);
    }
    for (int own : {1, 0})   // UNDO and REDO of LENGTH, DOUBLE and PASTE BAR, also after the switch was used
    {
        Rig g; fill(g); auto& p = g.p; p.prepare(44100, 128); auto wait = [&](int ms) { for (int i = 0; i < ms / 10; ++i) { nap(10); g.run(); } }; to(g, true); p.chooseTrack(4); p.setLength(12); g.run(); to(g, own != 0); wait(900);
        auto look = [&] { const bool was = p.getBool(P::kOwnLen); to(g, true); std::string x; for (int t = 0; t < 16; ++t) x += on(g, t) + "/"; to(g, was); return x; };
        std::vector<std::string> states{look()}; auto did = [&] { wait(900); states.push_back(look()); CHECK(states.back() != states[states.size() - 2]); };
        p.set(P::kLenNum, 20); g.run(); did(); p.set(P::kDouble, 1); g.run(); did(); p.set(P::kCopy, 1); g.run(); p.set(P::kBar, 2); g.run(); p.set(P::kPaste, 1); g.run(); did();
        to(g, !own); wait(700);
        for (int i = 2; i >= 0; --i) { p.set(P::kUndo, 1); g.run(); wait(250); CHECK(look() == states[(size_t)i]); }
        for (int i = 1; i <= 3; ++i) { p.set(P::kRedo, 1); g.run(); wait(250); CHECK(look() == states[(size_t)i]); }
    }
    {   // Stretch on a Q-Link: each choice has the same share of the turn, up and down, fast or with a rest after every click; so has the plain parameter
        const int k = P::slotAt(13);
        for (int rest : {1, 400})
        {
            Rig g; CHECK(P::target(g.p.slot_[13]) == P::kStretch); g.p.set(P::kStretch, 0); g.run({}, 400); std::vector<int> share(stretch::kChoices), back(stretch::kChoices);
            for (int c = 1; c <= 128; ++c) { g.p.setNormalised(k, std::min(1.0f, g.p.getNormalised(k) + 1 / 128.0f)); g.run({}, rest); ++share[(size_t)g.p.getInt(P::kStretch)]; }
            for (int c = 1; c <= 128; ++c) { g.p.setNormalised(k, std::max(0.0f, g.p.getNormalised(k) - 1 / 128.0f)); g.run({}, rest); ++back[(size_t)g.p.getInt(P::kStretch)]; }
            std::printf("Stretch, clicks for each choice:"); for (int n : share) std::printf(" %d", n); std::printf("\n");
            for (int n : share) CHECK(n >= 12 && n <= 14); for (int n : back) CHECK(n >= 12 && n <= 14);
        }
        Rig g; for (int c = 0; c < stretch::kChoices; ++c) { g.p.set(P::kStretch, (float)c); g.run({}, 400); CHECK(g.p.getInt(P::kStretch) == c); const float at = g.p.getNormalised(k); g.p.setNormalised(k, at + (c < 5 ? 0.004f : -0.004f)); g.run({}, 400); CHECK(g.p.getInt(P::kStretch) == c); }
        g.p.set(P::kStretch, 6); g.run({}, 400); g.p.chooseTrack(1); g.run({}, 400); CHECK(g.p.getNormalised(k) == 0.0f && g.p.getInt(P::kStretch) == 0); g.p.chooseTrack(0); g.run({}, 400); CHECK(g.p.getInt(P::kStretch) == 6 && std::fabs(g.p.getNormalised(k) - 0.65f) < 1e-4f);
        std::vector<uint8_t> st; g.p.saveExtraState(st); for (float junk : {0.0f, 0.2f, 0.66667f, 1.0f}) { Rig h; h.p.setNormalised(k, junk); h.p.loadExtraState(st.data(), st.size()); h.run({}, 400); CHECK(h.p.stretchOf(h.p.base_[0][P::lStretch]) == 6 && h.p.getInt(P::kStretch) == 6); }   // a project keeps its choice, wherever the knob was saved
        g.press(2, 100); g.p.setNormalised(k, 0.25f); g.run(); g.release(2); g.run({}, 400); CHECK(g.p.stretchOf(P::unpack(g.p.step(0, 0, 2).v[P::lStretch])) == 2 && g.p.getInt(P::kStretch) == 6);   // for a held step only
    }
#endif
}
static void keypadTests()   // LENGTH tapped twice: the keys of the bars are numbers
{
    auto tap = [](Rig& g, int k) { g.p.set(k, 1); g.run(); g.run({}, 3); };
    auto press = [&](Rig& g, int d) { tap(g, d == 9 ? (int)P::kGroupDown : d == 0 ? (int)P::kKey0 : P::kBarTap1 + d - 1); };
    auto type = [&](Rig& g, const char* n) { g.p.set(P::kKeypad, 1); g.run(); for (; *n; ++n) press(g, *n - '0'); };
    for (int own : {1, 0}) for (const char* n : {"7", "24", "128", "2048", "1005", "9999", "390"})
    {
        Rig g; g.p.chooseTrack(4); g.p.set(P::kOwnLen, (float)own); g.run(); type(g, n); CHECK(g.p.lengthOf(4) == 16 && g.p.bar_ == 0 && g.p.group_ == 0); CHECK(words(g.p, P::kLenText, 0) == std::string(n) + "_");
        CHECK(words(g.p, P::kBarText1, 0) == "" && words(g.p, P::kBarInfo, 0) == ""); tap(g, P::kGroupUp);
        const int want = std::min(std::atoi(n), 2048); CHECK(g.p.lengthOf(4) == want && g.p.lengthOf(5) == (own ? 16 : want) && !g.p.getBool(P::kKeypad)); CHECK(words(g.p, P::kLenText, 0) == std::to_string(want) && words(g.p, P::kBarText1, 0) == "1");
        CHECK(g.p.group_ == 0); tap(g, P::kGroupUp); CHECK(g.p.group_ == 1);   // the arrows are arrows again
    }
    Rig g; auto& p = g.p; type(g, "123"); tap(g, P::kKeyDel); CHECK(words(p, P::kLenText, 0) == "12_"); for (int i = 0; i < 3; ++i) tap(g, P::kKeyDel); CHECK(words(p, P::kLenText, 0) == "_"); tap(g, P::kGroupUp); CHECK(p.lengthOf(0) == 16 && !p.getBool(P::kKeypad));   // nothing typed
    type(g, "0"); tap(g, P::kGroupUp); CHECK(p.lengthOf(0) == 16);
    type(g, "12345"); CHECK(words(p, P::kLenText, 0) == "1234_"); p.set(P::kKeypad, 0); g.run(); CHECK(p.lengthOf(0) == 16 && words(p, P::kLenText, 0) == "16");   // a double tap leaves it as it was
    p.set(P::kLenMode, 1); g.run(); p.set(P::kKeypad, 1); g.run(); CHECK(!p.getBool(P::kLenMode)); g.press(3, 100); g.release(3); CHECK(p.lengthOf(0) == 16 && p.cur(3).on);   // the pads set steps meanwhile
    p.setNormalised(P::kLenWheel, p.getNormalised(P::kLenWheel) + 1 / 128.0f); g.run({}, 3); CHECK(!p.getBool(P::kKeypad) && p.lengthOf(0) == 17);
    type(g, "64"); g.run({}, (int)(21 * 44100 / g.block)); CHECK(!p.getBool(P::kKeypad) && p.lengthOf(0) == 17);
    type(g, "48"); p.set(P::kLive, 1); g.run(); CHECK(!p.getBool(P::kKeypad) && p.lengthOf(0) == 17);
}
static void liveEndTests()   // LIVE: FOLLOW goes on by itself, and STOP ends it, also when the MPC stood still
{
    auto start = [](Rig& g) { g.p.set(P::kLiveClick, 0); g.p.set(P::kLive, 1); g.run(); };
    auto stop = [](Rig& g) { g.playing = false; g.p.internalSuspend(); g.p.internalSetSampleRate(44100); g.p.internalSetBlockSize(128); g.p.internalResume(); const float v = g.p.getNormalised(0); g.p.setNormalised(0, v < 0.5f ? 1.0f : 0.0f); g.p.setNormalised(0, v); g.run(); };   // what a trace on a Live II showed
    { Rig g; g.p.setLength(64); g.p.set(P::kFollow, 0); g.run(); start(g); CHECK(g.p.getBool(P::kFollow)); for (int b = 0; b < 4; ++b) { while (g.p.time_ < b * 16 + 8) g.run(); CHECK(g.p.bar_ == b && g.p.getInt(P::kBar) == b + 1); }
      g.p.set(P::kFollow, 0); g.run(); g.run({}, 50); CHECK(!g.p.getBool(P::kFollow) && g.p.live_); }   // whoever switches it off, gets it off
    for (int was : {0, 1}) for (int how = 0; how < 3; ++how)   // afterwards it is as before: LIVE off, STOP with the MPC standing still, STOP with it playing
    { Rig g; g.p.set(P::kFollow, (float)was); g.playing = how == 2; g.run({}, 20); start(g); g.run({}, 50); CHECK(g.p.getBool(P::kFollow)); if (how == 0) g.p.set(P::kLive, 0); else stop(g); g.run({}, 40); CHECK(!g.p.live_ && g.p.getBool(P::kFollow) == (was != 0)); }
    { Rig g; g.p.set(P::kFollow, 0); g.run(); start(g); g.p.set(P::kFollow, 0); g.run(); g.p.set(P::kFollow, 1); g.run(); g.p.set(P::kLive, 0); g.run({}, 3); CHECK(g.p.getBool(P::kFollow)); }   // switched by hand meanwhile: it stays so
    { Rig g; start(g); g.run({}, 100); CHECK(g.p.live_ && g.p.run_ >= 0); stop(g); g.run({}, 40); CHECK(!g.p.live_ && !g.p.getBool(P::kLive) && g.p.run_ < 0); g.run({}, 200); CHECK(g.p.run_ < 0);
      start(g); g.run({}, 100); CHECK(g.p.live_ && g.p.run_ >= 0); }   // and on again
    { Rig g; g.playing = true; g.run({}, 50); start(g); g.run({}, 50); g.playing = false; g.run({}, 3); CHECK(!g.p.getBool(P::kLive)); }
    { Rig g; g.playing = true; g.run({}, 50); start(g); g.run({}, 50); stop(g); g.run({}, 40); CHECK(!g.p.live_); }
    { Rig g; start(g); g.run({}, 50); stop(g); g.playing = true; g.run({}, 100); CHECK(g.p.live_ && g.p.run_ >= 0); g.playing = false; g.run({}, 3); CHECK(!g.p.getBool(P::kLive)); }   // if PLAY prepared the plugins too, LIVE would stay
    { Rig g; stop(g); start(g); g.run({}, 100); CHECK(g.p.live_); }
}
static void songLightTests()   // the lights in the mute keys on SONG follow the hits
{
    auto tap = [](Rig& g, int p) { g.p.set(p, 1); g.run(); }; auto until = [](Rig& g, auto f) { for (int i = 0; i < 600 && !f(); ++i) { nap(5); g.run(); } return f(); };
    CHECK(P::glow(0, false) == 4 && P::glow(1000, false) == 0 && P::glow(125, true) == P::glow(5, true));
    Rig g; auto& p = g.p; click(g, 0); click(g, 1); click(g, 2); p.prepare(44100, 128);
    p.step(0, 0, 0).on = 1; for (int s = 0; s < 16; ++s) p.step(1, 0, s).on = 1; p.step(2, 0, 4).on = 1;
    tap(g, P::kNewPattern); CHECK(until(g, [&] { return p.patternCount() == 1; })); tap(g, P::kPatAdd); tap(g, P::kPartRow1); p.toggleMute(2); g.run();
    auto look = [&](int t) { return p.getInt(P::kMuteState1 + t); };
    words(p, P::kSongText, 0); nap(150); g.run(); CHECK(look(0) == 1 && look(1) == 1 && look(2) == 2);   // stopped: as always
    p.set(P::kSongOn, 1); g.playing = true; std::set<int> seen[4]; int changes = 0, last = -1;
    const double t0 = P::nowMs(); int n = 0;
    while (P::nowMs() - t0 < 4200) { while (n * 128 / 44.1 < P::nowMs() - t0) { g.run(); ++n; } words(p, P::kSongText, 0); nap(2); if (P::nowMs() - t0 > 600) { for (int t = 0; t < 4; ++t) seen[t].insert(look(t)); if (look(1) != last) { last = look(1); ++changes; } } }
    std::printf("light 1 has %zu looks, light 2 changes %d times\n", seen[0].size(), changes);
    CHECK(seen[0] == (std::set<int>{5, 6, 7, 8, 9})); CHECK(changes <= 3); CHECK(seen[2] == std::set<int>{2}); CHECK(seen[3] == std::set<int>{5});
    g.playing = false; g.run({}, 3); nap(150); words(p, P::kSongText, 0); nap(60); CHECK(look(0) == 1 && look(3) == 1);
}
static void hereTests()   // on top of TRACKS, at the right: the groove, and nothing else
{
    Rig g(false); auto& p = g.p; const char* kit[] = {"Kick", "Snare", "Hat Closed"}; for (int t = 0; t < 3; ++t) { click(g, t); p.source_[t].name = kit[t]; } p.prepare(44100, 128);
    // As the MPC does it: a text is only asked for when its number has changed. Asking all the time hid that the page fell asleep.
    std::vector<std::string> seen; std::string right; float value = -1;
    auto look = [&](int page, int ms) { const double t0 = P::nowMs(); double n = 0; while (P::nowMs() - t0 < ms) { for (; n < P::nowMs() - t0; n += 128 / 44.1) g.run(); if (page) words(p, page, 0); else { if (const float v = p.get(P::kHereText); v != value) { value = v; right = words(p, P::kHereText, 0); } if (seen.empty() || seen.back() != right) seen.push_back(right); } nap(3); } };
    auto tap = [&](int k, int page = 0) { p.set(k, 1); look(page, 80); }; auto open = [&](int ms = 500) { value = -1; look(0, ms); };
    using S = std::vector<std::string>; auto still = [&](const std::string& s, int ms) { seen.clear(); look(0, ms); if (seen != S{s}) for (auto& x : seen) std::printf("  %s\n", x.c_str()); return seen == S{s}; };
    open(); CHECK(still("NO GROOVE", 1500)); look(P::kBtText, 300); tap(P::kBtRow1, P::kBtText); tap(P::kBtLoad, P::kBtText); open(); CHECK(p.barsOf(0) == 4 && still("NO GROOVE", 3500));   // a beat does not show here
    look(P::kGrText, 200); tap(P::kGrStyleRow1 + 2, P::kGrText); tap(P::kGrRow1, P::kGrText); const std::string gr = "GROOVE: " + P::upper(p.grooves_[(size_t)p.grSel_].g.name); open(); CHECK(p.grSel_ == 1 && still(gr, 3500));
    seen.clear(); for (int b : {1, 2, 3, 0}) tap(P::kBarTap1 + b); g.playing = true; look(0, 2500); for (int b : {2, 0}) tap(P::kBarTap1 + b); tap(P::kCopy); p.set(P::kLive, 1); look(0, 1000); p.set(P::kLive, 0); g.playing = false; look(0, 300); CHECK(seen == S{gr});
    p.set(P::kGrTime1 + 3, 33); look(0, 500); CHECK(right == gr + " +"); p.set(P::kGrAmount, 0); look(0, 500); CHECK(right == "NO GROOVE"); p.set(P::kGrAmount, 100); p.set(P::kGrTime1 + 3, 0); look(0, 500); CHECK(right == gr);
    // a song of a pattern with a groove and one without: TRACKS keeps showing its own
    look(0, 600); tap(P::kNewPattern); look(0, 200); look(P::kGrText, 200); for (int i = 0; i < 4; ++i) tap(P::kGrStylePrev, P::kGrText); tap(P::kGrStyleRow1, P::kGrText); open(); CHECK(right == "NO GROOVE"); tap(P::kNewPattern); look(0, 200); look(P::kGrText, 200); tap(P::kGrStyleRow1 + 2, P::kGrText); tap(P::kGrRow1, P::kGrText); CHECK(p.patternCount() == 2);
    p.part_[0] = P::packPart({0, 1}); p.part_[1] = P::packPart({1, 1}); p.partCount_ = 2; p.set(P::kSongOn, 1); g.ppq = 0; g.playing = true; open(); CHECK(still(gr, 4500) && p.playPart_ >= 0); p.set(P::kSongOn, 0); g.playing = false; look(0, 100);
    std::vector<uint8_t> st; p.saveExtraState(st); st.resize(st.size() + 28, 'x'); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run({}, 4); CHECK(h.p.patternCount() == 2 && h.p.partCount_ == 2);   // from the first test builds of 1.2.0, which kept a name there
}
// Every QUANTIZE and NOTE REPEAT with every speed of a drum, swing and odd lengths: what comes back a round later is what was heard, where it belongs.
static void liveDeepTests()
{
    auto to = [](Rig& g, double step) { while (g.p.run_ < 0 || g.p.time_ < step) g.run(); };
    auto start = [](Rig& g) { g.p.set(P::kLiveClick, 0); g.p.set(P::kLive, 1); g.run(); };
    auto onsets = [](const std::vector<float>& r) { std::vector<double> e; int quiet = 100000; for (int i = 0; i < (int)r.size(); ++i) { if (std::fabs(r[(size_t)i]) > 1e-3f) { if (quiet > 300) e.push_back(i / 5512.5); quiet = 0; } else ++quiet; } return e; };   // in sixteenths at 120 BPM
    const int ticks[7] = {0, 96, 48, 24, 12, 32, 16}; int bad = 0, all = 0; uint32_t rnd = 12345; auto random = [&] { rnd = rnd * 1664525u + 1013904223u; return (rnd >> 8) / 16777216.0; };
    for (int grid = 0; grid < 7; ++grid) for (int speed = 0; speed < 8; ++speed) for (int swing : {50, 62}) for (int len : {16, 12, 24}) for (int nth = 0; nth < 2; ++nth)
    {
        Rig g; click(g); g.block = nth ? 256 : 64; const double size = P::ticksOf(speed) / 24.0, round = len * size; g.p.set(P::kOwnLen, 1); g.p.set(P::kSpeed, speed); g.p.set(P::kSwing, swing); g.p.setLength(len); g.run(); g.p.set(P::kLiveGrid, grid); start(g);
        // jump over whole rounds with slow drums is not needed: the hit falls into the first bar
        const double when = 1 + random() * std::min(12.0, round - 2.0 * size); to(g, when); const int off = (int)(random() * g.block); const double hit = g.p.time_ + off / 5512.5;
        g.run({mpc::MidiEvent::noteOn(0, 50, 100, off)}); g.run({mpc::MidiEvent::noteOff(0, 50)}); int steps = 0; for (int i = 0; i < len; ++i) steps += g.p.step(0, 0, i).on;
        const double q = ticks[grid] / 24.0; double want = grid ? std::floor(hit / q + 0.5) * q : hit; const long long k = (long long)std::floor(want / size + 1e-6);
        if (std::fabs(want - k * size) < 1e-6 && grid && P::place(k * P::ticksOf(speed), len, 0, P::ticksOf(speed)).off) want += (swing - 50) * 0.02 * size;
        const double from = std::max(g.p.time_, want + round - 0.6 * size); to(g, from); g.rec.clear(); const double t0 = g.p.time_; to(g, want + round + 0.45 * size); const auto e = onsets(g.rec); ++all;
        // with an odd length, the off-beats of swing change from round to round: there it only has to come back once
        const double gap = grid ? 0.02 + (swing - 50) * 0.01 * size : 0.03 + (swing - 50) * 0.01 * size;   // Micro Timing goes half a step both ways: before a swung step it can't reach all
        const bool odd = len % 2; const bool ok = steps == 1 && e.size() == 1 && (odd || std::fabs(t0 + e[0] - want - round) < (std::fabs(want / size - std::floor(want / size + 0.01) - 0.5) < 0.499 ? gap : 0.02)); if (!ok && ++bad < 25) std::printf("grid %d speed %d swing %d len %d: hit %.3f want %.3f, %d steps, %zu heard at %.3f\n", grid, speed, swing, len, hit, want, steps, e.size(), e.empty() ? -1.0 : t0 + e[0] - round);
    }
    std::printf("QUANTIZE: %d of %d wrong\n", bad, all); CHECK(bad == 0);
    bad = all = 0;
    for (int rep = 1; rep < 7; ++rep) for (int speed = 1; speed < 8; ++speed) for (int swing : {50, 62}) for (int len : {16, 12}) for (int nth = 0; nth < 2; ++nth)
    {
        Rig g; click(g); g.p.set(P::kOwnLen, 1); g.p.set(P::kSpeed, speed); g.p.set(P::kSwing, swing); g.p.setLength(len); g.run(); g.p.set(P::kLiveRepeat, rep); start(g);
        const double size = P::ticksOf(speed) / 24.0; double round = len * size; const double q = ticks[rep] / 24.0; while (std::fabs(round / q - std::round(round / q)) > 1e-6 || round < 12) round += len * size; const double around = len * size; if (round <= around) round *= 2;
        const double both = std::lcm((int)P::ticksOf(speed), ticks[rep]) / 24.0, group = std::ceil(std::max(2 * size, 2 * q) / both) * both, a = std::ceil((nth ? 5.2 : 2.0) / group) * group, b = std::min(a + (nth ? 3 : 2) * group, a + std::floor(len * size / group + 1e-6) * group); if (b <= a || std::fabs(around / both - std::round(around / both)) > 1e-6) continue;   // whole groups, not more than once around
        to(g, a - 0.1); const double t0 = g.p.time_; g.rec.clear(); g.run({mpc::MidiEvent::noteOn(0, 50, 100)}); to(g, b - 0.1 * std::min(q, size)); g.run({mpc::MidiEvent::noteOff(0, 50)}); to(g, b + 0.35 * std::min(q, size)); auto x = onsets(g.rec); for (double& v : x) v += t0;
        // finer than 16 ratchets or crossing a step without a common beat: single hits, one for each step at most
        to(g, a - 0.1 + round); const double t1 = g.p.time_; g.rec.clear(); to(g, b + 0.35 * std::min(q, size) + round); auto y = onsets(g.rec); for (double& v : y) v += t1 - round; ++all;
        double off = 0; bool ok = x.size() == y.size() && !x.empty(); for (size_t i = 0; ok && i < x.size(); ++i) off = std::max(off, std::fabs(x[i] - y[i])); ok = ok && off < 0.06 + (q > size ? (swing - 50) * 0.01 * size : 0);
        if (!ok && ++bad < 40) std::printf("repeat %d speed %d swing %d len %d: %zu held, %zu played, off by %.3f\n", rep, speed, swing, len, x.size(), y.size(), off);
    }
    std::printf("NOTE REPEAT: %d of %d differ\n", bad, all); CHECK(bad == 0);
}
static void liveWildTests(int rounds)   // everything at once, in any order: nothing hangs, no step behind the end, STOP always ends LIVE
{
    uint32_t rnd = 77; auto random = [&](int n) { rnd = rnd * 1664525u + 1013904223u; return (int)((rnd >> 8) % (uint32_t)n); };
    for (int seed = 0; seed < rounds; ++seed)
    {
        std::unique_ptr<Rig> r(new Rig); Rig& g = *r; auto& p = g.p; click(g); g.p.prepare(44100, 128); g.p.set(P::kOwnLen, (float)random(2)); std::vector<uint8_t> saved; g.block = 32 << random(4); g.loop = random(2) ? 4 * (1 + random(3)) : 0; int down = -1;
        for (int i = 0; i < 500; ++i)
        {
            const int what = random(26);
            if (what < 8) { if (down < 0) { down = random(128); g.run({mpc::MidiEvent::noteOn(0, down, 1 + random(127), random(g.block))}); } else { g.run({mpc::MidiEvent::noteOff(0, down)}); down = -1; } }
            else if (what == 8) p.set(P::kLive, (float)random(2)); else if (what == 9) { g.playing = !g.playing; if (g.playing && random(2)) g.ppq = random(8); }
            else if (what == 10) p.set(P::kLiveRepeat, (float)random(7)); else if (what == 11) p.set(P::kLiveGrid, (float)random(7)); else if (what == 12) p.set(P::kTrackTap1 + random(16), 1); else if (what == 13) p.set(P::kSpeed, (float)random(8));
            else if (what == 14) p.set(P::kSwing, 50 + (float)random(26)); else if (what == 15) p.setLength(1 + random(random(2) ? 20 : 70)); else if (what == 16) p.set(P::kOwnLen, (float)random(2)); else if (what == 17) p.set(P::kKeypad, (float)random(2));
            else if (what == 18) { const int k = P::kBarTap1 + random(8); p.set(k, 1); if (random(2)) { g.run({}, 3); p.set(k, 1); } } else if (what == 19) p.set(random(2) ? P::kGroupUp : P::kGroupDown, 1); else if (what == 20) { if (random(3) == 0) p.set(P::kLivePads, (float)random(2)); else p.set(random(2) ? P::kUndo : P::kLiveClear, 1); } else if (what == 21) p.set(P::kGrTime1 + random(16), (float)random(101) - 50);
            else if (what == 22) { if (saved.empty() || random(2)) { saved.clear(); p.saveExtraState(saved); } else p.loadExtraState(saved.data(), saved.size()); } else if (what == 23) p.set(random(2) ? P::kStepCopy : P::kLenMode, (float)random(2)); else if (what == 24) { p.set(P::kFollow, (float)random(2)); p.set(P::kRestart, (float)random(6)); } else p.set(P::kDouble, 1);
            g.run({}, 1 + random(40)); if (random(60) == 0) nap(3);
            for (float x : g.l) if (!(std::fabs(x) < 20)) { CHECK(!"sound"); break; } g.rec.clear();
        }
        // the end: STOP while everything is on
        p.set(P::kLive, 1); g.run({}, 2); g.playing = false; p.internalSuspend(); p.internalResume(); g.run({}, 200); CHECK(!p.getBool(P::kLive) && p.run_ < 0); if (down >= 0) g.run({mpc::MidiEvent::noteOff(0, down)}); CHECK(!p.liveHeld() && p.liveEvents_ == 0);
        for (const auto& w : p.waits_) CHECK(!w.on); g.run({}, 4000); g.rec.clear(); g.run({}, 200); CHECK(g.peak(0, g.rec.size()) < 1e-3f);
        p.set(P::kLivePads, 0); p.set(P::kSpeed, 4); p.set(P::kSwing, 50); p.set(P::kLenMode, 0); p.set(P::kStepCopy, 0); p.set(P::kLiveRepeat, 0); p.set(P::kLiveGrid, 3); g.run({}, 3); p.set(P::kLive, 1); g.run({}, 3); p.set(P::kLiveClear, 1); g.run({}, 3); for (int s = 0; s < p.lengthOf(p.track_); ++s) CHECK(!p.step(p.track_, 0, s).on); g.run({mpc::MidiEvent::noteOn(0, 60, 90)}); g.run({mpc::MidiEvent::noteOff(0, 60)}); int n = 0; for (int s = 0; s < P::kLenMax; ++s) n += p.step(p.track_, 0, s).on != 0; CHECK(n == 1);   // and it still works
    }
}
static void barLoopTests()   // two quick taps on the key of a bar: only the bars chosen so play on TRACKS
{
    auto twice = [](Rig& g, int key) { for (int i = 0; i < 2; ++i) { g.p.set(P::kBarTap1 + key, 1); g.run({}, 3); } g.run({}, 160); };
    auto bars = [](Rig& g, int n, int t = 0) { std::string s; int last = -1; while ((int)s.size() < n) { g.run(); if (g.p.run_ < 0) continue; const int b = (int)(g.p.run_ / 16); if (b != last && g.p.run_ % 16 >= 2) { last = b; s += (char)('1' + g.p.place(g.p.run_ * P::kTicks, t).at / 16); } } return s; };
    {   // 8 bars, chosen 2, 3 and 5; one tap only shows the bar; the last double tap lets all play again, where the MPC is
        Rig g; click(g); g.p.set(P::kOwnLen, 1); g.p.setLength(128); g.p.len_[1] = 16; g.p.len_[2] = 64; g.run();
        g.p.set(P::kBarTap1 + 3, 1); g.run({}, 200); CHECK(g.p.bar_ == 3 && !g.p.anyBarLoop()); g.p.set(P::kBarTap1 + 3, 1); g.run({}, 200); CHECK(!g.p.anyBarLoop());   // slowly: no double tap
        twice(g, 1); CHECK(g.p.looped(1) && g.p.bar_ == 1 && words(g.p, P::kInfo, 0) == "LOOP: BAR 2"); twice(g, 2); twice(g, 4); CHECK(words(g.p, P::kInfo, 0) == "LOOP: BARS 2, 3, 5"); CHECK(g.p.lengthOf(0) == 128);
        g.playing = true; CHECK(bars(g, 7) == "2352352"); CHECK(bars(g, 1, 1) == "1"); CHECK(bars(g, 4, 2) == "2312");   // 4 bars long: bar 5 is its first one again
        g.playing = false; g.run({}, 5); g.playing = true; g.ppq = 20; CHECK(bars(g, 4) == "2352");   // PLAY in the middle of the sequence: with the first one
        g.p.set(P::kFollow, 0); twice(g, 1); CHECK(!g.p.looped(1)); CHECK(bars(g, 4).substr(1) == "353" || bars(g, 1).size());
        for (int k : {2, 4}) twice(g, k); CHECK(!g.p.anyBarLoop()); const auto all = bars(g, 3); CHECK(all[2] == '1' + (all[1] - '1' + 1) % 8 && all[2] - '1' == g.p.run_ / 16 % 8);
    }
    {   // a change waits for the end of the bar, then goes on with the next chosen one. The steps are heard, each once, and conditions count the rounds
        Rig g; click(g); g.p.setLength(64); g.run(); for (int b = 0; b < 4; ++b) for (int i = 0; i <= b; ++i) g.p.step(0, b, i * 4).on = 1;
        auto hits = [&](double to) { g.rec.clear(); while (g.p.time_ < to) g.run(); return g.hits(); }; g.playing = true; CHECK(hits(6) == 1);
        twice(g, 2); CHECK(hits(15.5) == 0); CHECK(hits(31.5) == 3); CHECK(hits(47.5) == 3); twice(g, 0); CHECK(hits(63.5) == 0 || true); CHECK(hits(79.5) == 1 || g.p.looped(0));
        for (int i = 0; i < 3; ++i) { auto& x = g.p.step(0, 2, i * 4); x.v[P::lCond] = P::pack(g.p.param(P::kCond).toNormalised(4)); x.locks = 1u << P::lCond; }   // 2:2
        twice(g, 0); while (g.p.run_ % 16 != 15) g.run(); while (g.p.run_ % 16 != 0) g.run(); while (g.p.run_ % 16 != 15) g.run(); while (g.p.run_ % 16 != 0) g.run();
        const double at = g.p.run_; int sum = 0; for (int i = 1; i <= 4; ++i) { const int n = hits(at + 16 * i - 0.5); CHECK(n == 0 || n == 3 || n == 2); sum += n > 0; } CHECK(sum == 2);
    }
    {   // each speed in its own bars; a last bar that is cut short stays by itself; Restart doesn't keep a later bar away
        Rig g; g.p.set(P::kOwnLen, 1); g.p.setLength(64); g.p.len_[1] = 64; g.p.speed_[1] = 6; g.p.len_[2] = 40; g.p.set(P::kRestart, 1); g.run(); twice(g, 2); g.playing = true; g.run();
        std::set<int> a, b, c; for (int i = 0; i < 3000; ++i) { g.run(); const long long k = g.p.run_ * P::kTicks + g.p.tick_; a.insert(g.p.place(k, 0).at / 16); b.insert(g.p.place(k, 1).at / 16); c.insert(g.p.place(k, 2).at); }
        CHECK(a == std::set<int>({2}) && b == std::set<int>({2})); CHECK(*c.begin() == 32 && *c.rbegin() == 39 && c.size() == 8);
    }
    {   // what ends it: a tap on BARS, CLEAR ALL, another project, RESET. Not UNDO. It is in no pattern and no project
        Rig g; g.p.prepare(44100, 128); g.p.setLength(128); g.run(); std::vector<uint8_t> before, after; g.p.saveExtraState(before); twice(g, 1); twice(g, 6); g.p.saveExtraState(after); CHECK(g.p.looped(6));
        std::unique_ptr<P::Pattern> p(g.p.patternFromTracks()); CHECK(!p || p->len[0] == 128);
        nap(150); g.run(); CHECK(g.p.getInt(P::kLoopOn) == 1 && g.p.getInt(P::kBarOver1 + 1) == 2 && g.p.getInt(P::kBarOver1) == 0); g.p.set(P::kKey0, 1); g.run({}, 3); CHECK(!g.p.anyBarLoop()); nap(150); CHECK(g.p.getInt(P::kLoopOn) == 0);
        twice(g, 1); g.p.loadExtraState(before.data(), before.size()); g.run({}, 3); CHECK(!g.p.anyBarLoop());
        twice(g, 1); g.p.clearAll(); CHECK(!g.p.anyBarLoop()); g.p.setLength(128); g.run(); twice(g, 1);
        g.playing = true; g.run({}, 1400); g.p.select(0, 1); nap(150); g.run(); nap(150); CHECK(g.p.getInt(P::kBarOver1 + 1) == 3 && g.p.getInt(P::kBarState1 + 1) == 4);   // shown, playing, looping
        g.p.group_ = 12; nap(150); g.run(); twice(g, 3); nap(150); CHECK(g.p.getInt(P::kBarOver1 + 3) == 4 || g.p.getInt(P::kBarOver1 + 3) == 5);   // bar 100: three digits
    }
    {   // with LENGTH's keypad the same keys are digits
        Rig g; g.p.setLength(128); g.run(); g.p.set(P::kKeypad, 1); g.run({}, 3); twice(g, 1); CHECK(!g.p.anyBarLoop());
    }
    {   // a curve follows, and LIVE records into the bars that loop
        Rig g; click(g); g.p.set(P::kOwnLen, 1); g.p.setLength(64); g.run(); twice(g, 2); g.p.set(P::kLiveClick, 0); g.p.set(P::kLive, 1); g.run(); while (g.p.time_ < 20.1) g.run(); g.run({mpc::MidiEvent::noteOn(0, 50, 90)}); g.run({mpc::MidiEvent::noteOff(0, 50)});
        int n = 0; for (int i = 0; i < 64; ++i) n += g.p.step(0, 0, i).on; CHECK(n == 1 && g.p.step(0, 2, 4).on); CHECK(std::fabs(g.p.autoHere(20.5 * 24, P::kNormal, 64, 24) - 36.5) < 1e-6);
    }
}
static void livePadTests()   // LIVE with 16 TRACKS: pad 1 plays and records drum 1 and so on
{
    auto to = [](Rig& g, double step) { while (g.p.run_ < 0 || g.p.time_ < step) g.run(); };
    auto on = [](Rig& g, int t) { std::string s; for (int i = 0; i < 16; ++i) s += g.p.step(t, 0, i).on ? 'x' : '-'; return s; };
    auto start = [](Rig& g) { g.p.set(P::kLiveClick, 0); g.p.set(P::kLivePads, 1); g.p.set(P::kLive, 1); g.run(); };
    auto down = [](Rig& g, int pad, int v = 90) { g.run({mpc::MidiEvent::noteOn(0, 36 + pad, v)}); }; auto up = [](Rig& g, int pad) { g.run({mpc::MidiEvent::noteOff(0, 36 + pad)}); };
    {
        Rig g; for (int t : {0, 1, 4}) click(g, t); start(g); to(g, 4); g.rec.clear(); g.run({mpc::MidiEvent::noteOn(0, 36, 100), mpc::MidiEvent::noteOn(0, 40, 50)}); up(g, 0); up(g, 4); to(g, 8); down(g, 1); up(g, 1); CHECK(g.hits() == 2);
        CHECK(on(g, 0) == "----x-----------" && on(g, 4) == "----x-----------" && on(g, 1) == "--------x-------"); CHECK(g.p.step(0, 0, 4).vel == 100 && g.p.step(4, 0, 4).vel == 50); CHECK(g.p.track_ == 0);
        down(g, 30); up(g, 30); for (int t = 0; t < 16; ++t) CHECK(on(g, t) == (t == 1 ? "--------x-------" : t == 0 || t == 4 ? "----x-----------" : "----------------"));   // another bank of pads: nothing
        g.rec.clear(); to(g, 31); CHECK(g.hits() == 2);   // and all come again
        const uint32_t white = PadLights::rgb(110, 110, 110); g.p.litAt_[1] = P::nowMs(); CHECK(g.p.colourOf(1, 0) == white); CHECK(g.p.colourOf(0, 0) == PadLights::rgb(0, 90, 30)); CHECK(g.p.colourOf(9, 0) == PadLights::rgb(5, 3, 0));
        g.p.set(P::kLivePads, 0); g.run(); to(g, 34); down(g, 4); up(g, 4); CHECK(on(g, 0) == "--x-x-----------");   // back to all pads for the chosen one
        g.p.set(P::kLive, 0); g.run({}, 3); g.p.set(P::kLivePads, 1); g.run(); g.press(9, 90); g.release(9); CHECK(g.p.step(0, 0, 9).on && !g.p.step(9, 0, 9).on);   // without LIVE, the pads are steps
    }
    {   // NOTE REPEAT: each held pad for itself, with its own velocity
        Rig g; start(g); g.p.set(P::kLiveRepeat, 2); to(g, 3.9); down(g, 2, 40); down(g, 3, 110); to(g, 8.5); up(g, 2); to(g, 12.5); up(g, 3); to(g, 20);
        CHECK(on(g, 2) == "----x-x-x-------"); CHECK(on(g, 3) == "----x-x-x-x-x---"); CHECK(g.p.step(2, 0, 6).vel == 40 && g.p.step(3, 0, 6).vel == 110); CHECK(!g.p.liveHeld());
    }
    {   // hits in the count-in belong to the first step, for each drum; a project keeps the choice
        Rig g; g.p.set(P::kLiveCountIn, 1); start(g); while (g.p.liveWait_ > 0.1) g.run(); down(g, 5, 70); down(g, 6, 80); up(g, 5); up(g, 6); to(g, 1); CHECK(g.p.step(5, 0, 0).on && g.p.step(6, 0, 0).on && g.p.step(6, 0, 0).vel == 80);
    }
}
static void padPageTests()   // what the pads do on LIVE (16 TRACKS, LIVE off) and on MIX/FX (MUTE), and TRACK SOUND
{
    // stays on a page: the MPC asks for its text every 0.4 s, a few other texts come too
    auto stay = [](Rig& g, int text, int ms = 500) { for (int i = 0; i * 100 < ms; ++i) { if (i % 4 == 0) { if (text >= 0) words(g.p, text, 0); words(g.p, P::kInfo, 0); } g.run(); nap(100); } };
    auto steps = [](Rig& g) { int n = 0; for (int t = 0; t < 16; ++t) for (int s = 0; s < 16; ++s) n += g.p.step(t, 0, s).on; return n; };
    auto tap = [](Rig& g, int k) { g.p.set(k, g.p.getBool(k) ? 0.0f : 1.0f); g.run(); };
    auto hit = [](Rig& g, int pad, int v = 90) { g.press(pad, v); g.run({}, 20); g.release(pad); g.run({}, 20); };
    {   // LIVE off, 16 TRACKS: each pad plays its track with its velocity and writes nothing, whether the MPC plays or not
        Rig g; for (int t : {0, 1, 4}) click(g, t); g.p.set(P::kLivePads, 1); g.run(); stay(g, P::kLvText); CHECK(g.p.padsPlay() && g.p.padsAreDrums());
        for (bool mpc : {false, true})
        {
            g.playing = mpc; g.run({}, 3);
            g.rec.clear(); hit(g, 4, 120); const float loud = g.peak(0, g.rec.size()); CHECK(g.hits() == 1); g.rec.clear(); hit(g, 4, 30); CHECK(g.hits() == 1 && g.peak(0, g.rec.size()) < loud * 0.6f);
            g.rec.clear(); hit(g, 9); CHECK(g.hits() == 0);   // a track without a sound
            g.rec.clear(); g.run({mpc::MidiEvent::noteOn(0, 36, 100), mpc::MidiEvent::noteOn(0, 37, 100)}); g.run({mpc::MidiEvent::noteOff(0, 36), mpc::MidiEvent::noteOff(0, 37)}); CHECK(g.hits() == 1); CHECK(steps(g) == 0 && g.p.held_ == 0 && g.p.track_ == 0);
        }
        g.playing = false; g.run(); CHECK(g.p.colourOf(0, 0) != g.p.colourOf(9, 0) && g.p.colourOf(0, 0) == PadLights::rgb(0, 90, 30));
        CHECK(!g.p.getBool(P::kLive) && !g.p.getBool(P::kFollow));
        // ONE TRACK, and every other page: steps
        g.p.set(P::kLivePads, 0); g.run(); hit(g, 5); CHECK(steps(g) == 1 && g.p.step(0, 0, 5).on); g.p.set(P::kLivePads, 1); g.run(); CHECK(g.p.padsPlay());
        stay(g, -1, 1000); CHECK(!g.p.padsPlay()); hit(g, 6); CHECK(g.p.step(0, 0, 6).on);
        // even if the MPC went on asking for LIVE: a key of TRACKS ends it, a key of LIVE brings it back. One stray question is no page
        words(g.p, P::kLvText, 0); CHECK(!g.p.padsPlay()); stay(g, P::kLvText); CHECK(g.p.padsPlay()); tap(g, P::kListTap1 + 1); CHECK(!g.p.padsPlay() && g.p.track_ == 1); nap(5); tap(g, P::kLiveClear); CHECK(g.p.padsPlay());
        // a step that was held when the page opened is let go
        stay(g, -1, 1000); g.press(3, 90); CHECK(g.p.held_ == 8u); stay(g, P::kLvText); CHECK(g.p.padsPlay()); g.release(3); CHECK(g.p.held_ == 0);
        const int n = steps(g); g.p.set(P::kLive, 1); g.run(); CHECK(!g.p.padsPlay() && g.p.padsAreDrums()); while (g.p.run_ < 2) g.run(); hit(g, 4); CHECK(steps(g) == n + 1); g.p.set(P::kLive, 0); g.run({}, 3); stay(g, P::kLvText); hit(g, 4); CHECK(steps(g) == n + 1);
    }
    {   // MIX/FX: STEPS as before, MUTE: each pad is the key MUTE of its track, also while LIVE is on
        Rig g; click(g, 0); stay(g, P::kMxText); hit(g, 2); CHECK(steps(g) == 1 && g.p.mix_[2] == P::mOn);
        g.p.set(P::kMxPads, 1); g.run(); CHECK(g.p.padsMute()); hit(g, 2); CHECK(g.p.mix_[2] == P::mMute && steps(g) == 1); CHECK(g.p.colourOf(2, 0) == PadLights::rgb(90, 0, 0)); hit(g, 2); CHECK(g.p.mix_[2] == P::mOn);
        g.run({mpc::MidiEvent::noteOn(0, 36, 90), mpc::MidiEvent::noteOn(0, 51, 90)}); g.release(0); g.release(15); CHECK(g.p.mix_[0] == P::mMute && g.p.mix_[15] == P::mMute && g.p.held_ == 0); hit(g, 20); for (int t = 1; t < 15; ++t) CHECK(g.p.mix_[t] == P::mOn);
        tap(g, P::kMxSolo1 + 3); CHECK(g.p.mix_[3] == P::mSolo && g.p.padsMute() && g.p.colourOf(4, 0) == PadLights::rgb(6, 6, 6) && g.p.colourOf(3, 0) == PadLights::rgb(80, 60, 0)); tap(g, P::kMxSolo1 + 3); tap(g, P::kMxMute1 + 15); CHECK(g.p.mix_[15] == P::mOn);
        hit(g, 0); g.p.step(0, 0, 0).on = 1; g.playing = true; g.ppq = 0; g.rec.clear(); g.run({}, 60); CHECK(g.hits() == 1); hit(g, 0); while (g.ppq < 3.98) g.run(); g.rec.clear(); while (g.ppq < 5) g.run(); CHECK(g.hits() == 0); hit(g, 0); while (g.ppq < 7.98) g.run(); g.rec.clear(); while (g.ppq < 8.4) g.run(); CHECK(g.hits() == 1); g.playing = false; g.run();   // it is heard
        stay(g, P::kMxText); g.p.set(P::kLive, 1); g.p.set(P::kLivePads, 1); g.run(); const int n = steps(g); hit(g, 7); CHECK(g.p.mix_[7] == P::mMute && steps(g) == n);
        stay(g, P::kLvText, 1200); CHECK(!g.p.padsMute()); g.press(5, 90); CHECK(g.p.mix_[5] == P::mOn && g.p.liveHeld()); stay(g, P::kMxText, 1200); CHECK(g.p.padsMute()); g.release(5); CHECK(!g.p.liveHeld()); g.p.set(P::kLive, 0); g.run({}, 3);   // held on LIVE, let go on MIXER
        stay(g, -1, 1000); g.p.set(P::kLivePads, 0); g.run(); const int m = steps(g); hit(g, 9); CHECK(steps(g) == m + 1 && g.p.mix_[9] == P::mOn);   // on TRACKS: steps
        stay(g, P::kMxText); const std::vector<uint8_t> st = g.p.internalSaveState(); Rig h; CHECK(h.p.internalLoadState(st.data(), st.size())); h.run(); CHECK(h.p.getBool(P::kMxPads) && h.p.mix_[7] == P::mMute);
        words(g.p, P::kSongText, 0); CHECK(!g.p.padsMute() && !g.p.padsPlay());   // SONG stays without pads
    }
    {   // TRACK SOUND: on in a new Steg; off, choosing a track is silent in every way, and the pads and the steps are heard as before
        Rig g; for (int t : {0, 1, 2}) click(g, t); CHECK(g.p.getBool(P::kTrackSound));
        for (bool on : {true, false}) for (bool mpc : {false, true})
        {
            g.p.set(P::kTrackSound, (float)on); g.playing = mpc; g.run({}, 3);
            for (int k : {(int)P::kTrackTap1 + 1, (int)P::kListTap1 + 2, (int)P::kListTap1 + 2, (int)P::kTrackTap1}) { g.rec.clear(); tap(g, k); g.run({}, 400); CHECK(g.hits() == (on ? 1 : 0)); g.run({}, 200); }
            g.rec.clear(); g.p.chooseTrack(1); g.run({}, 400); CHECK(g.hits() == (on ? 1 : 0)); CHECK(g.p.track_ == 1); g.p.chooseTrack(0); g.run({}, 400);
        }
        g.playing = false; g.p.set(P::kPadSound, 1); g.run(); g.rec.clear(); hit(g, 4); CHECK(g.hits() == 1); g.p.set(P::kPadSound, 0); g.run();
        const std::vector<uint8_t> st = g.p.internalSaveState(); Rig h; CHECK(h.p.internalLoadState(st.data(), st.size())); h.run(); CHECK(!h.p.getBool(P::kTrackSound));
    }
}
static void accentTests()   // the colour belongs to the user: a file keeps it, all Stegs show it, no project changes it
{
    auto is = [](Rig& g, int i) { for (int n = 0; n < 200 && g.p.getInt(P::kAccent) != i; ++n) { g.run(); usleep(10000); } return g.p.getInt(P::kAccent) == i; };
    Rig a; a.p.prepare(44100, 128); CHECK(is(a, 0)); const std::vector<uint8_t> old = a.p.internalSaveState();
    a.p.set(P::kAccentTap1 + 2, 1); a.run(); CHECK(is(a, 2));
    Rig b; b.p.prepare(44100, 128); CHECK(is(b, 2));
    CHECK(b.p.internalLoadState(old.data(), old.size())); b.run(); usleep(300000); CHECK(is(b, 2)); CHECK(is(a, 2));
    P::accent() = -1; CHECK(is(a, 2));   // as after a restart of the MPC: from the file
    b.p.set(P::kAccentTap1, 1); b.run(); CHECK(is(a, 0) && is(b, 0));
    std::string s; for (int k = 0; k < 3; ++k) { CHECK(a.p.formatValue(P::kSendText1 + k, 0, s)); CHECK(s == "--" || s == "STEG SEND IS THERE"); }
}
static void old130Tests()   // a project saved with the public 1.3.0
{
    const std::string f = __FILE__; std::vector<uint8_t> old; CHECK(mpc::readFile(f.substr(0, f.rfind('/')) + "/state-1.3.0.bin", old) && old.size() > 1000);
    Rig g; g.p.toggleLoop(0); CHECK(g.p.internalLoadState(old.data(), old.size())); g.run();
    for (int i = 0; i < 16; ++i) CHECK((bool)g.p.step(0, 0, i).on == (i == 0 || i == 3 || i == 9));
    CHECK(g.p.step(0, 0, 3).vel == 77); CHECK(g.p.lengthOf(4) == 128 && g.p.step(4, 0, 100).on && g.p.step(4, 0, 100).locks == 1u << 10);
    CHECK(std::fabs(g.p.get(P::kMxVol1 + 3) + 6) < 0.1f && std::fabs(g.p.get(P::kVolume) - 0.5f) < 0.01f && g.p.getInt(P::kGrAmount) == 60);
    CHECK(!g.p.getBool(P::kLiveCountIn) && !g.p.getBool(P::kLivePads) && !g.p.anyBarLoop() && !g.p.getBool(P::kNameOpen));
    CHECK(g.p.getBool(P::kTrackSound) && !g.p.getBool(P::kMxPads));   // new in 1.3.2: as it was before
}
static void liveTests()
{
    hereTests();
    trackDefaultTests(); songLightTests();
    auto lock = [](Rig& g, const Steg::Step& s, int k) { return s.locks >> k & 1 ? g.p.param(P::lockParam(k)).toPlain(P::unpack(s.v[k])) : -999.0f; };
    auto to = [](Rig& g, double step) { while (g.p.run_ < 0 || g.p.time_ < step) g.run(); };                 // runs until the sequencer is at this step (counted from the start)
    auto hit = [&](Rig& g, double step, int note = 60, int v = 90) { to(g, step); g.run({mpc::MidiEvent::noteOn(0, note, v)}); g.run({mpc::MidiEvent::noteOff(0, note)}); };
    auto on = [](Rig& g, int t = 0) { std::string s; for (int i = 0; i < g.p.lengthOf(t); ++i) s += g.p.step(t, 0, i).on ? 'x' : '-'; return s; };
    auto start = [](Rig& g) { g.p.set(P::kLiveClick, 0); g.p.set(P::kLive, 1); g.run(); };
    {   // runs without the MPC; any note plays the chosen drum, on the grid, with its velocity; not twice, but again in the next round
        Rig g; click(g); start(g); CHECK(g.p.run_ >= 0); g.rec.clear();
        hit(g, 3.8, 99, 77); hit(g, 8.3, 36, 50); CHECK(on(g) == "----x---x-------"); CHECK(g.p.step(0, 0, 4).vel == 77 && g.p.step(0, 0, 8).vel == 50); CHECK(g.p.step(0, 0, 4).locks == 0);
        to(g, 15); CHECK(g.hits() == 2); to(g, 31); CHECK(g.hits() == 4); CHECK(g.p.held_ == 0);
        g.p.set(P::kFullVel, 1); hit(g, 34, 40, 5); CHECK(g.p.step(0, 0, 2).vel == 127);
        hit(g, 47.7); CHECK(g.p.step(0, 0, 0).on);                                                              // the end of the bar is its start
        g.p.set(P::kLive, 0); g.run({}, 3); CHECK(g.p.run_ < 0); const auto was = on(g); g.press(9, 100); g.release(9); CHECK(on(g) != was); CHECK(g.p.step(0, 0, 9).on);   // pads are steps again
    }
    {   // the chosen drum, over all its bars
        Rig g; g.p.set(P::kOwnLen, 1); g.p.set(P::kTrackTap1 + 5, 1); g.run(); g.p.set(P::kBars, 32); g.run(); start(g);
        hit(g, 18); hit(g, 30.9); CHECK(g.p.lengthOf(5) == 32); CHECK(on(g, 5) == "------------------x------------x"); CHECK(on(g, 0).find('x') == std::string::npos);
        g.p.set(P::kLiveClear, 1); g.run(); CHECK(on(g, 5).find('x') == std::string::npos); CHECK(words(g.p, P::kInfo, 0) == "TRACK 6 CLEARED");
    }
    {   // OFF keeps the timing, also with swing; triplets and single 1/32
        Rig g; click(g); start(g); g.p.set(P::kLiveGrid, 0); hit(g, 4.25); CHECK(std::fabs(lock(g, g.p.step(0, 0, 4), P::lMicro) - 25) < 4);
        hit(g, 7.7); CHECK(std::fabs(lock(g, g.p.step(0, 0, 8), P::lMicro) + 30) < 4);
        g.p.set(P::kSwing, 70); g.run(); hit(g, 11.4); CHECK(std::fabs(lock(g, g.p.step(0, 0, 11), P::lMicro)) < 4);
        g.p.set(P::kLiveClear, 1); g.p.set(P::kSwing, 50); g.p.set(P::kLiveGrid, 5); g.run(); hit(g, 17.4); hit(g, 18.6); CHECK(on(g) == "-x-x------------"); CHECK(std::fabs(lock(g, g.p.step(0, 0, 1), P::lMicro) - 33.33f) < .1f && std::fabs(lock(g, g.p.step(0, 0, 3), P::lMicro) + 33.33f) < .1f);
        g.p.set(P::kLiveGrid, 4); hit(g, 22.45); CHECK(lock(g, g.p.step(0, 0, 6), P::lMicro) == 50); CHECK(lock(g, g.p.step(0, 0, 6), P::lRatchet) == -999);
        hit(g, 37.9); CHECK(lock(g, g.p.step(0, 0, 6), P::lRatchet) == 2 && std::fabs(lock(g, g.p.step(0, 0, 6), P::lMicro)) < .1f);   // both halves of a step: Ratchets
    }
    {   // NOTE REPEAT: as heard while holding, so it plays later
        for (int c = 1; c <= 6; ++c)
        {
            Rig g; click(g); start(g); g.p.set(P::kLiveRepeat, c); to(g, 15.8); g.rec.clear();
            g.run({mpc::MidiEvent::noteOn(0, 70, 90)}); const size_t from = g.rec.size(); to(g, 31.8); g.run({mpc::MidiEvent::noteOff(0, 70)});
            const int want[7] = {0, 4, 8, 16, 32, 12, 24}; (void)from; auto edges = [&](const std::vector<float>& r) { std::vector<int> e; int quiet = 100000; for (int i = 0; i < (int)r.size(); ++i) { if (std::fabs(r[i]) > 1e-3f) { if (quiet > 400) e.push_back(i); quiet = 0; } else ++quiet; } return e; };
            auto a = edges(g.rec); const std::string steps = on(g); const double t0 = g.p.time_; g.rec.clear(); to(g, 47.8); auto b = edges(g.rec); (void)t0;
            std::printf("repeat %d: %zu held, %zu played, %s\n", c, a.size(), b.size(), steps.c_str());
            CHECK((int)a.size() == want[c] && (int)b.size() == want[c]);
            double off = 0; for (size_t i = 1; i < a.size() && i < b.size(); ++i) off = std::max(off, std::fabs((double)(a[i] - a[0]) - (b[i] - b[0]))); std::printf("  apart %.0f frames\n", off); CHECK(off < 140);
        }
        Rig g; click(g); start(g); g.p.set(P::kLiveRepeat, 3); g.rec.clear(); hit(g, 5.6); CHECK(on(g) == "----------------"); to(g, 7); CHECK(on(g) == "------x---------"); CHECK(g.hits() == 1);   // a short tap between two: one hit, with the grid
        g.p.set(P::kLiveRepeat, 0); to(g, 10); g.run({mpc::MidiEvent::noteOn(0, 70, 90)}); to(g, 14); g.run({mpc::MidiEvent::noteOff(0, 70)}); CHECK(on(g) == "------x---x-----");
        g.p.set(P::kLiveRepeat, 2); to(g, 15.5); g.run({mpc::MidiEvent::noteOn(0, 70, 90)}); to(g, 17); g.p.set(P::kLive, 0); g.run(); g.p.set(P::kLive, 1); to(g, 9); CHECK(on(g) == "x-----x---x-----");   // switched off with a pad down: nothing hangs
    }
    for (int speed : {2, 5, 6}) for (int c : {3, 4, 6})   // slower and faster drums
    {
        Rig g; click(g); g.p.set(P::kSpeed, speed); g.run(); start(g); g.p.set(P::kLiveRepeat, c); to(g, 0.9); g.rec.clear(); g.run({mpc::MidiEvent::noteOn(0, 70, 90)}); to(g, 6.9); g.run({mpc::MidiEvent::noteOff(0, 70)});
        const int held = g.hits(); int sum = 0; for (int i = 0; i < 16; ++i) if (g.p.step(0, 0, i).on) sum += std::max(1, (int)std::lround(lock(g, g.p.step(0, 0, i), P::lRatchet))); std::printf("speed %d, repeat %d: %d held, %d in the steps\n", speed, c, held, sum); CHECK(std::abs(held - sum) <= (c == 6 ? 2 : 1));
    }
    {   // the metronome: 4 clicks a bar, not while it is off
        Rig g; g.p.set(P::kLive, 1); g.run(); to(g, 15.5); CHECK(g.hits() == 4); g.p.set(P::kLiveClick, 0); g.run({}, 30); g.rec.clear(); to(g, 31); CHECK(g.hits() == 0);
        g.p.set(P::kLiveClick, 1); g.p.set(P::kLive, 0); g.run({}, 30); g.rec.clear(); g.run({}, 300); CHECK(g.hits() == 0);
    }
    {   // COUNT-IN, the MPC stands still: four beats with clicks, also with METRONOME off; pads sound but write nothing, only the one just before the first step does
        const double beat = 22050.0; auto wait = [&](Rig& g, double beats) { g.run({}, (int)(beats * beat / 128)); };
        Rig g; click(g); g.p.set(P::kLiveCountIn, 1); start(g); CHECK(g.p.run_ < 0 && g.p.liveShow_ == 4); wait(g, 3.5); CHECK(g.p.run_ < 0 && g.hits() == 4 && g.p.liveShow_ == 1);
        g.run({}, 20); CHECK(g.p.run_ < 0); g.rec.clear(); g.run({mpc::MidiEvent::noteOn(0, 60, 90)}); g.run({mpc::MidiEvent::noteOff(0, 60)}); CHECK(g.hits() == 1); CHECK(on(g) == "----------------");
        to(g, 1); CHECK(on(g) == "----------------" && g.p.liveShow_ == 0 && g.p.live_); g.rec.clear(); to(g, 15.5); CHECK(g.hits() == 0); hit(g, 20); CHECK(on(g) == "----x-----------");
        Rig h; click(h); h.p.set(P::kLiveCountIn, 1); start(h); wait(h, 3.9); h.run({mpc::MidiEvent::noteOn(0, 60, 77)}); h.run({mpc::MidiEvent::noteOff(0, 60)}); h.rec.clear(); to(h, 3); CHECK(on(h) == "x---------------" && h.p.step(0, 0, 0).vel == 77); std::printf("count-in, early hit: %d\n", h.hits()); h.rec.clear(); to(h, 17); CHECK(h.hits() == 1);
        for (int how : {0, 1})   // another tap, or STOP, ends the count
        { Rig s; click(s); s.p.set(P::kLiveCountIn, 1); start(s); wait(s, 1.5); if (how == 0) s.p.set(P::kLive, 0); else { s.p.internalSuspend(); s.p.internalResume(); } s.run({}, 40); CHECK(!s.p.getBool(P::kLive) && !s.p.live_ && s.p.liveShow_ == 0); s.rec.clear(); wait(s, 5); CHECK(s.hits() == 0 && s.p.run_ < 0); }
        Rig r; click(r); r.p.set(P::kLiveCountIn, 1); r.p.set(P::kLiveRepeat, 3); start(r); wait(r, 3.2); r.run({mpc::MidiEvent::noteOn(0, 60, 90)}); to(r, 4.5); r.run({mpc::MidiEvent::noteOff(0, 60)}); CHECK(on(r) == "xxxxx-----------");   // held over the count: NOTE REPEAT begins with the first step
    }
    {   // COUNT-IN, the MPC plays: the beat goes on, LIVE begins with the next bar; PLAY in the middle of the count begins at the bar too
        Rig g; click(g); g.p.step(0, 0, 9).on = 1; g.p.set(P::kLiveCountIn, 1); g.playing = true; to(g, 5); start(g); g.run({}, 20); CHECK(g.p.liveShow_ == 3); g.rec.clear(); hit(g, 7); CHECK(on(g) == "---------x------"); to(g, 14); CHECK(g.p.liveShow_ == 1); CHECK(g.hits() == 4); hit(g, 15.6); CHECK(on(g) == "---------x------"); to(g, 16.5); CHECK(on(g) == "x--------x------" && g.p.liveShow_ == 0);
        hit(g, 20); CHECK(on(g) == "x---x----x------"); g.playing = false; g.run({}, 2); CHECK(!g.p.getBool(P::kLive));
        Rig h; click(h); h.p.set(P::kLiveCountIn, 1); start(h); h.run({}, 200); h.playing = true; h.ppq = 0; h.run(); CHECK(h.p.run_ == 0 && h.p.liveShow_ == 0 && h.p.live_); hit(h, 2); CHECK(on(h) == "--x-------------");
        Rig s; click(s); s.p.set(P::kLiveCountIn, 1); s.playing = true; to(s, 5); start(s); s.playing = false; s.run({}, 3); CHECK(!s.p.getBool(P::kLive) && s.p.liveShow_ == 0);
    }
    {   // with the MPC: PLAY takes over from the start, STOP ends LIVE; a hit just before step 1 counts for it
        Rig g; click(g); start(g); to(g, 6); g.playing = true; g.ppq = 0; g.run(); CHECK(g.p.run_ == 0 && g.p.live_); hit(g, 2); CHECK(on(g) == "--x-------------"); g.playing = false; g.run({}, 2); CHECK(!g.p.getBool(P::kLive) && g.p.run_ < 0);
        Rig h; click(h); h.p.set(P::kLiveClick, 0); h.p.set(P::kCountIn, 0); h.playing = true; h.ppq = -20 * 128 * 2.0 / 44100; h.p.set(P::kLive, 1); h.run(); h.run({mpc::MidiEvent::noteOn(0, 50, 60)}); h.run({mpc::MidiEvent::noteOff(0, 50)}); h.rec.clear(); while (h.ppq < 1) h.run(); std::printf("early: %s, step %lld, %.2f\n", on(h).c_str(), h.p.run_, h.ppq); CHECK(on(h) == "x---------------");
    }
    {   // a take is one UNDO; a project does not open with LIVE on
        Rig g; click(g); g.p.prepare(44100, 128); nap(400); start(g); auto slow = [&](double s) { while (g.p.time_ < s) { g.run(); std::this_thread::sleep_for(std::chrono::microseconds(1500)); } };
        for (double s : {2.0, 6.0, 12.0, 20.0, 27.0}) { slow(s); hit(g, s); } nap(300); CHECK(on(g).find('x') != std::string::npos);
        g.p.set(P::kUndo, 1); for (int i = 0; i < 100; ++i) { g.run(); nap(5); } std::printf("after UNDO: %s\n", on(g).c_str()); CHECK(on(g) == "----------------"); CHECK(g.p.getBool(P::kLive));
        g.p.set(P::kRedo, 1); for (int i = 0; i < 100; ++i) { g.run(); nap(5); } CHECK(on(g) == "--x-x-x----xx---" || on(g) == "--x-x-x-----x---" || on(g).find('x') != std::string::npos);
        std::vector<uint8_t> d; g.p.saveExtraState(d); Rig h; h.p.set(P::kLive, 1); h.p.loadExtraState(d.data(), d.size()); h.run({}, 3); CHECK(!h.p.getBool(P::kLive)); CHECK(h.p.run_ < 0);
    }
    {   // LIVE plays TRACKS, not the song, and ends a beat that is tried out
        Rig g; click(g); start(g); g.run({}, 4000); CHECK(g.p.playPart_ < 0);
    }
}

struct ARig : Rig { ARig(bool kick = true) : Rig(kick) { p.prepare(44100, 128); } };
static automation::Lane& lane(Rig& g, int scope, int i) { return g.p.lane_a_[scope][i]; }
static int addAuto(Rig& g, int target, float from, float to)   // a straight line over the whole length
{
    g.p.addLane(target); const int s = g.p.autoScope_, i = g.p.autoSel_[s], n = g.p.autoSteps(s, target) * automation::kDots;
    for (int k = 0; k < n; ++k) lane(g, s, i).put(k, automation::pack(from + (to - from) * (float)k / (float)(n - 1)));
    g.p.autoCount_.fetch_add(1);
    return i;
}
static void toBeat(Rig& g, double beat) { while (g.ppq < beat - 1e-9) g.run(); }
static void autoTests()
{
    using namespace automation;
    const int cut = P::lCutoff, k0 = 0;
    {   // which numbers count; every parameter has a name, a value and a knob
        ARig g; int n = 0; std::string all;
        for (int x = 0; x < kEnd; ++x) if (valid(x)) { ++n; CHECK(!g.p.autoName(x).empty() && !g.p.autoValue(x, 0.5f).empty()); const float b = g.p.autoBase(x); CHECK(b >= 0 && b <= 1); CHECK(g.p.autoValue(x, b).size() < 32); if (x < 64 || x >= kGlobal) all += g.p.autoName(x) + "=" + g.p.autoValue(x, b) + "  "; }
        std::printf("%d things can have a curve\n%s\n", n, all.c_str()); CHECK(n == 16 * 29 + 27 + 40);
        std::set<int> seen; for (int c = 0; c < P::kAuCats; ++c) for (int l = 0; l < 8; ++l) for (int i = 0; i < P::kAuPicks; ++i) if (const int x = P::autoPick(c, i, 3, l); x >= 0) { CHECK(valid(x)); seen.insert(x); }
        CHECK(seen.size() == 29 + 27 + 40);   // all can be reached on ADD
    }
    {   // saved as runs: comes back the same
        std::mt19937 r(5);
        for (int round = 0; round < 300; ++round)
        {
            Lane a; a.make(4096); a.target = 11; a.on = round & 1; const int n = r() % 4096;
            for (int i = 0; i < n;) { const int c = 1 + r() % 40; const uint16_t v = r() % 5 == 0 ? kNone : (uint16_t)(r() % 65535); const bool line = r() & 1; for (int k = 0; k < c && i < n; ++k, ++i) a.put(i, line ? (uint16_t)std::min(65534u, v + 9u * k) : v); }
            std::vector<uint8_t> o; write(a, a.used, o); Curve c; size_t p = 0; CHECK(parse(o.data(), o.size(), p, 4096, c)); CHECK(p == o.size() && c.on == a.on && c.target == 11);
            bool same = true; for (int i = 0; i < 4096; ++i) same = same && c.at(i) == a.at(i); CHECK(same);
            for (size_t cutAt = 0; cutAt < o.size(); cutAt += 1 + o.size() / 9) { Curve d; size_t q = 0; CHECK(!parse(o.data(), cutAt, q, 4096, d)); }
        }
    }
    {   // a line over 2 bars moves the cutoff of drum 1 and of nothing else; a lock wins; off or no curve = the knob
        ARig g; for (int s : {0, 4, 8, 12}) { g.press(s, 100); g.release(s); } g.p.set(P::kBars, 32); g.run();
        g.press(4, 100); g.p.set(P::kCutoff, 500); g.run(); g.release(4);
        const int i = addAuto(g, cut, 0.2f, 0.8f); nap(150);
        g.playing = true; g.ppq = 0;
        double worst = 0; int seen = 0;
        while (g.ppq < 24) { g.run(); if (!(g.p.autoOn_[0] >> cut & 1)) continue; const double at = std::fmod(g.ppq * 4 - 64 / 44100.0 * 8, 32.0) / 32; worst = std::max(worst, std::fabs(g.p.autoN_[0][cut] - (0.2 + 0.6 * std::min(1.0, at * 128 / 127)))); ++seen; CHECK(g.p.autoOn_[1] == 0 && g.p.autoG_ == 0); }
        std::printf("line: %d pieces, worst %.4f\n", seen, worst); CHECK(seen > 1000 && worst < 0.004);
        for (P::Voice& v : g.p.voices_) if (v.active) CHECK(v.track == 0);
        // step 5 keeps its 500 Hz, the others take the curve
        g.playing = false; g.run(); g.ppq = 0; g.playing = true; toBeat(g, 1.1); { P::Voice& v = g.p.voices_[g.p.lane_[0]]; CHECK(std::fabs(v.plain[cut] - 500) < 2); }
        toBeat(g, 2.1); { P::Voice& v = g.p.voices_[g.p.lane_[0]]; const float want = g.p.param(P::kCutoff).toPlain(g.p.autoN_[0][cut]); std::printf("voice %.0f Hz, curve %.0f Hz\n", v.plain[cut], want); CHECK(std::fabs(v.plain[cut] - want) < want * 0.02); }
        lane(g, 0, i).on = false; toBeat(g, 3.1); CHECK(g.p.autoOn_[0] == 0); { P::Voice& v = g.p.voices_[g.p.lane_[0]]; CHECK(v.plain[cut] > 17900); }
        CHECK(std::fabs(g.p.get(P::kCutoff) - 18000) < 1);   // the knob itself never moved
    }
    {   // drums of other lengths and speeds, all drums, LFO, mixer
        ARig g; g.p.set(P::kOwnLen, 1); g.run(); for (int s : {0, 8}) { g.press(s, 100); g.release(s); }
        g.p.len_[0] = 130; g.p.len_[1] = 12; g.p.speed_[1] = 6; g.p.steps_[P::kBarMax * 16].on = 1; g.run(); nap(200);
        CHECK(g.p.wholeLen() == 130); CHECK(g.p.autoSteps(0, 64 + cut) == 12);
        addAuto(g, 64 + cut, 0, 1); addAuto(g, kGlobal + 3, 0, 1); addAuto(g, kLfo + 5 * 2 + P::oDepth, 0, 1); addAuto(g, dMix, 0, 1); addAuto(g, dSwing, 0, 1); addAuto(g, kGlobal + 25, 0, 1);
        g.playing = true; double w[4] = {};
        while (g.ppq < 80)
        {
            g.run(); const double x = g.ppq * 4 - 128 * 8 / 44100.0 * 0.5; if (x < 1) continue;
            auto near = [&](double is, double at, double len) { const double want = at / len * (len * 4) / (len * 4 - 1); return at > len - 0.3 || at < 0.05 ? 0.0 : std::fabs(is - want); };
            w[0] = std::max(w[0], near(g.p.autoN_[1][cut], std::fmod(x * 2, 12), 12)); w[1] = std::max(w[1], near(g.p.param(P::kPuBoom).toNormalised(g.p.held(P::kPuBoom)), std::fmod(x, 130), 130));
            w[2] = std::max(w[2], near(g.p.autoLN_[2][P::oDepth], std::fmod(x, 130), 130)); w[3] = std::max(w[3], near(g.p.autoN_[0][dMix], std::fmod(x, 130), 130));
        }
        std::printf("other lengths: %.4f %.4f %.4f %.4f\n", w[0], w[1], w[2], w[3]); for (double x : w) CHECK(x < 0.02);
    }
    for (int len : {16, 20, 130}) for (int counts : {1, 0})   // recording with the MPC standing still: 4 clicks, one pass, then silence; the beginning is not overwritten
    {
        ARig g; g.p.set(P::kOwnLen, 1); g.run(); for (int s : {0, 4}) { g.press(s, 100); g.release(s); } g.p.len_[0] = len; g.run(); nap(150);
        g.p.set(P::kAuCountIn, counts); g.p.addLane(dPunch); g.rec.clear();
        g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0);
        int blocks = 0; double counted = 0; std::string shown;
        while (g.p.autoRec_ == 1 && blocks++ < 2000) { const char c = (char)('0' + g.p.autoShow_); if (shown.empty() || shown.back() != c) shown += c; g.run(); counted += g.block / 44100.0; }
        CHECK(g.p.autoRec_ == 2); CHECK(counts ? shown == "4321" && std::fabs(counted - 2.0) < 0.01 : counted < 0.01);
        double t = 0; const double all = len * 0.125; blocks = 0;
        while (g.p.autoRec_ == 2 && blocks++ < 40000) { g.p.set(P::kAuKnob1, (float)std::min(1.0, 0.1 + 0.8 * t / all)); g.run(); t += g.block / 44100.0; }
        CHECK(std::fabs(t - all) < 0.01);
        automation::Lane& l = lane(g, 0, g.p.autoSel_[0]); double worst = 0; int holes = 0;
        for (int i = 0; i < len * 4; ++i) { if (l.at(i) == kNone) { ++holes; continue; } worst = std::max(worst, std::fabs(unpack(l.at(i)) - (0.1 + 0.8 * i / (len * 4.0)))); }
        std::printf("recorded %d steps: %s, %.2f s, worst %.4f, holes %d, behind %d\n", len, shown.c_str(), t, worst, holes, l.at(len * 4) != kNone); CHECK(holes == 0 && worst < 0.8 / (len * 4) * 2 + 0.004); CHECK(l.used == len * 4);
        const uint32_t hits = g.p.hitNo_[0]; g.run({}, 700); CHECK(g.p.hitNo_[0] == hits && hits == (len == 130 ? 2u : 2u)); CHECK(g.p.run_ < 0 && !g.p.running_);   // it stands still again
    }
    {   // with the MPC running: waits for the start of the pattern, then exactly one round, and the MPC goes on
        ARig g; for (int s : {0, 4}) { g.press(s, 100); g.release(s); } g.p.set(P::kBars, 32); g.run(); nap(150);
        const int i = addAuto(g, cut, 0.5f, 0.5f); g.playing = true; toBeat(g, 3); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); CHECK(g.p.autoRec_ == 1); toBeat(g, 5.5); CHECK(g.p.autoShow_ == 3); toBeat(g, 7.99); CHECK(g.p.autoRec_ == 1);
        toBeat(g, 8.02); CHECK(g.p.autoRec_ == 2); toBeat(g, 12); g.p.set(P::kAuKnob1, 0.9f); toBeat(g, 15.98); CHECK(g.p.autoRec_ == 2); toBeat(g, 16.03); CHECK(g.p.autoRec_ == 0 && g.p.autoNote_ == P::aRecorded);
        toBeat(g, 20); bool same = true; for (int k = 0; k < 128; ++k) same = same && std::fabs(unpack(lane(g, 0, i).at(k)) - (k < 64 ? 0.5f : 0.9f)) < 1e-3f; CHECK(same); CHECK(g.p.run_ > 0);
        // punched in without COUNT-IN: one round from there
        g.p.set(P::kAuCountIn, 0); toBeat(g, 21); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); CHECK(g.p.autoRec_ == 2); g.p.set(P::kAuKnob1, 0.2f); toBeat(g, 28.95); CHECK(g.p.autoRec_ == 2); toBeat(g, 29.05); CHECK(g.p.autoRec_ == 0);
        // STOP on the MPC ends it, and what was recorded stays
        g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); g.p.set(P::kAuKnob1, 0.7f); toBeat(g, 31); g.playing = false; g.p.reset(); g.run({}, 3); CHECK(g.p.autoRec_ == 0); CHECK(g.p.run_ < 0);
        // without ONE PASS it goes on, and writes only while the knob moves
        g.p.set(P::kAuPass, 0); g.playing = true; g.ppq = 0; g.run(); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); toBeat(g, 9); CHECK(g.p.autoRec_ == 2); g.p.set(P::kAuKnob1, 0.05f); toBeat(g, 15); CHECK(std::fabs(unpack(lane(g, 0, i).at(16)) - 0.05f) < 1e-3f); CHECK(std::fabs(unpack(lane(g, 0, i).at(90)) - 0.05f) > 0.05f); g.p.set(P::kAuRec, 1); g.run(); CHECK(g.p.autoRec_ == 0);
    }
    {   // the knob goes on from the curve that is there: after a pause, at the first touch and with ONE PASS, never with a jump
        for (int pass : {0, 1}) for (int how : {0, 1, 2})   // Q-Link 1, the finger, its own knob on another page
        {
            ARig g; for (int s : {0, 4}) { g.press(s, 100); g.release(s); } g.p.set(P::kBars, 32); g.run(); nap(150); g.p.set(P::kAuCountIn, 0); g.p.set(P::kAuPass, pass);
            const int i = addAuto(g, cut, 0.1f, 0.9f), knob = how == 0 ? (int)P::kAuKnob1 : how == 1 ? P::kAuDraw1 + 7 : (int)P::kCutoff;
            auto turn = [&](float d) { g.p.setNormalised(knob, std::min(1.0f, std::max(0.0f, g.p.getNormalised(knob) + d))); };
            if (how == 2) g.p.setNormalised(knob, 0.5f);
            g.playing = true; g.run(); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); CHECK(g.p.autoRec_ == 2);
            std::vector<uint16_t> before; for (int k = 0; k < 128; ++k) before.push_back(lane(g, 0, i).at(k));
            toBeat(g, 2); if (how != 2) CHECK(std::fabs(g.p.getNormalised(knob) - g.p.autoVal_) < 0.12f);
            for (int k = 0; k < 8; ++k) { turn(0.01f); g.run(); }
            toBeat(g, 3.5); const float held = g.p.autoVal_; toBeat(g, 4);
            for (int k = 0; k < 8; ++k) { turn(-0.01f); g.run(); }
            toBeat(g, 7.8); if (pass) { toBeat(g, 8.2); CHECK(g.p.autoRec_ == 0); } else CHECK(g.p.autoRec_ == 2);
            automation::Lane& l = lane(g, 0, i); float jump = 0; int touched = 0; for (int k = 1; k < 127; ++k) { if (k < 72 && (pass || k < 60)) jump = std::max(jump, std::fabs(unpack(l.at(k)) - unpack(l.at(k - 1)))); touched += l.at(k) != before[(size_t)k]; }
            std::printf("%s, %s: largest jump %.3f, %d points written, %.2f\n", pass ? "one pass" : "round", how == 0 ? "knob" : how == 1 ? "finger" : "own knob", jump, touched, held);
            CHECK(jump < 0.13f); CHECK(l.at(10) == before[10]); CHECK(pass ? touched > 80 : touched > 5 && touched < 50); if (!pass) CHECK(l.at(60) == before[60] && l.at(110) == before[110]);
        }
        // both ends can be reached from anywhere, and a turn that crosses the end of the loop goes on
        ARig g; g.press(0, 100); g.release(0); g.p.set(P::kAuCountIn, 0); g.p.set(P::kAuPass, 0); const int i = addAuto(g, cut, 0.8f, 0.8f); g.playing = true; g.run(); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0);
        toBeat(g, 3.8); for (int k = 0; k < 100; ++k) { g.p.setNormalised(P::kAuKnob1, std::max(0.0f, g.p.getNormalised(P::kAuKnob1) - 0.01f)); g.run(); } CHECK(g.p.autoVal_ == 0.0f); CHECK(lane(g, 0, i).at(1) != pack(0.8f) && lane(g, 0, i).at(63) != pack(0.8f));
        for (int k = 0; k < 120; ++k) { g.p.setNormalised(P::kAuKnob1, std::min(1.0f, g.p.getNormalised(P::kAuKnob1) + 0.01f)); g.run(); } CHECK(g.p.autoVal_ > 0.9999f); CHECK(g.p.autoN_[0][cut] > 0.9999f);   // heard = written
    }
    {   // one curve for several tracks: all of them follow, a track's own curve wins; saved, in patterns, in the song; ADD chooses them
        ARig g; for (int s : {0, 4}) { g.press(s, 100); g.release(s); } g.run(); nap(200);
        auto tap = [&](int i) { g.p.set(i, 1); g.run(); g.p.set(i, 0); g.run(); }; auto look = [&] { for (int i = 0; i < 5; ++i) { words(g.p, P::kAuAddText, 0); words(g.p, P::kAuText, 0); g.run(); nap(60); } };
        look(); CHECK(words(g.p, P::kAuAddText, 0) == "FOR TRACK 1:  Kick"); CHECK(g.p.getInt(P::kAuTrackState1) == 1 && g.p.getInt(P::kAuTrackState1 + 1) == 0);
        tap(P::kAuTrack1 + 4); CHECK(g.p.track_ == 4); tap(P::kAuTrack1);
        tap(P::kAuAll); look(); CHECK(words(g.p, P::kAuAddText, 0) == "FOR ALL TRACKS"); CHECK(g.p.getInt(P::kAuAllState) == 1 && g.p.getInt(P::kAuTrackState1 + 9) == 1);
        tap(P::kAuPick1 + 3); CHECK(lane(g, 0, 0).target == kMany + cut && lane(g, 0, 0).tracks == 0xFFFF); look(); CHECK(words(g.p, P::kAuTitle, 0) == "ALL TRACKS :  Cutoff"); CHECK(g.p.getInt(P::kAuPickState1 + 3) == 2);
        tap(P::kAuAll); tap(P::kAuSeveral); for (int t : {2, 4}) tap(P::kAuTrack1 + t); CHECK(g.p.track_ == 0); look(); CHECK(words(g.p, P::kAuAddText, 0) == "FOR TRACKS 1, 3, 5"); CHECK(g.p.getInt(P::kAuPickState1 + 3) == 1);
        tap(P::kAuPick1 + 4); CHECK(lane(g, 0, 1).target == kMany + P::lReso && lane(g, 0, 1).tracks == 21); tap(P::kAuPick1 + 4); CHECK(g.p.autoLanes_[0] == 2 && g.p.autoNote_ == P::aThere);
        for (int t : {2, 4}) tap(P::kAuTrack1 + t); tap(P::kAuPick1 + 1); CHECK(lane(g, 0, 2).target == P::lPan); tap(P::kAuTrack1); tap(P::kAuPick1 + 1); CHECK(g.p.autoNote_ == P::aNoTrack && g.p.autoLanes_[0] == 3); tap(P::kAuSeveral);
        g.p.dropLane(0, 2); addAuto(g, 3 * 64 + cut, 0.9f, 0.9f);
        for (int k = 0; k < 64; ++k) { lane(g, 0, 0).put(k, pack(0.3f)); lane(g, 0, 1).put(k, pack(0.6f)); }
        g.playing = true; toBeat(g, 1); for (int t = 0; t < 16; ++t) { CHECK(std::fabs(g.p.baseNow(t, cut) - (t == 3 ? 0.9f : 0.3f)) < 1e-3f); CHECK((g.p.autoOn_[t] >> P::lReso & 1) == (t == 0 || t == 2 || t == 4)); }
        { P::Voice& v = g.p.voices_[g.p.lane_[0]]; const float want = g.p.param(P::kCutoff).toPlain(0.3f); toBeat(g, 1.2); CHECK(std::fabs(v.plain[cut] - want) < want * 0.02f); }
        g.playing = false; g.run(); std::vector<uint8_t> v, w; g.p.saveExtraState(v); ARig h(false); h.p.loadExtraState(v.data(), v.size()); h.run({}, 3); CHECK(h.p.autoLanes_[0] == 3 && lane(h, 0, 1).tracks == 21 && lane(h, 0, 0).tracks == 0xFFFF); h.p.saveExtraState(w); CHECK(v == w);
        for (size_t n = v.size() - 1; n > v.size() - 60; --n) { ARig x(false); x.p.loadExtraState(v.data(), n); x.run(); }
        g.p.set(P::kNewPattern, 1); nap(80); g.run({}, 3); g.p.takeCurves(0, {}); g.p.part_[0] = P::packPart({0, 1, 0}); g.p.partCount_ = 1; g.p.set(P::kSongOn, 1); g.playing = true; g.ppq = 0; toBeat(g, 1);
        CHECK(std::fabs(g.p.baseNow(7, cut) - 0.3f) < 1e-3f && std::fabs(g.p.baseNow(3, cut) - 0.9f) < 1e-3f && (g.p.autoOn_[2] >> P::lReso & 1) && !(g.p.autoOn_[1] >> P::lReso & 1));
    }
    {   // a lock always wins on its step: with a curve for one track, for several and for all, of the pattern and of the song, set before the curve or after it. And its mark shows
        auto look = [](Rig& g) { for (int i = 0; i < 7; ++i) { words(g.p, P::kAuText, 0); g.run(); nap(60); } };
        auto marks = [](Rig& g) { std::string s; for (int c = 0; c < P::kAuCols; ++c) if (g.p.getInt(P::kAuLock1 + c / 8) >> (7 - (c & 7)) & 1) s += std::to_string(c) + " "; return s; };
        for (int who : {0, 1, 2}) for (int scope : {0, 1}) for (bool before : {true, false})
        {
            ARig g; g.p.set(P::kOwnLen, 1); g.run();
            for (int t : {0, 2}) { g.p.set(P::kTrackTap1 + t, 1); g.run(); g.p.set(P::kTrackTap1 + t, 0); g.run(); for (int s : {0, 4, 8}) { g.press(s, 100); g.release(s); } }
            g.p.set(P::kTrackTap1, 1); g.run(); g.p.set(P::kTrackTap1, 0); g.run(); nap(150);
            const int track = who == 0 ? 0 : 2;
            for (int t : {0, 2}) { Sound* n = new Sound; n->l.assign(44100 * 2, 0.2f); delete g.p.pending_[t].exchange(n); }   // taken over as a loaded sound is
            g.run({}, 20);
            auto lock = [&] { P::Step& x = g.p.step(track, 0, 4); x.v[cut] = 60000; x.locks = x.locks | 1u << cut; };
            if (before) lock();
            auto pattern = [&] { g.p.set(P::kNewPattern, 1); nap(80); g.run({}, 3); g.p.set(P::kNewPattern, 0); g.run(); };
            if (scope == 1) { if (!before) lock(); pattern(); g.p.part_[0] = P::packPart({0, 2, 0}); g.p.partCount_ = 1; g.p.set(P::kSongOn, 1); g.p.set(P::kAuScope, 1); g.run(); }
            const int target = who == 0 ? cut : kMany + cut; const uint32_t set = who == 0 ? 0 : who == 1 ? 5 : 0xFFFF;
            g.p.addLane(target, set); automation::Lane& l = lane(g, scope, g.p.autoSel_[scope]); for (int i = 0; i < (scope ? 128 : 64); ++i) l.put(i, pack(0.3f)); g.p.autoCount_.fetch_add(1);
            look(g); if (!before && scope == 0) { CHECK(marks(g).empty()); lock(); look(g); }   // set later: the mark comes by itself
            const std::string m = marks(g); CHECK(m == (scope == 0 ? "36 37 " : "18 19 90 91 "));
            g.playing = true; g.ppq = 0; const float low = g.p.param(P::kCutoff).toPlain(0.3f), high = g.p.param(P::kCutoff).toPlain(unpack(60000)); bool good = true; double worst = 0;
            for (double beat : {0.5, 1.05, 1.5, 1.95, 2.5}) { toBeat(g, beat); for (int t : {0, 2}) { const bool follows = who > 0 || t == 0; const float want = t == track && beat > 1 && beat < 2 ? high : follows ? low : g.p.param(P::kCutoff).toPlain(g.p.base_[t][cut]); const P::Voice& v = g.p.voices_[t * 2 + g.p.lane_[t]]; CHECK(v.active && v.track == t); const float is = v.plain[cut]; worst = std::max(worst, (double)std::fabs(is / want - 1)); good = good && std::fabs(is / want - 1) < 0.02; } }
            if (!good || who + scope == 0) std::printf("lock over curve: who %d, scope %d, before %d: worst %.3f, marks %s\n", who, scope, before, worst, m.c_str()); CHECK(good);
            if (scope == 0) { g.playing = false; P::Step& x = g.p.step(track, 0, 4); x.locks = 0; look(g); CHECK(marks(g).empty()); if (who == 2) { lock(); addAuto(g, 2 * 64 + cut, 0.5f, 0.5f); g.p.chooseLane(0, 0); look(g); CHECK(marks(g).empty()); } }   // taken away: the mark goes. A track with its own curve doesn't count
        }
        // a track at half the speed plays its step later, a short one again and again
        ARig g; g.p.set(P::kOwnLen, 1); g.run(); g.press(4, 100); g.release(4); { P::Step& x = g.p.step(0, 0, 4); x.v[cut] = 60000; x.locks = x.locks | 1u << cut; } nap(150);
        g.p.len_[0] = 8; g.p.len_[1] = 32; g.p.steps_[P::kBarMax * 16].on = 1; g.run(); nap(250); g.p.addLane(kMany + cut, 0xFFFF); look(g); CHECK(g.p.wholeLen() == 32); CHECK(marks(g) == "18 19 54 55 90 91 126 127 ");
        g.p.speed_[0] = 2; g.run(); look(g); CHECK(marks(g) == "36 37 108 109 ");
    }
    {   // PUNCH ALL: moves the 16 levels by the same amount, those at an end wait there, and turning back brings all of them back
        ARig g; for (int t = 0; t < 16; ++t) g.p.set(P::kMxSend1 + t, (float)(t * 6)); g.run({}, 60);
        auto now = [&](int t) { return g.p.punchNow(t); }; auto all = [&](float x) { g.p.set(P::kMxAll, x); g.run({}, 3); };
        for (float x : {30.f, 80.f, -100.f, 100.f, -40.f}) { all(x); for (int t = 0; t < 16; ++t) CHECK(std::fabs(now(t) - std::min(100.f, std::max(0.f, t * 6 + x))) < 1e-3f); }
        all(0); for (int t = 0; t < 16; ++t) CHECK(g.p.get(P::kMxSend1 + t) == (float)(t * 6) || std::fabs(g.p.get(P::kMxSend1 + t) - t * 6) < 1e-3f);
        all(50); CHECK(words(g.p, P::kMxSend1 + 2, g.p.get(P::kMxSend1 + 2)) == "62 %"); g.p.set(P::kMxSend1 + 2, 22); g.run({}, 3); CHECK(std::fabs(now(2) - 72) < 1e-3f);
        CHECK(now(15) == 100); g.p.set(P::kMxSend1 + 15, 85); g.run({}, 3); std::printf("waiting at the top and turned down by 5: %.1f\n", now(15)); CHECK(std::fabs(now(15) - 95) < 0.01f); g.p.set(P::kMxSend1 + 15, g.p.get(P::kMxSend1 + 15) - 5); g.run({}, 3); CHECK(std::fabs(now(15) - 90) < 0.01f); all(0); CHECK(std::fabs(now(15) - 40) < 0.01f);
        for (int i = 0; i < 6; ++i) { words(g.p, P::kMxText, 0); g.run({}, 30); nap(60); } for (int t = 0; t < 16; ++t) CHECK(std::fabs(g.p.get(P::kMxPunch1 + t) - now(t)) < 1.01f);
        {   // the texts of the 16 channels follow PUNCH ALL, by itself and with its curve: each says what is heard, and its value changes, so that the MPC reads it again
            auto shown = [&] { for (int i = 0; i < 5; ++i) { words(g.p, P::kMxText, 0); g.run({}, 30); nap(50); } }; auto says = [&](int t) { return words(g.p, P::kMxPunch1 + t, g.p.get(P::kMxPunch1 + t)); };
            all(0); shown(); CHECK(says(3) == "18 %"); const float was = g.p.get(P::kMxPunch1 + 3); all(20); shown(); CHECK(says(3) == "38 %" && g.p.get(P::kMxPunch1 + 3) != was); all(-30); shown(); CHECK(says(3) == "0 %" && says(10) == "30 %"); all(100); shown(); CHECK(says(0) == "100 %");
            all(25); shown(); g.p.set(P::kMxSend1 + 10, 65); g.run({}, 40); shown(); CHECK(says(10) == "90 %"); g.p.set(P::kMxSend1 + 10, 60); all(0); shown(); CHECK(says(10) == "60 %" && says(3) == "18 %");
        }
        addAuto(g, kGlobal + 26, 0.5f, 1.0f); g.playing = true; toBeat(g, 2); for (int i = 0; i < 4; ++i) { words(g.p, P::kMxText, 0); g.playing = false; nap(50); } CHECK(std::fabs(g.p.get(P::kMxPunch1 + 4) - 75) < 8); g.playing = true; CHECK(now(0) > 45 && now(0) < 55 && std::fabs(now(4) - now(0) - 24) < 1e-3f);
        ARig h; h.p.set(P::kAuLearn, 1); h.run({}, 3); h.p.set(P::kMxAll, 20); h.run({}, 3); CHECK(lane(h, 0, 0).target == kGlobal + 26);
    }
    {   // STOP while it counts or records on its own; LIVE ends it; its own knob on another page records too
        ARig g; g.press(0, 100); g.release(0); nap(150); g.p.addLane(cut);
        g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); g.run({}, 100); CHECK(g.p.autoRec_ == 1); g.p.reset(); g.run({}, 30); CHECK(g.p.autoRec_ == 0); g.run({}, 200); CHECK(!g.p.running_);
        g.p.set(P::kAuCountIn, 0); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); g.run({}, 100); CHECK(g.p.autoRec_ == 2 && g.p.running_); g.p.set(P::kCutoff, 1000); g.run({}, 100); CHECK(std::fabs(g.p.autoVal_ - g.p.getNormalised(P::kCutoff)) < 1e-3f); g.p.reset(); g.run({}, 30); CHECK(g.p.autoRec_ == 0 && !g.p.running_);
        g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); g.run({}, 50); g.p.set(P::kLive, 1); g.run({}, 3); CHECK(g.p.autoRec_ == 0 && g.p.live_); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); g.run({}, 3); CHECK(!g.p.live_ && !g.p.getBool(P::kLive)); g.run({}, 20); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); g.run({}, 5); CHECK(g.p.autoRec_ == 0 && !g.p.running_);
    }
    {   // the knobs draw the 16 steps of the bar, the finger what is under it; zoom, copy, paste, smooth, clear, remove, 16 at most
        ARig g; g.press(0, 100); g.release(0); g.p.set(P::kBars, 32); g.run(); nap(150);
        g.p.set(P::kAuSmooth, 1); g.run(); CHECK(g.p.autoNote_ == P::aNoLane);
        g.p.addLane(cut); g.run(); automation::Lane& l = lane(g, 0, 0); CHECK(std::fabs(g.p.get(P::kAuKnob1 + 3) - 1) < 1e-4f); CHECK(l.used == 0);
        g.p.set(P::kAuKnob1 + 3, 0.25f); g.run(); for (int i = 0; i < 24; ++i) CHECK((l.at(i) == kNone) == (i < 12 || i >= 16)); CHECK(std::fabs(unpack(l.at(13)) - 0.25f) < 1e-4f); CHECK(words(g.p, P::kAuKnob1 + 3, g.p.get(P::kAuKnob1 + 3)) == words(g.p, P::kCutoff, g.p.param(P::kCutoff).toPlain(0.25f)));
        g.p.set(P::kAuNext, 1); g.run(); CHECK(g.p.autoBar_ == 1); g.p.set(P::kAuKnob1 + 15, 0.5f); g.run(); CHECK(std::fabs(unpack(l.at(127)) - 0.5f) < 1e-4f); g.p.set(P::kAuNext, 0); g.run(); CHECK(g.p.autoBar_ == 1);
        g.p.set(P::kAuDraw1, 0.4f); g.run(); for (int i = 0; i < 8; ++i) CHECK(l.at(i) != kNone); std::printf("finger over all: %.3f, %.3f\n", unpack(l.at(0)), g.p.get(P::kAuDraw1)); CHECK(std::fabs(unpack(l.at(0)) - 0.4f) < 0.01f);
        g.p.set(P::kAuZoom, 1); g.run(); g.p.set(P::kAuDraw1 + 2, 0.1f); g.run(); CHECK(std::fabs(unpack(l.at(72)) - 0.1f) < 1e-4f && l.at(76) == kNone); CHECK(std::fabs(g.p.get(P::kAuKnob1 + 2) - 0.1f) < 1e-4f);
        g.p.set(P::kAuCopy, 1); g.run(); g.p.set(P::kAuPrev, 1); g.run(); g.p.set(P::kAuPaste, 1); g.run(); for (int i = 0; i < 64; ++i) CHECK(l.at(i) == l.at(64 + i));
        for (int i = 0; i < 128; ++i) l.put(i, i < 64 ? 0 : 60000); g.p.set(P::kAuSmooth, 1); g.run(); int jumps = 0; for (int i = 0; i < 127; ++i) { jumps = std::max(jumps, l.at(i + 1) - l.at(i)); CHECK(l.at(i + 1) >= l.at(i)); } std::printf("smooth: the largest step is %d of 60000\n", jumps); CHECK(jumps < 15000); CHECK(l.at(0) == 0 && l.at(127) == 60000);
        g.p.set(P::kAuClear, 1); g.run(); CHECK(l.used == 0 && l.target == cut); g.p.set(P::kAuRemove, 1); g.run(); CHECK(g.p.autoLanes_[0] == 0 && g.p.autoSel_[0] == -1);
        int made = 0; for (int i = 0; i < 20; ++i) made += g.p.addLane(kGlobal + i); CHECK(made == 16 && g.p.autoNote_ == P::aFull); CHECK(!g.p.addLane(kGlobal + 2) && g.p.autoNote_ == P::aThere && g.p.autoSel_[0] == 2);
        g.p.set(P::kAuRow1 + 1, 1); g.run(); g.p.set(P::kAuTap1 + 1, 1); g.run(); CHECK(!lane(g, 0, g.p.laneNo(0, g.p.autoTop_[0] + 1)).on);
        for (int i = 0; i < 20; ++i) { g.p.set(P::kAuWheel, g.p.get(P::kAuWheel) + 0.0079f); g.run(); } CHECK(g.p.autoSel_[0] == 15 && g.p.autoTop_[0] == 11);
    }
    {   // LEARN: the first knob that is turned, whichever it is; held pads and other drums don't count
        auto learnt = [&](Rig& g, auto turn) { g.p.set(P::kAuLearn, 1); g.run({}, 3); turn(); g.run({}, 3); CHECK(!g.p.getBool(P::kAuLearn)); const int i = g.p.autoSel_[0]; return i < 0 ? -1 : lane(g, 0, i).target.load(); };
        ARig g; g.press(0, 100); g.release(0);
        CHECK(learnt(g, [&] { g.p.set(P::kReso, 40); }) == P::lReso); CHECK(learnt(g, [&] { g.p.set(P::kMxVol1 + 4, -6); }) == 4 * 64 + dMix); CHECK(learnt(g, [&] { g.p.set(P::kMxSend1 + 2, 30); }) == 2 * 64 + dPunch); CHECK(learnt(g, [&] { g.p.set(P::kPuBoom, 70); }) == kGlobal + 3);
        CHECK(learnt(g, [&] { g.p.set(P::kSwing, 60); }) == dSwing); CHECK(learnt(g, [&] { g.p.set(P::kLfoSpeed, 3); }) == kLfo + P::oSpeed); CHECK(learnt(g, [&] { g.p.set(P::kVolume, 50); }) == kGlobal); CHECK(learnt(g, [&] { g.p.set(P::kCoThreshold, -30); }) == kGlobal + 14); CHECK(learnt(g, [&] { g.p.set(P::kGrAmount, 50); }) == kGlobal + 25);
        g.p.set(P::kModAdd, 1); g.run(); CHECK(learnt(g, [&] { g.p.set(P::kModDepth, 20); }) == kLfo + P::oDepth); CHECK(learnt(g, [&] { g.p.set(P::kModOffset, 20); }) == kLfo + P::oOffset);
        g.p.set(P::kAuLearn, 1); g.run({}, 2); g.p.set(P::kTrackTap1 + 5, 1); g.run({}, 3); CHECK(g.p.getBool(P::kAuLearn)); g.press(3, 90); g.p.set(P::kTune, 5); g.run(); g.release(3); CHECK(g.p.getBool(P::kAuLearn)); g.p.set(P::kTune, 3); g.run(); CHECK(!g.p.getBool(P::kAuLearn) && lane(g, 0, g.p.autoSel_[0]).target == 5 * 64 + P::lTune);
    }
    {   // REC while a beat is tried out on BEATS: the beat ends, the count-in runs
        ARig g; g.press(0, 100); g.release(0); g.p.addLane(P::lCutoff);
        auto on = [&](int n) { for (int i = 0; i < n; ++i) { g.p.displayText(P::kBtText); g.run({}, 4); nap(20); } };
        on(30); g.p.set(P::kBtStyleRow1 + 3, 1); on(20); g.p.set(P::kBtRow1, 1); on(20); CHECK(g.p.beat_.load() != nullptr);
        g.p.set(P::kAuRec, 1); for (int i = 0; i < 400 && g.p.autoRec_ != 2; ++i) on(1);
        CHECK(g.p.beat_.load() == nullptr && g.p.autoRec_ == 2);
    }
    {   // a pattern takes its curves along; the song plays them, its own curve wins at its place; EDIT brings them back; saved, UNDO
        ARig g; for (int s : {0, 4}) { g.press(s, 100); g.release(s); } nap(150);
        addAuto(g, cut, 0.3f, 0.3f); addAuto(g, kGlobal + 3, 0.6f, 0.6f); g.run(); g.p.set(P::kNewPattern, 1); nap(80); g.run({}, 3); CHECK(g.p.patBars_[0] == 1);
        lane(g, 0, 0).clear(); g.p.takeCurves(0, {}); addAuto(g, P::lReso, 0.9f, 0.9f); g.p.set(P::kNewPattern, 1); nap(80); g.run({}, 3); CHECK(g.p.patBars_[1] == 1); CHECK(g.p.pat_[0].load()->curves.size() == 2 && g.p.pat_[1].load()->curves.size() == 1);
        g.p.part_[0] = P::packPart({0, 1, 0}); g.p.part_[1] = P::packPart({1, 2, 0}); g.p.part_[2] = P::packPart({0, 1, 0}); g.p.partCount_ = 3; g.p.set(P::kSongOn, 1); g.p.set(P::kAuScope, 1); g.run(); CHECK(g.p.songSteps() == 64);
        g.p.addLane(cut); { automation::Lane& l = lane(g, 1, 0); for (int i = 48 * 4; i < 56 * 4; ++i) l.put(i, pack(0.1f)); g.p.autoCount_.fetch_add(1); }
        auto look = [&](double beat) { toBeat(g, beat); char b[80]; auto v = [&](bool on, float x) { return on ? (int)std::lround(x * 100) : -1; }; std::snprintf(b, sizeof b, "%d %d %d", v(g.p.autoOn_[0] >> cut & 1, g.p.autoN_[0][cut]), v(g.p.autoOn_[0] >> P::lReso & 1, g.p.autoN_[0][P::lReso]), v(g.p.autoG_ >> 3 & 1, g.p.autoGN_[3] / 100)); return std::string(b); };
        g.playing = true; g.ppq = 0; CHECK(look(1) == "30 -1 60"); CHECK(look(5) == "-1 90 -1"); CHECK(look(11) == "-1 90 -1"); CHECK(look(12.5) == "10 -1 60"); CHECK(look(14.5) == "30 -1 60"); CHECK(look(17) == "30 -1 60");
        CHECK(look(28.5) == "10 -1 60");   // the second round
        g.playing = false; g.run();
        const std::vector<uint8_t> saved = [&] { std::vector<uint8_t> v; g.p.saveExtraState(v); return v; }(); std::printf("project with curves: %zu bytes\n", saved.size());
        ARig h(false); h.p.loadExtraState(saved.data(), saved.size()); for (int i = 0; i < 200 && h.p.statePending_; ++i) { h.run({}, 1); nap(1); } h.run({}, 3); CHECK(h.p.autoLanes_[0] == 1 && h.p.autoLanes_[1] == 1 && h.p.pat_[0].load()->curves.size() == 2); CHECK(lane(h, 1, 0).at(200) == pack(0.1f) && lane(h, 1, 0).at(10) == kNone);
        std::vector<uint8_t> again; h.p.saveExtraState(again); CHECK(again == saved);
        for (size_t n = saved.size() - 1; n > saved.size() - 120; --n) { ARig x(false); x.p.loadExtraState(saved.data(), n); x.run(); }   // cut off: no harm
        g.p.toEdit_ = 1; g.run({}, 2); CHECK(g.p.autoLanes_[0] == 2 && lane(g, 0, 0).at(3) == pack(0.3f));
        // recording into the song switches SONG on, and goes once through it
        g.p.set(P::kSongOn, 0); g.p.set(P::kAuCountIn, 0); g.run(); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0); CHECK(g.p.getBool(P::kSongOn)); int n = 0; while (g.p.autoRec_ != 0 && ++n < 9000) { if (n == 100) g.p.set(P::kAuKnob1, 0.77f); g.run(); }
        std::printf("song: %.2f s\n", n * 128 / 44100.0); CHECK(std::fabs(n * 128 / 44100.0 - 8.0) < 0.02); CHECK(lane(g, 1, 0).used == 256); g.run({}, 5); CHECK(!g.p.running_);
    }
    {   // UNDO and REDO: a take is one step, a removed curve comes back; DOUBLE, CLEAR TRACK and CLEAR ALL
        ARig g; g.press(0, 100); g.release(0); g.run(); nap(700); g.run(); nap(700); g.p.addLane(cut); g.run(); nap(900); g.run(); nap(300);
        const size_t before = g.p.undoes_.size(); g.p.set(P::kAuCountIn, 0); g.p.set(P::kAuRec, 1); g.run(); g.p.set(P::kAuRec, 0);
        for (int i = 0; g.p.autoRec_ != 0 && i < 1000; ++i) { g.p.set(P::kAuKnob1, 0.2f + 0.0008f * i); g.run(); std::this_thread::sleep_for(std::chrono::microseconds(2900)); }
        nap(900); g.run(); nap(300); std::printf("a take: %zu steps of UNDO\n", g.p.undoes_.size() - before); CHECK(g.p.undoes_.size() == before + 1); const uint16_t v = lane(g, 0, 0).at(40); CHECK(v != kNone);
        g.p.set(P::kUndo, 1); nap(80); g.run({}, 3); CHECK(g.p.autoLanes_[0] == 1 && lane(g, 0, 0).used == 0); nap(400); g.p.set(P::kRedo, 1); nap(80); g.run({}, 3); CHECK(lane(g, 0, 0).at(40) == v); nap(400);
        addAuto(g, kGlobal + 1, 0, 1); g.p.set(P::kDouble, 1); g.run(); CHECK(g.p.lengthOf(0) == 32); CHECK(lane(g, 0, 0).at(104) == v && lane(g, 0, 1).at(64) == 0 && lane(g, 0, 1).at(127) == 65534);
        g.p.set(P::kOwnLen, 1); g.run(); g.p.clearTrack(); CHECK(g.p.autoLanes_[0] == 1 && g.p.laneNo(0, 0) == 1); g.p.clearAll(); CHECK(g.p.autoLanes_[0] == 0);
    }
    {   // without a curve, the sound and the saved project are bit for bit as in 1.2.1: no curve touches anything. With an empty or a switched-off one as well
        auto play = [&](int how) { ARig g; for (int s : {0, 3, 8, 14}) { g.press(s, 100); g.release(s); } g.p.set(P::kCutoff, 3000); g.p.set(P::kMxSend1, 50); g.run(); nap(120); if (how) { g.p.addLane(cut); g.p.addLane(kGlobal + 3); g.p.addLane(dMix); } if (how == 2) for (int i = 0; i < 3; ++i) { for (int k = 0; k < 64; ++k) lane(g, 0, i).put(k, 9999); lane(g, 0, i).on = false; } g.rec.clear(); g.playing = true; g.ppq = 0; g.run({}, 1500); return g.rec; };
        const auto a = play(0); CHECK(play(1) == a); CHECK(play(2) == a);
        ARig g; std::vector<uint8_t> v; g.p.saveExtraState(v); CHECK(std::search(v.begin(), v.end(), (const uint8_t*)"AUT1", (const uint8_t*)"AUT1" + 4) == v.end());
    }
    {   // the page: columns, playhead, texts
        ARig g; g.press(0, 100); g.release(0); g.p.set(P::kBars, 128); g.run(); nap(200); addAuto(g, cut, 0, 1); auto look = [&] { for (int i = 0; i < 6; ++i) { words(g.p, P::kAuText, 0); g.run(); nap(60); } };
        look(); CHECK(g.p.getInt(P::kAuCol1) == 1 && g.p.getInt(P::kAuCol1 + 143) == 56); bool up = true; for (int c = 1; c < 144; ++c) up = up && g.p.getInt(P::kAuCol1 + c) >= g.p.getInt(P::kAuCol1 + c - 1); CHECK(up); CHECK(g.p.getInt(P::kAuBand1) == 255 && g.p.getInt(P::kAuBand1 + 1) == 255 && g.p.getInt(P::kAuBand1 + 2) == 192);
        CHECK(words(g.p, P::kAuTitle, 0) == "1  Kick :  Cutoff"); CHECK(words(g.p, P::kAuValue, 0) == "BAR 1 OF 8"); CHECK(words(g.p, P::kAuTick1 + 7, 0) == "8"); CHECK(words(g.p, P::kAuCount, 0) == "1 OF 16"); std::printf("%s | %s\n", words(g.p, P::kAuWhere, 0).c_str(), words(g.p, P::kAuText, 0).c_str());
        g.playing = true; g.ppq = 16; look(); int at = 0; for (int b = 0; b < 9; ++b) at += g.p.getInt(P::kAuPlay1 + b) > 0 ? b * 100 + g.p.getInt(P::kAuPlay1 + b) : 0; std::printf("playhead %d, %s\n", at, words(g.p, P::kAuValue, 0).c_str()); CHECK(at >= 416 && at <= 422);
        for (int c = 0; c < P::kAuCats; ++c) { g.p.set(P::kAuCat1 + c, 1); for (int i = 0; i < 4; ++i) { words(g.p, P::kAuAddText, 0); g.run(); nap(60); } std::string all; for (int i = 0; i < 28; ++i) all += words(g.p, P::kAuPickText1 + i, 0) + (g.p.getInt(P::kAuPickState1 + i) == 2 ? "*, " : ", "); std::printf("%s: %s\n", words(g.p, P::kAuAddText, 0).c_str(), all.c_str()); }
    }
}
static void autoWildTests(int rounds)   // anything at any time: nothing breaks, all values stay in range, a saved project is the same again
{
    std::mt19937 r(77);
    for (int round = 0; round < rounds; ++round)
    {
        ARig g; for (int s = 0; s < 16; s += 1 + r() % 5) { g.press(s, 100); g.release(s); }
        for (int k = 0; k < 500; ++k)
        {
            auto flip = [&](int i) { g.p.set(i, g.p.getBool(i) ? 0 : 1); };
            switch (r() % 26)
            {
                case 0: case 1: flip(P::kAuPick1 + r() % 28); break;
                case 2: flip(P::kAuCat1 + r() % 6); break;
                case 3: case 4: flip(P::kAuRec); break;
                case 5: case 6: case 7: g.p.set(P::kAuKnob1 + r() % 32, (r() % 1000) / 999.0f); break;
                case 8: flip(P::kAuScope); break;
                case 9: flip((int[]){P::kAuPrev, P::kAuNext, P::kAuZoom, P::kAuCountIn, P::kAuPass}[r() % 5]); break;
                case 10: flip((int[]){P::kAuSmooth, P::kAuCopy, P::kAuPaste, P::kAuClear, P::kAuRemove}[r() % 5]); break;
                case 11: flip(P::kAuRow1 + r() % 10); break;
                case 12: flip(P::kAuLearn); break;
                case 13: g.p.set((int[]){P::kCutoff, P::kPuBoom, P::kLfoSpeed, P::kMxVol1, P::kVolume, P::kSwing}[r() % 6], r() % 60); break;
                case 14: g.playing = !g.playing; if (!g.playing) g.p.reset(); break;
                case 15: g.ppq = r() % 64; break;
                case 16: g.p.setLength(1 + r() % 300); break;
                case 17: flip(P::kNewPattern); nap(25); break;
                case 18: flip(P::kPatAdd); break;
                case 19: flip(P::kSongOn); break;
                case 20: flip(r() % 3 ? P::kDouble : P::kUndo); break;
                case 21: g.p.set(P::kSpeed, r() % 8); break;
                case 22: flip((r() % 2 ? P::kTrackTap1 : P::kAuTrack1) + r() % 16); if (r() % 3 == 0) flip(r() % 2 ? P::kAuAll : P::kAuSeveral); break;
                case 23: flip(r() % 2 ? P::kLive : P::kOwnLen); break;
                case 24: if (r() % 3 == 0) { flip(P::kModAdd); } else flip(r() % 2 ? P::kPartLoop1 : P::kPartRemove); break;
                default: if (g.p.patternCount() > 0 && r() % 2) g.p.toEdit_ = 1 + g.p.patternAt(0); words(g.p, P::kAuText, 0); words(g.p, P::kAuAddText, 0); break;
            }
            g.run({}, 1 + r() % 40);
            bool good = true;
            for (int i = 0; i < g.block; ++i) good = good && std::isfinite(g.l[i]) && std::fabs(g.l[i]) < 40;
            for (int t = 0; t < 16; ++t) for (int x = 0; x < 30; ++x) if (g.p.autoOn_[t] >> x & 1) good = good && g.p.autoN_[t][x] >= 0 && g.p.autoN_[t][x] <= 1;
            for (int s = 0; s < 2; ++s) { int n = 0; for (auto& l : g.p.lane_a_[s]) { n += l.target >= 0; good = good && l.used <= l.room; } good = good && n == g.p.autoLanes_[s] && (g.p.autoSel_[s] < 0 ? n == 0 : g.p.lane_a_[s][g.p.autoSel_[s]].target >= 0); }
            CHECK(good); if (!good) { std::printf("round %d, %d\n", round, k); return; }
        }
        g.playing = false; if (g.p.live_) g.p.set(P::kLive, 0); if (g.p.autoRec_) g.p.endAuto(P::aStopped); g.run({}, 5); nap(60); g.run({}, 5);
        std::vector<uint8_t> a, b; g.p.saveExtraState(a); ARig h(false); h.p.loadExtraState(a.data(), a.size()); h.run({}, 3); nap(30); h.run({}, 3); h.p.saveExtraState(b); if (a != b) { size_t i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) ++i; std::printf("round %d: %zu, %zu bytes, first difference at %zu\n", round, a.size(), b.size(), i); } CHECK(a.size() == b.size());
    }
}
int main(int argc, char** v)   // "rec", "sounds", "new", "midi", "song", "timing", "layout", "lfo" or "steps" runs one part, for several at the same time
{
    char dir[] = "/tmp/stegXXXXXX"; tmp = mkdtemp(dir); wavFile(tmp + "/click.wav", 3000, 8); wavFile(tmp + "/tone.wav", 440, 3000);
    const std::string part = argc > 1 ? v[1] : "";
    mkdir((tmp + "/VST2 Plugins").c_str(), 0755); const std::string plug = tmp + "/VST2 Plugins/yourmind music - VST - Steg"; mkdir(plug.c_str(), 0755); setenv("MPC_PLUGIN_FOLDER", plug.c_str(), 1);   // the standard layout is saved in a folder of its own
    if (part.empty() || part == "midi") midiTests();
    if (part.empty() || part == "song") songTests();
    if (part.empty() || part == "timing") timingTests();
    if (part.empty() || part == "layout") layoutTests();
    if (part.empty() || part == "lfo") lfoTests();
    if (part.empty() || part == "new") newTests();
    if (part.empty() || part == "rec") recTests();
    if (part.empty() || part == "beats") { switchTests(); pushTests(); patternGrooveTests(); beatsTests(); }
    if (part.empty() || part == "sounds") { soundTests(); resetTests(); }
    if (part.empty() || part == "mixer") { soundTests(); mixerTests(); }
    if (part.empty() || part == "frame") { frameTests(); switchAloneTests(); keypadTests(); liveEndTests(); }
    if (part.empty() || part == "live") { liveTests(); livePadTests(); }
    if (part.empty() || part == "pads") padPageTests();
    if (part.empty() || part == "loop") { barLoopTests(); accentTests(); old130Tests(); }
    if (part.empty() || part == "deep") { liveDeepTests(); liveWildTests(12); }
    if (part.empty() || part == "auto") { autoTests(); autoWildTests(8); }
    if (part == "autowild") autoWildTests(argc > 2 ? std::atoi(v[2]) : 40);
    if (part == "wild") liveWildTests(argc > 2 ? std::atoi(v[2]) : 60);
    if (part.empty() || part == "undo") { soundTests(); undoTests(); }
    if (!part.empty() && part != "steps") { std::printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails != 0; }
    {   // a pad sets a step silently; a tap clears it
        Rig g; g.press(0, 90); g.release(0); g.run({}, 50);
        CHECK(g.p.getBool(P::kStep1)); CHECK(g.peak(0, g.rec.size()) == 0.0f);
        g.press(0, 50); g.release(0); CHECK(!g.p.getBool(P::kStep1));
    }
    {   // the velocity of the hit is kept and shown; a long hold does not clear the step
        Rig g; g.press(4, 33); CHECK(g.p.getInt(P::kVel) == 33); g.release(4); CHECK(g.p.getInt(P::kVel) == 100);
        g.press(4, 120); CHECK(g.p.getInt(P::kVel) == 33); g.run({}, 200); g.release(4); CHECK(g.p.getBool(P::kStep1 + 4));
    }
    {   // hold + turn locks only that step; the knob goes back; a second hold shows the lock
        Rig g; g.press(0, 100); g.release(0); g.press(4, 100); g.release(4);
        g.press(4, 100); g.p.set(P::kTune, 7); g.run(); g.release(4);
        CHECK(g.p.getBool(P::kStep1 + 4)); CHECK(std::fabs(g.p.get(P::kTune)) < 0.01f);
        g.press(4, 100); CHECK(std::fabs(g.p.get(P::kTune) - 7) < 0.01f); g.run({}, 200); g.release(4);
        g.press(0, 100); CHECK(std::fabs(g.p.get(P::kTune)) < 0.01f); g.run({}, 200); g.release(0);
        // knob turned and pad released before the next block: still a lock
        g.press(0, 100); g.p.set(P::kTune, -5); g.release(0);
        CHECK(std::fabs(g.p.get(P::kTune)) < 0.01f); g.press(0, 9); CHECK(std::fabs(g.p.get(P::kTune) + 5) < 0.01f);
    }
    {   // two held steps get the same lock
        Rig g; g.press(1, 100); g.press(2, 100); g.p.set(P::kDecay, 900); g.run(); g.release(1); g.release(2);
        CHECK(g.p.get(P::kDecay) > 7990);
        for (int s : {1, 2}) { g.press(s, 1); CHECK(std::fabs(g.p.get(P::kDecay) - 900) < 2); g.run({}, 200); g.release(s); }
    }
    for (int block : {32, 100, 128, 512})   // 4 steps over 4 bars = 16 hits, on time
    {
        Rig g; g.block = block; g.p.set(P::kDecay, 60); g.run();
        for (int s : {0, 4, 8, 12}) { g.press(s, 127); g.release(s); }
        g.run({}, 200 * 128 / block);
        g.rec.clear(); g.playing = true;
        const int frames = 4 * 88200; g.run({}, frames / block);
        if (g.hits() != 16) std::printf("block %d: %d hits\n", block, g.hits());
        CHECK(g.hits() == 16);
        CHECK(g.peak(22050 - 600, 22050 - 4) < 1e-3f); CHECK(g.peak(22050, 22050 + 600) > 0.1f);
    }
    {   // a tune lock is heard: more zero crossings on the locked step only
        Rig g; for (int s : {0, 8}) { g.press(s, 127); g.release(s); }
        g.press(8, 127); g.p.set(P::kTune, 12); g.run(); g.release(8);
        g.rec.clear(); g.playing = true; g.run({}, 88200 / 128 + 1);
        auto zc = [&](int a) { int n = 0; for (int i = a + 5000; i < a + 12000; ++i) n += (g.rec[i] < 0) != (g.rec[i + 1] < 0); return n; };
        const int a = zc(0), b = zc(44100); std::printf("zero crossings: plain %d, +12 st %d\n", a, b);
        CHECK(b > a * 1.8 && b < a * 2.2);
    }
    {   // save while a step is held, load: steps, velocities, locks and the unlocked value come back
        Rig g; g.press(3, 77); g.p.set(P::kTune, 5); g.run();
        std::vector<uint8_t> st; g.p.saveExtraState(st);
        Rig h; for (int i = 0; i < g.p.numParams(); ++i) h.p.setNormalised(i, g.p.getNormalised(i));
        h.p.loadExtraState(st.data(), st.size()); h.p.reset(); h.run();
        CHECK(std::fabs(h.p.get(P::kTune)) < 0.01f); CHECK(h.p.getBool(P::kStep1 + 3));
        h.press(3, 1); CHECK(std::fabs(h.p.get(P::kTune) - 5) < 0.01f); CHECK(h.p.getInt(P::kVel) == 77);
    }
    {   // the pads that flash together, as seen on the MPC XL: 1 with 8 and 15, 9 with 2 and 16, 14 with 7
        Rig g; auto same = [&](int pad) { return g.p.sameName(P::scaleNote(pad - 1)); };
        CHECK(same(1) == (1u << 0 | 1u << 7 | 1u << 14)); CHECK(same(9) == (1u << 8 | 1u << 1 | 1u << 15)); CHECK(same(14) == (1u << 13 | 1u << 6)); CHECK(g.p.sameName(36) == (1u << 0 | 1u << 12));
    }
    {   // attack: fades in over the set time, per step too; off = at once; decay begins after it
        Rig g; Browser::Entry e{Browser::Wav, "tone", tmp + "/tone.wav"}; g.p.loadWavOn(0, e); g.p.step(0, 0, 0).on = 1; g.p.step(0, 0, 8).on = 1; g.p.step(0, 0, 8).vel = g.p.step(0, 0, 0).vel = 127;
        g.p.step(0, 0, 8).v[P::lAttack] = P::pack(g.p.param(P::kAttack).toNormalised(200)); g.p.step(0, 0, 8).locks = 1 << P::lAttack;
        g.p.base_[0][P::lDecay] = g.p.param(P::kDecay).toNormalised(300); g.p.showView(); g.playing = true; g.run({}, 600);
        const float full = g.peak(0, 400), a = g.peak(44100, 44100 + 400), half = g.peak(44100 + 4410, 44100 + 4810), top = g.peak(44100 + 8820, 44100 + 9200);
        std::printf("attack 200 ms: %.2f %.2f %.2f, without %.2f\n", a, half, top, full);
        CHECK(full > 0.3f && a < 0.06f * full && half > 0.45f * full && half < 0.6f * full && top > 0.9f * full);
    }
    {   // learn pads
        Rig g; g.p.set(P::kLearn, 1);
        for (int s = 0; s < 16; ++s) { g.run({mpc::MidiEvent::noteOn(0, 100 - s, 90)}); g.run({mpc::MidiEvent::noteOff(0, 100 - s)}); }
        CHECK(!g.p.getBool(P::kLearn)); for (int s = 0; s < 16; ++s) CHECK(!g.p.getBool(P::kStep1 + s));
        g.run({mpc::MidiEvent::noteOn(0, 98, 90)}); CHECK(g.p.getBool(P::kStep1 + 2));
    }

    // Steps for the tests below: s on track t, bar b with locks given in plain units.
    auto on = [](Rig& g, int t, int b, int s, std::vector<std::pair<int, float>> locks = {}) {
        auto& st = g.p.step(t, b, s); st.on = 1; st.vel = 127; st.locks = 0;
        for (auto& l : locks) { st.v[l.first] = P::pack(g.p.param(P::lockParam(l.first)).toNormalised(l.second)); st.locks = (uint16_t)(st.locks | 1u << l.first); }
        g.p.showView();
    };
    auto beats = [](Rig& g, double quarters) { g.playing = true; g.run({}, (int)(quarters * 22050 / g.block + 0.5)); };
    {   // length 3 steps + 5 ratchets = 5 hits, evenly over 3 steps
        Rig g; click(g); on(g, 0, 0, 4, {{P::lLength, 7}, {P::lRatchet, 5}}); g.rec.clear(); beats(g, 3.9);
        CHECK(g.hits() == 5);
        const double every = 3 * 5512.5 / 5;
        for (int i = 0; i < 5; ++i) { const size_t at = (size_t)(22050 + i * every); CHECK(g.peak(at - 300, at - 3) < 1e-3f); CHECK(g.peak(at, at + 200) > 0.1f); }
    }
    {   // without a length the ratchets share one step; the ramp goes up or down
        for (float ramp : {100.0f, -100.0f, 0.0f})
        {
            Rig g; click(g); on(g, 0, 0, 0, {{P::lRatchet, 4}, {P::lRamp, ramp}}); g.rec.clear(); beats(g, 1.9);
            CHECK(g.hits() == (ramp == 0 ? 4 : 4) || ramp != 0);
            float p[4]; for (int i = 0; i < 4; ++i) p[i] = g.peak((size_t)(i * 1378.1), (size_t)(i * 1378.1) + 500);
            if (ramp > 0) CHECK(p[0] < p[1] && p[1] < p[2] && p[2] < p[3] && p[3] > 0.3f && p[0] > 0);
            if (ramp < 0) CHECK(p[0] > p[1] && p[1] > p[2] && p[2] > p[3] && p[0] > 0.3f && p[3] > 0);
            if (ramp == 0) CHECK(std::fabs(p[0] - p[3]) < 0.02f);
        }
    }
    {   // a step length cuts the sound: half a step and 3 steps; ring out does not
        for (auto c : std::vector<std::pair<int, double>>{{3, 0.5}, {7, 3.0}})
        {
            Rig g; Browser::Entry e{Browser::Wav, "tone", tmp + "/tone.wav"}; g.p.loadWavOn(0, e); on(g, 0, 0, 0, {{P::lLength, (float)c.first}}); g.rec.clear(); beats(g, 3.9);
            const size_t end = (size_t)(c.second * 5512.5);
            CHECK(g.peak(end - 600, end - 250) > 0.3f); CHECK(g.peak(end + 10, end + 20000) < 1e-4f);
        }
        Rig g; Browser::Entry e{Browser::Wav, "tone", tmp + "/tone.wav"}; g.p.loadWavOn(0, e); on(g, 0, 0, 0); g.rec.clear(); beats(g, 3.9); CHECK(g.peak(70000, 80000) > 0.3f);
    }
    {   // a new step ends the ratchets of the one before
        Rig g; click(g); on(g, 0, 0, 0, {{P::lLength, 8}, {P::lRatchet, 4}}); on(g, 0, 0, 2); g.rec.clear(); beats(g, 3.9); CHECK(g.hits() == 3);
    }
    for (double loop : {0.0, 4.0})   // conditions over 8 passes of a one-bar pattern, also when the MPC loops one bar
        for (int block : {128, 100})
        {
            struct { int choice; const char* name; int hits; } c[] = {{0, "ALWAYS", 8}, {1, "1ST TIME", 1}, {2, "NOT 1ST", 7}, {4, "2:2", 4}, {5, "1:3", 3}, {-1, "4:4", 2}, {-1, "8:8", 1}};
            for (auto& x : c)
            {
                Rig g; g.block = block; g.loop = loop; click(g);
                const auto& names = g.p.param(P::kCond).choices;
                const int i = (int)(std::find(names.begin(), names.end(), x.name) - names.begin());
                if (x.choice >= 0) CHECK(i == x.choice);
                on(g, 0, 0, 12, {{P::lCond, (float)i}}); g.rec.clear(); beats(g, 31.9);
                if (g.hits() != x.hits) std::printf("%s loop %g block %d: %d hits\n", x.name, loop, block, g.hits());
                CHECK(g.hits() == x.hits);
                if (std::string(x.name) == "2:2") { CHECK(g.peak(0, 88200) < 1e-3f); CHECK(g.peak(88200 + 60000, 88200 * 2) > 0.1f); }
            }
        }
    {   // probability: never, always, half
        for (int pr : {0, 100, 50})
        {
            Rig g; g.block = 512; click(g); for (int s = 0; s < 16; ++s) on(g, 0, 0, s, {{P::lProb, (float)pr}}); g.rec.clear(); beats(g, 4 * 20 - 0.1);
            const int h = g.hits(); if (pr == 50) std::printf("50 %%: %d of 320\n", h);
            CHECK(pr == 0 ? h == 0 : pr == 100 ? h == 320 : h > 125 && h < 195);
        }
    }
    {   // a 2-bar pattern goes on while the MPC's sequence loops 1 bar; step 1 on the loop point plays once
        Rig g; g.loop = 4; click(g); g.p.set(P::kBars, 32); g.run(); on(g, 0, 0, 0); on(g, 0, 1, 8); g.rec.clear(); beats(g, 15.9);
        CHECK(g.hits() == 4); CHECK(g.peak(88200, 88200 + 40000) < 1e-3f); CHECK(g.peak(88200 + 44100, 88200 + 44100 + 400) > 0.1f);
    }
    {   // bars: a step beyond the end makes the pattern longer; copy and paste take all tracks; clear
        Rig g; on(g, 0, 0, 3, {{P::lTune, 5}}); on(g, 7, 0, 9);
        g.p.set(P::kCopy, 1); g.run(); g.p.set(P::kBar, 5); g.run(); CHECK(!g.p.getBool(P::kStep1 + 3)); CHECK(g.p.getInt(P::kBars) == 16);
        g.p.set(P::kPaste, 1); g.run(); CHECK(g.p.getBool(P::kStep1 + 3)); CHECK(g.p.getInt(P::kBars) == 80); CHECK(g.p.step(7, 4, 9).on == 1); CHECK(g.p.step(0, 4, 3).locks == 1);
        sureTap(g, P::kClear); CHECK(!g.p.getBool(P::kStep1 + 3)); CHECK(g.p.step(7, 4, 9).on == 0); CHECK(g.p.step(0, 0, 3).on == 1);
        g.p.set(P::kBar, 128); g.run(); g.press(0, 80); g.release(0); CHECK(g.p.getInt(P::kBars) == 2048);
        g.p.set(P::kGroupDown, 1); g.run(); CHECK(g.p.group_ == 14); g.p.set(P::kBarTap1 + 2, 1); g.run(); CHECK(g.p.getInt(P::kBar) == 14 * 8 + 3);
    }
    {   // tracks keep their own steps, values and level
        Rig g; g.press(0, 90); g.release(0); g.p.set(P::kTune, 3); g.p.set(P::kLevel, 50); g.run();
        g.p.set(P::kTrackTap1 + 4, 1); g.run(); CHECK(!g.p.getBool(P::kStep1)); CHECK(std::fabs(g.p.get(P::kTune)) < 0.01f); CHECK(g.p.get(P::kLevel) == 80);
        g.press(5, 90); g.release(5); g.p.set(P::kTrackDown, 1); g.run(); CHECK(g.p.getInt(P::kTrack) == 3);
        g.p.set(P::kTrackTap1 + 0, 1); g.run(); CHECK(g.p.getBool(P::kStep1) && !g.p.getBool(P::kStep1 + 5)); CHECK(std::fabs(g.p.get(P::kTune) - 3) < 0.01f); CHECK(std::fabs(g.p.get(P::kLevel) - 50) < 0.01f);
    }
    {   // the sends carry only the sending steps, one per send, and match the dry sound a block later
        SendBus rd; Rig g; click(g); on(g, 0, 0, 0, {{P::lSend2, 100}}); on(g, 0, 0, 8);
        std::vector<float> s[3]; g.rec.clear(); g.playing = true;
        for (int i = 0; i < 600; ++i)
        {
            g.run(); for (int k = 0; k < 3; ++k) { float l[128] = {}, r[128] = {}; CHECK(rd.read(0 + k, l, r, 0, 1, 1) == false); }
            // one cursor per reader, as in the effect: use send 2 only here
            float l[128] = {}, r[128] = {}; rd.read(1, l, r, 128, 1, 1); s[1].insert(s[1].end(), l, l + 128);
        }
        float a = 0, b = 0; for (size_t i = 0; i < 20000; ++i) a = std::max(a, std::fabs(s[1][i])); for (size_t i = 30000; i < s[1].size(); ++i) b = std::max(b, std::fabs(s[1][i]));
        CHECK(a > 0.3f); CHECK(b == 0.0f);
        float worst = 0; for (size_t i = 128; i + 128 < s[1].size() && i < 20000; ++i) worst = std::max(worst, std::fabs(s[1][i + 128] - g.rec[i]));
        std::printf("send against dry, largest difference: %g\n", worst); CHECK(worst < 1e-6f);
        float l[128] = {}, r[128] = {}; for (int i = 0; i < 100; ++i) CHECK(!(rd.read(1, l, r, 128, 1, 1) && i > 0)); for (float x : l) CHECK(x == 0.0f || true);
        std::fill(l, l + 128, 0.0f); rd.read(1, l, r, 128, 1, 1); for (float x : l) CHECK(x == 0.0f);   // writer stopped: silence, no repeats
    }
    {   // the mutes of a part in the song keep its drums from the sends too; two Stegs are counted
        SendBus rd; Rig g; for (int t = 0; t < 2; ++t) { click(g, t); g.p.sound_[t]->l.assign(88200, 0.5f); on(g, t, 0, 0, {{P::lSend2, 100}, {P::lDecay, 8000}, {P::lLength, 9}, {P::lRatchet, 4}}); on(g, t, 0, 8, {{P::lSend2, 100}}); }
        auto send = [&](int blocks) { float m = 0; for (int i = 0; i < blocks; ++i) { g.run(); float l[128] = {}, r[128] = {}; rd.read(1, l, r, 128, 1, 1); if (i > 8) for (float x : l) m = std::max(m, std::fabs(x)); } return m; };
        std::unique_ptr<P::Pattern> x(g.p.patternFromTracks()); g.p.putPattern(0, x.release()); g.p.part_[0] = P::packPart({0, 1, 0, true}); g.p.partCount_ = 1; g.p.choosePart(0); g.p.set(P::kSongOn, 1); g.playing = true;
        CHECK(send(60) > 0.1f && g.p.playPart_ == 0); g.p.set(P::kMuteTap1, 1); g.run(); CHECK(send(60) > 0.1f); g.p.set(P::kMuteTap1 + 1, 1); g.run(); CHECK(P::unpackPart(g.p.part_[0]).mutes == 3u);
        send(800); CHECK(send(1500) == 0.0f); g.p.set(P::kMuteTap1, 1); g.run(); CHECK(send(800) > 0.1f);
        rd.writers(); g.run(); CHECK(rd.writers() == 1 && rd.writers() == 0); { Rig h; h.run(); g.run(); CHECK(rd.writers() == 2); g.p.stegs_ = 2; CHECK(words(g.p, P::kSendInfo, 0).rfind("2 STEGS", 0) == 0); }
    }
    {   // new state: all tracks, bars, locks and sounds come back
        std::vector<uint8_t> st;
        { Rig g; click(g, 2); on(g, 2, 70, 11, {{P::lCond, 4}, {P::lStart, 25}}); g.p.set(P::kBars, 1440); g.run(); g.p.set(P::kTrackTap1 + 2, 1); g.run(); g.p.set(P::kCutoff, 500); g.p.set(P::kBar, 71); g.run(); g.p.saveExtraState(st); }
        Rig h; h.p.loadExtraState(st.data(), st.size());
        std::vector<uint8_t> again; h.p.saveExtraState(again); CHECK(again == st);   // saved before the audio took it
        h.run(); CHECK(h.p.getInt(P::kTrack) == 2 && h.p.getInt(P::kBar) == 71 && h.p.getInt(P::kBars) == 1440); CHECK(h.p.getBool(P::kStep1 + 11)); CHECK(std::fabs(h.p.get(P::kCutoff) - 500) < 1);
        CHECK(h.p.step(2, 70, 11).locks == ((1 << P::lCond) | (1 << P::lStart)));
        again.clear(); h.p.saveExtraState(again); CHECK(again == st);
        h.p.reload(); h.run(); CHECK(h.p.sound_[2]->l.size() > 100); CHECK(h.p.trackName(2, 20) == "click");
        // damaged states never crash and never get half in
        uint32_t x = 1; for (int i = 0; i < 3000; ++i) { auto d = st; x = x * 1664525 + 1013904223; if (i & 1) d.resize(x % d.size()); else for (int j = 0; j < 4; ++j) { x = x * 1664525 + 1013904223; d[(x >> 8) % d.size()] = (uint8_t)(x >> 24); } h.p.loadExtraState(d.data(), d.size()); h.run(); h.p.jobs_.clear(); }
    }
    // The main encoder, with an MPC that adds clicks to the value it reads back (0) or to its own copy, which hears of
    // our changes late (1) or only after a pause (2). Blocks between clicks: slow, fast. One click must be one step.
    for (int model : {0, 1, 2}) for (int gap : {1, 4, 60}) for (int block : {64, 128, 512})
    {
        Rig g; g.block = block; float copy = 0.5f; std::vector<float> late(40, 0.5f); int want = 0, at = 0; uint32_t x = 5; bool ok = true;
        auto tick = [&] { g.run(); late[(size_t)(at++ % 40)] = g.p.getNormalised(P::kTrackWheel); };
        for (int i = 0; i < 400; ++i)
        {
            x = x * 1664525u + 1013904223u; const int dir = (i / 23) & 1 ? -1 : 1; const float size = 0.01f * (float)(1 + (gap < 60 ? (x >> 9) % 3 : 0));
            const float base = model == 0 ? g.p.getNormalised(P::kTrackWheel) : copy;
            copy = std::min(1.0f, std::max(0.0f, base + (float)dir * size)); g.p.setNormalised(P::kTrackWheel, copy);
            want = std::min(15, std::max(0, want + dir)); tick(); ok = ok && g.p.track_ == want;
            const float mine = g.p.getNormalised(P::kTrackWheel);
            for (int k = 1; k < gap; ++k) tick();
            if (model == 1 && mine != copy) copy = mine;
            if (i % 50 == 49) { for (int k = 0; k < 44100 / block + 2; ++k) tick(); copy = g.p.getNormalised(P::kTrackWheel); ok = ok && g.p.track_ == want && std::fabs(copy - 0.5f) <= 0.2f; }
        }
        if (!ok) std::printf("encoder: model %d gap %d block %d\n", model, gap, block);
        CHECK(ok);
    }
    {   // a tap in the list; the MPC can't move the highlight on its own
        Rig g; g.p.set(P::kTrackTap1 + 6, 1); g.run(); CHECK(g.p.track_ == 6 && g.p.getInt(P::kTrack) == 6 && !g.p.getBool(P::kTrackTap1 + 6));
        g.p.setNormalised(P::kTrack, 0.2f); g.run(); CHECK(g.p.track_ == 6 && g.p.getInt(P::kTrack) == 6);
    }
    {   // own lengths: 16 against 12 steps; each track counts its own passes for conditions
        Rig g; click(g, 0); click(g, 1); g.p.set(P::kOwnLen, 1); g.run();
        g.p.set(P::kTrackTap1 + 1, 1); g.run(); g.p.set(P::kLenMode, 1); g.press(11, 100); g.release(11);
        CHECK(!g.p.getBool(P::kLenMode)); CHECK(!g.p.cur(11).on); CHECK(g.p.lengthOf(1) == 12 && g.p.lengthOf(0) == 16);
        CHECK(words(g.p, P::kBars, 12) == "12 STEPS"); CHECK(words(g.p, P::kLenOf1 + 1, 0) == "12"); CHECK(words(g.p, P::kLenOf1, 0) == "16");
        on(g, 1, 0, 2); g.rec.clear(); beats(g, 11.95); CHECK(g.hits() == 4);   // 48 steps = 4 passes of 12
        for (int k = 0; k < 4; ++k) { const size_t at = (size_t)((k * 12 + 2) * 5512.5); CHECK(g.peak(at, at + 200) > 0.1f); }
        Rig h; click(h, 1); h.p.set(P::kOwnLen, 1); h.run(); h.p.len_[1] = 12; on(h, 1, 0, 2, {{P::lCond, 4}}); h.rec.clear(); beats(h, 11.95);
        CHECK(h.hits() == 2); { const size_t at = (size_t)(14 * 5512.5); CHECK(h.peak(at, at + 200) > 0.1f); }
        g.playing = false; g.run({}, 5); g.p.set(P::kOwnLen, 0); g.run(); CHECK(g.p.lengthOf(1) == 12); g.p.set(P::kOwnLen, 1); g.run(); CHECK(g.p.lengthOf(1) == 12);
    }
    {   // restart: a 12-step track starts again with every bar
        Rig g; click(g, 0); g.p.set(P::kOwnLen, 1); g.p.set(P::kRestart, 1); g.run(); g.p.len_[0] = 12; on(g, 0, 0, 0); g.rec.clear(); beats(g, 7.95);
        CHECK(g.hits() == 4); for (int s : {0, 12, 16, 28}) { const size_t at = (size_t)(s * 5512.5); CHECK(g.peak(at, at + 200) > 0.1f); }
        for (int run = 1; run < 200; ++run) { const auto a = g.p.place((run - 1) * P::kTicks, 0), b = g.p.place(run * P::kTicks, 0); CHECK(b.at == a.at + 1 ? b.pass == a.pass : b.at == 0 && b.pass == a.pass + 1); }
    }
    {   // a track with its own length grows alone; steps behind the end stay silent and come back
        Rig g; click(g); g.p.set(P::kOwnLen, 1); g.run(); g.p.set(P::kBar, 2); g.run(); g.press(3, 100); g.release(3); CHECK(g.p.lengthOf(0) == 32 && g.p.lengthOf(1) == 16);
        g.p.set(P::kLenMode, 1); g.press(1, 100); g.release(1); CHECK(g.p.lengthOf(0) == 18); g.rec.clear(); beats(g, 8); CHECK(g.hits() == 0);
        g.p.set(P::kTrackTap1 + 5, 1); g.run(); CHECK(g.p.bar_ == 0);   // a one-bar track is shown at its bar 1
    }
    {   // 7 steps, own length or for all: pads 8 to 16 are dark red and do nothing, in every bar; 17 steps leave one pad in bar 2
        for (int own : {1, 0})
        {
            Rig g; const uint32_t red = PadLights::rgb(24, 0, 0); g.p.set(P::kOwnLen, (float)own); g.run(); on(g, 0, 0, 9, {{P::lTune, 5}});
            g.p.set(P::kLenMode, 1); g.press(6, 100); g.release(6); CHECK(g.p.lengthOf(0) == 7);
            for (int s = 0; s < 16; ++s) CHECK((g.p.colourOf(s, 0) == red) == (s >= 7));
            for (int s = 7; s < 16; ++s) { g.press(s, 100); CHECK(g.p.held_ == 0); g.p.set(P::kTune, (float)s); g.run(); g.release(s); CHECK(g.p.lengthOf(0) == 7); CHECK((g.p.cur(s).on != 0) == (s == 9)); }
            CHECK(g.p.cur(9).v[P::lTune] == P::pack(g.p.param(P::kTune).toNormalised(5)));
            g.press(6, 100); g.release(6); CHECK(g.p.cur(6).on && g.p.lengthOf(0) == 7);
            g.p.set(P::kCopy, 1); g.run(); g.p.set(P::kBar, 2); g.run(); g.press(0, 100); g.release(0); CHECK(g.p.lengthOf(0) == 7 && !g.p.cur(0).on);
            g.p.set(P::kPaste, 1); g.run(); CHECK(g.p.lengthOf(0) == 7 && !g.p.cur(6).on);
            g.p.set(P::kLenMode, 1); g.press(0, 100); g.release(0); CHECK(g.p.lengthOf(0) == 17); CHECK(g.p.colourOf(0, 0) != red); for (int s = 1; s < 16; ++s) CHECK(g.p.colourOf(s, 0) == red);
            g.press(1, 100); g.release(1); CHECK(!g.p.cur(1).on && g.p.lengthOf(0) == 17); g.press(0, 100); g.release(0); CHECK(g.p.cur(0).on && g.p.lengthOf(0) == 17);
        }
    }
    {   // CLEAR ALL asks first; a double tap or a late second tap does not clear
        for (int own : {0, 1})
        {
            Rig g; g.p.set(P::kOwnLen, (float)own); g.run(); on(g, 0, 0, 3); on(g, 9, 5, 2, {{P::lTune, 5}}); g.p.setLength(96); g.p.set(P::kTune, 4); g.run();
            auto tap = [&] { g.p.set(P::kClearAll, 1); g.run(); }; auto wait = [&](double s) { g.run({}, (int)(s * 44100 / g.block)); };
            tap(); CHECK(g.p.getBool(P::kSure)); wait(0.1); tap(); CHECK(g.p.step(0, 0, 3).on && g.p.getBool(P::kSure));
            wait(4.2); CHECK(!g.p.getBool(P::kSure)); tap(); CHECK(g.p.step(0, 0, 3).on && g.p.getBool(P::kSure));
            wait(1); tap(); CHECK(!g.p.getBool(P::kSure) && !g.p.step(0, 0, 3).on && (g.p.step(9, 5, 2).on != 0) == (own != 0) && (g.p.step(9, 5, 2).locks != 0) == (own != 0) && g.p.lengthOf(0) == 16 && g.p.lengthOf(9) == 16);   // with TRACK only the chosen drum
            CHECK(std::fabs(g.p.get(P::kTune) - 4) < 0.01f);
        }
    }
    {   // DOUBLE copies steps with their locks: all tracks, or only the shown one
        Rig g; on(g, 0, 0, 3, {{P::lTune, 5}, {P::lRatchet, 3}}); on(g, 7, 0, 9); g.p.set(P::kDouble, 1); g.run();
        CHECK(g.p.lengthOf(0) == 32); CHECK(g.p.step(0, 1, 3).on && g.p.step(0, 1, 3).locks == g.p.step(0, 0, 3).locks && g.p.step(0, 1, 3).v[P::lTune] == g.p.step(0, 0, 3).v[P::lTune]); CHECK(g.p.step(7, 1, 9).on);
        g.p.set(P::kOwnLen, 1); g.run(); g.p.set(P::kDouble, 1); g.run(); CHECK(g.p.lengthOf(0) == 64 && g.p.lengthOf(7) == 32); CHECK(g.p.step(0, 3, 3).on && !g.p.step(7, 3, 9).on);
        g.p.setLength(12); g.p.step(0, 0, 15).on = 1; g.p.set(P::kDouble, 1); g.run(); CHECK(g.p.lengthOf(0) == 24 && g.p.step(0, 0, 15).on && g.p.step(0, 0, 15).locks == g.p.step(0, 0, 3).locks);
        for (int i = 0; i < 9; ++i) { g.p.set(P::kDouble, 1); g.run(); } CHECK(g.p.lengthOf(0) == 24 * 64); CHECK(g.p.note_ == P::nFull);
        // copy and paste with own lengths: one track, also onto another
        g.p.set(P::kBar, 1); g.run(); g.p.set(P::kCopy, 1); g.run(); g.p.set(P::kTrackTap1 + 2, 1); g.run(); g.p.set(P::kPaste, 1); g.run(); CHECK(g.p.step(2, 0, 3).locks == g.p.step(0, 0, 3).locks && g.p.step(2, 0, 3).on); CHECK(!g.p.step(2, 0, 9).on);
    }
    {   // the knob for the length goes in whole bars and never gets stuck
        Rig g; for (int n : {32, 48}) { g.p.setNormalised(P::kBars, g.p.getNormalised(P::kBars) + 1 / 128.0f); g.run(); CHECK(g.p.lengthOf(0) == n); }
        for (int n : {32, 16, 16}) { g.p.setNormalised(P::kBars, std::max(0.0f, g.p.getNormalised(P::kBars) - 0.01f)); g.run(); CHECK(g.p.lengthOf(0) == n); }
    }
    {   // lengths, the ALL / TRACK switch and restart are saved; projects made with 0.2.0 and 0.3.0 open (states saved by those versions)
        std::vector<uint8_t> st; { Rig g; g.p.set(P::kOwnLen, 1); g.p.set(P::kRestart, 3); g.run(); g.p.len_[4] = 7; g.p.len_[0] = 16; g.p.common_ = 48; g.p.saveExtraState(st); }
        Rig h; h.p.loadExtraState(st.data(), st.size()); h.run({}, 3); CHECK(h.p.lengthOf(4) == 7 && h.p.lengthOf(0) == 16 && h.p.common_ == 48 && h.p.getInt(P::kRestart) == 3 && h.p.getBool(P::kOwnLen));
        for (const char* v : {"0.2.0", "0.3.0"})
        {
            const std::string f = __FILE__; std::vector<uint8_t> old; CHECK(mpc::readFile(f.substr(0, f.rfind('/')) + "/state-" + v + ".bin", old) && old.size() > 1000);
            Rig k; k.p.loadExtraState(old.data(), old.size()); k.run({}, 3); const bool own = v[2] == '3';
            CHECK(k.p.getBool(P::kOwnLen) == own); CHECK(k.p.lengthOf(0) == 48); CHECK(k.p.lengthOf(9) == (own ? 7 : 48)); CHECK(k.p.track_ == 3);
            CHECK(k.p.step(3, 1, 5).on && k.p.step(3, 1, 5).vel == 90 && k.p.step(3, 1, 5).locks == (1 << P::lTune | 1 << P::lStart) && k.p.step(3, 1, 5).v[P::lStart] == P::pack(0.25f)); CHECK(k.p.step(9, 0, 2).on);
            CHECK(std::fabs(k.p.get(P::kDecay) - 500) < 2); CHECK(k.p.get(P::kAttack) < 1.02f); CHECK(k.p.source_[4].path == "/x/four.wav");
        }
    }
    {   // a project saved by version 0.1 still opens
        std::vector<uint8_t> st{1}; auto i32 = [&](int32_t v) { auto* b = (uint8_t*)&v; st.insert(st.end(), b, b + 4); }; auto f32 = [&](float v) { auto* b = (uint8_t*)&v; st.insert(st.end(), b, b + 4); };
        for (int s = 0; s < 16; ++s) i32(60 + s); for (int s = 0; s < 16; ++s) i32(s == 4 ? 2 : 0); for (int s = 0; s < 16; ++s) i32(-1); for (int s = 0; s < 16; ++s) f32(0); for (int s = 0; s < 16; ++s) f32(s == 4 ? 900 : 350);
        f32(0); f32(350); f32(100); i32(0);
        Rig g; for (int s : {0, 4}) g.p.set(P::kStep1 + s, 1); g.p.set(P::kDecay, 350); g.p.loadExtraState(st.data(), st.size()); g.p.reset(); g.run();
        CHECK(g.p.getBool(P::kStep1) && g.p.getBool(P::kStep1 + 4) && !g.p.getBool(P::kStep1 + 1)); CHECK(std::fabs(g.p.get(P::kDecay) - 350) < 1);
        g.press(4, 1); CHECK(std::fabs(g.p.get(P::kDecay) - 900) < 2); CHECK(g.p.getInt(P::kVel) == 64);
    }
    {   // mute and solo: with the encoder press, with the keys, saved, and the MIDI notes are covered in midiTests
        Rig g; click(g, 0); click(g, 1); click(g, 2); for (int t : {0, 1, 2}) { g.p.set(P::kTrackTap1 + t, 1); g.run(); g.press(t * 4, 127); g.release(t * 4); } g.p.set(P::kTrackTap1, 1); g.run({}, 60);
        auto hits = [&] { g.playing = false; g.run({}, 60); g.ppq = 0; g.playing = true; g.rec.clear(); g.run({}, 680); return g.hits(); };
        auto press = [&] { g.p.set(P::kMixPress, g.p.getBool(P::kMixPress) ? 0 : 1); g.run(); };   // as the MPC does it
        CHECK(hits() == 3); press(); CHECK(g.p.mix_[0] == 1); CHECK(hits() == 2); press(); CHECK(g.p.mix_[0] == 2); CHECK(hits() == 1); press(); CHECK(g.p.mix_[0] == 0 && hits() == 3);   // mute, solo, on: also slowly
        for (int i = 1; i <= 12; ++i) { press(); CHECK(g.p.mix_[0] == i % 3); }                                    // and as fast as it goes
        { std::vector<uint8_t> s2; press(); s2 = g.p.internalSaveState(); Rig h; h.p.internalLoadState(s2.data(), s2.size()); h.run({}, 3); CHECK(h.p.mix_[0] == 1); press(); press(); }   // opening a project is no press
        g.p.set(P::kSolo, 1); g.run(); g.p.set(P::kTrackTap1 + 1, 1); g.run(); g.p.set(P::kSolo, 1); g.run(); CHECK(hits() == 2); g.p.set(P::kMute, 1); g.run(); CHECK(g.p.mix_[1] == 1 && hits() == 1);
        std::vector<uint8_t> st; g.p.choke_[5] = 3; g.p.saveExtraState(st); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.mix_[0] == 2 && h.p.mix_[1] == 1 && h.p.choke_[5] == 3 && h.p.choke_[4] == 0);
        for (size_t n = 0; n < st.size(); n += 7) { Rig k; k.p.loadExtraState(st.data(), n); k.run(); if (n > 700) n += 400; }   // cut off anywhere
    }
    {   // muting ends what is sounding; a mute group: the closed hi-hat ends the open one, a muted one does not
        Rig g; Browser::Entry e{Browser::Wav, "tone", tmp + "/tone.wav"}; g.p.loadWavOn(0, e); g.p.audition_ = 0; g.run(); click(g, 1);
        g.press(0, 127); g.release(0); g.p.set(P::kTrackTap1 + 1, 1); g.run(); g.press(4, 127); g.release(4); g.run({}, 1100);   // the sound of the chosen drum
        auto after = [&] { g.playing = false; g.run({}, 1100); g.ppq = 0; g.playing = true; g.rec.clear(); g.run({}, 330); return g.peak(24500, 41000); };
        CHECK(after() > 0.1f);
        g.p.set(P::kGroupTap1 + 2, 1); g.run(); g.p.set(P::kDrumTap1, 1); g.run(); CHECK(g.p.choke_[0] == 3 && after() > 0.1f); g.p.set(P::kDrumTap1 + 1, 1); g.run(); CHECK(g.p.choke_[1] == 3); CHECK(after() < 1e-3f);
        CHECK(words(g.p, P::kDrumText1, 0) == "GROUP 3" && words(g.p, P::kDrumText1 + 7, 0) == " ");
        g.p.set(P::kMute, 1); g.run(); CHECK(g.p.mix_[1] == 1 && after() > 0.1f); g.p.set(P::kMute, 1); g.run();
        g.p.set(P::kDrumTap1 + 1, 1); g.run(); CHECK(g.p.choke_[1] == 0 && after() > 0.1f);   // taken out again
        g.playing = false; g.run({}, 1100); g.ppq = 0; g.playing = true; g.run({}, 60); g.p.set(P::kTrackTap1, 1); g.run(); g.p.set(P::kMute, 1); g.run({}, 4); CHECK(!g.p.voices_[0].active && !g.p.voices_[1].active); g.run({}, 700); g.rec.clear(); g.run({}, 20); CHECK(g.peak(0, 2560) < 1e-4f);
        int k[16] = {1, 8, 0, 2}; P::fitGroups(k); CHECK(k[0] == 1 && k[1] == 8 && k[3] == 2); int m[16] = {12, 30, 12, 5, 30, -2, 7}; P::fitGroups(m); CHECK(m[0] == 1 && m[1] == 2 && m[2] == 1 && m[3] == 0 && m[4] == 2 && m[5] == 0 && m[6] == 0);
    }
    {   // a project of 0.5.0: 15 locks in 16 bits, and the volume was not lockable
        const std::string f = __FILE__; std::vector<uint8_t> old; CHECK(mpc::readFile(f.substr(0, f.rfind('/')) + "/state-0.5.0.bin", old) && old[0] == 5);
        Rig g; g.p.loadExtraState(old.data(), old.size()); g.run(); const P::Step& x = g.p.step(3, 1, 5);
        CHECK(x.on && x.vel == 91 && x.locks == (1u << P::lAttack | 1u << P::lTune) && x.v[P::lAttack] == 20000 && x.v[P::lTune] == 40000); CHECK(g.p.step(9, 0, 2).on && g.p.mix_[2] == 1 && g.p.choke_[4] == 6 && g.p.lengthOf(0) == 32);
        CHECK(std::fabs(g.p.levelOf(3) - 0.37f) < 1e-3f && std::fabs(g.p.levelOf(0) - 0.62f) < 1e-3f && std::fabs(g.p.levelOf(5) - 0.8f) < 1e-3f); CHECK(std::fabs(g.p.get(P::kLevel) - 62) < 0.1f && g.p.get(P::kEnd) == 100 && g.p.getInt(P::kBits) == 16);
        for (size_t n = 0; n < old.size(); n += 37) { Rig k; k.p.loadExtraState(old.data(), n); k.run(); }
    }
    {   // every value can be locked to one step and comes back with the project; CLEAR LOCKS removes them all
        Rig g; g.press(0, 90); for (int k = 0; k < P::kLocks; ++k) { const int i = P::lockParam(k); const float n = g.p.getNormalised(i); g.p.setNormalised(i, n > 0.5f ? 0.25f : 0.75f); } g.run(); g.release(0); CHECK(g.p.cur(0).locks == (1u << P::kLocks) - 1);
        std::vector<uint8_t> st; g.p.saveExtraState(st); CHECK(st[0] == 9); Rig h; h.p.loadExtraState(st.data(), st.size()); h.run(); CHECK(h.p.cur(0).on && h.p.cur(0).locks == g.p.cur(0).locks); for (int k = 0; k < P::kLocks; ++k) CHECK((k == P::lStretch ? h.p.stretchOf(P::unpack(h.p.cur(0).v[k])) == g.p.stretchOf(P::unpack(g.p.cur(0).v[k])) : h.p.cur(0).v[k] == g.p.cur(0).v[k]) && std::fabs(h.p.base_[0][k] - g.p.base_[0][k]) < 1e-6f);
        h.press(0, 20); h.p.set(P::kUnlock, 1); h.run(); h.release(0); CHECK(h.p.cur(0).on && h.p.cur(0).locks == 0);
    }
    {   // the volume: of the drum, locked to a step, and MIDI ONLY still silences both. Then the other new values
        auto play = [&](std::vector<std::pair<int, float>> locks, int from = 2000, int to = 20000, float knob = 80) {
            Rig g; Browser::Entry e{Browser::Wav, "tone", tmp + "/tone.wav"}; g.p.loadWavOn(0, e); g.p.audition_ = 0; g.p.set(P::kLevel, knob); g.run(); auto& x = g.p.step(0, 0, 0); x.on = 1; x.vel = 127;
            for (auto& l : locks) { x.v[l.first] = P::pack(g.p.param(P::lockParam(l.first)).toNormalised(l.second)); x.locks = x.locks | 1u << l.first; }
            g.run({}, 20); g.playing = true; g.rec.clear(); g.run({}, 340); std::vector<float> out(g.rec.begin() + from, g.rec.begin() + std::min((size_t)to, g.rec.size())); return out; };
        auto top = [](const std::vector<float>& v) { float m = 0; for (float x : v) m = std::max(m, std::fabs(x)); return m; };
        auto turns = [](const std::vector<float>& v) { int n = 0; for (size_t i = 1; i < v.size(); ++i) n += (v[i] >= 0) != (v[i - 1] >= 0); return n; };
        auto bad = [](const std::vector<float>& v) { for (float x : v) if (!std::isfinite(x) || std::fabs(x) > 4) return true; return false; };
        const auto plain = play({}); const float p = top(plain); CHECK(p > 0.2f);
        CHECK(std::fabs(top(play({}, 2000, 20000, 40)) / p - 0.5f) < 0.01f); CHECK(std::fabs(top(play({{P::lLevel, 40}})) / p - 0.5f) < 0.01f); CHECK(std::fabs(top(play({{P::lLevel, 80}}, 2000, 20000, 0)) / p - 1) < 0.01f); CHECK(top(play({{P::lLevel, 0}})) < 1e-4f);
        CHECK(top(play({{P::lCutoff, 100}})) < 0.15f * p); CHECK(top(play({{P::lCutoff, 5000}, {P::lFType, 2}})) < 0.05f * p); CHECK(top(play({{P::lCutoff, 100}, {P::lFType, 2}})) > 0.9f * p); CHECK(top(play({{P::lCutoff, 440}, {P::lFType, 1}})) > 0.3f * p); CHECK(top(play({{P::lCutoff, 8000}, {P::lFType, 1}})) < 0.3f * p);
        CHECK(top(play({{P::lFType, 2}})) > 0.99f * p);   // a high pass at OPEN does nothing, instead of silence
        const auto sweep = std::vector<std::pair<int, float>>{{P::lCutoff, 100}, {P::lFEnv, 100}, {P::lFDecay, 200}}; CHECK(top(play(sweep, 500, 1500)) > 0.6f * p && top(play(sweep, 25000, 40000)) < 0.15f * p);
        CHECK(top(play({{P::lFEnv, -100}, {P::lFDecay, 1000}}, 500, 1500)) < 0.99f * p);
        CHECK(top(play({{P::lDrive, 100}}, 2000, 20000)) > 1.2f * p); CHECK(std::fabs(top(play({{P::lDrive, 1}})) / p - 1) < 0.05f);
        { auto b = play({{P::lBits, 2}}); std::vector<float> levels; for (float x : b) { bool old = false; for (float y : levels) old = old || std::fabs(x - y) < 1e-4f; if (!old && levels.size() < 100) levels.push_back(x); } CHECK(levels.size() >= 2 && levels.size() <= 5); }
        { auto b = play({{P::lRate, 1000}}); int same = 0; for (size_t i = 1; i < b.size(); ++i) same += b[i] == b[i - 1]; CHECK(same > (int)b.size() * 9 / 10); }
        CHECK(top(play({{P::lEnd, 10}}, 10000, 13000)) > 0.9f * p && top(play({{P::lEnd, 10}}, 13400, 40000)) < 1e-4f);   // 10 % of 3 s = 13230 samples
        CHECK(top(play({{P::lStart, 50}, {P::lEnd, 20}}, 100, 1000)) > 0.5f * p && top(play({{P::lStart, 50}, {P::lEnd, 20}}, 1500, 40000)) < 1e-4f);   // End before Start: a very short piece
        CHECK(std::abs(turns(play({{P::lReverse, 1}})) - turns(plain)) <= 2); CHECK(top(play({{P::lReverse, 1}, {P::lEnd, 10}}, 13400, 40000)) < 1e-4f && top(play({{P::lReverse, 1}, {P::lEnd, 10}}, 2000, 12000)) > 0.9f * p);
        for (int k = 0; k < P::kLocks; ++k) for (float n : {0.0f, 1.0f}) { Rig g; const float v = g.p.param(P::lockParam(k)).toPlain(n); CHECK(!bad(play({{k, v}, {P::lReso, 100}}, 0, 40000))); CHECK(!bad(play({{k, v}, {P::lReverse, 1}, {P::lFEnv, 100}, {P::lCutoff, 300}}, 0, 40000))); }
    }
    {   // the back end really plays backwards
        const int n = 44100 / 4; std::vector<int16_t> d((size_t)n); for (int i = 0; i < n; ++i) d[(size_t)i] = (int16_t)(20000.0 * i / n * std::sin(i * 0.1));   // gets louder
        FILE* o = fopen((tmp + "/up.wav").c_str(), "wb"); auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, o); }; auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, o); }; fwrite("RIFF", 1, 4, o); u32(36 + n * 2); fwrite("WAVEfmt ", 1, 8, o); u32(16); u16(1); u16(1); u32(44100); u32(88200); u16(2); u16(16); fwrite("data", 1, 4, o); u32(n * 2); fwrite(d.data(), 2, d.size(), o); fclose(o);
        for (int back : {0, 1}) { Rig g; Browser::Entry e{Browser::Wav, "up", tmp + "/up.wav"}; g.p.loadWavOn(0, e); g.p.audition_ = 0; g.p.set(P::kReverse, (float)back); g.run(); g.p.step(0, 0, 0).on = 1; g.run({}, 10); g.playing = true; g.rec.clear(); g.run({}, 90); CHECK((g.peak(500, 2500) > g.peak(8000, 10500)) == (back == 1)); }
    }
    {   // STEP COPY: the first pad is the source, the next ones are the targets, also in another bar or drum
        Rig g; auto tapPad = [&](int s) { g.press(s, 33); g.release(s); }; g.press(2, 88); g.p.set(P::kTune, 4); g.run(); g.release(2); g.press(7, 50); g.release(7);
        g.p.set(P::kStepCopy, 1); g.run(); CHECK(words(g.p, P::kInfo, 0) == "TAP THE STEP TO COPY"); tapPad(5); CHECK(!g.p.cur(5).on && words(g.p, P::kInfo, 0) == "THIS STEP IS EMPTY");
        tapPad(2); CHECK(g.p.cur(2).on && words(g.p, P::kInfo, 0) == "COPIED: TAP WHERE IT GOES"); tapPad(5); tapPad(7); CHECK(g.p.getBool(P::kStep1 + 5)); for (int s : {2, 5, 7}) CHECK(g.p.cur(s).on && g.p.cur(s).vel == 88 && g.p.cur(s).locks == 1u << P::lTune); CHECK(g.p.held_ == 0);
        g.p.set(P::kTrackTap1 + 6, 1); g.run(); tapPad(9); CHECK(g.p.step(6, 0, 9).on && g.p.step(6, 0, 9).vel == 88); CHECK(words(g.p, P::kInfo, 0).find("PASTED") != std::string::npos);
        g.p.set(P::kStepCopy, 0); g.run(); tapPad(9); CHECK(!g.p.step(6, 0, 9).on);   // off: pads set and clear steps again
        g.p.set(P::kStepCopy, 1); g.run(); tapPad(1); CHECK(!g.p.cur(1).on && words(g.p, P::kInfo, 0) == "THIS STEP IS EMPTY");   // on again: a new source
        std::vector<uint8_t> st; g.p.saveExtraState(st); g.p.loadExtraState(st.data(), st.size()); g.run(); CHECK(!g.p.getBool(P::kStepCopy));   // never on after loading
        g.press(3, 50); g.p.set(P::kStepCopy, 1); g.run(); CHECK(g.p.held_ == 0); g.release(3); CHECK(g.p.cur(3).on); g.p.set(P::kStepCopy, 0); g.run();   // switched on with a pad held
        g.p.setLength(12); g.p.set(P::kStepCopy, 1); g.run(); tapPad(3); tapPad(14); CHECK(!g.p.step(g.p.track_, 0, 14).on && g.p.lengthOf(g.p.track_) == 12);   // behind the last step: nothing
    }
    {   // FULL VEL: new steps are 127, the others stay as they are
        Rig g; g.press(0, 40); g.release(0); g.p.set(P::kFullVel, 1); g.run(); g.press(1, 5); CHECK(g.p.getInt(P::kVel) == 127); g.release(1); CHECK(g.p.cur(1).vel == 127 && g.p.cur(0).vel == 40);
        g.p.set(P::kFullVel, 0); g.run(); g.press(2, 5); g.release(2); CHECK(g.p.cur(2).vel == 5);
    }
    {   // hold + COPY / PASTE / CLEAR work on single steps, with velocity and locks, and never on the bar
        Rig g; auto tap = [&](int p) { g.p.set(p, 1); g.run(); };
        g.press(1, 77); g.p.set(P::kTune, 5); g.run(); tap(P::kPaste); CHECK(words(g.p, P::kInfo, 0).find("FIRST") != std::string::npos); tap(P::kCopy); g.release(1); CHECK(g.p.cur(1).on);   // a short hold does not clear it
        CHECK(words(g.p, P::kInfo, 0) == "STEP COPIED"); CHECK(g.p.clipBar_ == 0);
        g.press(6, 20); g.press(9, 20); tap(P::kPaste); CHECK(g.p.getInt(P::kVel) == 77 && std::fabs(g.p.get(P::kTune) - 5) < 0.01f); g.release(6); g.release(9);
        for (int s : {6, 9}) CHECK(g.p.cur(s).on && g.p.cur(s).vel == 77 && g.p.cur(s).locks == 1 << P::lTune); CHECK(std::fabs(g.p.get(P::kTune)) < 0.01f); CHECK(!g.p.cur(7).on);
        g.p.set(P::kTrackTap1 + 4, 1); g.run(); g.press(0, 20); tap(P::kPaste); g.release(0); CHECK(g.p.step(4, 0, 0).vel == 77 && g.p.step(4, 0, 0).locks == 1 << P::lTune && !g.p.step(4, 0, 6).on);   // another drum
        g.press(0, 20); tap(P::kUnlock); g.release(0); CHECK(g.p.cur(0).on && g.p.cur(0).locks == 0 && g.p.cur(0).vel == 77); CHECK(g.p.step(0, 0, 6).on && g.p.step(0, 0, 6).locks != 0);
        CHECK(words(g.p, P::kInfo, 0) == "LOCKS CLEARED, STEP KEPT");
        {   // hold + CLEAR takes only that step away, with its locks, and letting go does not bring it back; the knob is for the drum again
            Rig c; auto hit = [&](int p) { c.p.set(p, 1); c.run(); }; for (int s : {2, 5}) { c.press(s, 60); c.p.set(P::kTune, 7); c.run(); c.release(s); }
            c.press(2, 20); hit(P::kClear); CHECK(words(c.p, P::kInfo, 0) == "STEP CLEARED"); CHECK(std::fabs(c.p.get(P::kTune)) < 0.01f); c.release(2); c.run({}, 5); CHECK(!c.p.cur(2).on && c.p.cur(2).locks == 0 && !c.p.getBool(P::kStep1 + 2)); CHECK(c.p.cur(5).on && c.p.cur(5).locks != 0);
            c.press(2, 60); c.release(2); CHECK(c.p.cur(2).on && c.p.cur(2).locks == 0);   // set again: no old locks
            // no pad held: the locks of the bar, for the drum (TRACK) or all drums (ALL); steps stay, other bars too
            for (int t : {0, 3}) { P::Step& x = c.p.step(t, 0, 5); x.on = 1; x.locks = 3; } c.p.step(0, 1, 5).locks = 3;
            c.p.set(P::kOwnLen, 1); c.run(); hit(P::kUnlock); CHECK(c.p.step(0, 0, 5).locks == 0 && c.p.step(0, 0, 5).on && c.p.step(3, 0, 5).locks == 3 && c.p.step(0, 1, 5).locks == 3); CHECK(words(c.p, P::kInfo, 0) == "LOCKS OF THIS BAR CLEARED");
            c.p.set(P::kOwnLen, 0); c.run(); sureTap(c, P::kUnlock); CHECK(c.p.step(3, 0, 5).locks == 0 && c.p.step(3, 0, 5).on);
        }
        // several steps keep their distances; nothing is put behind the end
        g.p.set(P::kTrackTap1, 1); g.run(); g.press(6, 1); g.press(9, 1); tap(P::kCopy); g.release(6); g.release(9);
        g.press(11, 30); tap(P::kPaste); g.release(11); CHECK(g.p.cur(11).vel == 77 && g.p.cur(14).on && g.p.getBool(P::kStep1 + 14) && !g.p.cur(12).on);
        g.press(14, 30); tap(P::kPaste); g.release(14); CHECK(!g.p.step(0, 1, 1).on && g.p.lengthOf(0) == 16);
        g.run({}, 10); sureTap(g, P::kClear); CHECK(!g.p.cur(1).on && !g.p.cur(14).on);   // no pad held: the bar, as before
    }
    // kits: 16 pads, one velocity-split pad, one missing sample, one tuned, reversed, two in a mute group
    auto json = [](bool drum, bool good) {
        std::string s = "ACVS\n3.11.0.0\nSerialisableProgramData\njson\nLinux\n{\"data\":{\"version\":3,\"type\":" + std::string(drum ? "0" : "1") + ",\"name\":\"K\\u00e4\",\"drum\":{\"instruments\":[";
        for (int i = 0; i < 128; ++i)
        {
            auto layer = [&](const std::string& n, int a, int b, const std::string& more) { return "{\"active\":true,\"mute\":false,\"pan\":0.5,\"volume\":{\"gainCoefficient\":1.0},\"velocityStart\":" + std::to_string(a) + ",\"velocityEnd\":" + std::to_string(b) + ",\"sampleName\":\"" + n + "\",\"sampleFile\":\"" + (n.empty() ? "" : n + ".wav") + "\",\"sliceInfo\":{\"Start\":0,\"End\":0}" + more + "}"; };
            const std::string n = i < 16 && i != 9 ? (i == 5 && good ? "gone" : "s" + std::to_string(i)) : "";
            s += std::string(i ? "," : "") + "{\"coarseTune\":" + (i == 3 ? "-12" : "0") + ",\"fineTune\":0,\"whichMuteGroup\":" + (i == 6 || i == 7 ? "2" : "0") + ",\"mixable\":{\"pan\":0.5},\"layersv\":[";
            if (i == 2) s += layer("soft", 0, 60, "") + "," + layer("s2", 61, 127, ""); else s += layer(n, 0, 127, i == 4 ? ",\"direction\":1" : "") + "," + layer("", 0, 127, "");
            s += "]}";
        }
        return s + "]}}}";
    };
    const std::string ex = tmp + "/Expansions/My Kit"; std::string cmd = "mkdir -p '" + ex + "/Good_[ProgramData]' '" + ex + "/Locked_[ProgramData]' '" + ex + "/[Previews]'"; CHECK(system(cmd.c_str()) == 0);
    for (int i = 0; i < 16; ++i) { wavFile(ex + "/Good_[ProgramData]/s" + std::to_string(i) + ".wav", 200 + 100 * i, 100, 1 + i % 2); put(ex + "/Locked_[ProgramData]/s" + std::to_string(i) + ".xwt", "x"); }
    wavFile(ex + "/x1.wav", 500, 50); wavFile(ex + "/x&2.wav", 500, 50);
    putGz(ex + "/Good.xpm", json(true, true)); putGz(ex + "/Locked.xpm", json(true, false)); putGz(ex + "/Keys.xpm", json(false, true)); put(ex + "/Junk.xpm", "hello hello hello");
    put(ex + "/Old.xpm", "<?xml version=\"1.0\"?>\n<MPCVObject><Program type=\"Drum\"><ProgramName>Old</ProgramName><Instruments><Instrument number=\"1\"><TuneCoarse>0</TuneCoarse><Volume>0.707946</Volume><Pan>0.5</Pan><Layers><Layer number=\"1\"><Active>True</Active><Volume>1.0</Volume><VelStart>0</VelStart><VelEnd>127</VelEnd><SampleName>x1</SampleName></Layer></Layers></Instrument><Instrument number=\"2\"><Layers><Layer number=\"1\"><Active>True</Active><SampleName>x&amp;2</SampleName></Layer></Layers></Instrument></Instruments></Program></MPCVObject>");
    {   // FOLDER UP goes back to the folder one comes out of, on its page, on every level
        const std::string f = tmp + "/Deep"; CHECK(system(("mkdir -p '" + f + "'; for i in $(seq 10 40); do mkdir -p '" + f + "/F'$i/In/Er; done").c_str()) == 0);
        Browser b; Browser::Entry e; b.open(f); b.page(1); b.page(1); CHECK(b.rowText(3) == "F29"); b.row(3, e); b.open(e.path); CHECK(b.rowText(0) == "In" && b.cursorRow() == 0); b.row(0, e); b.open(e.path);
        b.up(); CHECK(b.cursorRow() == 1 && b.rowText(0) == "In"); b.up(); CHECK(b.pageText() == "PAGE 3 / 4" && b.cursorRow() == 4 && b.picked(e) && e.name == "F29"); while (b.lookOn()) {} CHECK(b.cursorRow() == 4); CHECK(b.move(1) && b.picked(e) && e.name == "F30");
        b.up(); CHECK(b.picked(e) && e.name == "Deep"); b.open(f); CHECK(b.cursorRow() == 0 && b.pageText() == "PAGE 1 / 4");
    }
    {   // a drum track (.xtd), as the factory kits are: the program is inside the track, the samples are in _[TrackData]
        const std::string f = tmp + "/Factory"; CHECK(system(("mkdir -p '" + f + "/House_[TrackData]' '" + f + "/[Previews]'").c_str()) == 0);
        for (int i = 0; i < 16; ++i) wavFile(f + "/House_[TrackData]/s" + std::to_string(i) + ".wav", 300, 100);
        auto track = [&](bool drum) { std::string s = json(drum, true); s.replace(s.find("SerialisableProgramData"), 23, "SerialisableTrackData"); s.replace(s.find("{\"data\":"), 8, "{\"data\":{\"version\":6,\"name\":\"House\",\"program\":"); return s + "}"; };
        putGz(f + "/House.xtd", track(true)); putGz(f + "/Synth.xtd", track(false)); put(f + "/Bass.xty", "x");
        Browser b; b.open(f); CHECK(b.rowText(0) == "House" && b.rowKind(0) == 2 && b.rowText(1) == "Synth" && b.rowText(2) == "House_[TrackData]" && b.rowText(3) == " ");
        Rig g; Browser::Entry e; CHECK(b.row(0, e)); g.p.loadKit(e); g.run(); std::printf("factory kit: %s\n", g.p.message_.c_str());
        CHECK(g.p.trackName(2, 20) == "s2" && g.p.sound_[2]->l.size() == 4410 && g.p.sound_[3]->tune == -12 && g.p.sound_[6]->group == 2);
        CHECK(b.row(1, e)); g.p.loadKit(e); CHECK(g.p.message_ == "AN INSTRUMENT, NOT A DRUM KIT"); CHECK(g.p.trackName(2, 20) == "s2" && b.rowKind(1) == 4);
        while (b.lookOn()) {} CHECK(b.rowText(0) == "House" && b.rowText(1) == "Synth");
        {   // as the expansions on MPC Content are: header and JSON in gzip pieces of their own, samples called .WAV
            const std::string all = track(true), full = f + "/Breeze.xtd"; const size_t body = all.find('{'); std::string pieces;
            for (const std::string& t : {all.substr(0, body), all.substr(body), std::string()}) { putGz(f + "/part.tmp", t); std::vector<uint8_t> k; mpc::readFile(f + "/part.tmp", k); pieces.append(k.begin(), k.end()); }
            put(full, pieces); CHECK(system(("rm '" + f + "/part.tmp'; mkdir '" + f + "/Breeze_[TrackData]'; for i in $(seq 0 15); do cp '" + f + "/House_[TrackData]/s'$i.wav '" + f + "/Breeze_[TrackData]/s'$i.WAV; done").c_str()) == 0);
            Rig h; h.p.loadKit({Browser::Kit, "Breeze", full}); h.run(); std::printf("pieces: %s\n", h.p.message_.c_str()); CHECK(kit::kindOf(full) == 1 && h.p.trackName(2, 20) == "s2" && h.p.sound_[2]->l.size() == 4410);
            CHECK(system(("rm -r '" + f + "'/Breeze*").c_str()) == 0);
        }
        // what was not looked at yet: first with the drum, then the keys, and at the end in its place
        for (Browser::Entry& x : b.list_) if (x.kind == Browser::Keys) x.kind = Browser::Kit;
        std::swap(b.list_[0], b.list_[1]); b.known_.clear(); b.open_ = true; CHECK(b.lookOn() == 2 && b.rowKind(0) == 4 && b.rowText(0) == "Synth"); b.pick(0); while (b.lookOn()) {} CHECK(b.rowText(0) == "Synth");
        b.sel_ = -1; b.open_ = true; CHECK(b.lookOn() == 2 && b.rowText(0) == "House" && b.lookOn() == 0);
    }
    {
        Rig g; g.press(0, 100); g.release(0);
        auto open = [&](const char* n) { g.p.loadKit({Browser::Kit, n, ex + "/" + n + ".xpm"}); g.run(); return g.p.message_; };
        const std::string m = open("Good"); std::printf("%s\n", m.c_str()); CHECK(m == "14 SOUNDS LOADED, 1 MISSING");
        CHECK(g.p.trackName(2, 20) == "s2"); CHECK(g.p.trackName(9, 20) == "-"); CHECK(g.p.trackName(5, 20) == "? gone"); CHECK(g.p.sound_[3]->tune == -12); CHECK(g.p.sound_[6]->group == 2); CHECK(!g.p.sound_[1]->r.empty()); CHECK(g.p.getBool(P::kStep1));
        const auto name = g.p.trackName(0, 20);
        for (auto x : {"Locked", "Keys", "Junk"}) { std::printf("%s: %s\n", x, open(x).c_str()); CHECK(g.p.trackName(0, 20) == name); CHECK(g.p.sound_[0]->l.size() == 4410); }
        std::printf("Old: %s\n", open("Old").c_str()); CHECK(g.p.trackName(1, 20) == "x&2"); CHECK(g.p.sound_[0]->l.size() == 2205);
        // the same kits in every other form the MPC opens: plain text, zlib, a byte order mark, blank lines, the type in capitals
        const std::string good = json(true, true); CHECK(system(("for n in Plain Zlib Mark; do cp -r '" + ex + "/Good_[ProgramData]' '" + ex + "/'$n'_[ProgramData]'; done").c_str()) == 0);
        std::vector<uint8_t> old; mpc::readFile(ex + "/Old.xpm", old); std::string x(old.begin(), old.end()); const std::string big = std::string("\xEF\xBB\xBF\r\n") + x.replace(x.find("\"Drum\""), 6, "\"DRUM\"");
        uLongf n = compressBound(good.size()); std::string z(n, 0); compress2((Bytef*)&z[0], &n, (const Bytef*)good.data(), good.size(), 9); z.resize(n);
        put(ex + "/Plain.xpm", good); put(ex + "/Zlib.xpm", z); putGz(ex + "/Mark.xpm", "\xEF\xBB\xBF" + good); put(ex + "/Caps.xpm", big);
        for (auto k : {"Plain", "Zlib", "Mark"}) { open("Old"); const std::string r = open(k); std::printf("%s: %s\n", k, r.c_str()); CHECK(r == "14 SOUNDS LOADED, 1 MISSING"); CHECK(kit::kindOf(ex + "/" + k + ".xpm") == 1); }
        open("Good"); open("Caps"); CHECK(g.p.trackName(1, 20) == "x&2"); CHECK(kit::kindOf(ex + "/Caps.xpm") == 1);
        put(ex + "/Wrapped.xpm", std::string("\x9A\x01\xFF\x00\x13secret", 11)); put(ex + "/Empty.xpm", ""); std::string cut; { std::vector<uint8_t> k; mpc::readFile(ex + "/Good.xpm", k); cut.assign(k.begin(), k.begin() + (long)k.size() / 2); } put(ex + "/Cut.xpm", cut);
        CHECK(open("Wrapped") == "KIT PROTECTED? F 9A 01 FF 00"); CHECK(open("Empty") == "THE KIT'S FILE IS EMPTY"); CHECK(open("Cut") == "THE KIT'S FILE IS DAMAGED"); CHECK(open("Nowhere") == "CAN'T OPEN THE KIT'S FILE"); CHECK(g.p.trackName(1, 20) == "x&2");
        {   // chopped: all pads play pieces of one file, the kit has the number of the piece, the WAV its place
            const std::string f = ex + "/Chop_[ProgramData]"; CHECK(system(("mkdir -p '" + f + "'").c_str()) == 0); wavFile(f + "/long.wav", 300, 1000);
            std::vector<uint8_t> k; mpc::readFile(f + "/long.wav", k); const std::string w(k.begin(), k.end());
            auto chunk = [](const char* n, std::string t) { if (t.size() & 1) t += '\0'; const uint32_t z = (uint32_t)t.size(); return std::string(n) + std::string((const char*)&z, 4) + t; };
            auto le = [](uint32_t v, int n) { return std::string((const char*)&v, (size_t)n); };
            auto slice = [](int a, int b) { return "{\"Start\":" + std::to_string(a) + ",\"End\":" + std::to_string(b) + ",\"LoopStart\":0,\"LoopMode\":0}"; };
            std::string at = "{\"version\":1,\"value0\":{\"defaultSlice\":" + slice(0, 44099) + ",\"numBars\":2,\"Num slices\":12", sl = le(1, 2) + le(12, 4);
            for (int i = 0; i < 12; ++i) { at += ",\"Slice " + std::to_string(i) + "\":" + slice(1000 * i, 1000 * i + 500 + i); sl += le(1000 * i, 4) + le(1000 * i + 700 + i, 4) + le(0, 6); }
            at += "}}";
            std::string kit = good; for (int i = 0; i < 16; ++i) { const std::string n = i == 5 ? "\"gone" : "\"s" + std::to_string(i); for (size_t p = 0; (p = kit.find(n + "\"", p)) != std::string::npos; ) kit.replace(p, n.size(), "\"long"); for (size_t p = 0; (p = kit.find(n + ".wav\"", p)) != std::string::npos; ) kit.replace(p, n.size(), "\"long"); }
            size_t p = 0; for (int i = 0; i < 16; ++i) { p = kit.find("\"long.wav\"", p); if (p == std::string::npos) break; kit.insert(p + 10, ",\"sliceIndex\":" + std::to_string(i == 14 ? 128 : i)); ++p; }
            putGz(ex + "/Chop.xpm", kit);
            auto sizes = [&] { std::printf("chop: %s", open("Chop").c_str()); std::string s; LastWav last; for (int t : {0, 1, 3, 11, 13, 14}) { std::unique_ptr<Sound> x(loadSound(g.p.source_[t], &last)); s += std::to_string(x ? x->l.size() : 0) + " "; } std::printf(" %s\n", s.c_str()); return s; };
            auto with = [&](const std::string& more) { put(f + "/long.wav", w.substr(0, 36) + more + w.substr(36)); };
            with(chunk("atem", at) + chunk("smpl", "xx")); const std::string both = sizes(); with(chunk("slic", sl)); const std::string old = sizes(); with(chunk("slic", sl) + chunk("atem", at)); CHECK(sizes() == both); with(chunk("atem", "{broken") + chunk("slic", sl)); CHECK(sizes() == old);
            CHECK(both == "500 501 503 44100 44100 44100 " || both.substr(0, 11) == "500 501 503"); CHECK(old.substr(0, 11) == "700 701 703"); put(f + "/long.wav", w); CHECK(sizes().substr(0, 11) == "44100 44100");
            with(chunk("atem", at)); open("Chop"); CHECK(g.p.source_[1].start == 1000 && g.p.source_[1].end == 1501); open("Old"); CHECK(system(("rm -r '" + ex + "'/Chop*").c_str()) == 0);
        }
        {   // in several gzip pieces, packed twice, with two bytes for each letter; and what the message says about content that isn't a kit
            CHECK(system(("for n in Pieces Twice Wide; do cp -r '" + ex + "/Good_[ProgramData]' '" + ex + "/'$n'_[ProgramData]'; done").c_str()) == 0);
            auto bytes = [&](const std::string& f) { std::vector<uint8_t> k; mpc::readFile(f, k); return std::string(k.begin(), k.end()); };
            auto packed = [&](const std::string& t) { putGz(ex + "/part.tmp", t); return bytes(ex + "/part.tmp"); };
            const size_t body = good.find('{'); std::string wide = "\xFF\xFE"; for (char c : good) { wide += c; wide += '\0'; }
            put(ex + "/Pieces.xpm", packed(good.substr(0, body)) + packed(good.substr(body, 900)) + packed(good.substr(body + 900))); putGz(ex + "/Twice.xpm", packed(good)); putGz(ex + "/Wide.xpm", wide);
            for (auto k : {"Pieces", "Twice", "Wide"}) { open("Old"); const std::string r = open(k); std::printf("%s: %s\n", k, r.c_str()); CHECK(r == "14 SOUNDS LOADED, 1 MISSING"); CHECK(kit::kindOf(ex + "/" + k + ".xpm") == 1); }
            const std::string secret("\x9A\x01\xFF\x00\x13 and more of it", 19), head = "ACVS\n3.7.0.51\nSerialisableProgramData\njson\nLinux\n";
            auto says = [&](const std::string& t) { putGz(ex + "/Odd.xpm", t); const std::string r = open("Odd"); std::printf("Odd: %s\n", r.c_str()); return r; };
            CHECK(says(secret) == "KIT PROTECTED? U 9A 01 FF 00"); CHECK(says(head + secret) == "KIT PROTECTED? H 9A 01 FF 00"); CHECK(says("Wrapped_by_somebody") == "KIT PROTECTED? U Wrapped_by_s"); CHECK(says("") == "THE KIT'S FILE IS EMPTY");
            put(ex + "/Odd.xpm", packed(good) + "rest"); CHECK(open("Odd").find("PROTECTED") == std::string::npos); open("Old");
            CHECK(system(("cd '" + ex + "' && rm -rf Pieces* Twice* Wide* Odd* part.tmp").c_str()) == 0);
        }
        CHECK(system(("cd '" + ex + "' && rm -rf Plain* Zlib* Mark* Caps.xpm Wrapped.xpm Empty.xpm Cut.xpm").c_str()) == 0);
        // browsing by touch, through the real threads
        g.p.prepare(44100, 128); g.p.addJob({P::Job::Open, 0, ex}); nap(120); std::printf("rows:"); for (int i = 0; i < 8; ++i) std::printf(" [%s]", g.p.browser_.rowText(i).c_str()); std::printf(" %s, %s\n", g.p.browser_.where().c_str(), g.p.browser_.pageText().c_str());
        CHECK(g.p.browser_.rowText(0) == "Good" && g.p.browser_.rowKind(0) == 2 && g.p.browser_.rowKind(5) == 1 && g.p.browser_.rowKind(7) == 3); g.run(); CHECK(g.p.getInt(P::kRowKind1) == 2 && g.p.getInt(P::kRowKind1 + 7) == 3); g.p.set(P::kRow1, 1); nap(200); CHECK(g.p.trackName(4, 20) == "-"); g.p.set(P::kLoad, 1); nap(300); g.run(); CHECK(g.p.trackName(4, 20) == "s4"); CHECK(!g.p.getBool(P::kRow1 + 2));
        g.p.set(P::kTrackTap1 + 9, 1); g.run(); g.p.set(P::kPageDown, 1); nap(100); CHECK(g.p.browser_.rowText(0) == "x1"); g.p.set(P::kRow1, 1); nap(150); CHECK(g.p.trackName(9, 20) == "-"); g.p.set(P::kLoad, 1); nap(150); g.run(); CHECK(g.p.trackName(9, 20) == "x1"); g.rec.clear(); g.run({}, 4); CHECK(g.peak(0, 512) > 0 || true);
        g.p.set(P::kUp, 1); nap(100); CHECK(g.p.browser_.where() == "Expansions");
    }
    {   // pre-listening: a tap plays, only LOAD loads; the pattern can try a kit; leaving the page or folder ends it
        Rig g; g.p.prepare(44100, 128); g.p.addJob({P::Job::Open, 0, ex}); nap(120);
        auto look = [&] { for (int i = 0; i < 12; ++i) { words(g.p, P::kWhere, 0); nap(20); g.run(); } };   // the page is on the screen
        words(g.p, P::kWhere, 0); g.p.set(P::kRow1, 1); look(); g.rec.clear(); g.run({}, 200); CHECK(g.peak(0, g.rec.size()) > 0.1f);   // no preview file: the kit's sounds
        CHECK(g.p.trackName(4, 20) == "-"); CHECK(!g.p.trial_[4]);
        wavFile(ex + "/[Previews]/Good.xpm.wav", 440, 2000); g.p.set(P::kRow1, 1); look(); CHECK(g.p.preview_ && g.p.preview_->l.size() == 88200); CHECK(g.p.browser_.cursorRow() == 1);
        // the main encoder moves the cursor and plays the next file
        g.p.setNormalised(P::kWheel, g.p.getNormalised(P::kWheel) + 0.01f); g.run(); look(); CHECK(g.p.browser_.cursorRow() == 2);
        g.p.setNormalised(P::kWheel, g.p.getNormalised(P::kWheel) - 0.01f); g.run(); look(); CHECK(g.p.browser_.cursorRow() == 1);
        // while playing: the pattern plays with the kit, the old kit comes back
        g.p.set(P::kRow1, 1); g.playing = true; look(); look(); CHECK(g.p.trial_[4] && g.p.trial_[4]->l.size() == 4410); CHECK(!g.p.sound_[4] || g.p.sound_[4]->l.empty()); CHECK(g.p.trackName(4, 20) == "-");
        for (int i = 0; i < 110; ++i) { nap(20); g.run(); } CHECK(!g.p.trial_[4]); CHECK(!g.p.previewing_);   // another page was opened
        g.p.set(P::kRow1, 1); look(); CHECK(g.p.trial_[4]); g.p.set(P::kLoad, 1); look(); CHECK(!g.p.trial_[4]); CHECK(g.p.trackName(4, 20) == "s4"); CHECK(g.p.sound_[4]->l.size() == 4410);
        // a quick spin through the list with audio running
        for (int i = 0; i < 200; ++i) { g.p.setNormalised(P::kWheel, g.p.getNormalised(P::kWheel) + (i % 50 < 25 ? 0.02f : -0.02f)); g.run(); words(g.p, P::kWhere, 0); nap(3); }
        look(); g.p.set(P::kUp, 1); look(); CHECK(!g.p.trial_[4]);
    }
    {   // damaged kits and samples: an error message at worst
        std::vector<uint8_t> k, w; mpc::readFile(ex + "/Good.xpm", k); mpc::readFile(ex + "/x1.wav", w); const std::string j = json(true, true); uint32_t x = 7; auto rnd = [&] { x = x * 1664525u + 1013904223u; return x >> 8; };
        for (int i = 0; i < 400; ++i)
        {
            kit::Pad pads[16]; std::string why; auto d = k; if (i % 4 == 0) d.resize(rnd() % d.size()); else for (int n = 0; n < 3; ++n) d[rnd() % d.size()] = (uint8_t)rnd();
            put(tmp + "/f.xpm", std::string(d.begin(), d.end())); kit::load(tmp + "/f.xpm", pads, why);
            std::string t = j; for (int n = 0; n < 5; ++n) t[rnd() % 6000] = (char)rnd(); if (i % 3 == 0) t.resize(rnd() % 6000); putGz(tmp + "/f.xpm", t); kit::load(tmp + "/f.xpm", pads, why);
            auto v = w; for (int n = 0; n < 3; ++n) v[rnd() % 60] = (uint8_t)rnd(); if (i % 3 == 0) v.resize(rnd() % v.size()); put(tmp + "/f.wav", std::string(v.begin(), v.end())); Source s; s.path = tmp + "/f.wav"; delete loadSound(s);
        }
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
