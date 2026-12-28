// StegSend.cpp - plays Send 1, 2 or 3 of Steg on the track or return it sits on.
//
// SPDX-License-Identifier: MIT
//
// An insert effect: what comes in goes out unchanged, and the chosen send of every Steg in the project is added.

#include "mpc_plugin.h"
#include "SendBus.h"

#include <chrono>
#include <thread>

class StegSend : public mpc::Plugin
{
public:
    enum { kLevel, kSend, kInfo };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Steg Send";
        i.vendor = "yourmind music";
        i.uniqueId = MPC_FOURCC('M', 'g', 'I', 's');   // == "uid" in plugin.json
        i.version = 1006;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        return i;
    }
    StegSend() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam("level", "Level", 0.0f, 100.0f, 100.0f, "", 0));
        addParam(mpc::choiceParam("send", "Send", {"Send 1", "Send 2", "Send 3"}, 0));
        mpc::Param info = mpc::choiceParam("info", "Info", {"NO STEG PLAYING HERE", "CONNECTED TO STEG"}, 0);
        info.automatable = false;
        addParam(info);
    }
    ~StegSend() override
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
    }
    void prepare(double sr, int) override
    {
        hold_ = 0; keep_ = (int)(sr * 0.5);
        if (!worker_.joinable()) worker_ = std::thread([this] {   // tells the MPC to redraw the line; not a job for the audio thread
            for (int last = 0; !quit_; std::this_thread::sleep_for(std::chrono::milliseconds(50)))
                if (connected_ != last) { last = connected_; set(kInfo, (float)last); notifyHostParameterChanged(kInfo); }
        });
    }
    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 2) return;
        for (int c = 0; c < 2; ++c)   // the MPC processes in place; copy only where it doesn't
            if (c < ctx.numInputs && ctx.inputs[c] != ctx.outputs[c]) std::memmove(ctx.outputs[c], ctx.inputs[c], sizeof(float) * (size_t)n);
        const float g = get(kLevel) * 0.01f;
        if (bus_.read(getInt(kSend), ctx.outputs[0], ctx.outputs[1], (uint32_t)n, gain_, g)) hold_ = keep_;
        else hold_ = std::max(0, hold_ - n);
        gain_ = g;
        connected_ = hold_ > 0 ? 1 : 0;
    }

private:
    SendBus bus_;
    float gain_ = 1.0f;
    int hold_ = 0, keep_ = 22050;
    std::atomic<int> connected_{0};
    std::atomic<bool> quit_{false};
    std::thread worker_;
};

MPC_PLUGIN_ENTRY(StegSend)
