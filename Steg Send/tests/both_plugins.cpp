// Loads the two real plugin libraries in one process, like the MPC, runs them on threads of their own and listens to what
// comes out of Steg Send. Arguments: steg.so steg-send.so a-state-with-a-kick.bin
#include "mpc_plugin.h"
#include <atomic>
#include <chrono>
#include <dlfcn.h>
#include <fstream>
#include <iterator>
#include <thread>
static VstTimeInfo ti;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { if (op == 1) return 2400; if (op == 7) return (VstIntPtr)&ti; return 0; }
typedef AEffect* (*Main)(audioMasterCallback);
static AEffect* load(const char* f)
{
    void* h = dlopen(f, RTLD_NOW | RTLD_LOCAL); if (!h) { puts(dlerror()); exit(1); }
    AEffect* e = ((Main)dlsym(h, "VSTPluginMain"))(host);
    e->dispatcher(e, 0, 0, 0, 0, 0); e->dispatcher(e, 10, 0, 0, 0, 44100); e->dispatcher(e, 11, 0, 128, 0, 0); e->dispatcher(e, 12, 0, 1, 0, 0);
    return e;
}
static int find(AEffect* e, const std::string& name)
{
    for (int i = 0; i < e->numParams; ++i) { char t[256] = ""; e->dispatcher(e, 8, i, 0, t, 0); if (name == t) return i; }
    printf("no parameter %s\n", name.c_str()); exit(1);
}
int main(int c, char** v)
{
    if (c < 4) return 2;
    AEffect* steg = load(v[1]); AEffect* fx[3];
    for (int k = 0; k < 3; ++k) { fx[k] = load(v[2]); fx[k]->setParameter(fx[k], 1, k / 2.0f); }
    std::ifstream f(v[3], std::ios::binary); std::vector<char> state((std::istreambuf_iterator<char>(f)), {});
    if (state.size() > 4 && std::memcmp(state.data(), "MPCP", 4) != 0)   // only Steg's own part: put the head of the framework before it
    {
        const uint32_t head[4] = {0x5043504D, 2, 0, (uint32_t)state.size()};   // "MPCP", version, no parameters, length
        state.insert(state.begin(), (const char*)head, (const char*)(head + 4));
    }
    ti.sampleRate = 44100; ti.tempo = 120; ti.flags = (1 << 9) | (1 << 10);
    float dry[2] = {}, out[3] = {};
    // `blocks` blocks of `n` frames; Steg and the three Steg Sends each run on a thread, in any order. With `play` the MPC's transport runs.
    auto run = [&](int blocks, int n, bool play) {
        ti.flags = (1 << 9) | (1 << 10) | (play ? 2 : 0); ti.ppqPos = 0;
        std::atomic<int> go{0}, done{0}; dry[0] = 0; for (float& o : out) o = 0;
        auto work = [&](int who) {
            std::vector<float> l(n), r(n); float* io[2] = {l.data(), r.data()}; unsigned x = who * 77 + 5;
            for (int i = 1; i <= blocks; ++i)
            {
                while (go.load() < i) std::this_thread::yield();
                x = x * 1664525 + 1013904223; for (volatile unsigned k = 0; k < (x >> 20); k = k + 1) {}
                std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f);
                AEffect* e = who ? fx[who - 1] : steg;
                e->processReplacing(e, io, io, n);
                float& p = who ? out[who - 1] : dry[0]; for (float s : l) p = std::max(p, std::fabs(s));
                ++done;
            } };
        std::thread t[4]; for (int w = 0; w < 4; ++w) t[w] = std::thread(work, w);
        for (int i = 1; i <= blocks; ++i) { done = 0; if (play && i > 1) ti.ppqPos += n * 2.0 / 44100; go = i; while (done < 4) std::this_thread::yield(); if (i % 100 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
        for (auto& q : t) q.join();
    };
    int bad = 0;
    auto check = [&](const char* what, bool ok) { printf("%-46s Steg %.3f, sends %.3f %.3f %.3f  %s\n", what, dry[0], out[0], out[1], out[2], ok ? "ok" : "FAILED"); bad += !ok; };
    auto on = [&](int k) { return out[k] > 0.05f; }; auto off = [&](int k) { return out[k] < 1e-6f; };
    if (!state.empty()) steg->dispatcher(steg, 24, 0, (VstIntPtr)state.size(), state.data(), 0);
    run(50, 128, false); std::this_thread::sleep_for(std::chrono::milliseconds(300)); run(50, 128, false);
    auto pad = [&](int note, bool down) {
        VstMidiEvent m{}; m.type = 1; m.byteSize = sizeof m; m.midiData[0] = (char)(down ? 0x90 : 0x80); m.midiData[1] = (char)note; m.midiData[2] = 100;
        VstEvents ev{}; ev.numEvents = 1; ev.events[0] = (VstEvent*)&m; steg->dispatcher(steg, 25, 0, 0, &ev, 0); run(2, 128, false); };
    steg->setParameter(steg, find(steg, "Track Tap 1"), 1.0f); run(20, 128, false);   // the kick
    for (int note : {36, 40, 44, 48}) { pad(note, true); pad(note, false); }   // steps for the kick
    run(400, 128, true); check("sends at 0", dry[0] > 0.05f && off(0) && off(1) && off(2));
    for (int k = 0; k < 3; ++k)
    {
        const int s = find(steg, "Send " + std::to_string(k + 1));
        steg->setParameter(steg, s, 1.0f); run(20, 128, false); run(400, 128, true);
        check(("Send " + std::to_string(k + 1) + " at 100").c_str(), on(k) && off((k + 1) % 3) && off((k + 2) % 3));
        steg->setParameter(steg, s, 0.0f); run(900, 128, false);   // the last note rings out
    }
    for (int k = 0; k < 3; ++k) steg->setParameter(steg, find(steg, "Send " + std::to_string(k + 1)), 1.0f);
    for (int n : {32, 64, 256, 512, 1024}) { run(20, n, false); run(400, n, true); check(("all, blocks of " + std::to_string(n)).c_str(), on(0) && on(1) && on(2)); }
    char t[64] = ""; fx[0]->dispatcher(fx[0], 7, 2, 0, t, 0); printf("Steg Send says: %s\n", t); bad += std::string(t) != "CONNECTED TO STEG";
    for (auto& w : std::vector<std::pair<std::string, float>>{{"Punch Level 1", 1.0f}, {"Comp", 1.0f}, {"Limiter", 1.0f}})
    {
        int i = -1; for (int j = 0; j < steg->numParams; ++j) { char q[256] = ""; steg->dispatcher(steg, 8, j, 0, q, 0); if (w.first == q) i = j; }
        if (i < 0) i = find(steg, w.first);
        steg->setParameter(steg, i, w.second); run(20, 128, false); run(400, 128, true); check((w.first + " on too").c_str(), on(0) && on(1) && on(2));
    }
    for (AEffect* e : {steg, fx[0], fx[1], fx[2]}) { e->dispatcher(e, 12, 0, 0, 0, 0); e->dispatcher(e, 1, 0, 0, 0, 0); }
    puts(bad ? "FAILED" : "all passed"); return bad != 0;
}
