// Loads the two real plugin libraries in one process, like the MPC, and runs them on two threads.
#include "mpc_plugin.h"
#include <dlfcn.h>
#include <thread>
#include <atomic>
#include <chrono>
static VstTimeInfo ti;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { if (op == 1) return 2400; if (op == 7) return (VstIntPtr)&ti; return 0; }
typedef AEffect* (*Main)(audioMasterCallback);
static AEffect* load(const char* f, void*& h) { h = dlopen(f, RTLD_NOW | RTLD_LOCAL); if (!h) { puts(dlerror()); exit(1); } auto m = (Main)dlsym(h, "VSTPluginMain"); AEffect* e = m(host); e->dispatcher(e, 0, 0, 0, 0, 0); e->dispatcher(e, 10, 0, 0, 0, 44100); e->dispatcher(e, 11, 0, 128, 0, 0); e->dispatcher(e, 12, 0, 1, 0, 0); return e; }
int main(int c, char** v)
{
    void *a, *b; AEffect* inst = load(v[1], a); AEffect* fx = load(v[2], b); AEffect* fx3 = load(v[2], b);
    inst->setParameter(inst, atoi(v[3]), 1.0f); fx3->setParameter(fx3, 1, 1.0f);
    ti.sampleRate = 44100; ti.tempo = 120; ti.flags = (1 << 9) | (1 << 10);
    std::vector<float> rec, rec3; std::atomic<int> go{0}, done{0}; const int N = 1500;
    auto work = [&](int who) { float x[2][128]; float* io[2] = {x[0], x[1]}; unsigned r = who * 77 + 5;
        for (int i = 1; i <= N; ++i) { while (go.load() < i) std::this_thread::yield(); r = r * 1664525 + 1013904223; for (volatile unsigned k = 0; k < (r >> 18); k = k + 1) {}
            memset(x, 0, sizeof x); AEffect* e = who == 0 ? inst : who == 1 ? fx : fx3; e->processReplacing(e, io, io, 128);
            if (who == 1) rec.insert(rec.end(), x[0], x[0] + 128); if (who == 2) rec3.insert(rec3.end(), x[0], x[0] + 128); ++done; } };
    std::thread t0(work, 0), t1(work, 1), t2(work, 2);
    for (int i = 1; i <= N; ++i) { done = 0; go = i; while (done < 3) std::this_thread::yield(); if (i % 100 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
    t0.join(); t1.join(); t2.join();
    for (auto* q : {&rec, &rec3}) { float pk = 0, jump = 0; int cross = 0; for (size_t i = 5000; i + 1 < q->size(); ++i) { pk = std::max(pk, std::fabs((*q)[i])); jump = std::max(jump, std::fabs((*q)[i + 1] - (*q)[i])); cross += ((*q)[i] < 0) != ((*q)[i + 1] < 0); }
        std::printf("peak %.3f, biggest step between samples %.4f, crossings %d\n", pk, jump, cross); }
    char t[64] = ""; fx->dispatcher(fx, 7, 2, 0, t, 0); std::printf("Steg Send says: %s\n", t); std::this_thread::sleep_for(std::chrono::milliseconds(50));
    inst->dispatcher(inst, 7, atoi(v[3]) + 1, 0, t, 0); std::printf("Steg says: %s\n", t);
    for (AEffect* e : {inst, fx, fx3}) { e->dispatcher(e, 12, 0, 0, 0, 0); e->dispatcher(e, 1, 0, 0, 0, 0); }
    if (system("ls -l /dev/shm | grep steg")) {} return 0;
}
