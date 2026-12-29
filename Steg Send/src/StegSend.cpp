// StegSend.cpp - plays Send 1, 2 or 3 of Steg on the track or return it sits on.
//
// SPDX-License-Identifier: MIT
//
// An insert effect: what comes in goes out unchanged, and the chosen send of every Steg in the project is added.
// Set to RECORD, it adds nothing and hands what comes in to the page RECORD of Steg.

#include "mpc_plugin.h"
#include "SendBus.h"
#include "RecIn.h"

#include <chrono>
#include <thread>

class StegSend : public mpc::Plugin
{
public:
    enum { kLevel, kSend, kInfo, kMode, kMonitor };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Steg Send";
        i.vendor = "yourmind music";
        i.uniqueId = MPC_FOURCC('M', 'g', 'I', 's');   // == "uid" in plugin.json
        i.version = 1100;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        return i;
    }
    StegSend() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam("level", "Level", 0.0f, 100.0f, 100.0f, "", 0));
        addParam(mpc::choiceParam("send", "Send", {"Send 1", "Send 2", "Send 3"}, 0));
        mpc::Param info = mpc::choiceParam("info", "Info", {"NO STEG PLAYING HERE", "CONNECTED TO STEG", "OPEN THE PAGE RECORD IN STEG", "STEG HEARS THIS TRACK", "STEG HEARS THIS, YOU DON'T"}, 0);
        info.automatable = false;
        addParam(info);
        // A parameter of its own and not a fourth send: in a saved project, the three sends would become others.
        addParam(mpc::choiceParam("mode", "Mode", {"SEND", "RECORD"}, 0));
        addParam(mpc::choiceParam("monitor", "Monitor", {"OFF", "ON"}, 0));   // only for RECORD: an open microphone should not be heard
    }
    ~StegSend() override
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
    }
    void prepare(double sr, int) override
    {
        hold_ = 0; keep_ = (int)(sr * 0.5); step_ = (float)(200.0 / sr);
        if (!worker_.joinable()) worker_ = std::thread([this] {   // tells the MPC to redraw the line; not a job for the audio thread
            for (int last = 0; !quit_; std::this_thread::sleep_for(std::chrono::milliseconds(50)))
            {
                if (const int w = wish_.exchange(-1); w >= 0) { set(kMonitor, (float)w); notifyHostParameterChanged(kMonitor); }
                if (connected_ != last) { last = connected_; set(kInfo, (float)last); notifyHostParameterChanged(kInfo); }
            }
        });
    }
    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 2) return;
        for (int c = 0; c < 2; ++c)   // the MPC processes in place; copy only where it doesn't
            if (c < ctx.numInputs && ctx.inputs[c] != ctx.outputs[c]) std::memmove(ctx.outputs[c], ctx.inputs[c], sizeof(float) * (size_t)n);
        const bool record = getInt(kMode) == 1;
        if (record != recording_) { recording_ = record; hold_ = 0; gain_ = 0.0f; if (record) in_.join(); else in_.leave(); }
        if (!record) heard_ = 1.0f;
        if (record)
        {
            in_.write(ctx.outputs[0], ctx.outputs[1], (uint32_t)n);   // the same as what came in
            const uint32_t reads = in_.readerCount();
            if (reads != reads_) hold_ = keep_; else hold_ = std::max(0, hold_ - n);
            reads_ = reads;
            if (const int w = in_.monitorWish()) wish_ = w - 1;
            const bool on = wish_ >= 0 ? wish_ == 1 : getInt(kMonitor) == 1;
            in_.tellMonitor(on);
            for (int i = 0; i < n; ++i)   // 5 ms from one to the other
            {
                heard_ = on ? std::min(1.0f, heard_ + step_) : std::max(0.0f, heard_ - step_);
                ctx.outputs[0][i] *= heard_; ctx.outputs[1][i] *= heard_;
            }
            connected_ = hold_ > 0 ? on ? 3 : 4 : 2;
            return;
        }
        const float g = get(kLevel) * 0.01f;
        if (bus_.read(getInt(kSend), ctx.outputs[0], ctx.outputs[1], (uint32_t)n, gain_, g)) hold_ = keep_;
        else hold_ = std::max(0, hold_ - n);
        gain_ = g;
        connected_ = hold_ > 0 ? 1 : 0;
    }

private:
    SendBus bus_;
    RecIn in_;
    bool recording_ = false;
    uint32_t reads_ = 0;
    float heard_ = 1.0f, step_ = 0.005f;
    std::atomic<int> wish_{-1};   // the key MONITOR in Steg was tapped: the worker sets the switch
    float gain_ = 1.0f;
    int hold_ = 0, keep_ = 22050;
    std::atomic<int> connected_{0};
    std::atomic<bool> quit_{false};
    std::thread worker_;
};

MPC_PLUGIN_ENTRY(StegSend)
