// Steg.cpp - prototype of a step sequencer played from the MPC's pads.
//
// SPDX-License-Identifier: MIT
//
// 16 tracks (one sample each), up to 128 bars of 16 steps. The 16 pads ARE the steps of the shown track and bar:
//   hit a dark pad                 -> the step is set, with the velocity of the hit (no sound)
//   tap a lit pad                  -> the step is cleared
//   hold a pad + turn a Q-Link     -> the value is locked to that step only (tune, decay, velocity, send, pan, ...)
//   turn it with no pad held       -> the track's value, for all its steps without a lock
//
// Signal: sample -> bits and sample rate -> drive -> filter -> decay and length -> pan -> track level -> main out, and through Send 1-3 to the Steg Send
//         effect, which plays them on the MPC's own tracks and returns (see SendBus.h).
//
// A step can have a length (part of a step up to 16 steps), ratchets spread evenly over that length with a volume ramp,
// a probability in percent and a condition ("2:4" = the 2nd of every 4 times the pattern plays).
//
// Threads
//   audio   owns the steps, the selection and the voices. It never allocates, locks or talks to the MPC.
//   worker  tells the MPC about changed values, paints the pads, turns button taps for files into jobs.
//   MIDI    sends the notes of the steps through a port of the plugin's own (see MidiOut.h).
//   loader  reads folders, kits and samples, and hands finished sounds to the audio thread.
//   UI      (the MPC's) saves and loads the project state and asks for texts.
//
// Pad lights are NOT part of Akai's plugin SDK, see PadLights.h.

#include <array>
#include "mpc_plugin.h"
#include "Auto.h"
#include "Beats.h"
#include "Browser.h"
#include "MidiOut.h"
#include "Mixer.h"
#include "PadLights.h"
#include "RecIn.h"
#include "SendBus.h"
#include "CountIn.h"
#include "Sound.h"
#include "Stretch.h"
#include "dsp/svf.h"

#include <sys/stat.h>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

class Steg : public mpc::Plugin
{
public:
    static constexpr int kSteps = 16, kTracks = 16, kBeatFrames = 20, kColumns = 96, kMeter = 24, kLetters = 37, kNameKeys = 45, kBarMax = 128, kGroup = 16, kShownBars = 8, kGroups = 8, kPatterns = 32, kParts = 64, kSongRows = 6, kSlots = 32, kPlaces = 16, kTargets = 31, kFirstTargets = 28, kSpeeds = 8, kLfos = 8, kWaves = 8, kMods = 32, kModRows = 5, kBtRows = 10, kGrRows = 5, kGoals = 26, kAccents = 4, kLenMax = kBarMax * kSteps;
    static constexpr int kAuRows = 5, kAuMini = 14, kAuCols = 144, kAuBits = 18, kAuBlocks = 9, kAuTicks = 8, kAuCats = 6, kAuPicks = 28, kAuHeights = 57, kAutoSong = 512 * kSteps;   // the page AUTO; the song is automated up to its bar 512
    // The numbers are permanent: projects and the screen pages use them. New ones go at the end.
    enum
    {
        kVolume = 0, kSlot2, kSlot4, kSlot5, kStep1, kPlayhead = kStep1 + kSteps, kInfo, kLearn, kLights, kLightInfo,
        kSlot15, kSlot1, kTrack, kSlot6, kSlot7, kSlot8, kSlot9, kSlot10, kSlot11, kProb, kCond, kCutoff, kReso, kSlot16, kSlot12, kBars,
        kCopy, kPaste, kClear, kFollow, kGroupDown, kGroupUp, kTrackDown, kTrackUp,
        kBarTap1, kBarText1 = kBarTap1 + kGroup, kBarState1 = kBarText1 + kGroup,
        kTrackText = kBarState1 + kGroup, kBarInfo, kMessage, kName1,
        kRow1 = kName1 + kTracks, kRowText1 = kRow1 + Browser::kRows, kUp = kRowText1 + Browser::kRows, kPageUp, kPageDown,
        kWhere, kPageText, kSendTest, kSendInfo,
        kOwnLen, kLenMode, kDouble, kLenText, kRestart, kLenOf1, kUsed1 = kLenOf1 + kTracks, kLoad = kUsed1 + kTracks, kWheel, kCursor, kSlot3, kTrackWheel, kTrackTap1, kRowKind1 = kTrackTap1 + kTracks, kClearAll = kRowKind1 + Browser::kRows, kSure, kMidiOut, kMidiInfo, kMidiOnly, kFullVel,
        kMixPress, kMute, kSolo, kMix, kMixOf1, kGroupTap1 = kMixOf1 + kTracks, kGroupKey1 = kGroupTap1 + kGroups, kDrumTap1 = kGroupKey1 + kGroups,
        kDrumState1 = kDrumTap1 + kTracks, kDrumText1 = kDrumState1 + kTracks, kUnlock = kDrumText1 + kTracks, kStepCopy, kFType, kFEnv, kFDecay, kDrive, kBits, kRate, kEnd, kReverse,
        kNewPattern, kSongOn, kSongText, kPatWheel, kPartWheel, kPatRow1, kPatText1 = kPatRow1 + kSongRows, kPatInfo1 = kPatText1 + kSongRows, kPatState1 = kPatInfo1 + kSongRows,
        kPartRow1 = kPatState1 + kSongRows, kPartText1 = kPartRow1 + kSongRows, kPartInfo1 = kPartText1 + kSongRows, kPartState1 = kPartInfo1 + kSongRows,
        kMuteTap1 = kPartState1 + kSongRows, kMuteState1 = kMuteTap1 + kTracks, kPatAdd = kMuteState1 + kTracks, kPatEdit, kPatUpdate, kPatDelete, kAsk,
        kPartBars, kBarsLess, kBarsMore, kPartUp, kPartDown, kPartRemove, kPatPrev, kPatNext, kPartPrev, kPartNext,
        kBar, kTune, kAttack, kDecay, kVel, kSend1, kSend2, kSend3, kLength, kRatchet, kRamp, kStart, kSlot13, kSlot14, kLevel, kPan, kSlot17, kSlotName1 = kSlot17 + kPlaces, kSlotText1 = kSlotName1 + kSlots, kLayLayer = kSlotText1 + kSlots, kPlace1, kPlaceState1 = kPlace1 + kPlaces, kPlaceText1 = kPlaceState1 + kPlaces,
        kPick1 = kPlaceText1 + kPlaces, kPickState1 = kPick1 + kFirstTargets, kLaySave = kPickState1 + kFirstTargets, kLayLoad, kLayFactory, kLayText, kMicro,
        kLfoTap1, kLfoKey1 = kLfoTap1 + kLfos, kLfoWave1 = kLfoKey1 + kLfos, kLfoText1 = kLfoWave1 + kLfos, kLfoTitle = kLfoText1 + kLfos, kLfoWave, kLfoSpeed, kLfoRestart, kLfoPhase,
        kModLfo, kModTrack, kModGoal, kModDepth, kModWheel, kModRow1, kModFrom1 = kModRow1 + kModRows, kModTo1 = kModFrom1 + kModRows, kModBy1 = kModTo1 + kModRows, kModState1 = kModBy1 + kModRows,
        kModAdd = kModState1 + kModRows, kModRemove, kModPrev, kModNext, kPartLoop1, kPartLoopState1 = kPartLoop1 + kSongRows, kBeat = kPartLoopState1 + kSongRows,
        kSpeed, kSwing, kSpeedText, kSwingText, kSlower, kFaster, kSwingLess, kSwingMore, kPartSwing, kPartSwingLess, kPartSwingMore, kNoteInfo, kPick29, kPick30, kPickState29, kPickState30, kClassic, kSongLight, kModOffset, kCountIn, kStretch, kPick31, kPickState31, kPadSound,
        kRec, kRecPlay, kRecUndo, kRecInput, kRecBegin, kRecState, kRecPlays, kRecUndoState, kRecLeft, kRecRight, kRecText, kColumn1, kRecMonitor = kColumn1 + kColumns, kRecMonitorState, kRecGain,
        kNameKey1, kNameSpace = kNameKey1 + kNameKeys, kNameDelete, kNameClear, kNameOld, kNameText, kPatNameText, kAllExpansions, kDrives, kListKind, kCover1, 
        kBtStyleWheel = kCover1 + Browser::kRows, kBtWheel, kBtStyleRow1, kBtRow1 = kBtStyleRow1 + kBtRows, kBtStyleState1 = kBtRow1 + kBtRows, kBtState1 = kBtStyleState1 + kBtRows,
        kBtStyleText1 = kBtState1 + kBtRows, kBtText1 = kBtStyleText1 + kBtRows, kBtInfo1 = kBtText1 + kBtRows, kGrText1 = kBtInfo1 + kBtRows, kGrInfo1 = kGrText1 + kGrRows,
        kBtStylePrev = kGrInfo1 + kGrRows, kBtStyleNext, kBtPrev, kBtNext, kBtPlay, kBtPlays, kBtLoad, kBtNew, kBtSave, kBtDelete, kBtAsk, kBtText, kBtMissing, kBtNameText,
        kGrWheel, kGrRow1, kGrState1 = kGrRow1 + kGrRows, kGrPrev = kGrState1 + kGrRows, kGrNext, kGrSave, kGrDelete, kGrAsk, kGrText, kGrNameText, kGrPress,
        kGrName1, kGrAmount = kGrName1 + kTracks, kGrDepth1, kGrVel1 = kGrDepth1 + kTracks, kGrTime1 = kGrVel1 + kSteps, kReset = kGrTime1 + kSteps, kUndo, kRedo, kUndoState, kRedoState,
        kMxVol1, kMxSend1 = kMxVol1 + kTracks, kMxComp1 = kMxSend1 + kTracks, kMxMute1 = kMxComp1 + kTracks, kMxMeter1 = kMxMute1 + kTracks, kMxName1 = kMxMeter1 + kTracks,
        kPuAttack = kMxName1 + kTracks, kPuSustain, kPuBoom, kPuTune, kPuShack, kPuShift, kPuSpace, kPuSize, kPuSqueeze, kPuDirt, kPuMore, kPuLevel,
        kCoOn, kCoThreshold, kCoRatio, kCoAttack, kCoRelease, kCoMakeup, kCoMix, kCoSide, kCoHz, kCoMeter, kLiOn, kLiGain, kLiCeiling, kLiMeter, kMxText,
        kBarDots1, kMxSolo1 = kBarDots1 + 256, kLive = kMxSolo1 + kTracks, kLiveClick, kLiveGrid, kLiveRepeat, kLiveLoud, kLiveLight, kLiveClear, kHereText, kLenWheel, kLenNum, kClearLook, kKeypad, kKey0, kKeyDel,
        kAuKnob1, kAuDraw1 = kAuKnob1 + kSteps, kAuText = kAuDraw1 + kSteps, kAuTitle, kAuCount, kAuValue, kAuWhere, kAuWheel, kAuRow1, kAuTap1 = kAuRow1 + kAuRows, kAuState1 = kAuTap1 + kAuRows, kAuOn1 = kAuState1 + kAuRows, kAuName1 = kAuOn1 + kAuRows, kAuWho1 = kAuName1 + kAuRows,
        kAuMini1 = kAuWho1 + kAuRows, kAuCol1 = kAuMini1 + 70, kAuLock1 = kAuCol1 + kAuCols, kAuBand1 = kAuLock1 + kAuBits, kAuPlay1 = kAuBand1 + kAuBits, kAuWash1 = kAuPlay1 + kAuBlocks, kAuTick1 = kAuWash1 + kAuBlocks,
        kAuScope = kAuTick1 + kAuTicks, kAuPrev, kAuNext, kAuZoom, kAuRec, kAuRecLook, kAuCountIn, kAuPass, kAuSmooth, kAuCopy, kAuPaste, kAuLearn, kAuClear, kAuRemove, kAuBig,
        kAuCat1, kAuCatState1 = kAuCat1 + kAuCats, kAuPick1 = kAuCatState1 + kAuCats, kAuPickState1 = kAuPick1 + kAuPicks, kAuPickText1 = kAuPickState1 + kAuPicks, kAuAddText = kAuPickText1 + kAuPicks, kRecCrop, kRecNorm, kRecAuto, kFadeIn, kFadeOut, kAuAdd, kMxAll, kMxPunch1, kAuTrack1 = kMxPunch1 + kTracks, kAuTrackState1 = kAuTrack1 + kTracks, kAuAll = kAuTrackState1 + kTracks, kAuAllState, kAuSeveral, kAuSeveralState, kNameOpen, kGrTurn, kGrKnob1, kLayOpen = kGrKnob1 + kSteps, kLayText2, kLiveCountIn, kLiveCount, kListTap1, kTrNameOpen = kListTap1 + kTracks, kTrNameText, kGrStyleWheel, kGrStyleRow1, kGrStyleState1 = kGrStyleRow1 + kGrRows, kGrStylePrev = kGrStyleState1 + kGrRows, kGrStyleNext, kGrNew, kGrSaveNew, kBarOver1, kLoopOn = kBarOver1 + kShownBars, kLivePads, kSendText1, kSendText4 = kSendText1 + SendBus::kSends, kAccent, kAccentTap1, kTrackSound = kAccentTap1 + kAccents, kMxPads, kLvText, kNumParams   // Bar Dots: the small pictures in the bar keys, 8 steps of a drum each, a bit for each step
    };
    // The Q-Links 1 to 16 have the numbers that their parameters had up to 0.6: the MPC keeps the numbers of its knobs with the
    // project, so in an old one the knobs find the layout too. Those parameters took the free places in the row of the slots.
    static int slotAt(int i)
    {
        static const int p[kPlaces] = {kSlot1, kSlot2, kSlot3, kSlot4, kSlot5, kSlot6, kSlot7, kSlot8, kSlot9, kSlot10, kSlot11, kSlot12, kSlot13, kSlot14, kSlot15, kSlot16};
        return i < kPlaces ? p[i] : kSlot17 + i - kPlaces;
    }
    static int pickParam(int a) { return a < kFirstTargets ? kPick1 + a : a < 30 ? kPick29 + a - kFirstTargets : (int)kPick31; }
    static int pickState(int a) { return a < kFirstTargets ? kPickState1 + a : a < 30 ? kPickState29 + a - kFirstTargets : (int)kPickState31; }
    // How long a step of a drum is, in ticks. A bar has a whole number of steps at each speed.
    static constexpr int kTicks = 24, kNormal = 4, kNoSwing = 50;
    static int ticksOf(int speed) { static const int n[kSpeeds] = {192, 96, 48, 32, 24, 16, 12, 6}; return n[speed]; }
    static int slotOf(int index) { for (int i = 0; i < kSlots; ++i) if (slotAt(i) == index) return i; return -1; }
    static constexpr int kLocks = 26;   // new ones at the end: projects are saved in this order
    static int lockParam(int k)
    {
        static const int p[kLocks] = {kTune, kDecay, kSend1, kSend2, kSend3, kLength, kRatchet, kRamp, kProb, kCond, kCutoff, kReso, kPan, kStart, kAttack, kLevel,
                                       kFType, kFEnv, kFDecay, kDrive, kBits, kRate, kEnd, kReverse, kMicro, kStretch};
        return p[k];
    }
    enum { lTune, lDecay, lSend1, lSend2, lSend3, lLength, lRatchet, lRamp, lProb, lCond, lCutoff, lReso, lPan, lStart, lAttack, lLevel, lFType, lFEnv, lFDecay, lDrive, lBits, lRate, lEnd, lReverse, lMicro, lStretch };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Steg";
        i.vendor = "yourmind music";
        i.uniqueId = MPC_FOURCC('M', 'g', 'I', 'l');   // == "uid" in plugin.json
        i.version = 1320;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        return i;
    }

    Steg() : mpc::Plugin(makeInfo()), steps_(new Step[(size_t)kTracks * kBarMax * kSteps])
    {
        using namespace mpc;
        auto numbered = [this](const char* id, const char* name, int n, auto make) {
            for (int i = 1; i <= n; ++i) addParam(hidden(make((id + std::to_string(i)).c_str(), (std::string(name) + " " + std::to_string(i)).c_str())));
        };
        auto button = [](const char* id, const char* name) { return boolParam(id, name, false); };
        auto text = [](const char* id, const char* name) { return intParam(id, name, 0, 999, 0); };

        Covers::get().frame("");   // puts the pictures of the expansions back after an update, before the MPC reads them
        // A new Steg is always the same: factory layout, no sounds, no steps. What the user changes belongs to the project.
        // The MPC asks for the names now, before the project is there, and again when the project has another layout; see newNames().
        int layout[kSlots];
        factoryLayout(layout);
        std::copy(layout, layout + kSlots, named_);
        std::copy(named_, named_ + kSlots, asked_);
        for (int i = 0; i < kSlots; ++i) told_[i] = named_[i];
        auto slot = [this](int n) {   // Q-Link n
            const std::string number = std::to_string(n), name = named_[n - 1] == 0 ? "Q-Link " + number : targetName(named_[n - 1]);
            addParam(floatParam(("qlink" + number).c_str(), name.c_str(), 0.0f, 1.0f, 0.0f));
        };

        addParam(floatParam("volume", "Master", 0.0f, 100.0f, 80.0f, "", 0));   // parameter 0: the host nudges it on load
        slot(2);
        slot(4);
        slot(5);
        numbered("step", "Step", kSteps, button);
        std::vector<std::string> pos{"-"}, num;
        for (int s = 1; s <= kSteps; ++s) { pos.push_back(std::to_string(s)); num.push_back("T" + std::to_string(s)); }
        addParam(hidden(choiceParam("playhead", "Playhead", pos, 0)));
        addParam(hidden(text("info", "Info")));
        addParam(hidden(button("learn", "Learn Pads")));
        addParam(hidden(choiceParam("lights", "Pad Lights", {"Off", "MPCe", "Standard"}, 1)));
        addParam(hidden(text("lightinfo", "Light Info")));

        slot(15);
        slot(1);
        addParam(hidden(choiceParam("track", "Track", num, 0)));
        for (int i : {6, 7, 8}) slot(i);
        std::vector<std::string> len{"RING OUT", "1/8 STEP", "1/4 STEP", "1/2 STEP", "3/4 STEP", "1 STEP"}, cond{"ALWAYS", "1ST TIME", "NOT 1ST"};
        for (int n = 2; n <= kSteps; ++n) len.push_back(std::to_string(n) + " STEPS");
        for (int b = 2; b <= 8; ++b) for (int a = 1; a <= b; ++a) cond.push_back(std::to_string(a) + ":" + std::to_string(b));
        slot(9);
        slot(10);
        slot(11);
        addParam(intParam("prob", "Probability", 0, 100, 100));
        addParam(choiceParam("cond", "Condition", cond, 0));
        addParam(logParam("cutoff", "Cutoff", 40.0f, 18000.0f, 18000.0f, "", 0));
        addParam(floatParam("reso", "Reso", 0.0f, 100.0f, 0.0f, "", 0));
        slot(16);
        slot(12);
        addParam(hidden(intParam("steps", "Track Steps", 1, kLenMax, kSteps)));
        addParam(hidden(button("copy", "Copy")));
        addParam(hidden(button("paste", "Paste")));
        addParam(hidden(button("clear", "Clear")));
        addParam(hidden(button("follow", "Follow")));
        addParam(hidden(button("groupdown", "Bars Down")));
        addParam(hidden(button("groupup", "Bars Up")));
        addParam(hidden(button("trackdown", "Track Down")));
        addParam(hidden(button("trackup", "Track Up")));
        numbered("bartap", "Bar Tap", kGroup, button);
        numbered("bartext", "Bar Text", kGroup, text);
        numbered("barstate", "Bar State", kGroup, [](const char* id, const char* name) {
            return choiceParam(id, name, {"unused", "empty", "steps", "playing", "shown"}, 0); });
        addParam(hidden(text("tracktext", "Track Text")));
        addParam(hidden(text("barinfo", "Bar Info")));
        addParam(hidden(text("message", "Message")));
        numbered("name", "Name", kTracks, text);
        numbered("row", "Row", Browser::kRows, button);
        numbered("rowtext", "Row Text", Browser::kRows, text);
        addParam(hidden(button("up", "Folder Up")));
        addParam(hidden(button("pageup", "Page Up")));
        addParam(hidden(button("pagedown", "Page Down")));
        addParam(hidden(text("where", "Where")));
        addParam(hidden(text("pagetext", "Page Text")));
        addParam(hidden(button("sendtest", "Send Test")));   // until 1.0.8; it does nothing now, but the places of the parameters must stay
        addParam(hidden(text("sendinfo", "Send Info")));
        addParam(hidden(boolParam("ownlen", "Own Length", true)));   // the key ALL / TRACK: a new Steg starts with TRACK
        addParam(hidden(button("lenmode", "Set Length")));
        addParam(hidden(button("double", "Double")));
        addParam(hidden(text("lentext", "Length Text")));
        addParam(hidden(choiceParam("restart", "Restart", {"OFF", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS", "32 BARS"}, 0)));
        numbered("lenof", "Length Of", kTracks, text);
        numbered("used", "Used", kTracks, [](const char* id, const char* name) { return choiceParam(id, name, {"no", "yes"}, 0); });
        addParam(hidden(button("load", "Load")));
        addParam(hidden(floatParam("wheel", "Wheel", 0.0f, 1.0f, 0.5f)));
        addParam(hidden(choiceParam("cursor", "Cursor", {"none", "R1", "R2", "R3", "R4", "R5", "R6", "R7", "R8"}, 0)));
        slot(3);
        addParam(hidden(floatParam("trackwheel", "Track Wheel", 0.0f, 1.0f, 0.5f)));
        numbered("tracktap", "Track Tap", kTracks, button);
        numbered("rowkind", "Row Kind", Browser::kRows, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "folder", "kit", "sample", "keys"}, 0); });
        addParam(hidden(button("clearall", "Clear All")));
        addParam(hidden(intParam("sure", "Sure", 0, kSures - 1, 0)));   // which key asks
        addParam(hidden(choiceParam("midiout", "MIDI Out", {"OFF", "16 CH", "CH 10"}, 0)));
        addParam(hidden(text("midiinfo", "MIDI Info")));
        addParam(hidden(button("midionly", "MIDI Only")));
        addParam(hidden(button("fullvel", "Full Velocity")));
        auto mix = [](const char* id, const char* name) { return choiceParam(id, name, {"on", "mute", "solo"}, 0); };
        addParam(hidden(button("mixpress", "Mute Press")));
        addParam(hidden(button("mute", "Mute")));
        addParam(hidden(button("solo", "Solo")));
        addParam(hidden(mix("mix", "Mix")));
        numbered("mixof", "Mix Of", kTracks, mix);
        numbered("grouptap", "Group Tap", kGroups, button);
        numbered("groupkey", "Group Key", kGroups, [](const char* id, const char* name) { return choiceParam(id, name, {"empty", "used", "shown"}, 0); });
        numbered("drumtap", "Drum Tap", kTracks, button);
        numbered("drumstate", "Drum State", kTracks, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "other", "in"}, 0); });
        numbered("drumtext", "Drum Text", kTracks, text);
        addParam(hidden(button("unlock", "Clear Locks")));
        addParam(hidden(button("stepcopy", "Step Copy")));
        addParam(choiceParam("ftype", "Filter Type", {"LOW PASS", "BAND PASS", "HIGH PASS"}, 0));   // in the order of SVF::Mode
        addParam(floatParam("fenv", "Filter Env", -100.0f, 100.0f, 0.0f, "", 0));
        addParam(logParam("fdecay", "Env Decay", 10.0f, 4000.0f, 300.0f, "", 0));
        addParam(floatParam("drive", "Drive", 0.0f, 100.0f, 0.0f, "", 0));
        addParam(intParam("bits", "Bits", 1, 16, 16));
        addParam(logParam("rate", "Sample Rate", 500.0f, 48000.0f, 48000.0f, "", 0));
        addParam(floatParam("end", "End", 0.0f, 100.0f, 100.0f, "", 0));
        addParam(choiceParam("reverse", "Reverse", {"OFF", "ON"}, 0));
        addParam(hidden(button("newpattern", "Create Pattern")));
        addParam(hidden(button("songon", "Song")));
        addParam(hidden(text("songtext", "Song Text")));
        addParam(hidden(floatParam("patwheel", "Pattern Wheel", 0.0f, 1.0f, 0.5f)));
        addParam(hidden(floatParam("partwheel", "Part Wheel", 0.0f, 1.0f, 0.5f)));
        numbered("patrow", "Pattern Row", kSongRows, button);
        numbered("pattext", "Pattern Text", kSongRows, text);
        numbered("patinfo", "Pattern Info", kSongRows, text);
        numbered("patstate", "Pattern State", kSongRows, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "there", "chosen"}, 0); });
        numbered("partrow", "Part Row", kSongRows, button);
        numbered("parttext", "Part Text", kSongRows, text);
        numbered("partinfo", "Part Info", kSongRows, text);
        numbered("partstate", "Part State", kSongRows, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "there", "chosen", "playing", "both"}, 0); });
        numbered("mutetap", "Mute Tap", kTracks, button);
        numbered("mutestate", "Mute State", kTracks, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "on", "muted", "solo", "silent", "on 0", "on 1", "on 2", "on 3", "on 4", "solo 0", "solo 1", "solo 2", "solo 3", "solo 4"}, 0); });   // 0 to 4: how bright, see showHits()
        addParam(hidden(button("patadd", "Add To Song")));
        addParam(hidden(button("patedit", "Edit Pattern")));
        addParam(hidden(button("patupdate", "Update Pattern")));
        addParam(hidden(button("patdelete", "Delete Pattern")));
        addParam(hidden(choiceParam("ask", "Ask", {"nothing", "edit", "update", "delete", "standard", "factory"}, 0)));
        addParam(intParam("partbars", "Part Bars", 1, kBarMax, 1));
        for (const char* n : {"Bars Less", "Bars More", "Part Up", "Part Down", "Part Remove", "Patterns Back", "Patterns On", "Parts Back", "Parts On"})
        {
            std::string id;
            for (const char* c = n; *c; ++c) if (*c != ' ') id += (char)std::tolower(*c);
            addParam(hidden(button(id.c_str(), n)));
        }
        addParam(intParam("bar", "Bar", 1, kBarMax, 1));
        addParam(floatParam("tune", "Tune", -24.0f, 24.0f, 0.0f, "", 1));
        addParam(logParam("attack", "Attack", 1.0f, 2000.0f, 1.0f, "", 0));
        addParam(logParam("decay", "Decay", 40.0f, 8000.0f, 8000.0f, "", 0));
        addParam(intParam("vel", "Velocity", 1, 127, 100));
        for (const char* n : {"1", "2", "3"}) addParam(floatParam((std::string("send") + n).c_str(), (std::string("Send ") + n).c_str(), 0.0f, 100.0f, 0.0f, "", 0));
        addParam(choiceParam("length", "Length", len, 0));
        addParam(intParam("ratchet", "Ratchets", 1, 16, 1));
        addParam(floatParam("ramp", "Ramp", -100.0f, 100.0f, 0.0f, "", 0));
        addParam(floatParam("start", "Start", 0.0f, 100.0f, 0.0f, "", 0));
        slot(13); slot(14);
        addParam(floatParam("level", "Volume", 0.0f, 100.0f, 80.0f, "", 0));
        addParam(floatParam("pan", "Pan", -50.0f, 50.0f, 0.0f, "", 0));
        for (int i = kPlaces + 1; i <= kSlots; ++i) slot(i);
        numbered("qname", "Q-Name", kSlots, text);
        numbered("qtext", "Q-Text", kSlots, text);
        addParam(hidden(choiceParam("laylayer", "Layout Layer", {"1 - 16", "17 - 32"}, 0)));
        numbered("place", "Place", kPlaces, button);
        numbered("placestate", "Place State", kPlaces, [](const char* id, const char* name) { return choiceParam(id, name, {"there", "chosen"}, 0); });
        numbered("placetext", "Place Text", kPlaces, text);
        numbered("pick", "Pick", kFirstTargets, button);
        numbered("pickstate", "Pick State", kFirstTargets, [](const char* id, const char* name) { return choiceParam(id, name, {"unused", "used", "chosen"}, 0); });
        addParam(hidden(button("laysave", "Save Standard")));
        addParam(hidden(button("layload", "Load Standard")));
        addParam(hidden(button("layfactory", "Factory Layout")));
        addParam(hidden(text("laytext", "Layout Text")));
        addParam(floatParam("micro", "Micro Timing", -50.0f, 50.0f, 0.0f, "", 0));
        const std::vector<std::string> waves{"SINE", "TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE", "RANDOM", "EXP FALL", "EXP RISE"};
        numbered("lfotap", "LFO Tap", kLfos, button);
        numbered("lfokey", "LFO Key", kLfos, [](const char* id, const char* name) { return choiceParam(id, name, {"idle", "used", "chosen"}, 0); });
        numbered("lfowave", "LFO Wave", kLfos, [&](const char* id, const char* name) { return choiceParam(id, name, waves, 0); });
        numbered("lfotext", "LFO Text", kLfos, text);
        addParam(hidden(text("lfotitle", "LFO Title")));
        addParam(choiceParam("lfoshape", "Shape", waves, 0));
        addParam(choiceParam("lfospeed", "Speed", {"1/32", "1/16", "1/8 T", "1/8", "1/4 T", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS"}, 7));
        addParam(choiceParam("lforestart", "Begins", {"WITH PLAY", "EACH BAR", "EACH HIT", "HIT, ONCE"}, 0));
        addParam(intParam("lfophase", "Phase", 0, 359, 0));
        std::vector<std::string> goals, drums{"ALL TRACKS"};
        for (int i = 0; i < kGoals; ++i) goals.push_back(goalName(i));
        for (int i = 1; i <= kTracks; ++i) drums.push_back("TRACK " + std::to_string(i));
        for (int i = 1; i <= kLfos; ++i) drums.push_back("LFO " + std::to_string(i));
        addParam(intParam("modlfo", "LFO", 1, kLfos, 1));
        addParam(choiceParam("modtrack", "Track / LFO", drums, 0));
        addParam(choiceParam("modgoal", "Parameter", goals, 0));
        addParam(floatParam("moddepth", "Depth", -100.0f, 100.0f, 0.0f, "", 0));
        addParam(hidden(floatParam("modwheel", "Mod Wheel", 0.0f, 1.0f, 0.5f)));
        numbered("modrow", "Mod Row", kModRows, button);
        numbered("modfrom", "Mod From", kModRows, text);
        numbered("modto", "Mod To", kModRows, text);
        numbered("modby", "Mod By", kModRows, text);
        numbered("modstate", "Mod State", kModRows, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "there", "chosen"}, 0); });
        addParam(hidden(button("modadd", "Mod Add")));
        addParam(hidden(button("modremove", "Mod Remove")));
        addParam(hidden(button("modprev", "Mod Prev")));
        addParam(hidden(button("modnext", "Mod Next")));
        numbered("partloop", "Part Loop", kSongRows, button);
        numbered("partloopstate", "Part Loop State", kSongRows, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "off", "on"}, 0); });
        addParam(hidden(intParam("beat", "Beat", 0, kBeatFrames - 1, 0)));
        addParam(choiceParam("drumspeed", "Track Speed", {"1/8 x", "1/4 x", "1/2 x", "3/4 x", "1 x", "3/2 x", "2 x", "4 x"}, kNormal));
        addParam(intParam("swing", "Swing", kNoSwing, 75, kNoSwing));
        addParam(hidden(text("speedtext", "Speed Text")));
        addParam(hidden(text("swingtext", "Swing Text")));
        addParam(hidden(button("slower", "Slower")));
        addParam(hidden(button("faster", "Faster")));
        addParam(hidden(button("swingless", "Swing Less")));
        addParam(hidden(button("swingmore", "Swing More")));
        addParam(intParam("partswing", "Part Swing", kNoSwing - 1, 75, kNoSwing - 1));   // the lowest value: each drum has its own
        addParam(hidden(button("partswingless", "Part Swing Less")));
        addParam(hidden(button("partswingmore", "Part Swing More")));
        addParam(hidden(text("noteinfo", "Note Info")));
        for (const char* n : {"29", "30"}) addParam(hidden(button((std::string("pick") + n).c_str(), (std::string("Pick ") + n).c_str())));
        for (const char* n : {"29", "30"}) addParam(hidden(choiceParam((std::string("pickstate") + n).c_str(), (std::string("Pick State ") + n).c_str(), {"unused", "used", "chosen"}, 0)));
        addParam(hidden(boolParam("classicpads", "Classic Pads", false)));
        addParam(hidden(choiceParam("songlight", "Song Light", {"off", "dim", "on"}, 0)));
        addParam(floatParam("modoffset", "Offset", -100.0f, 100.0f, 0.0f, "", 0));
        addParam(choiceParam("countin", "Count-In", {"OFF", "AUTO", "1 BAR", "2 BARS"}, 2));
        addParam(choiceParam("stretch", "Stretch", std::vector<std::string>(stretch::names(), stretch::names() + stretch::kChoices), 0));
        addParam(hidden(button("pick31", "Pick 31")));
        addParam(hidden(choiceParam("pickstate31", "Pick State 31", {"unused", "used", "chosen"}, 0)));
        addParam(boolParam("padsound", "Pad Sound", true));
        addParam(hidden(button("rec", "Record")));
        addParam(hidden(button("recplay", "Record Play")));
        addParam(hidden(button("recundo", "Record Undo")));
        addParam(choiceParam("recinput", "Input", {"STEREO", "LEFT", "RIGHT", "MONO"}, 0));
        addParam(choiceParam("recbegin", "Starts", {"AT ONCE", "BY SOUND", "WITH BAR"}, 1));
        addParam(hidden(choiceParam("recstate", "Record State", {"ready", "waiting", "recording", "ending", "saving"}, 0)));
        addParam(hidden(boolParam("recplays", "Record Plays", false)));
        addParam(hidden(choiceParam("recundostate", "Record Undo State", {"none", "undo", "redo"}, 0)));
        addParam(hidden(intParam("recleft", "Meter Left", 0, kMeter, 0)));
        addParam(hidden(intParam("recright", "Meter Right", 0, kMeter, 0)));
        addParam(hidden(text("rectext", "Record Text")));
        numbered("column", "Column", kColumns, [](const char* id, const char* name) { return intParam(id, name, 0, 47, 0); });
        addParam(hidden(button("recmonitor", "Record Monitor")));
        addParam(hidden(boolParam("recmonitorstate", "Monitor State", false)));
        addParam(floatParam("recgain", "Gain", -36.0f, 36.0f, 0.0f, "", 0));
        numbered("namekey", "Name Key", kNameKeys, button);
        addParam(hidden(button("namespace", "Name Space")));
        addParam(hidden(button("namedelete", "Name Delete")));
        addParam(hidden(button("nameclear", "Name Clear")));
        addParam(hidden(button("nameold", "Name Old")));
        addParam(hidden(text("nametext", "Name Text")));
        addParam(hidden(text("patnametext", "Pattern Name Text")));
        addParam(hidden(button("allexpansions", "All Expansions")));
        addParam(hidden(button("drives", "Drives")));
        addParam(hidden(choiceParam("listkind", "List Kind", {"expansions", "drives"}, 0)));
        numbered("cover", "Cover", Browser::kRows, [](const char* id, const char* name) { return intParam(id, name, 0, Covers::kFrames - 1, 0); });
        // BEATS and GROOVE
        auto wheel = [](const char* id, const char* name) { return floatParam(id, name, 0.0f, 1.0f, 0.5f); };
        auto rowState = [](const char* id, const char* name) { return choiceParam(id, name, {"none", "there", "chosen", "playing"}, 0); };
        addParam(hidden(wheel("btstylewheel", "Style Wheel")));
        addParam(hidden(wheel("btwheel", "Beat Wheel")));
        numbered("btstylerow", "Style Row", kBtRows, button);
        numbered("btrow", "Beat Row", kBtRows, button);
        numbered("btstylestate", "Style State", kBtRows, rowState);
        numbered("btstate", "Beat State", kBtRows, rowState);
        numbered("btstyletext", "Style Text", kBtRows, text);
        numbered("bttext", "Beat Text", kBtRows, text);
        numbered("btinfo", "Beat Info", kBtRows, text);
        numbered("grtext", "Groove Text", kGrRows, text);
        numbered("grinfo", "Groove Info", kGrRows, text);
        addParam(hidden(button("btstyleprev", "Styles Back")));
        addParam(hidden(button("btstylenext", "Styles On")));
        addParam(hidden(button("btprev", "Beats Back")));
        addParam(hidden(button("btnext", "Beats On")));
        addParam(hidden(button("btplay", "Beat Play")));
        addParam(hidden(boolParam("btplays", "Beat Plays", false)));
        addParam(hidden(button("btload", "Beat Load")));
        addParam(hidden(button("btnew", "Beat New Pattern")));
        addParam(hidden(button("btsave", "Beat Save")));
        addParam(hidden(button("btdelete", "Beat Delete")));
        addParam(hidden(choiceParam("btask", "Beat Ask", {"nothing", "load", "delete"}, 0)));
        addParam(hidden(text("btsays", "Beat Says")));
        addParam(hidden(text("btmissing", "Beat Missing")));
        addParam(hidden(text("btnametext", "Beat Name Text")));
        addParam(hidden(wheel("grwheel", "Groove Wheel")));
        numbered("grrow", "Groove Row", kGrRows, button);
        numbered("grstate", "Groove State", kGrRows, rowState);
        addParam(hidden(button("grprev", "Grooves Back")));
        addParam(hidden(button("grnext", "Grooves On")));
        addParam(hidden(button("grsave", "Groove Save")));
        addParam(hidden(button("grdelete", "Groove Delete")));
        addParam(hidden(choiceParam("grask", "Groove Ask", {"nothing", "delete"}, 0)));
        addParam(hidden(text("grsays", "Groove Says")));
        addParam(hidden(text("grnametext", "Groove Name Text")));
        addParam(hidden(button("grpress", "Groove Press")));
        numbered("grname", "Groove Drum Name", kTracks, text);
        addParam(intParam("gramount", "Amount", 0, 100, 100));
        for (int i = 1; i <= kTracks; ++i) addParam(intParam(("grdepth" + std::to_string(i)).c_str(), ("Groove Depth " + std::to_string(i)).c_str(), 0, 100, 100));
        for (int i = 1; i <= kSteps; ++i) addParam(intParam(("grvel" + std::to_string(i)).c_str(), ("Groove Vel " + std::to_string(i)).c_str(), -100, 100, 0));
        for (int i = 1; i <= kSteps; ++i) addParam(intParam(("grtime" + std::to_string(i)).c_str(), ("Groove Time " + std::to_string(i)).c_str(), -50, 50, 0));
        addParam(hidden(button("reset", "Reset")));
        for (auto [id, name] : {std::pair("undo", "Undo"), {"redo", "Redo"}, {"undostate", "Undo State"}, {"redostate", "Redo State"}}) addParam(hidden(button(id, name)));
        // MIXER. At first nothing in it changes the sound: no drum goes into PUNCH, the compressor and the limiter are off.
        auto each = [this](const char* id, const char* name, auto make) { for (int i = 1; i <= kTracks; ++i) addParam(make((id + std::to_string(i)).c_str(), (std::string(name) + " " + std::to_string(i)).c_str())); };
        each("mxvol", "Mix Volume", [](const char* id, const char* name) { return floatParam(id, name, kMxOff, 6.0f, 0.0f, "", 1); });
        each("mxsend", "Punch Level", [](const char* id, const char* name) { return floatParam(id, name, 0.0f, 100.0f, 0.0f, "", 0); });
        each("mxcomp", "Mix Comp", [](const char* id, const char* name) { return boolParam(id, name, true); });
        numbered("mxmute", "Mix Mute", kTracks, button);
        numbered("mxmeter", "Mix Meter", kTracks, [](const char* id, const char* name) { return intParam(id, name, 0, kMxBars, 0); });
        numbered("mxname", "Mix Name", kTracks, text);
        for (auto [id, name, low, def] : {std::tuple("puattack", "Punch Attack", -100.0f, 30.0f), {"pusustain", "Punch Sustain", -100.0f, 0.0f}, {"puboom", "Punch Boom", 0.0f, 25.0f}}) addParam(floatParam(id, name, low, 100.0f, def, "%", 0));
        addParam(floatParam("putune", "Punch Boom Tune", 35.0f, 110.0f, 55.0f, "Hz", 0));
        for (auto [id, name, low, def] : {std::tuple("pushack", "Punch Shack", 0.0f, 20.0f), {"pushift", "Punch Shift", -100.0f, 0.0f}, {"puspace", "Punch Space", 0.0f, 10.0f}, {"pusize", "Punch Room Size", 0.0f, 30.0f},
                                          {"pusqueeze", "Punch Compress", 0.0f, 40.0f}, {"pudirt", "Punch Saturate", 0.0f, 20.0f}, {"pumore", "Punch More", 0.0f, 20.0f}}) addParam(floatParam(id, name, low, 100.0f, def, "%", 0));
        addParam(floatParam("pulevel", "Punch Level", -18.0f, 12.0f, 0.0f, "dB", 1));
        addParam(boolParam("coon", "Comp", false));
        addParam(floatParam("cothreshold", "Comp Threshold", -48.0f, 0.0f, -18.0f, "dB", 1));
        addParam(floatParam("coratio", "Comp Ratio", 1.0f, 20.0f, 4.0f, "", 1));
        addParam(floatParam("coattack", "Comp Attack", 0.1f, 100.0f, 10.0f, "ms", 1));
        addParam(floatParam("corelease", "Comp Release", 20.0f, 1000.0f, 120.0f, "ms", 0));
        addParam(floatParam("comakeup", "Comp Make-up", 0.0f, 24.0f, 0.0f, "dB", 1));
        addParam(floatParam("comix", "Comp Mix", 0.0f, 100.0f, 100.0f, "%", 0));
        std::vector<std::string> keys{"MIX"};
        for (int t = 1; t <= kTracks; ++t) keys.push_back("TRACK " + std::to_string(t));
        addParam(choiceParam("coside", "Comp Sidechain", keys, 0));
        addParam(intParam("cohz", "Comp Frequency", 0, kMxTones, 0));
        addParam(hidden(intParam("cometer", "Comp Meter", 0, kMxBars, 0)));
        addParam(boolParam("lion", "Limiter", false));
        addParam(floatParam("ligain", "Limiter Gain", 0.0f, 18.0f, 0.0f, "dB", 1));
        addParam(floatParam("liceiling", "Limiter Ceiling", -12.0f, 0.0f, -0.3f, "dB", 1));
        addParam(hidden(intParam("limeter", "Limiter Meter", 0, kMxBars, 0)));
        addParam(hidden(text("mxtext", "Mixer Text")));
        static_assert(kMxSolo1 - kBarDots1 == kShownBars * kTracks * 2, "Bar Dots");
        for (int i = 1; i <= kMxSolo1 - kBarDots1; ++i) addParam(hidden(intParam(("bardots" + std::to_string(i)).c_str(), ("Bar Dots " + std::to_string(i)).c_str(), 0, 255, 0)));
        numbered("mxsolo", "Mix Solo", kTracks, button);
        const std::vector<std::string> grids{"OFF", "1/4", "1/8", "1/16", "1/32", "1/8 T", "1/16 T"};   // see gridTicks()
        addParam(hidden(boolParam("live", "Live", false)));
        addParam(hidden(boolParam("liveclick", "Live Metronome", true)));
        addParam(choiceParam("livegrid", "Quantize", grids, 3));
        addParam(choiceParam("liverepeat", "Note Repeat", grids, 0));
        addParam(floatParam("liveloud", "Metronome", 0.0f, 100.0f, 50.0f, "", 0));
        addParam(hidden(choiceParam("livelight", "Live Light", {"off", "dim", "on"}, 0)));
        addParam(hidden(button("liveclear", "Clear Track")));
        addParam(hidden(text("here", "Groove On Tracks")));
        addParam(hidden(floatParam("lenwheel", "Length Wheel", 0.0f, 1.0f, 0.5f)));
        addParam(hidden(intParam("lennum", "Length Number", 1, kLenMax, kSteps)));   // as it is typed
        addParam(hidden(choiceParam("clearlook", "Clear Look", {"all", "track", "sure"}, 0)));
        addParam(hidden(boolParam("keypad", "Length Keys", false)));   // the keys of the bars are numbers now
        addParam(hidden(button("key0", "Key 0")));
        addParam(hidden(button("keydel", "Key Delete")));
        // AUTO
        for (auto [id, name] : {std::pair("austep", "Auto Step"), {"audraw", "Auto Draw"}}) for (int i = 1; i <= kSteps; ++i) addParam(floatParam((id + std::to_string(i)).c_str(), (std::string(name) + " " + std::to_string(i)).c_str(), 0.0f, 1.0f, 0.0f));
        for (auto [id, name] : {std::pair("autext", "Auto Text"), {"autitle", "Auto Title"}, {"aucount", "Auto Count"}, {"auvalue", "Auto Value"}, {"auwhere", "Auto Where"}}) addParam(hidden(text(id, name)));
        addParam(hidden(wheel("auwheel", "Auto Wheel")));
        numbered("aurow", "Auto Row", kAuRows, button);
        numbered("autap", "Auto Switch", kAuRows, button);
        numbered("austate", "Auto Row State", kAuRows, rowState);
        numbered("auon", "Auto Row On", kAuRows, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "off", "on"}, 0); });
        numbered("auname", "Auto Row Name", kAuRows, text);
        numbered("auwho", "Auto Row Who", kAuRows, text);
        static_assert(kAuCol1 - kAuMini1 == kAuRows * kAuMini && kAuBits * 8 == kAuCols, "Auto");
        numbered("aumini", "Auto Mini", kAuRows * kAuMini, [](const char* id, const char* name) { return intParam(id, name, 0, 16, 0); });
        numbered("aucol", "Auto Column", kAuCols, [](const char* id, const char* name) { return intParam(id, name, 0, kAuHeights - 1, 0); });
        numbered("aulock", "Auto Lock", kAuBits, [](const char* id, const char* name) { return intParam(id, name, 0, 255, 0); });
        numbered("auband", "Auto Band", kAuBits, [](const char* id, const char* name) { return intParam(id, name, 0, 255, 0); });
        numbered("auplay", "Auto Play", kAuBlocks, [](const char* id, const char* name) { return intParam(id, name, 0, 32, 0); });
        numbered("auwash", "Auto Wash", kAuBlocks, [](const char* id, const char* name) { return intParam(id, name, 0, 32, 0); });
        numbered("autick", "Auto Tick", kAuTicks, text);
        addParam(hidden(choiceParam("auscope", "Auto Scope", {"PATTERN", "SONG"}, 0)));
        addParam(hidden(button("auprev", "Auto Bar Back")));
        addParam(hidden(button("aunext", "Auto Bar On")));
        addParam(hidden(button("auzoom", "Auto Zoom")));
        addParam(hidden(button("aurec", "Auto Record")));
        addParam(hidden(choiceParam("aureclook", "Auto Record State", {"ready", "waits", "runs"}, 0)));
        addParam(hidden(boolParam("aucountin", "Auto Count-In", true)));
        addParam(hidden(boolParam("aupass", "Auto One Pass", true)));
        for (auto [id, name] : {std::pair("ausmooth", "Auto Smooth"), {"aucopy", "Auto Copy"}, {"aupaste", "Auto Paste"}, {"aulearn", "Auto Learn"}, {"auclear", "Auto Clear"}, {"auremove", "Auto Remove"}}) addParam(hidden(button(id, name)));
        addParam(hidden(intParam("aubig", "Auto Counts", 0, 5, 0)));
        numbered("aucat", "Auto Kind", kAuCats, button);
        numbered("aucatstate", "Auto Kind State", kAuCats, [](const char* id, const char* name) { return choiceParam(id, name, {"other", "chosen"}, 0); });
        numbered("aupick", "Auto Pick", kAuPicks, button);
        numbered("aupickstate", "Auto Pick State", kAuPicks, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "free", "used", "chosen"}, 0); });
        numbered("aupicktext", "Auto Pick Text", kAuPicks, text);
        addParam(hidden(text("auaddtext", "Auto Add Text")));
        addParam(hidden(button("reccrop", "Record Crop")));
        addParam(hidden(button("recnorm", "Record Normalize")));
        addParam(boolParam("recauto", "Auto Level", false));
        addParam(floatParam("fadein", "Fade In", 0.0f, 100.0f, 0.0f, "", 1)); addParam(floatParam("fadeout", "Fade Out", 0.0f, 100.0f, 0.0f, "", 1));   // of the shown drum
        addParam(hidden(choiceParam("auadd", "Auto Add", {"CURVES", "ADD"}, 0)));                    // AUTO shows its part ADD
        addParam(floatParam("mxall", "Punch All", -100.0f, 100.0f, 0.0f, "", 0));             // moves the 16 levels together
        numbered("mxpunch", "Punch Shown", kTracks, [](const char* id, const char* name) { return intParam(id, name, 0, 100, 0); });   // the levels as they are now
        numbered("autrack", "Auto Track", kTracks, button);                                   // ADD: for which tracks
        numbered("autrackstate", "Auto Track State", kTracks, [](const char* id, const char* name) { return choiceParam(id, name, {"other", "chosen"}, 0); });
        addParam(hidden(button("auall", "Auto All")));
        addParam(hidden(choiceParam("auallstate", "Auto All State", {"off", "on"}, 0)));
        addParam(hidden(button("auseveral", "Auto Several")));
        addParam(hidden(choiceParam("auseveralstate", "Auto Several State", {"off", "on"}, 0)));
        addParam(hidden(choiceParam("nameopen", "Name Open", {"off", "on"}, 0)));   // the keyboard lies over SONG, BEATS, GROOVE or RECORD
        addParam(hidden(choiceParam("grturn", "Groove Turn", {"DEPTH", "VELOCITY", "TIMING"}, 0)));   // what the 16 Q-Links turn on GROOVE
        for (int i = 1; i <= kSteps; ++i) addParam(floatParam(("grknob" + std::to_string(i)).c_str(), ("Groove " + std::to_string(i)).c_str(), 0.0f, 1.0f, 1.0f));
        addParam(hidden(choiceParam("layopen", "Layout Open", {"off", "on"}, 0)));   // LAYOUT lies over the two pages Q-LINKS, each with its own text
        addParam(hidden(text("laytext2", "Layout Text 2")));
        addParam(hidden(boolParam("livecountin", "Live Count-In", true)));
        addParam(hidden(choiceParam("livecount", "Live Count", {"-", "1", "2", "3", "4"}, 0)));   // what the key LIVE shows while it counts
        numbered("listtap", "List Tap", kTracks, button);   // the drum list on TRACKS: there, a double tap opens the keyboard
        addParam(hidden(choiceParam("trnameopen", "Track Name Open", {"off", "on"}, 0)));
        addParam(hidden(text("trnametext", "Track Name Text")));
        addParam(hidden(wheel("grstylewheel", "Groove Style Wheel")));
        numbered("grstylerow", "Groove Style Row", kGrRows, button);
        numbered("grstylestate", "Groove Style State", kGrRows, rowState);
        addParam(hidden(button("grstyleprev", "Groove Styles Back")));
        addParam(hidden(button("grstylenext", "Groove Styles On")));
        addParam(hidden(button("grnew", "Groove New")));
        addParam(hidden(choiceParam("grsavenew", "Groove Save New", {"own", "new"}, 1)));   // SAVE writes over your own groove, or makes a new one
        numbered("barover", "Bar Over", kShownBars, [](const char* id, const char* name) { return choiceParam(id, name, {"none", "plays", "loop", "loop plays", "wide loop", "wide loop plays"}, 0); });   // over the key of a bar: a frame if the shown bar plays, arrows around the number if it loops (wide: three digits)
        addParam(hidden(choiceParam("loopon", "Loop On", {"off", "on"}, 0)));   // some bars loop
        addParam(hidden(boolParam("livepads", "Live Pads", false)));   // LIVE: all pads play the chosen drum, or each pad its own
        numbered("sendtext", "Send Text", SendBus::kSends + 1, text);   // SETUP: each send, and how many Stegs there are
        addParam(hidden(choiceParam("accent", "Accent", {"PINK", "ORANGE", "BLUE", "GREY"}, 0)));
        numbered("accenttap", "Accent Tap", kAccents, button);
        addParam(hidden(boolParam("tracksound", "Track Sound", true)));   // a track that is chosen plays once
        addParam(hidden(boolParam("mixpads", "Mix Pads", false)));        // MIX/FX: the pads are steps, or mute their tracks
        addParam(hidden(text("livetext", "Live Text")));
        std::fill(autoIndex_, autoIndex_ + kNumParams, (int8_t)-1);
        for (int g = 0; g < automation::kGlobals; ++g) autoIndex_[autoGlobals()[g]] = (int8_t)g;
        for (auto& l : lane_a_[0]) l.make(kLenMax * automation::kDots);
        for (auto& l : lane_a_[1]) l.make(kAutoSong * automation::kDots);
        for (int i = 0; i < kLfos; ++i) lfo_[i] = firstLfo(i);

        for (int i = 0; i < kSlots; ++i) slot_[i] = layout[i];

        for (std::atomic<int>& n : noteMap_) n.store(-1);
        for (int t = 0; t < kTracks; ++t)
        {
            for (int k = 0; k < kLocks; ++k) base_[t][k] = getNormalised(lockParam(k));
            baseVel_[t] = 100; len_[t] = 0; mix_[t] = 0; choke_[t] = 0; speed_[t] = kNormal; swing_[t] = kNoSwing;
        }
        for (int k = 0; k <= kLocks; ++k) shown_[k] = getNormalised(knob(k));
        bus_.join();
        saveExtraState(asNew_);
    }

    // As the SDK's dispatcher, but with names that can change.
    static VstIntPtr dispatch(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
    {
        if (opcode == effGetParamName && e->object && ptr)
            if (const int i = slotOf((int)index); i >= 0)
            {
                std::snprintf(static_cast<char*>(ptr), 32, "%s", static_cast<Steg*>(static_cast<mpc::Plugin*>(e->object))->slotName(i).c_str());
                return 0;
            }
        return mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
    }

    ~Steg() override
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
        if (loader_.joinable()) loader_.join();
        if (stretcher_.joinable()) stretcher_.join();
        if (Order* o = order_.load()) delete o->copy.sound;   // made, but never taken
        for (Copy& c : copy_) delete c.sound;
        for (Sound* s : old_) delete s;
        for (int t = 0; t < kTracks; ++t) { delete sound_[t]; delete pending_[t].load(); delete trial_[t]; delete pendingTrial_[t].load(); }
        delete preview_; delete pendingPreview_.load();
        for (auto& p : pat_) delete p.load();
        delete beat_.load(); delete beatGiven_;
        for (auto& o : oldPatterns_) delete o.first;
        emptyBin();
        delete take_.load();
    }

    void prepare(double sr, int) override
    {
        sr_ = sr > 0 ? sr : 44100.0;
        for (Voice& v : voices_) { v.active = false; v.fl.setSampleRate(sr_); v.fr.setSampleRate(sr_); }
        prepareMixer();
        if (!worker_.joinable())
        {
            worker_ = std::thread([this] { workerLoop(); });
            loader_ = std::thread([this] { loaderLoop(); });
            stretcher_ = std::thread([this] { stretchLoop(); });
        }
    }

    void reset() override
    {
        if (live_) stopAt_ = clock_;   // see readLive()
        if (autoRec_ != 0) autoStop_ = clock_;
        if (!applyState() && held_.load() != 0) { held_ = 0; showView(); }
        for (int k = 0; k <= kLocks; ++k) shown_[k] = getNormalised(knob(k));
        forgetTold();
        for (int i = 0; i < kSlots; ++i) { slotSeen_[i] = slotHost_[i] = getNormalised(slotAt(i)); slotAt_[i] = -1000000; }
        for (int s = 0; s < kSteps; ++s) wasOn_[s] = getBool(kStep1 + s);
        for (Voice& v : voices_) v.active = false;
        if (recState_ != rSaving) recState_ = rReady;
        dropRolls();
        stopClock();
        recGain_ = std::pow(10.0f, get(kRecGain) * 0.05f);
        recFall_ = (float)std::exp(-1.0 / (0.25 * sr_));
        vol_ = get(kVolume) * 0.01f;
        for (int t = 0; t < kTracks; ++t) smooth_[t] = levelOf(t);
        for (int i = 0; i < 80; ++i) readMixer();   // no fading in
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        frame_ = 0;
        blockAt_ = MidiOut::now();
        applyState();
        takeSounds();
        readLayout();
        readSlots();
        readKnobs();
        readTiming();
        readFades();
        readPunch();
        readGroove(feel_);
        readScreenSteps();
        readButtons();
        readSelection();
        readMidiMode();
        readMix();
        readSong();
        readLfos();
        showSlots();
        for (int e = 0; e < ctx.numMidiEvents; ++e) handlePad(ctx.midi[e]);

        mpc::Transport t = ctx.transport;
        if (t.tempoValid && t.bpm > 0) bpm_.store((float)t.bpm, std::memory_order_relaxed);
        readLive(t.playing);
        clicks_ = 0;
        readAuto(t.playing);
        const bool alone = ownClock(t, n / ctx.sampleRate);   // a beat is tried out, or LIVE is on, while the MPC stands still
        int done = 0;
        bool plays = false;
        if (t.playing && t.ppqValid && t.bpm > 0 && (alone || !countingIn(t, n / ctx.sampleRate)))
        {
            plays = true;
            const double inc = t.bpm / 60.0 / ctx.sampleRate;
            const double p0 = t.ppqPos, p1 = p0 + n * inc;
            if (expected_ >= 0.0 && std::fabs(p0 - expected_) > 0.02) jumped_ = true;   // the MPC's sequence looped or was moved
            expected_ = p1;
            stepFrames_ = 0.25 / inc;
            if (const uint32_t a = audition_.exchange(0, std::memory_order_relaxed); a && running_) cue(a);
            running_ = true;
            if (run_ >= 0) liveNotes();
            // A 16th has 24 ticks, so that the steps of slower and faster drums and the points halfway between them fall on ticks.
            // The small tolerance catches a tick that rounding put just before the block.
            // Halfway to the next step it is the turn of those that play early (Micro Timing): they get up to half a step.
            for (long long h = (long long)std::ceil(p0 * 4.0 * kTicks - 2.4e-2); h / (4.0 * kTicks) < p1 - 1e-9; ++h)
            {
                if (h < 0) continue;
                const int tick = (int)(h % kTicks);
                if (tick % 3 != 0 && tick % 8 != 0) continue;   // no speed has anything there
                const int at = mpc::clamp((int)std::lround((h / (4.0 * kTicks) - p0) / inc), done, n - 1);
                if (tick != 0 ? run_ < 0 || jumped_ || lastK_ != h / kTicks || tick <= tick_ : !nextStep(h / kTicks, clock_ + at)) continue;
                tick_ = tick;
                renderTo(ctx, done, at); done = at; frame_ = at;
                if (tick == 0) time_ = (double)run_ - at / stepFrames_;   // the LFOs run with the steps, on through the loops of the MPC's sequence
                liveTick(run_ * kTicks + tick, at);
                runAuto((double)run_ + (double)tick / kTicks);
                if (alone && !live_ && autoRec_ == 0 && !beat_.load(std::memory_order_relaxed)) break;   // AUTO has just recorded its one pass
                playTick(run_ * kTicks + tick);
            }
        }
        else
        {
            if (!t.playing) countingIn(t, n / ctx.sampleRate);
            if (run_ >= 0) { dropRolls(); endNotes(); }
            stopClock();
            running_ = false;
            const uint32_t a = audition_.exchange(0, std::memory_order_relaxed);
            if (a) endPlay();
            for (int tr = 0; tr < kTracks; ++tr) if (a & (1u << tr)) { rolls_[tr] = Roll(); hitOf(tr, (const Step*)nullptr, rolls_[tr].hit, time_); hitAt_[tr] = time_; ++hitNo_[tr]; startVoice(tr, rolls_[tr].hit, 100.0f, 0.0); playNote(tr, rolls_[tr].hit, 100.0f, 0.25 * sr_); }
        }
        if (liveEvents_ > 0) liveNotes();   // the sequencer does not run yet, or began in this block
        renderTo(ctx, done, n);
        liveClicks(ctx);
        record(ctx, plays && !alone);
        countNotes(n);
        midi_.blockDone(blockAt_);
        bus_.publish((uint32_t)n);
        clock_ += n; time_ += n / stepFrames_;

        int at = 0;
        const bool own = run_ >= 0 && !songPlays() && !beat_.load(std::memory_order_relaxed);   // the song plays its patterns, not the steps on TRACKS
        if (own) at = place(run_ * kTicks + tick_, track_).at;   // where the shown track is; each track can be somewhere else
        if (run_ < 0 || own) { playPart_ = -1; playPartBar_ = 0; }
        const int pos = own ? 1 + at % kSteps : 0, bar = own ? 1 + at / kSteps : 0;
        playBar_ = bar;
        if (bar > 0 && getBool(kFollow) && held_ == 0 && bar - 1 != bar_) { bar_ = bar - 1; showView(); }
        const int seen = bar - 1 == bar_ ? pos : 0;   // the running light, only in the bar that is shown
        if (seen != getInt(kPlayhead)) show(kPlayhead, (float)seen);
        rememberTargets();
        blocks_.fetch_add(1);
    }

    // The page BEATS plays a beat at its own tempo if the MPC stands still. Otherwise it plays in place of TRACKS, with the MPC.
    bool ownClock(mpc::Transport& t, double seconds)
    {
        const bool beat = beat_.load(std::memory_order_acquire) != nullptr, alone = (beat || live_ || autoRec_ != 0) && !t.playing;
        const uint32_t start = beatStart_ + (beat ? 0u : 1u << 31);
        if (alone != wasAlone_ || (alone && start != beatSeen_)) { dropRolls(); endNotes(); stopClock(); running_ = false; beatPpq_ = 0.0; }
        wasAlone_ = alone; beatSeen_ = start;
        if (!alone) return false;
        countingIn(t, seconds);
        if (!beat && liveCounts(seconds * bpm_ / 60.0, bpm_)) { beatPpq_ = 0.0; return true; }
        if (!beat && autoCounts(seconds * bpm_ / 60.0, bpm_)) { beatPpq_ = 0.0; return true; }
        t.playing = t.ppqValid = t.tempoValid = true; t.recording = false;
        t.bpm = beat ? beatBpm_ : bpm_; t.ppqPos = beatPpq_;
        beatPpq_ += seconds * t.bpm / 60.0;
        return true;
    }

    // The MPC says "playing" while it still counts in. Steg waits until the recording really begins.
    bool countingIn(const mpc::Transport& t, double seconds)
    {
        const int set = getInt(kCountIn);
        const double bar = t.timeSigNumerator > 0 && t.timeSigDenominator > 0 ? 4.0 * t.timeSigNumerator / t.timeSigDenominator : 4.0;
        // AUTO: a recording that starts right on a bar has no count-in; one that starts elsewhere is counting.
        if (t.playing && !wasPlaying_) autoBars_ = std::fabs(t.ppqPos - t.barStartPpq) < 0.01 ? 0 : 1;
        wasPlaying_ = t.playing;
        return countIn_.waits({t.playing, t.recording, t.ppqPos, t.barStartPpq, bar, seconds * t.bpm / 60.0, set == 1 ? autoBars_ : std::max(0, set - 1), false});
    }

    // ------------------------------------------------------------------------------------------------ project state
    void saveExtraState(std::vector<uint8_t>& out) override
    {
        std::lock_guard<std::mutex> g(stateM_);
        if (statePending_) { out = lastBlob_; return; }   // loaded, but the audio thread has not taken it yet
        writeState(out, false);
    }
    // Up to 1.2.5, the switch on ALL (0) made all drums equally long, and Restart did nothing then. With this bit in the same number,
    // the lengths count as they are. Older versions read it as TRACK and play such a project right.
    static constexpr int kFreeLen = 2;
    // For UNDO (past) without what is only looked at or played with: the chosen drum and bar, mute and solo.
    void writeState(std::vector<uint8_t>& out, bool past)
    {
        const int longest = longestStretch(), locksKept = longest >= 0 ? (int)kLocks : 25;   // only a project with Stretch needs version 9; all others still open in 1.0.6
        const bool old = longest <= stretch::kOldTop;                                         // and only one with 8 or 16 BARS needs version 10
        out.push_back(locksKept != kLocks ? 8 : old ? 9 : 10);
        auto kept = [old](int k, uint16_t v) { return old && k == lStretch ? pack(stretch::toOld(unpack(v))) : v; };
        auto raw = [&out](const void* p, size_t n) { const uint8_t* b = static_cast<const uint8_t*>(p); out.insert(out.end(), b, b + n); };
        auto i32 = [&raw](int32_t v) { raw(&v, 4); };
        auto f32 = [&raw](float v) { raw(&v, 4); };
        auto str = [&](const std::string& s) { i32((int32_t)s.size()); raw(s.data(), s.size()); };
        i32(past ? 0 : track_.load()); i32(past ? 0 : bar_.load()); i32(common_); i32(getBool(kOwnLen) | kFreeLen); i32(getInt(kRestart));
        for (const auto& n : len_) i32(n);
        for (const auto& m : noteMap_) i32(m);
        {
            std::lock_guard<std::mutex> l(sourceM_);
            for (int t = 0; t < kTracks; ++t)
            {
                const Source& s = source_[t];
                str(s.path); str(s.name);
                f32(s.tune); f32(s.gain); f32(s.pan); f32((float)s.start); f32((float)s.end); i32(s.reverse); i32(s.group);
                const bool shown = t == track_ && held_ == 0;   // the knobs are the newest values of the shown track
                const float level = shown ? get(kLevel) : levelOf(t) * 100.0f;
                f32(past ? std::round(level * 100.0f) / 100.0f : level);
                i32(shown ? getInt(kVel) : baseVel_[t].load());
                for (int k = 0; k < locksKept; ++k) { const float v = shown ? getNormalised(lockParam(k)) : base_[t][k].load(); f32(old && k == lStretch ? stretch::toOld(v) : v); }
            }
        }
        const size_t countAt = out.size();
        i32(0);
        int32_t count = 0;
        for (int i = 0; i < kTracks * kBarMax * kSteps; ++i)
        {
            const Step& s = steps_[(size_t)i];
            if (!s.on) continue;
            const uint16_t at = (uint16_t)i;
            raw(&at, 2);
            out.push_back(s.vel);
            const uint32_t locks = s.locks & ((1u << locksKept) - 1);
            raw(&locks, 4);
            for (int k = 0; k < kLocks; ++k) if (locks & (1u << k)) { const uint16_t v = kept(k, s.v[k]); raw(&v, 2); }
            ++count;
        }
        std::memcpy(&out[countAt], &count, 4);
        for (const auto& n : mix_) i32(past ? 0 : n.load());
        for (const auto& n : choke_) i32(n);

        std::lock_guard<std::mutex> l(songM_);   // the worker deletes no pattern now
        int32_t patterns = 0;
        for (const auto& p : pat_) patterns += p.load() != nullptr;
        i32(patterns);
        for (int i = 0; i < kPatterns; ++i)
        {
            const Pattern* p = pat_[i].load();
            if (!p) continue;
            i32(i); i32(p->own | kFreeLen); i32(p->restart);
            for (int n : p->len) i32(n);
            i32((int32_t)p->steps.size());
            for (const SavedStep& s : p->steps)
            {
                const uint32_t locks = s.locks & ((1u << locksKept) - 1);
                raw(&s.at, 2); out.push_back(s.vel); raw(&locks, 4);
                for (int k = 0; k < kLocks; ++k) if (locks & (1u << k)) { const uint16_t v = kept(k, s.v[k]); raw(&v, 2); }
            }
        }
        const int parts = partCount_;
        i32(parts);
        for (int i = 0; i < parts; ++i) i32((int32_t)((uint32_t)part_[i] & 0x7FFFFFFFu));
        for (const auto& s : slot_) i32(s);
        for (const auto& x : lfo_) i32((int32_t)x.load());
        const int mods = modCount_;
        i32(mods);
        for (int i = 0; i < mods; ++i) { Mod m = unpackMod(mod_[i]); m.offset = 0; i32((int32_t)pack4(m)); }   // as before 1.0.7, the offsets are at the end
        uint32_t loops[2] = {};   // new in 0.9.0. At the end, so that 0.8.0 can open the project and only leaves the loops out
        for (int i = 0; i < parts; ++i) loops[i / 32] |= (uint32_t)(part_[i] >> 31 & 1) << (i % 32);
        for (uint32_t l : loops) i32((int32_t)l);
        // New in 1.0.2, at the end for the same reason: speed and swing of the drums, of the patterns, and the swing of the parts.
        for (int t = 0; t < kTracks; ++t) i32(speed_[t] | swing_[t] << 8);
        for (const auto& q : pat_) if (const Pattern* p = q.load()) for (int t = 0; t < kTracks; ++t) i32(p->speed[t] | p->swing[t] << 8);
        for (int i = 0; i < parts; ++i) { const Part p = unpackPart(part_[i]); i32((int32_t)((uint32_t)p.swing | p.solos << 8)); }
        for (int i = 0; i < mods; ++i) i32(unpackMod(mod_[i]).offset);   // new in 1.0.7
        for (int i = 0; i < kPatterns; ++i) if (pat_[i].load()) for (const auto& w : patName_[i]) { const uint64_t v = w; raw(&v, 8); }   // new in 1.0.10
        for (const auto& q : pat_)   // new in 1.1.3: the groove of each pattern
            if (const Pattern* p = q.load())
            {
                raw(p->feel.groove.vel, kSteps); raw(p->feel.groove.time, kSteps); out.push_back((uint8_t)p->feel.amount);
                for (int v : p->feel.depth) out.push_back((uint8_t)v);
            }
        writeCurves(out);                          // new in 1.2.2
        bool fades = false;
        for (const auto& f : fade_) for (const auto& x : f) fades = fades || x > 0.0f;
        if (!fades) return;                        // new in 1.2.5. A project without fades is as before
        raw("FAD1", 4);
        for (const auto& f : fade_) for (const auto& x : f) f32(x);
    }

    int longestStretch()   // -1 = Stretch is not used
    {
        const uint32_t bit = 1u << lStretch;
        int most = held_ == 0 && getInt(kStretch) != 0 ? getInt(kStretch) : -1;
        for (int t = 0; t < kTracks; ++t) if (const float n = base_[t][lStretch]; n > 0.0f) most = std::max(most, stretch::choiceOf(n));
        for (int i = 0; i < kTracks * kBarMax * kSteps; ++i) if (const Step& s = steps_[(size_t)i]; s.on && s.locks & bit) most = std::max(most, stretch::choiceOf(unpack(s.v[lStretch])));
        std::lock_guard<std::mutex> l(songM_);
        for (const auto& q : pat_) if (const Pattern* p = q.load()) for (const SavedStep& x : p->steps) if (x.locks & bit) most = std::max(most, stretch::choiceOf(unpack(x.v[lStretch])));
        return most;
    }

    void loadExtraState(const uint8_t* d, size_t n) override { forget_ = true; wantFresh_ = false; takeState(d, n, sProject); }
    // RESET: as the MPC loads a project, but with the state of a new Steg.
    enum { sProject, sFresh, sPast };
    void takeState(const uint8_t* d, size_t n, int kind, const std::vector<float>& knobs = {}, int note = 0)
    {
        std::lock_guard<std::mutex> one(loadM_);
        std::unique_ptr<State> st(new State());
        if (!parseState(d, n, *st)) return;
        st->kind = kind; st->knobs = knobs; st->note_ = note;
        {
            std::lock_guard<std::mutex> g(stateM_);
            state_.swap(st);
            lastBlob_.assign(d, d + n);
            statePending_ = true;
        }
        { std::lock_guard<std::mutex> l(songM_); st.reset(); }   // the old one is freed here, on this thread
        int other = 0;
        {
            std::lock_guard<std::mutex> l(sourceM_);
            for (int t = 0; t < kTracks; ++t)
            {
                const Source &a = source_[t], &b = sourcesIn_[t];
                if (kind == sPast && a.path == b.path && a.name == b.name && a.tune == b.tune && a.gain == b.gain && a.pan == b.pan && a.start == b.start && a.end == b.end && a.reverse == b.reverse && a.group == b.group) continue;
                source_[t] = b; missing_[t] = false; other |= 1 << t;
            }
            if (other) undo_.track = -1;
        }
        if (other) addJob({Job::Reload, other, {}});   // UNDO leaves the sounds alone that stay the same
    }

    // ------------------------------------------------------------------------------------------------ texts
    bool formatValue(int index, float plain, std::string& out) override
    {
        char b[80] = "";
        auto pct = [&] { std::snprintf(b, sizeof b, "%.0f %%", plain); };
        switch (index)
        {
            // Units are part of the text: the MPC does not add a unit label itself.
            case kVolume: case kLevel: case kSend1: case kSend2: case kSend3: case kReso: case kStart: case kProb: case kEnd: pct(); break;
            case kRecGain: if (getBool(kRecAuto)) { out = "AUTO"; return true; } std::snprintf(b, sizeof b, std::fabs(plain) < 0.5f ? "0 dB" : "%+.0f dB", plain); break;
            case kDrive: if (plain < 0.5f) std::snprintf(b, sizeof b, "OFF"); else pct(); break;
            case kFEnv: if (std::fabs(plain) < 0.5f) std::snprintf(b, sizeof b, "OFF"); else std::snprintf(b, sizeof b, "%+.0f %%", plain); break;
            case kFDecay: std::snprintf(b, sizeof b, "%.0f ms", plain); break;
            case kBits: if (plain > 15.5f) std::snprintf(b, sizeof b, "OFF"); else std::snprintf(b, sizeof b, "%.0f BIT", plain); break;
            case kRate: if (plain > 47000.0f) std::snprintf(b, sizeof b, "OFF"); else std::snprintf(b, sizeof b, "%.1f kHz", plain / 1000.0f); break;
            case kRatchet: if (plain < 1.5f) std::snprintf(b, sizeof b, "OFF"); else std::snprintf(b, sizeof b, "%.0f HITS", plain); break;
            case kRamp: if (std::fabs(plain) < 0.5f) std::snprintf(b, sizeof b, "FLAT"); else std::snprintf(b, sizeof b, "%s %.0f %%", plain > 0 ? "UP" : "DOWN", std::fabs(plain)); break;
            case kLfoPhase: std::snprintf(b, sizeof b, "%.0f\xC2\xB0", plain); break;
            case kModTrack: out = modSel_ < 0 ? "-" : drumName((int)std::lround(plain), 9); return true;
            case kModGoal: if (modSel_ >= 0 && getInt(kModTrack) > kTracks) { out = modName(getInt(kModTrack), (int)std::lround(plain)); return true; }   // else as LFO
                [[fallthrough]];
            case kModLfo: if (modSel_ >= 0) return false; out = "-"; return true;
            case kModDepth: case kModOffset: if (modSel_ < 0) { out = "-"; return true; } std::snprintf(b, sizeof b, "%+.0f %%", plain); break;
            case kMicro: if (std::fabs(plain) < 0.5f) std::snprintf(b, sizeof b, "ON GRID"); else std::snprintf(b, sizeof b, "%s %.0f %%", plain < 0 ? "EARLY" : "LATE", std::fabs(plain)); break;
            case kTune: std::snprintf(b, sizeof b, "%+.1f st", plain); break;
            case kAttack: if (plain < 1.02f) std::snprintf(b, sizeof b, "OFF"); else std::snprintf(b, sizeof b, plain < 10.0f ? "%.1f ms" : "%.0f ms", plain); break;
            case kDecay: if (plain > 7900.0f) std::snprintf(b, sizeof b, "FULL"); else std::snprintf(b, sizeof b, "%.0f ms", plain); break;
            case kCutoff: if (plain > 17800.0f) { std::snprintf(b, sizeof b, "OPEN"); break; }
                if (plain >= 1000.0f) std::snprintf(b, sizeof b, "%.1f kHz", plain / 1000.0f); else std::snprintf(b, sizeof b, "%.0f Hz", plain); break;
            case kPan:
            {
                const int p = (int)std::lround(plain * 2.0f);
                if (p == 0) std::snprintf(b, sizeof b, "CENTRE"); else std::snprintf(b, sizeof b, "%c %d", p < 0 ? 'L' : 'R', std::abs(p));
                break;
            }
            case kLayText: laySeenAt_[0].store(nowMs()); out = layoutText(); return true;   // LAYOUT, over Q-LINKS 1 to 16 and over 17 to 32
            case kLayText2: laySeenAt_[1].store(nowMs()); out = layoutText(); return true;
            case kSongText: songSeen(); out = songText(); return true;   // asked for only while SONG is on the screen
            case kPartBars: std::snprintf(b, sizeof b, partCount_ == 0 ? "-" : plain < 1.5f ? "1 BAR" : "%.0f BARS", plain); break;
            case kHereText: seenAt_.store(nowMs()); hereSeenAt_.store(nowMs()); { std::lock_guard<std::mutex> l(btM_); out = hereGroove_; } return true;
            case kInfo: seenAt_.store(nowMs()); infoSeenAt_.store(nowMs()); out = infoText(); return true;   // asked for only while a page is on the screen
            case kSpeedText: out = param(kSpeed).choices[(size_t)speed_[track_]]; return true;
            case kSwingText: std::snprintf(b, sizeof b, "%d %%", swing_[track_].load()); break;
            case kSwing: pct(); break;
            case kMxAll: std::snprintf(b, sizeof b, std::fabs(plain) < 0.5f ? "0 %%" : "%+.0f %%", plain); break;
            case kFadeIn: case kFadeOut:
                if (const float ms = fadeMs(plain); ms <= 0.0f) std::snprintf(b, sizeof b, "OFF"); else std::snprintf(b, sizeof b, ms < 9.95f ? "%.1f ms" : ms < 999.5f ? "%.0f ms" : "%.2f s", ms < 999.5f ? std::max(0.1f, ms) : ms * 0.001f);
                break;
            case kPartSwing: std::snprintf(b, sizeof b, partCount_ == 0 ? "-" : plain < kNoSwing - 0.5f ? "PATTERN" : "%.0f %%", plain); break;
            case kNoteInfo: if (lastNote_ < 0) out = "-"; else out = "CHANNEL " + std::to_string(lastChannel_ + 1) + ",  NOTE " + std::to_string(lastNote_); return true;
            // The keyboard for names, a layer over four pages, each with its own text. The MPC asks for the texts of a layer that isn't open too,
            // as long as its page is there. So only an open one may say that it is seen: else SONG looked left all the time, and the pads set steps.
            case kPatNameText: nameSeen(0); out = patternNameText(); return true;
            case kBtNameText: nameSeen(1); out = fileNameText(kFileNames); return true;
            case kGrNameText: nameSeen(2); out = fileNameText(kFileNames + 1); return true;
            case kTrNameText: out = nameText(); return true;   // the same over TRACKS, which the MPC goes on asking for when another page is there
            case kNameText: nameSeen(3); out = nameText(); return true;
            case kRecText: recSeenAt_.store(nowMs()); seenAt_.store(nowMs()); out = recText(); return true;   // asked for only while RECORD is on the screen
            case kBtText: btSeenAt_.store(nowMs()); seenAt_.store(nowMs()); { std::lock_guard<std::mutex> l(btM_); out = btSays_.empty() ? " " : btSays_; } return true;   // asked for only while BEATS is on the screen
            case kBtMissing: { std::lock_guard<std::mutex> l(btM_); out = btMissing_.empty() ? " " : btMissing_; return true; }
            case kGrText: grSeenAt_.store(nowMs()); seenAt_.store(nowMs()); { std::lock_guard<std::mutex> l(btM_); out = grSays_.empty() ? " " : grSays_; } return true;   // the same for GROOVE
            case kGrAmount: pct(); break;
            case kAuText: autoSeenAt_.store(nowMs()); seenAt_.store(nowMs()); { std::lock_guard<std::mutex> l(btM_); out = autoSays_[index - kAuKnob1]; } if (out.empty()) out = " "; return true;   // asked for only while AUTO is on the screen
            case kAuAddText: autoAddAt_.store(nowMs()); seenAt_.store(nowMs()); { std::lock_guard<std::mutex> l(btM_); out = autoSays_[index - kAuKnob1]; } if (out.empty()) out = " "; return true;   // the same for ADD
            case kLvText: livePage_.asked(nowMs()); out = " "; return true;   // the same for LIVE
            case kMxText: mxSeenAt_.store(nowMs()); mixPage_.asked(nowMs()); out = " "; return true;   // asked for only while MIXER is on the screen
            case kCoRatio: std::snprintf(b, sizeof b, "%.1f : 1", plain); break;
            case kCoHz: if ((int)std::lround(plain) == 0) std::snprintf(b, sizeof b, "ALL"); else { const float hz = toneHz((int)std::lround(plain)); std::snprintf(b, sizeof b, hz < 1000.0f ? "%.0f Hz" : "%.1f kHz", hz < 1000.0f ? hz : hz * 0.001f); } break;
            case kLightInfo: out = lights_.status(); return true;
            case kSendInfo: out = sendText(); return true;
            case kSendText1: case kSendText1 + 1: case kSendText1 + 2: case kSendText4: out = sendRow(index - kSendText1); return true;
            case kMidiInfo: out = midiText(); return true;
            case kTrackText: out = std::to_string(track_ + 1) + "  " + trackName(track_, 24); return true;
            case kBarInfo: if (keysOpen_) return out.clear(), true; std::snprintf(b, sizeof b, "%d - %d", group_ * kShownBars + 1, (group_ + 1) * kShownBars); break;
            case kMessage: { std::lock_guard<std::mutex> l(messageM_); out = message_.empty() ? " " : message_; return true; }
            case kWhere: browseSeenAt_.store(nowMs()); out = browser_.where(); return true;   // asked for only while SOUNDS is on the screen
            case kLenText: out = !keysOpen_ ? std::to_string(lengthOf(track_)) : (typed_ > 0 ? std::to_string(typed_) : std::string()) + "_"; return true;
            case kLenNum: std::snprintf(b, sizeof b, "%.0f", plain); break;
            case kBars: out = steps((int)std::lround(plain)); return true;
            case kPageText: out = browser_.pageText(); return true;
            default:
                if (index >= kBarText1 && index < kBarText1 + kGroup && keysOpen_) return out.clear(), true;
                if (index >= kBarText1 && index < kBarText1 + kGroup) std::snprintf(b, sizeof b, "%d", group_ * kShownBars + index - kBarText1 + 1);
                else if (index >= kName1 && index < kName1 + kTracks) { out = trackName(index - kName1, speed_[index - kName1] == kNormal ? 27 : 20); return true; }
                else if (index >= kLenOf1 && index < kLenOf1 + kTracks) 
                {
                    const int t = index - kLenOf1, v = speed_[t];
                    out = (v == kNormal ? std::string() : param(kSpeed).choices[(size_t)v] + "   ") + std::to_string(lengthOf(t));
                    return true;
                }
                else if ((index >= kSlotName1 && index < kSlotText1 + kSlots) || slotOf(index) >= 0)
                {
                    const bool knob = slotOf(index) >= 0;
                    const int i = knob ? slotOf(index) : (index - kSlotName1) % kSlots, a = slot_[i];
                    const std::string value = a == 0 ? " " : displayText(target(a));
                    if (!knob) out = index >= kSlotText1 ? value : targetName(a);
                    else out = a == 0 ? "FREE" : a == told_[i] ? value : std::string(targetName(a)) + "  " + value;   // see slotName()
                    return true;
                }
                else if ((index >= kLfoText1 && index <= kLfoTitle) || (index >= kModFrom1 && index < kModState1))
                {
                    std::lock_guard<std::mutex> l(lfoM_);
                    out = lfoSays_[index - kLfoText1];
                    if (out.empty()) out = " ";
                    return true;
                }
                else if (index >= kPlaceText1 && index < kPlaceText1 + kPlaces) { out = targetName(slot_[getInt(kLayLayer) * kPlaces + index - kPlaceText1]); return true; }
                else if (index >= kPatText1 && index < kPatState1)
                {
                    const int i = (index - kPatText1) % kSongRows, p = patternAt(patTop_ + i);
                    out = p < 0 ? " " : index < kPatInfo1 ? patternName(p) : speedText(patSpeed_[p]) + bars(patBars_[p]);
                    return true;
                }
                else if (index >= kPartText1 && index < kPartState1)
                {
                    const int i = partTop_ + (index - kPartText1) % kSongRows;
                    if (i >= partCount_) { out = " "; return true; }
                    const Part p = unpackPart(part_[i]);
                    if (index < kPartInfo1) out = std::to_string(i + 1) + "   " + patternName(p.pattern);
                    else { const int m = __builtin_popcount(p.mutes); out = (p.solos ? std::to_string(__builtin_popcount(p.solos)) + " SOLO     " : m ? std::to_string(m) + " MUTED     " : std::string()) + (p.swing ? "SWING " + std::to_string(p.swing) + " %     " : "") + bars(p.bars); }
                    return true;
                }
                else if (index >= kBtStyleText1 && index < kBtStylePrev)
                {
                    std::lock_guard<std::mutex> l(btM_);
                    out = rowSays_[index - kBtStyleText1];
                    if (out.empty()) out = " ";
                    return true;
                }
                else if (index >= kGrKnob1 && index < kGrKnob1 + kSteps) { const int p = grooveTarget(getInt(kGrTurn)) + index - kGrKnob1; return formatValue(p, std::round(param(p).toPlain(plain)), out); }
                else if (index >= kAuKnob1 && index < kAuText) { const int s = autoScope_, i = autoSel_[s]; out = i < 0 ? " " : autoValue(lane_a_[s][i].target, plain); return true; }
                else if ((index >= kAuTitle && index <= kAuWhere) || (index >= kAuName1 && index < kAuMini1) || (index >= kAuTick1 && index < kAuScope) || (index >= kAuPickText1 && index < kAuAddText))
                {
                    std::lock_guard<std::mutex> l(btM_);
                    out = autoSays_[index - kAuKnob1];
                    if (out.empty()) out = " ";
                    return true;
                }
                else if (index >= kMxName1 && index < kMxName1 + kTracks) { out = trackName(index - kMxName1, 40).substr(0, 8); return true; }
                else if (index >= kMxVol1 && index < kMxVol1 + kTracks) { if (plain <= kMxOff + 0.05f) std::snprintf(b, sizeof b, "OFF"); else std::snprintf(b, sizeof b, std::fabs(plain) < 0.05f ? "0 dB" : "%+.1f", plain); }
                else if (index >= kMxPunch1 && index < kMxPunch1 + kTracks) pct();
                else if (index >= kMxSend1 && index < kMxSend1 + kTracks) { plain = mpc::clamp(plain + get(kMxAll), 0.0f, 100.0f); pct(); }   // as it sounds
                else if (index >= kGrName1 && index < kGrName1 + kTracks) { out = trackName(index - kGrName1, 19); return true; }
                else if (index >= kGrDepth1 && index < kGrDepth1 + kTracks) { if (plain < 0.5f) std::snprintf(b, sizeof b, "OFF"); else pct(); }
                else if (index >= kGrVel1 && index < kGrVel1 + kSteps) std::snprintf(b, sizeof b, std::fabs(plain) < 0.5f ? "0 %%" : "%+.0f %%", plain);
                else if (index >= kGrTime1 && index < kGrTime1 + kSteps) { if (std::fabs(plain) < 0.5f) std::snprintf(b, sizeof b, "ON GRID"); else std::snprintf(b, sizeof b, "%s %.0f %%", plain < 0 ? "EARLY" : "LATE", std::fabs(plain)); }
                else if (index >= kDrumText1 && index < kDrumText1 + kTracks) { const int g = choke_[index - kDrumText1]; out = g > 0 ? "GROUP " + std::to_string(g) : " "; return true; }
                else if (index >= kRowText1 && index < kRowText1 + Browser::kRows) { out = browser_.rowText(index - kRowText1); return true; }
                else return false;
        }
        out = b;
        return true;
    }

#ifndef STEG_TEST
private:
#endif
    struct Step
    {
        std::atomic<uint8_t> on{0}, vel{100};
        std::atomic<uint32_t> locks{0};              // bit k = value k is locked
        std::atomic<uint16_t> v[kLocks] = {};      // 0..65535 = the knob's whole range
        void copyFrom(const Step& o)
        {
            constexpr auto rx = std::memory_order_relaxed;
            on.store(o.on.load(rx), rx); vel.store(o.vel.load(rx), rx); locks.store(o.locks.load(rx), rx);
            for (int k = 0; k < kLocks; ++k) v[k].store(o.v[k].load(rx), rx);
        }
    };
    struct Voice
    {
        bool active = false, filter = false, crush = false, back = false;
        const Sound* snd = nullptr;
        int track = 0;
        double pos = 0.0, inc = 1.0, stopPos = 0.0;
        float ending = -1;                         // the fade at its end, for each frame
        float placeFrom = 0, placeTo = 1;          // which part of the drum's sample snd is
        long long stopAt = -1;                     // frames left until the set length is over, -1 = rings out
        float attack = 1, attackStep = 0, env = 1, envMul = 1, fade = 1, fadeStep = 0, gl = 0, gr = 0, send[SendBus::kSends] = {};
        float plain[kLocks] = {}, still[kLocks] = {}, amp = 0;       // as in Hit, and the loudness that comes from the velocity
        uint32_t locks = 0, curves = 0; int glides = 0; float own[kLocks] = {};   // locked to the step; what a curve moves now, and how long gains still glide; the values without curves
        bool moved = false, open = false;          // an LFO moves it, so gains glide; it moves the filter, so that is never left out
        bool fades = false;                        // the fades of the drum, in frames of snd: they lie at Start and End whatever Tune does
        double inAt = 0, inBy = 0, outAt = 0, outBy = 0;
        float level = -1;                          // a volume locked to the step, -1 = the knob of the drum
        float wave = -1;                           // the volume that an LFO makes of it
        float cutoff = 0, reso = 0, sweep = 0, sweepMul = 1;                     // filter envelope: octaves above the cutoff, falling to 0
        float drive = 0, driveGain = 1, bits = 0, hold = 1, holdStep = 1, heldL = 0, heldR = 0;
        mpc::dsp::SVF::Mode mode = mpc::dsp::SVF::Mode::Lowpass;
        mpc::dsp::SVF fl, fr;
    };
    struct Hit { float v[kLocks], n[kLocks]; int vel; bool ownLevel; uint32_t locks; };   // everything a sounding step needs: v in plain units with the LFOs, n = 0..1 without them
    struct Roll { int left = 0, index = 0, count = 1; double next = 0, every = 0; Hit hit{}; };   // the ratchets still to come
    struct Wait { bool on = false; double in = 0; Roll x{}; bool live = false; };    // a step that Micro Timing moved: it sounds in so many frames
    struct SavedStep { uint16_t at; uint32_t locks; uint8_t vel; uint16_t v[kLocks]; };
    // A groove as it plays: the 16 steps, Amount and the depth of each drum.
    struct Feel
    {
        beats::Groove groove; int amount = 100, depth[kTracks];
        float drum[kTracks] = {};                  // how much of it each drum gets, 0 to 1
        Feel() { std::fill(depth, depth + kTracks, 100); }
        void finish()
        {
            bool flat = true;
            for (int i = 0; i < kSteps; ++i) flat = flat && groove.vel[i] == 0 && groove.time[i] == 0;
            const float a = flat ? 0.0f : (float)amount * 0.0001f;
            for (int t = 0; t < kTracks; ++t) drum[t] = a * (float)depth[t];
        }
    };
    // A stored sequence: the steps of all drums with their velocities and locks, and the lengths. It never changes once it is
    // made, so the audio thread can read it without waiting. The sounds and the knobs of the drums are the same for all patterns.
    struct Pattern
    {
        int speed[kTracks], swing[kTracks];
        Pattern() { std::fill(speed, speed + kTracks, (int)kNormal); std::fill(swing, swing + kTracks, (int)kNoSwing); }
        int own = 0, restart = 0, len[kTracks] = {}, first[kTracks + 1] = {};
        Feel feel;                                 // its own groove
        bool grooved = false;                      // false: it plays with the groove of the page, as a beat on the page BEATS does
        std::vector<SavedStep> steps;              // in the order of the drums; at = like in steps_
        std::vector<automation::Curve> curves;     // its curves from the page AUTO
        int whole = kSteps;                        // how long they are, for what belongs to all drums: until the longest drum is through once, in sixteenths
        std::vector<int> where;                    // where[first[t] + place] = the number of the step, -1 = empty
        void finish()
        {
            for (int t = 0; t < kTracks; ++t) first[t + 1] = first[t] + len[t];
            where.assign((size_t)first[kTracks], -1);
            for (size_t i = 0; i < steps.size(); ++i)
            {
                const int t = steps[i].at / (kBarMax * kSteps), at = steps[i].at % (kBarMax * kSteps);
                if (at < len[t]) where[(size_t)(first[t] + at)] = (int)i;
            }
            whole = 1;
            int last = -1;
            for (const SavedStep& x : steps) if (const int t = x.at / (kBarMax * kSteps); t != last) { last = t; whole = std::max(whole, (len[t] * ticksOf(speed[t]) + kTicks - 1) / kTicks); }
            whole = std::min(whole, (int)kLenMax);
        }
        const SavedStep* at(int t, int place) const { const int i = where[(size_t)(first[t] + place)]; return i < 0 ? nullptr : &steps[(size_t)i]; }
        int bars() const   // until the longest drum is through once
        {
            constexpr int bar = kSteps * kTicks;
            int size[kTracks], n = 1;
            std::fill(size, size + kTracks, (int)kTicks);
            for (const SavedStep& s : steps) { const int t = s.at / (kBarMax * kSteps); size[t] = ticksOf(speed[t]); }   // without steps, the speed says nothing
            for (int t = 0; t < kTracks; ++t) n = std::max(n, (len[t] * size[t] + bar - 1) / bar);
            return std::min(n, (int)kBarMax);
        }
        int commonSpeed() const   // of the drums with steps; -1 = they differ
        {
            int v = -2;
            for (const SavedStep& s : steps) { const int x = speed[s.at / (kBarMax * kSteps)]; v = v == -2 || v == x ? x : -1; if (v == -1) break; }
            return v == -2 ? (int)kNormal : v;
        }
    };
    struct Part   // one line of the song
    {
        int pattern, bars; uint32_t mutes; bool loop = false; int swing = 0; uint32_t solos = 0;
        uint32_t silent() const { return solos ? ~solos & 0xFFFFu : mutes; }   // the drums that don't play in it
    };
    static int muteLook(const Part& p, int t) { return p.solos >> t & 1 ? 3 : p.mutes >> t & 1 ? 2 : p.solos ? 4 : 1; }   // the frame of its key on SONG; 4: plays not, as another is solo
    static uint64_t packPart(const Part& p) { return (uint64_t)(p.solos & 0xFFFFu) << 40 | (uint64_t)p.swing << 32 | (p.loop ? 1u << 31 : 0u) | (uint32_t)p.pattern << 24 | (uint32_t)p.bars << 16 | (p.mutes & 0xFFFFu); }
    static Part unpackPart(uint64_t v) { return {(int)(v >> 24 & 0x7F), (int)(v >> 16 & 0xFF), (uint32_t)(v & 0xFFFFu), (v >> 31 & 1) != 0, (int)(v >> 32 & 0x7F), (uint32_t)(v >> 40 & 0xFFFFu)}; }
    std::string speedText(int v) const { return v == kNormal ? "" : (v < 0 ? std::string("MIXED") : param(kSpeed).choices[(size_t)v]) + "   "; }
    static std::string bars(int n) { return std::to_string(n) + (n == 1 ? " BAR" : " BARS"); }
    // The user's names of the patterns, empty = "PATTERN 1". Numbers, so that no thread has to wait for another one.
    static constexpr int kNameWords = 3;
    using PatternName = std::array<uint64_t, kNameWords>;
    std::string givenName(int p) const
    {
        char b[8 * kNameWords + 1] = {};
        for (int i = 0; i < kNameWords; ++i) { const uint64_t v = patName_[p][i]; std::memcpy(b + 8 * i, &v, 8); }
        return b;
    }
    void giveName(int p, const std::string& name)
    {
        PatternName w{};
        std::memcpy(w.data(), name.data(), std::min(name.size(), (size_t)kPatNameMax));
        for (int i = 0; i < kNameWords; ++i) patName_[p][i] = w[(size_t)i];
    }
    std::string patternName(int p) const
    {
        const std::string n = p >= 0 ? givenName(p) : std::string();
        return n.empty() ? "PATTERN " + std::to_string(p + 1) : n;
    }
    struct State
    {
        PatternName name[kPatterns] = {};
        int kind = 0, note_ = 0;                   // a project, RESET, or UNDO and REDO
        std::vector<float> knobs;                  // with UNDO: the values of pastKnobs()
        bool old = false;                          // saved by version 0.1: one kick, one bar
        int track = 0, bar = 0, common = kSteps, own = 0, restart = 0, len[kTracks] = {}, note[kSteps], mix[kTracks] = {}, choke[kTracks] = {};
        float base[kTracks][kLocks]; int vel[kTracks];
        std::vector<SavedStep> steps;
        bool oldHeld = false;
        std::unique_ptr<Pattern> pattern[kPatterns];   // after it was taken over: the patterns from before, until the next project is loaded
        std::vector<uint64_t> song;
        bool hasLayout = false;
        int layout[kSlots] = {};
        uint32_t lfo[kLfos];
        std::vector<uint32_t> mods;
        std::vector<automation::Curve> curves[2];  // of TRACKS and of the song
        int speed[kTracks], swing[kTracks];
        float fade[2][kTracks] = {};
        State() { std::fill(speed, speed + kTracks, (int)kNormal); std::fill(swing, swing + kTracks, (int)kNoSwing); for (int i = 0; i < kLfos; ++i) lfo[i] = firstLfo(i); }
    };
    struct Job { enum Type { Open, Up, PageUp, PageDown, Row, Reload, Move, Load, Again, Quiet, Undo, Rename, Crop, Normalize } type; int arg; std::string path; };

    static mpc::Param hidden(mpc::Param p) { p.automatable = false; return p; }
    static double nowMs()
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    static int knob(int k) { return k < kLocks ? lockParam(k) : (int)kVel; }   // the 9 knobs that can be locked to a step
    static constexpr int kLongStretch = 31;   // in the files of beats: 8 or 16 BARS. Versions up to 1.1.6 leave it out
    static uint16_t pack(float n) { return (uint16_t)std::lround(mpc::clamp(n, 0.0f, 1.0f) * 65535.0f); }
    static float unpack(uint16_t v) { return v / 65535.0f; }
    Step& step(int t, int b, int s) { return steps_[(size_t)((t * kBarMax + b) * kSteps + s)]; }
    Step& cur(int s) { return step(track_, bar_, s); }

    // How long a track's pattern is, in steps. The switch ALL / TRACK has no say in it: it only tells for whom the next change is.
    int lengthOf(int t) const { const int own = len_[t]; return own > 0 ? own : common_.load(); }
    int barsOf(int t) const { return (lengthOf(t) + kSteps - 1) / kSteps; }
    struct Place { int at; long long pass; bool off, loop = false; };   // off: the second one of two steps, which swing plays later
    // Where a track is after so many ticks, and how often it has gone around. Restart brings tracks with own lengths together.
    Place place(long long ticks, int t) const
    {
        const long long n = ticks / ticksOf(speed_[t]);
        if (const Loop* l = loopNow(speed_[t], n / kSteps)) return {loopAt(*l, l->barAt(n / kSteps), (int)(n % kSteps), lengthOf(t), ticksOf(speed_[t])), 0, (n & 1) != 0, true};
        return place(ticks, lengthOf(t), getInt(kRestart), ticksOf(speed_[t]));
    }
    static Place place(long long ticks, long long len, int restart, int size)
    {
        const long long again = restart > 0 ? (long long)(kSteps * kTicks / size) << (restart - 1) : 0, n = ticks / size;
        const bool off = (n & 1) != 0;
        if (again == 0) return {(int)(n % len), n / len, off};
        return {(int)(n % again % len), n / again * ((again + len - 1) / len) + n % again / len, off};
    }
    // ---- The loop of chosen bars on TRACKS: only these bars play, in their order. It is for working on them: patterns, the song and the
    // project know nothing of it. Each drum counts in bars of its own speed, so all drums of one speed are in the same bar. A change waits
    // for the end of the bar that plays; until then the one before counts.
    struct Loop
    {
        int n = 0, first = 0;          // how many bars, 0 = all play; the one it begins with
        long long from = 0;            // from this bar since PLAY on
        uint8_t bar[kBarMax] = {};
        long long round(long long b) const { return std::max(0ll, b - from) + first; }
        int barAt(long long b) const { return bar[round(b) % n]; }
    };
    const Loop* loopNow(int speed, long long bar) const { const Loop* l = loop_[speed]; if (bar < l->from) ++l; return l->n > 0 ? l : nullptr; }
    int loopAt(const Loop&, int b, int s, int len, int size) const   // the step of a drum at step s of bar b
    {
        int from = b * kSteps;
        if (from < len) return from + s % std::min((int)kSteps, len - from);   // also a bar that the end cuts short stays by itself
        if (const int r = getInt(kRestart); r > 0) from = (int)(from % ((long long)(kSteps * kTicks / size) << (r - 1)));
        return (from + s) % len;                                               // a shorter drum: what it plays there without the loop
    }
    long long loopPass(long long ticks, int t, int at) const   // how often this step has played since the loop began, for the conditions
    {
        const int size = ticksOf(speed_[t]), len = lengthOf(t);
        const long long n = ticks / size, now = n / kSteps;
        const Loop* l = loopNow(speed_[t], now);
        if (!l) return 0;
        auto in = [&](int b, int end) { int c = 0; for (int s = 0; s < end; ++s) c += loopAt(*l, b, s, len, size) == at; return c; };
        const long long k = l->round(now);
        long long whole = 0, sum = in(l->bar[k % l->n], (int)(n % kSteps));
        for (int i = 0; i < l->n; ++i)
        {
            const int c = in(l->bar[i], kSteps);
            whole += c; sum += (i < k % l->n ? c : 0) - (i < l->first ? c : 0);
        }
        return sum + k / l->n * whole;
    }
    bool looped(int b) const { return loopMask_[b >> 6].load(std::memory_order_relaxed) >> (b & 63) & 1; }
    bool anyBarLoop() const { return (loopMask_[0] | loopMask_[1]) != 0; }
    void toggleLoop(int b) { loopMask_[b >> 6] = loopMask_[b >> 6] ^ 1ull << (b & 63); loopChanged(); note_ = nLooped; }
    void endLoop() { if (anyBarLoop()) { loopMask_[0] = loopMask_[1] = 0; loopChanged(); } }
    void loopChanged()
    {
        for (int v = 0; v < kSpeeds; ++v)
        {
            Loop &l = loop_[v][0], &was = loop_[v][1];
            const long long now = run_ < 0 ? -1 : (run_ * kTicks + tick_) / (kSteps * ticksOf(v));
            int here = -1;
            if (now >= 0)
            {
                if (now >= l.from) was = l;
                if (was.n > 0) here = was.barAt(now);
                else   // where the longest drum of this speed is
                {
                    int t = -1;
                    for (int k = 0; k < kTracks; ++k) if (speed_[k] == v && (t < 0 || lengthOf(k) > lengthOf(t))) t = k;
                    if (t >= 0) here = place(now * kSteps * ticksOf(v), lengthOf(t), getInt(kRestart), ticksOf(v)).at / kSteps;
                }
            }
            else was = Loop();
            l.n = 0; l.first = 0; l.from = now + 1;
            for (int b = 0; b < kBarMax; ++b) if (looped(b)) l.bar[l.n++] = (uint8_t)b;
            while (l.first < l.n && l.bar[l.first] <= here) ++l.first;   // on with the next one
            if (l.first == l.n) l.first = 0;
        }
        viewCount_.fetch_add(1, std::memory_order_relaxed);
    }
    void loopStarts() { for (int v = 0; v < kSpeeds; ++v) { loop_[v][1] = Loop(); loop_[v][0].first = 0; loop_[v][0].from = run_ * kTicks / (kSteps * ticksOf(v)); } }   // PLAY: with the first one
    std::string loopText() const
    {
        if (!anyBarLoop()) return "LOOP OFF, ALL BARS PLAY";
        std::string s;
        int count = 0;
        for (int b = 0; b < kBarMax; ++b) if (looped(b) && ++count <= 8) s += (s.empty() ? " " : ", ") + std::to_string(b + 1);
        return (count == 1 ? "LOOP: BAR" : "LOOP: BARS") + s + (count > 8 ? " ..." : "");
    }
    void setLength(int n)   // of the shown track, or of all
    {
        n = mpc::clamp(n, 1, kLenMax);
        if (getBool(kOwnLen)) len_[track_] = n; else { common_ = n; for (auto& own : len_) own = 0; }   // with ALL, all get it now
        showLength();
    }
    void turnLength(int by)   // with a knob or the main encoder: in whole bars. Single steps are set with LENGTH and a pad.
    {
        const int bars = std::max(1, (std::abs(by) + kSteps / 2) / kSteps);
        setLength(std::max((int)kSteps, by > 0 ? (lenShown_ / kSteps + bars) * kSteps : ((lenShown_ + kSteps - 1) / kSteps - bars) * kSteps));
    }
    // Something was put behind the end of a drum: it gets that bar. The other drums keep their lengths, whatever the switch says.
    void growTo(int t, int end) { if (lengthOf(t) < end) { len_[t] = std::min(end, (int)kLenMax); if (t == track_) showLength(); } }
    void showLength()
    {
        lenShown_ = lengthOf(track_);
        if (getInt(kBars) != lenShown_) show(kBars, (float)lenShown_);
        if (getInt(kLenNum) != lenShown_) show(kLenNum, (float)lenShown_);
        viewCount_.fetch_add(1, std::memory_order_relaxed);
    }
    // Pads behind the last step are locked. Only a pattern of whole bars grows, when something is put into a bar behind it.
    bool locked(int at) const { const int n = lengthOf(track_); return at >= n && n % kSteps != 0; }
    void reachBar(int t) { if (bar_ * kSteps >= lengthOf(t)) growTo(t, (bar_ + 1) * kSteps); }

    // Set a parameter from the plugin; the worker tells the MPC.
    void showN(int i, float n) { setNormalised(i, n); dirty_[i].store(true, std::memory_order_release); }
    void show(int i, float plain) { showN(i, param(i).toNormalised(plain)); }
    void showIfNew(int i, float plain) { if (std::fabs(get(i) - plain) > 1e-3f) show(i, plain); }

    // ------------------------------------------------------------------------------------------------ audio thread: view
    void showKnob(int k, float n)
    {
        if (std::fabs(getNormalised(knob(k)) - n) > 1e-6f) showN(knob(k), n);
        shown_[k] = getNormalised(knob(k));
    }
    void showKnobs(const Step* s)   // the values of a step, or of the track
    {
        for (int k = 0; k < kLocks; ++k) showKnob(k, s && (s->locks & (1u << k)) ? unpack(s->v[k]) : base_[track_][k].load());
        showKnob(kLocks, param(kVel).toNormalised((float)(s ? (int)s->vel : baseVel_[track_].load())));
    }
    void showView()   // after another track or bar was chosen, or its steps changed
    {
        for (int s = 0; s < kSteps; ++s)
        {
            wasOn_[s] = cur(s).on != 0;
            if (getBool(kStep1 + s) != wasOn_[s]) show(kStep1 + s, wasOn_[s] ? 1.0f : 0.0f);
        }
        if (std::fabs(getNormalised(kTrack) - param(kTrack).toNormalised((float)track_)) > 1e-5f) show(kTrack, (float)track_);
        showIfNew(kBar, (float)(bar_ + 1));
        group_ = bar_ / kShownBars;
        showKnobs(nullptr);
        showLength();
        showTiming();
        showFades();
    }
    // The fades at Start and End, which belong to the shown drum too. 0..100 on the knob: up to 500 ms on the first 70 %, fine at the
    // beginning, then up to 5 s.
    static float fadeMs(float knob) { const float x = knob * (1.0f / 70.0f); return x <= 1.0f ? 500.0f * x * x : 500.0f * std::pow(10.0f, (knob - 70.0f) * (1.0f / 30.0f)); }
    static float fadeCurve(float x) { return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * (3.0f - 2.0f * x); }
    // Both in the units of `size`, the part between Start and End: if they are longer than that together, both get shorter.
    static void fitFades(double& in, double& out, double size) { if (in + out > size) { const double f = size / (in + out); in *= f; out *= f; } }
    void showFades() { for (int i = 0; i < 2; ++i) if (get(kFadeIn + i) != (fadeShown_[i] = fade_[i][track_])) show(kFadeIn + i, fadeShown_[i]); }
    void readFades() { for (int i = 0; i < 2; ++i) if (const float v = get(kFadeIn + i); std::fabs(v - fadeShown_[i]) > 1e-4f) fade_[i][track_] = fadeShown_[i] = v; }
    // Speed and swing of the drums. The parameters belong to the shown one.
    void showTiming()
    {
        speedShown_ = speed_[track_]; swingShown_ = swing_[track_];
        if (getInt(kSpeed) != speedShown_) show(kSpeed, (float)speedShown_);
        if (getInt(kSwing) != swingShown_) show(kSwing, (float)swingShown_);
        viewCount_.fetch_add(1, std::memory_order_relaxed);
    }
    static int nextSwing(int v, int by) { return by > 0 ? v + 2 - v % 2 : v - 2 + v % 2; }   // the keys go by 2 %, a Q-Link by 1 %
    void readTiming()
    {
        int speed = getInt(kSpeed), swing = getInt(kSwing);
        if (tapped(kSlower)) --speed;
        if (tapped(kFaster)) ++speed;
        if (tapped(kSwingLess)) swing = nextSwing(swing, -1);
        if (tapped(kSwingMore)) swing = nextSwing(swing, 1);
        if (speed == speedShown_ && swing == swingShown_) return;
        const bool own = getBool(kOwnLen);                    // the switch: TRACK = the shown drum, ALL = all of them get what was changed
        for (int t = own ? track_.load() : 0, end = own ? t + 1 : (int)kTracks; t < end; ++t)
        {
            if (speed != speedShown_) speed_[t] = mpc::clamp(speed, 0, kSpeeds - 1);
            if (swing != swingShown_) swing_[t] = mpc::clamp(swing, (int)kNoSwing, 75);
        }
        showTiming();
    }
    void select(int t, int b)
    {
        held_ = 0;
        t = mpc::clamp(t, 0, kTracks - 1);
        if (t != track_) b = std::min(b, barsOf(t) - 1);   // a shorter track shows its last bar, not an empty one behind it
        track_ = t; bar_ = mpc::clamp(b, 0, kBarMax - 1);
        showView();
    }

    // A knob value that the plugin did not write itself was turned by the user: lock it to the held steps.
    void readKnobs()
    {
        const uint32_t held = held_;
        for (int k = 0; k <= kLocks; ++k)
        {
            const float n = getNormalised(knob(k));
            if (std::fabs(n - shown_[k]) <= 1e-5f) continue;
            shown_[k] = n;
            if (held == 0) { if (k < kLocks) base_[track_][k] = n; else baseVel_[track_] = getInt(kVel); continue; }
            for (int s = 0; s < kSteps; ++s)
            {
                if (!(held & (1u << s))) continue;
                Step& st = cur(s);
                if (k < kLocks) { st.v[k] = pack(n); st.locks = st.locks | 1u << k; }
                else st.vel = (uint8_t)getInt(kVel);
                edited_ |= 1u << s;
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ audio thread: Q-Links
    // Which parameter a Q-Link turns is up to the user. The MPC only knows fixed ones, so it gets 32 stand-ins, the slots, and
    // each passes its movements on to the parameter that was put there. The numbers are saved: new parameters go at the end.
    static int target(int a)
    {
        static const int p[kTargets] = {-1, kBar, kTune, kAttack, kDecay, kVel, kSend1, kSend2, kSend3, kLength, kRatchet, kRamp, kStart, kLevel, kPan,
                                        kCutoff, kReso, kProb, kCond, kFType, kFEnv, kFDecay, kDrive, kBits, kRate, kEnd, kReverse, kMicro, kSpeed, kSwing, kStretch};
        return p[a];
    }
    static const char* targetId(int a)
    {
        static const char* const p[kTargets] = {"", "bar", "tune", "attack", "decay", "vel", "send1", "send2", "send3", "length", "ratchet", "ramp", "start", "level", "pan",
                                                "cutoff", "reso", "prob", "cond", "ftype", "fenv", "fdecay", "drive", "bits", "rate", "end", "reverse", "micro", "drumspeed", "swing", "stretch"};
        return p[a];
    }
    static const char* targetName(int a)   // the same as in the list of parameters, but needed before that is there
    {
        static const char* const p[kTargets] = {"FREE", "Bar", "Tune", "Attack", "Decay", "Velocity", "Send 1", "Send 2", "Send 3", "Length", "Ratchets", "Ramp", "Start", "Volume", "Pan",
                                                "Cutoff", "Reso", "Probability", "Condition", "Filter Type", "Filter Env", "Env Decay", "Drive", "Bits", "Sample Rate", "End", "Reverse", "Micro Timing", "Track Speed", "Swing", "Stretch"};
        return p[a];
    }
    static void factoryLayout(int (&l)[kSlots], bool before = false)   // before: as it was up to 1.1.3, with Attack and Decay in front
    {
        static const int f[kSlots] = {1, 2, 17, 18, 5, 6, 7, 8, 9, 10, 11, 12, 27, 30, 13, 14, 15, 16, 3, 4, 19, 20, 21, 22, 23, 24, 25, 26, 28, 29, 13, 14};
        std::copy(f, f + kSlots, l);
        if (before) { l[2] = 3; l[3] = 4; l[18] = 17; l[19] = 18; }
    }
    static int stepsOf(const mpc::Param& p)
    {
        using K = mpc::Param::Kind;
        return p.kind == K::Bool ? 2 : p.kind == K::Choice ? (int)p.choices.size() : p.kind == K::Int ? (int)std::lround(p.max - p.min) + 1 : 0;
    }
    // The Bar would go through its 128 bars in 128 clicks of a Q-Link, too fast to go from one bar to the next. It takes 12 clicks
    // for a bar, so the knob stands where it has room for 5 bars down and up, or as far as the first and the last bar.
    static constexpr float kBarTurn = 12.0f / 128.0f;
    float slotPlace(int a) const   // where the knob of a parameter stands
    {
        if (a == 0) return 0.0f;
        if (target(a) == kStretch)   // in the middle of its share
        {
            const int n = stretch::kChoices, c = getInt(kStretch);
            return c == 0 ? 0.0f : c == n - 1 ? 1.0f : ((float)c + 0.5f) / (float)n;
        }
        if (target(a) != kBar) return getNormalised(target(a));
        const int below = getInt(kBar) - 1, above = kBarMax - 1 - below;
        return below <= 5 ? (float)below * kBarTurn : above <= 5 ? 1.0f - (float)above * kBarTurn : 0.5f;
    }
    float barMove(int i, float v)
    {
        float d = v - slotHost_[i];
        int used = -1;
        for (int k = 0; k < kTold; ++k) if (const float x = slotTold_[i][k]; x >= 0.0f && std::fabs(v - x) <= std::fabs(d)) { d = v - x; used = k; }
        for (int k = 0; k <= used; ++k) slotTold_[i][k] = -1.0f;   // it was taken up, so those before it are past, too
        return d;
    }
    void toldSlot(int i, float v)   // the plugin moves this knob: the newest place is the last one
    {
        for (int k = 1; k < kTold; ++k) slotTold_[i][k - 1] = slotTold_[i][k];
        slotTold_[i][kTold - 1] = v;
    }
    void forgetTold() { for (auto& x : slotTold_) for (float& v : x) v = -1.0f; }
    void readSlots()
    {
        const bool choosing = layoutPage();
        for (int i = 0; i < kSlots; ++i)
        {
            const float v = getNormalised(slotAt(i));
            float d = v - slotSeen_[i];
            if (std::fabs(d) <= 1e-5f) continue;
            // After the plugin has moved the knob, the MPC can go on counting from where it was for a while, also back and forth, before it
            // takes up the new place. So all places it can count from are kept, and the smallest movement is the real one (#4).
            if (target(slot_[i]) == kBar) d = barMove(i, v);
            slotSeen_[i] = slotHost_[i] = v;
            dirty_[slotAt(i)].store(false, std::memory_order_release);   // the MPC knows the newest value. A report that still waited would take the knob back to an older one
            const bool again = clock_ - slotAt_[i] < (long long)((target(slot_[i]) == kBar ? 1.0 : 0.7) * sr_);   // the Bar takes many clicks, so a short pause doesn't lose those before it
            slotAt_[i] = clock_;
            if (choosing) { choosePlace(i % kPlaces); continue; }   // LAYOUT: turning a Q-Link chooses it
            const int a = slot_[i];
            if (a == 0) continue;
            const mpc::Param& p = param(target(a));
            const int n = stepsOf(p);
            const bool bar = target(a) == kBar;
            const float turn = bar ? kBarTurn - 2e-4f : 0.0199f;
            if (!bar && (n < 2 || n > 40)) { showN(target(a), v); slotWrote_[i] = v; continue; }
            if (target(a) == kStretch)   // the whole turn, with the same share for each choice
            {
                if (std::fabs(getNormalised(kStretch) - targetWas_[a]) <= 1e-5f) showN(kStretch, (float)std::min(n - 1, (int)(v * (float)n)) / (float)(n - 1));
                slotWrote_[i] = slotPlace(a);
                continue;
            }
            // Few choices: every 2 % of a turn is one of them, instead of half a turn from OFF to ON.
            if (!again) slotMoved_[i] = 0.0f;
            slotMoved_[i] += d;
            int moves = (int)(slotMoved_[i] / turn);
            slotMoved_[i] -= (float)moves * turn;
            // Recorded automation: the parameter has moved itself, or the slot jumps farther than a knob does.
            if (std::fabs(getNormalised(target(a)) - targetWas_[a]) > 1e-5f) moves = 0;
            // While a knob is turned, it stands elsewhere than its parameter. Then a fast turn is a movement too: taken for a place, it let
            // the value jump back, for example 10, 1, 5, 1 (#4).
            else if (!bar && std::fabs(d) > 0.12f && (!again || std::fabs((v - d) * (float)(n - 1) - getNormalised(target(a)) * (float)(n - 1)) <= 0.51f)) { showN(target(a), std::round(v * (float)(n - 1)) / (float)(n - 1)); slotWrote_[i] = getNormalised(target(a)); continue; }
            const int now = (int)std::lround(getNormalised(target(a)) * (float)(n - 1));
            const float to = (float)mpc::clamp(now + moves, 0, n - 1) / (float)(n - 1);
            if (moves != 0) showN(target(a), to);
            if (moves != 0 && std::fabs(slotMoved_[i]) < 0.1f * turn) slotMoved_[i] = 0.0f;   // the way back takes as many clicks
            slotWrote_[i] = slotPlace(a);
            if (!bar) continue;
            // The knob comes to its end long before the last bar. It would stand still there until it rests, so it goes back to the middle.
            const float below = (float)(getInt(kBar) - 1) * kBarTurn + slotMoved_[i], above = (float)(kBarMax - getInt(kBar)) * kBarTurn - slotMoved_[i];
            if ((v < 0.15f && v < below - 0.004f) || (v > 0.85f && 1.0f - v < above - 0.004f)) { setNormalised(slotAt(i), 0.5f); toldSlot(i, 0.5f); slotSeen_[i] = getNormalised(slotAt(i)); slotMiddle_[i].store(true, std::memory_order_release); }
        }
    }
    void rememberTargets()
    {
        for (int a = 1; a < kTargets; ++a) targetWas_[a] = getNormalised(target(a));
    }
    // Slots follow their parameters: at once after another drum, step or layout was chosen, otherwise when the knob rests.
    void showSlots()
    {
        for (int i = 0; i < kSlots; ++i)
        {
            const int a = slot_[i];
            float want = slotPlace(a);
            // Another parameter with the same value: a change too small to notice makes the MPC read the text again.
            if (slotWrote_[i] < 0.0f && std::fabs(getNormalised(slotAt(i)) - want) <= 1e-6f) want += want > 0.5f ? -4e-6f : 4e-6f;
            if (want == slotWrote_[i] && clock_ - slotAt_[i] < (long long)(0.7 * sr_)) continue;
            const bool chosen = slotWrote_[i] < 0.0f;
            if (target(a) == kBar && want == slotWrote_[i] && slotRest_[i] == slotAt_[i]) continue;   // it rests and has said so. Said again and again, the MPC could be taken back while a new turn begins
            slotRest_[i] = slotAt_[i];
            if (const float is = getNormalised(slotAt(i)); a != 0 && !chosen && target(a) == kStretch && std::min(stretch::kChoices - 1, (int)(is * stretch::kChoices)) == getInt(kStretch))
            {
                slotWrote_[i] = want; slotSeen_[i] = is; continue;   // it stands well: slow turns must not start over
            }
            slotWrote_[i] = want;
            // The Bar's knob only moves far or not at all: after a small move, it would not be clear from where the MPC counts on.
            if (const float is = getNormalised(slotAt(i)); !chosen && target(a) == kBar && std::fabs(is - want) <= 0.1f && is != want) want = is + (is > 0.5f ? -4e-6f : 4e-6f);
            if (std::fabs(getNormalised(slotAt(i)) - want) > 1e-6f) { showN(slotAt(i), want); if (target(a) == kBar) toldSlot(i, want); }
            slotSeen_[i] = getNormalised(slotAt(i));
        }
    }
    void layoutChanged() { for (float& w : slotWrote_) w = -1.0f; layCount_.fetch_add(1); }
    void choosePlace(int i) { if (place_ != i) { place_ = i; layCount_.fetch_add(1); } }
    void readLayout()
    {
        if (layoutIn_)   // from the worker: the user's standard or the factory layout
        {
            for (int i = 0; i < kSlots; ++i) slot_[i] = newLayout_[i];
            layoutIn_ = false;
            layoutChanged();
        }
        const int layer = getInt(kLayLayer);
        if (layer != wasLayer_) { wasLayer_ = layer; layCount_.fetch_add(1); }
        for (int i = 0; i < kPlaces; ++i) if (tapped(kPlace1 + i)) choosePlace(i);
        for (int a = 0; a < kTargets; ++a)
        {
            if (!tapped(pickParam(a))) continue;
            slot_[layer * kPlaces + place_] = a;
            place_ = (place_ + 1) % kPlaces;   // on to the next one, so that a whole row can be filled quickly
            layoutChanged();
        }
    }

    void setStep(int s, bool on, int vel)
    {
        Step& st = cur(s);
        if (on) { st.vel = (uint8_t)mpc::clamp(vel, 1, 127); st.locks = 0; }
        st.on = on ? 1 : 0;
        wasOn_[s] = on;
        if (on && bar_ * kSteps + s >= lengthOf(track_) && !locked(bar_ * kSteps + s)) growTo(track_, (bar_ + 1) * kSteps);
        if (getBool(kStep1 + s) != on) show(kStep1 + s, on ? 1.0f : 0.0f);
    }
    // Steps switched on the screen get the track's velocity and no locks.
    void readScreenSteps()
    {
        for (int s = 0; s < kSteps; ++s)
        {
            const bool on = getBool(kStep1 + s);
            if (on != wasOn_[s]) setStep(s, on, baseVel_[track_]);
        }
    }

    // Mute and solo. A drum is on, muted or soloed; as long as one is soloed, only the soloed ones play.
    enum { mOn, mMute, mSolo };
    bool heard(int t) const
    {
        bool solo = false;
        for (const auto& m : mix_) solo = solo || m == mSolo;
        return solo ? mix_[t] == mSolo : mix_[t] == mOn;
    }
    void setMix(int m)
    {
        mix_[track_] = m;
        for (int t = 0; t < kTracks; ++t) if (!heard(t)) stopDrum(t);
        viewCount_.fetch_add(1, std::memory_order_relaxed);
    }
    void flipMute(int t) { mix_[t] = mix_[t] == mMute ? mOn : mMute; viewCount_.fetch_add(1); }   // MIXER: its key MUTE, or its pad
    void stopDrum(int t)   // what still sounds, its ratchets and its MIDI note
    {
        for (int i = 0; i < kTracks * 2; ++i) if (Voice& v = voices_[i]; v.active && v.track == t) fadeOut(v);
        rolls_[t].left = 0; waits_[t * 2].on = waits_[t * 2 + 1].on = false;
        endNote(t, frame_);
    }
    void readMix()
    {
        const int m = mix_[track_];
        // The main encoder pressed in the drum list: mute, solo, on. The MPC flips the parameter with each press, and the plugin leaves
        // it there: putting it back, as with the keys, lost a press that came before the MPC had heard of it.
        if (const bool p = getBool(kMixPress); p != mixPressed_) { mixPressed_ = p; setMix(m == mOn ? mMute : m == mMute ? mSolo : mOn); }
        if (tapped(kMute)) setMix(m == mMute ? mOn : mMute);
        if (tapped(kSolo)) setMix(m == mSolo ? mOn : mSolo);
        // GROUPS page: a group is chosen, then a tap puts a drum in or takes it out.
        for (int g = 0; g < kGroups; ++g) if (tapped(kGroupTap1 + g)) { shownGroup_ = g + 1; viewCount_.fetch_add(1); }
        for (int t = 0; t < kTracks; ++t)
        {
            if (tapped(kMxMute1 + t)) flipMute(t);
            if (tapped(kMxSolo1 + t)) { mix_[t] = mix_[t] == mSolo ? mOn : mSolo; viewCount_.fetch_add(1); }
        }
        for (int t = 0; t < kTracks; ++t)
            if (tapped(kDrumTap1 + t)) { choke_[t] = choke_[t] == shownGroup_ ? 0 : shownGroup_.load(); viewCount_.fetch_add(1); }
    }
    // The groups of a kit are 1 to 32. If they don't fit into 1 to 8, the ones with several drums are counted anew.
    static void fitGroups(int (&g)[kTracks])
    {
        bool fits = true;
        for (int& x : g) { if (x < 0) x = 0; fits = fits && x <= kGroups; }
        if (fits) return;
        int to[kTracks] = {}, next = 0;
        for (int t = 0; t < kTracks; ++t)
            for (int u = 0; u < kTracks && g[t] > 0 && to[t] == 0; ++u)
                if (u != t && g[u] == g[t]) to[t] = u < t ? to[u] : next < kGroups ? ++next : 0;
        std::copy(to, to + kTracks, g);
    }

    // ------------------------------------------------------------------------------------------------ audio thread: song
    // Which pattern stands in row i of the list. The list has no gaps where patterns were deleted.
    int patternAt(int i) const { for (int p = 0; p < kPatterns; ++p) if (patBars_[p] > 0 && i-- == 0) return p; return -1; }
    int rowOf(int pattern) const { int n = 0; for (int p = 0; p < pattern; ++p) n += patBars_[p] > 0; return n; }
    int patternCount() const { return rowOf(kPatterns); }
    bool songPlays() const { return getBool(kSongOn) && partCount_ > 0 && !live_ && (autoRec_ == 0 || autoScope_ == 1); }   // LIVE plays and fills TRACKS
    int songBars() const   // one round: the whole song, or the parts with a loop
    {
        int n = 0;
        const bool loops = anyLoop();
        for (int i = 0; i < partCount_; ++i) if (const Part p = unpackPart(part_[i]); !loops || p.loop) n += p.bars;
        return n;
    }
    static void keepInView(std::atomic<int>& top, int row, int count)
    {
        int v = top;
        if (row >= 0) v = mpc::clamp(v, row - kSongRows + 1, row);
        top = mpc::clamp(v, 0, std::max(0, count - 1));
    }
    void choosePattern(int p) { patSel_ = p; if (p >= 0) keepInView(patTop_, rowOf(p), patternCount()); songView(); }
    void choosePart(int i)
    {
        partSel_ = partCount_ == 0 ? -1 : mpc::clamp(i, 0, partCount_ - 1);
        keepInView(partTop_, partSel_, partCount_);
        barsShown_ = partSel_ < 0 ? 1 : unpackPart(part_[partSel_]).bars;
        if (getInt(kPartBars) != barsShown_) show(kPartBars, (float)barsShown_);
        const int swing = partSel_ < 0 ? 0 : unpackPart(part_[partSel_]).swing;
        partSwingShown_ = swing == 0 ? kNoSwing - 1 : swing;
        if (getInt(kPartSwing) != partSwingShown_) show(kPartSwing, (float)partSwingShown_);
        songView();
    }
    void songView() { viewCount_.fetch_add(1, std::memory_order_relaxed); songCount_.fetch_add(1); }
    void setBars(int n)
    {
        if (partSel_ < 0) return;
        Part p = unpackPart(part_[partSel_]);
        p.bars = mpc::clamp(n, 1, (int)kBarMax);
        part_[partSel_] = packPart(p);
        choosePart(partSel_);
    }
    void setPartSwing(int v)   // below 50 %: each drum keeps the swing it has in the pattern
    {
        if (partSel_ >= 0)
        {
            Part p = unpackPart(part_[partSel_]);
            p.swing = v < kNoSwing ? 0 : std::min(v, 75);
            part_[partSel_] = packPart(p);
        }
        choosePart(partSel_);
    }
    void toggleMute(int t)   // on, muted, solo, on
    {
        if (partSel_ < 0) return;
        Part p = unpackPart(part_[partSel_]);
        const uint32_t bit = 1u << t;
        if (p.solos & bit) p.solos &= ~bit;
        else if (p.mutes & bit) { p.mutes &= ~bit; p.solos |= bit; }
        else p.mutes |= bit;
        part_[partSel_] = packPart(p);
        songView();
    }
    void addPart()   // behind the chosen one, so that several taps build the song from top to bottom
    {
        const int p = patSel_, n = partCount_;
        if (p < 0 || patBars_[p] == 0 || n >= kParts) return;
        const int at = partSel_ < 0 ? n : partSel_ + 1;
        for (int i = n; i > at; --i) part_[i] = part_[i - 1].load();
        part_[at] = packPart({p, patBars_[p], 0});
        partCount_ = n + 1;
        if (at <= songAt_) ++songAt_;
        choosePart(at);
    }
    void removePart(int i)
    {
        const int n = partCount_ - 1;
        if (i < 0 || i > n) return;
        for (int k = i; k < n; ++k) part_[k] = part_[k + 1].load();
        partCount_ = n;
        if (i < songAt_) --songAt_;
        else if (i == songAt_) songRun_ = -1;
    }
    void movePart(int by)
    {
        const int i = partSel_, to = i + by;
        if (i < 0 || to < 0 || to >= partCount_) return;
        const uint64_t v = part_[i];
        part_[i] = part_[to].load(); part_[to] = v;
        if (songAt_ == i) songAt_ = to; else if (songAt_ == to) songAt_ = i;
        choosePart(to);
    }
    void readSong()
    {
        if (const int gone = dropped_)   // the worker deleted a pattern: it leaves the song too
        {
            for (int i = partCount_ - 1; i >= 0; --i) if (unpackPart(part_[i]).pattern == gone - 1) removePart(i);
            choosePart(partSel_);
            if (patSel_ == gone - 1) choosePattern(patternCount() > 0 ? patternAt(std::min(rowOf(gone - 1), patternCount() - 1)) : -1);
            dropped_ = 0;
        }
        if (const int made = created_.exchange(0)) choosePattern(made - 1);
        if (const int edit = toEdit_.exchange(0)) if (const Pattern* p = pat_[edit - 1].load()) editPattern(*p);
        if (const Pattern* p = beatIn_.load(std::memory_order_acquire)) { editPattern(*p); note_ = nBeat; beatIn_.store(nullptr, std::memory_order_release); }
        const int rows = patternCount();
        if (const int d = clicks(patEncoder_, kPatWheel)) if (rows > 0) choosePattern(patternAt(mpc::clamp((patSel_ < 0 ? 0 : rowOf(patSel_)) + d, 0, rows - 1)));
        if (const int d = clicks(partEncoder_, kPartWheel)) choosePart(partSel_ + d);
        for (int i = 0; i < kSongRows; ++i)
        {
            if (tapped(kPatRow1 + i)) if (const int p = patternAt(patTop_ + i); p >= 0) choosePattern(p);
            if (tapped(kPartRow1 + i)) if (partTop_ + i < partCount_) choosePart(partTop_ + i);
        }
        for (int k = 0; k < 2; ++k)   // the arrows go a page back or on
        {
            const int by = k == 0 ? -kSongRows : (int)kSongRows;
            if (tapped(kPatPrev + k) && rows > 0) choosePattern(patternAt(mpc::clamp((patSel_ < 0 ? 0 : rowOf(patSel_)) + by, 0, rows - 1)));
            if (tapped(kPartPrev + k)) choosePart(partSel_ + by);
        }
        for (int i = 0; i < kSongRows; ++i) if (tapped(kPartLoop1 + i) && partTop_ + i < partCount_) { part_[partTop_ + i] = part_[partTop_ + i] ^ 1u << 31; songView(); }
        if (tapped(kPatAdd)) addPart();
        if (tapped(kBarsLess)) setBars(getInt(kPartBars) - 1);
        if (tapped(kBarsMore)) setBars(getInt(kPartBars) + 1);
        if (getInt(kPartBars) != barsShown_) { if (partSel_ < 0) choosePart(-1); else setBars(getInt(kPartBars)); }   // turned with a knob
        const int swing = getInt(kPartSwing);
        if (tapped(kPartSwingLess)) setPartSwing(swing <= kNoSwing ? kNoSwing - 1 : nextSwing(swing, -1));
        else if (tapped(kPartSwingMore)) setPartSwing(swing < kNoSwing ? (int)kNoSwing : nextSwing(swing, 1));
        else if (swing != partSwingShown_) setPartSwing(swing);
        if (tapped(kPartUp)) movePart(-1);
        if (tapped(kPartDown)) movePart(1);
        if (tapped(kPartRemove)) { removePart(partSel_); choosePart(partSel_); }
        for (int t = 0; t < kTracks; ++t) if (tapped(kMuteTap1 + t)) toggleMute(t);
        const bool on = getBool(kSongOn);
        if (on != wasSong_) { wasSong_ = on; songRun_ = -1; dropRolls(); songView(); }
    }
    void editPattern(const Pattern& p)   // onto TRACKS, in place of what is there
    {
        constexpr auto rx = std::memory_order_relaxed;
        for (int i = 0; i < kTracks * kBarMax * kSteps; ++i) { steps_[(size_t)i].on.store(0, rx); steps_[(size_t)i].locks.store(0, rx); }
        for (const SavedStep& x : p.steps)
        {
            Step& s = steps_[x.at];
            s.vel = x.vel; s.locks = x.locks; s.on = 1;
            for (int k = 0; k < kLocks; ++k) s.v[k] = x.v[k];
        }
        for (int t = 0; t < kTracks; ++t) { len_[t] = p.len[t]; speed_[t] = p.speed[t]; swing_[t] = p.swing[t]; }
        show(kOwnLen, (float)p.own); wasOwn_ = p.own != 0;
        show(kRestart, (float)p.restart);
        if (p.grooved) { showGroove(p.feel); endAuto(aStopped); takeCurves(0, p.curves); }   // a beat has none and leaves the page as it is
        endLoop();
        select(track_, 0);
        note_ = nOpened;
    }
    // Where the song is after `run` steps of the MPC's sequence. It starts again after its last part.
    struct Spot { int part; long long step; Part what; };
    // From the last step on, not from the start of the song: so the part that plays goes on when loops, parts or bars change.
    Spot spotAt(long long run) const
    {
        const int n = partCount_;
        const bool fresh = songRun_ < 0 || run < songRun_ || songAt_ >= n;
        int i = fresh ? nextPart(n - 1) : songAt_;
        long long step = fresh ? run : songStep_ + run - songRun_;
        for (bool whole = true;;)
        {
            const Part p = unpackPart(part_[i]);
            if (step < (long long)p.bars * kSteps) return {i, step, p};
            step -= (long long)p.bars * kSteps;
            i = nextPart(i);
            if (whole) { step %= (long long)songBars() * kSteps; whole = false; }   // from the start of a part, a round changes nothing
        }
    }
    int nextPart(int i) const   // after part i. With loops, only the parts with a loop play, in their order
    {
        const int n = partCount_;
        const bool loops = anyLoop();
        for (int k = 1; k <= n; ++k) if (const int to = (i + k) % n; !loops || part_[to] >> 31 & 1) return to;
        return 0;
    }
    bool anyLoop() const { for (int i = 0; i < partCount_; ++i) if (part_[i] >> 31 & 1) return true; return false; }
    void playSong(long long ticks)
    {
        const long long run = ticks / kTicks;
        const Spot s = spotAt(run);
        if (ticks % kTicks == 0)
        {
            if (s.part != playPart_) { for (int t = 0; t < kTracks; ++t) if (s.what.silent() >> t & 1) rolls_[t].left = 0; }
            songRun_ = run; songAt_ = s.part; songStep_ = s.step; songBeat_ = (int)(s.step / 4 & 1);
            playPart_ = s.part; playPartBar_ = (int)(s.step / kSteps) + 1;
        }
        playPart(s, ticks, -1);
        // What plays early can already belong to the next part, where the pattern and its speeds are others.
        for (int v = 0; v < kSpeeds; ++v)
            if (const int size = ticksOf(v), half = size / 2; ticks % size == half) playPart(spotAt((ticks + half) / kTicks), ticks + half, v);
    }
    void playPart(const Spot& s, long long ticks, int early)   // the steps that begin at this tick; early: the speed whose steps are looked at ahead, or -1
    {
        if (const Pattern* p = pat_[s.what.pattern].load()) playPattern(p, s, s.step * kTicks + ticks % kTicks, ticks, early);   // each part starts its pattern anew
    }
    void playBeat(const Pattern* p, long long ticks)
    {
        const Spot s{0, 0, {0, 1, 0}};
        playPattern(p, s, ticks, ticks, -1);
        for (int v = 0; v < kSpeeds; ++v) if (const int size = ticksOf(v), half = size / 2; ticks % size == half) playPattern(p, s, ticks + half, ticks + half, v);
    }
    void playPattern(const Pattern* p, const Spot& s, long long at, long long ticks, int early)
    {
        playing_ = p->grooved ? &p->feel : &feel_;
        for (int t = 0; t < kTracks; ++t)
        {
            const int size = ticksOf(p->speed[t]);
            if ((early >= 0 && p->speed[t] != early) || at % size != 0 || (s.what.silent() >> t & 1) || !heard(t)) continue;
            const Place w = place(at, p->len[t], p->restart, size);
            if (const SavedStep* st = p->at(t, w.at)) hit(t, st, w.pass, ticks, (double)at / kTicks, early >= 0, size, w.off ? s.what.swing ? s.what.swing : swingNow(t, p->swing[t]) : (int)kNoSwing);
        }
    }

    // The groove: 16 steps that make what plays louder or softer, earlier or later. The user's steps stay as they are.
    // The page holds the one of TRACKS. A pattern has its own: CREATE PATTERN and UPDATE store it, EDIT brings it back to the page.
    void readGroove(Feel& f) const
    {
        for (int i = 0; i < kSteps; ++i) { f.groove.vel[i] = (int8_t)getInt(kGrVel1 + i); f.groove.time[i] = (int8_t)getInt(kGrTime1 + i); }
        f.amount = getInt(kGrAmount);
        for (int t = 0; t < kTracks; ++t) f.depth[t] = getInt(kGrDepth1 + t);
        f.finish();
    }
    void showGroove(const Feel& f)
    {
        for (int i = 0; i < kSteps; ++i) { show(kGrVel1 + i, (float)f.groove.vel[i]); show(kGrTime1 + i, (float)f.groove.time[i]); }
        show(kGrAmount, (float)f.amount);
        for (int t = 0; t < kTracks; ++t) show(kGrDepth1 + t, (float)f.depth[t]);
        grLoaded_ = true;                          // the page looks for its name in the list
    }

    void clearAll()   // every step of all tracks, and the lengths; sounds and knob values stay
    {
        constexpr auto rx = std::memory_order_relaxed;
        for (int i = 0; i < kTracks * kBarMax * kSteps; ++i) { steps_[(size_t)i].on.store(0, rx); steps_[(size_t)i].locks.store(0, rx); }
        common_ = kSteps;
        for (auto& n : len_) n = getBool(kOwnLen) ? (int)kSteps : 0;
        for (int t = 0; t < kTracks; ++t) { speed_[t] = kNormal; swing_[t] = kNoSwing; }
        endAuto(aStopped); takeCurves(0, {});
        dropRolls(); endLoop();
        select(track_, 0);
        note_ = nAllCleared;
    }
    void clearTrack()   // the same for the chosen drum
    {
        for (int i = 0; i < kLenMax; ++i) { Step& x = step(track_, 0, i); x.on = 0; x.locks = 0; }
        len_[track_] = kSteps; speed_[track_] = kNormal; swing_[track_] = kNoSwing;
        endAuto(aStopped);
        for (int i = 0; i < automation::kLanes; ++i) if (const int x = lane_a_[0][i].target; x >= 0 && automation::drumOf(x) == track_) dropLane(0, i);
        held_ = 0; dropRolls(); select(track_, 0); showLength();
        note_ = nTrackCleared;
    }
    // A key that deletes for all drums asks first, in red, and does it when it is tapped again. A double tap does not count as a yes.
    enum { sNo, sAll, sBar, sLocks, sReset, kSures };
    bool confirmed(int which)
    {
        if (getInt(kSure) != which) { show(kSure, (float)which); askedAt_ = clock_; note_ = nNone; return false; }
        if ((double)(clock_ - askedAt_) / sr_ <= 0.4) return false;
        show(kSure, 0.0f);
        return true;
    }
    void stepButtons()
    {
        const uint32_t held = held_;
        const int first = __builtin_ctz(held), at = bar_ * kSteps;
        const bool copy = tapped(kCopy), paste = tapped(kPaste), clear = tapped(kClear), unlock = tapped(kUnlock);
        if (!copy && !paste && !clear && !unlock) return;
        edited_ |= held;   // letting go of the pads is no tap now
        if (copy)
        {
            stepClips_ = 0;
            for (int s = 0; s < kSteps; ++s) if (held & (1u << s)) { stepClip_[stepClips_].copyFrom(cur(s)); stepAway_[stepClips_++] = s - first; }
            note_ = nStepCopied;
        }
        if (paste && stepClips_ == 0) note_ = nNoStep;
        else if (paste)
        {
            // One step goes onto every held pad. Several keep their distances and begin at the first held pad.
            auto put = [&](int i, int to) { if (to < lengthOf(track_)) step(track_, 0, to).copyFrom(stepClip_[i]); };
            if (stepClips_ == 1) { for (int s = 0; s < kSteps; ++s) if (held & (1u << s)) put(0, at + s); }
            else for (int i = 0; i < stepClips_; ++i) put(i, at + first + stepAway_[i]);
            note_ = nStepPasted;
        }
        if (clear || unlock)
        {
            for (int s = 0; s < kSteps; ++s) if (held & (1u << s)) { cur(s).locks = 0; if (clear) cur(s).on = 0; }
            note_ = clear ? nStepCleared : nUnlocked;
            if (clear) held_ = 0;   // the steps are gone: knobs are for the whole drum again
        }
        showView();
        showKnobs(held_ != 0 ? &cur(focus_) : nullptr);
    }
    // A key on the screen was tapped. The MPC flips its parameter and says nothing when the finger leaves, so the plugin leaves it on
    // for a moment, in which the screen shows the key pushed in, and then puts it back. Each change by the MPC is a tap, on or off.
    bool tapped(int i)
    {
        const bool on = getBool(i);
        if (statePending_) return false;
        if (on != pushed_[i])
        {
            pushed_[i] = pushMs_ > 0; pushedAt_[i] = nowMs(); if (on) tapSeen(i);
            if (on != pushed_[i]) show(i, pushed_[i] ? 1.0f : 0.0f);
            return true;
        }
        if (on && nowMs() - pushedAt_[i] >= pushMs_) { pushed_[i] = false; show(i, 0.0f); }
        return false;
    }
    void readButtons()
    {
        if (getBool(kStepCopy) != wasStepCopy_)   // on: starts with a new step to copy
        {
            wasStepCopy_ = !wasStepCopy_; copyReady_ = false; note_ = nNone;
            if (held_ != 0) { held_ = 0; showKnobs(nullptr); }
            if (wasStepCopy_ && getBool(kLenMode)) show(kLenMode, 0.0f);
        }
        const bool own = getBool(kOwnLen);
        if (own != wasOwn_)
        {
            wasOwn_ = own;   // nothing else: the switch alone changes no drum
            if (getInt(kSure) == sAll) show(kSure, 0.0f);   // the key means something else now
        }
        // With TRACK, the buttons below work on the shown track only, with ALL on all tracks.
        const int t0 = own ? track_.load() : 0, t1 = own ? t0 + 1 : kTracks;
        if (held_ != 0) stepButtons();   // with a pad held, COPY, PASTE and CLEAR are for that step
        if (tapped(kCopy))
        {
            clipHas_ = 0;   // a shorter drum may not have this bar: PASTE BAR leaves it alone then
            for (int t = t0; t < t1; ++t) { if (own || bar_ * kSteps < lengthOf(t)) clipHas_ |= 1u << t; for (int s = 0; s < kSteps; ++s) clip_[t][s].copyFrom(step(t, bar_, s)); }
            clipBar_ = bar_ + 1; clipTrack_ = own ? t0 : -1; note_ = nCopied;
        }
        if (tapped(kPaste))
        {
            if (clipBar_ == 0) note_ = nNothing;
            else if (locked(bar_ * kSteps)) note_ = nLocked;
            else
            {
                const bool one = own || clipTrack_ >= 0;   // a copied single track can go to another track
                for (int t = one ? track_.load() : 0, end = one ? t + 1 : kTracks; t < end; ++t)
                {
                    const int from = one && clipTrack_ >= 0 ? clipTrack_ : t;
                    if (!(clipHas_ >> from & 1)) continue;
                    for (int s = 0; s < kSteps; ++s) step(t, bar_, s).copyFrom(clip_[from][s]);
                    reachBar(t);
                }
                held_ = 0; showView(); note_ = nPasted;
            }
        }
        if (tapped(kClear) && (own || confirmed(sBar)))   // for one drum it needs no question
        {
            for (int t = t0; t < t1; ++t) for (int s = 0; s < kSteps; ++s) { Step& x = step(t, bar_, s); x.on = 0; x.locks = 0; }
            held_ = 0; showView(); note_ = nCleared;
        }
        if (tapped(kUnlock) && (own || confirmed(sLocks)))   // the steps stay
        {
            for (int t = t0; t < t1; ++t) for (int s = 0; s < kSteps; ++s) step(t, bar_, s).locks = 0;
            showView(); note_ = nBarUnlocked;
        }
        if (tapped(kLiveClear))   // the steps of the chosen drum in all its bars; its settings stay
        {
            for (int i = 0; i < kLenMax; ++i) { Step& x = step(track_, 0, i); x.on = 0; x.locks = 0; }
            held_ = 0; showView(); note_ = nTrackCleared;
        }
        if (tapped(kClearAll) && confirmed(sAll)) { if (own) clearTrack(); else clearAll(); }
        if (tapped(kReset) && confirmed(sReset)) wantFresh_ = true;   // the worker does it
        // The question goes away after 4 seconds, and with the switch to TRACK, where nothing is asked.
        const int asks = getInt(kSure);
        if (asks != sNo && ((double)(clock_ - askedAt_) / sr_ > 4.0 || (own && (asks == sBar || asks == sLocks)))) show(kSure, 0.0f);
        showIfNew(kClearLook, getInt(kSure) == sAll ? 2.0f : own ? 1.0f : 0.0f);   // what its key says
        if (tapped(kDouble))
        {
            const int whole = wholeLen();
            bool fits = true;
            for (int t = t0; t < t1; ++t) fits = fits && lengthOf(t) * 2 <= kLenMax;
            if (!fits) note_ = nFull;
            else
            {
                for (int t = t0; t < t1; ++t)   // each one its own length
                {
                    const int n = lengthOf(t);
                    for (int i = 0; i < n; ++i)
                    {
                        const Step& from = step(t, 0, i);
                        Step& to = step(t, 0, n + i);
                        if (from.on) to.copyFrom(from); else { to.on = 0; to.locks = 0; }
                    }
                    growTo(t, n * 2);
                }
                held_ = 0; showView(); note_ = nDoubled;
                doubleCurves(own ? 1 << track_ : 0xFFFF, whole);
            }
        }
        readKeypad();
        if (tapped(kGroupDown) && group_ > 0) { group_ = group_ - 1; viewCount_.fetch_add(1); }
        if (tapped(kGroupUp) && group_ < kBarMax / kShownBars - 1) { group_ = group_ + 1; viewCount_.fetch_add(1); }
        if (tapped(kTrackDown)) chooseTrack(track_ - 1);
        if (tapped(kTrackUp)) chooseTrack(track_ + 1);
        if (const bool a = tapped(kKey0), b = tapped(kKeyDel); (a || b) && anyBarLoop()) { endLoop(); note_ = nLooped; }   // the display BARS, where the loop sign is
        for (int i = 0; i < kShownBars; ++i)
        {
            if (!tapped(kBarTap1 + i)) continue;
            const int b = group_ * kShownBars + i;
            const bool twice = b == barTap_ && (double)(clock_ - barTapAt_) < 0.4 * sr_;   // two quick taps: this bar loops, or not any more
            barTap_ = twice ? -1 : b; barTapAt_ = clock_;
            select(track_, b);
            if (twice) toggleLoop(b);
        }
    }
    // LENGTH was tapped twice: the keys of the bars become 1 to 8, those below them 9, 0, DELETE and OK, until OK or another double tap.
    // The MPC's own number pad took only one digit.
    void readKeypad()
    {
        const bool open = getBool(kKeypad);
        if (open != keysOpen_) { keysOpen_ = open; typed_ = 0; keyAt_ = clock_; viewCount_.fetch_add(1); }
        if (!open) return;
        if (getBool(kLenMode)) show(kLenMode, 0.0f);   // the taps of the double tap
        const int was = typed_;
        bool any = false;
        auto digit = [&](int d) { any = true; typed_ = typed_ >= 1000 ? typed_.load() : typed_ * 10 + d; };
        for (int i = 0; i < kShownBars; ++i) if (tapped(kBarTap1 + i)) digit(i + 1);
        if (tapped(kGroupDown)) digit(9);
        if (tapped(kKey0)) digit(0);
        if (tapped(kKeyDel)) { any = true; typed_ = typed_ / 10; }
        if (any) keyAt_ = clock_;
        if (typed_ != was) viewCount_.fetch_add(1);
        const bool ok = tapped(kGroupUp);
        if (ok && typed_ > 0) { setLength(std::min(typed_.load(), (int)kLenMax)); held_ = 0; showView(); }
        if (ok || (double)(clock_ - keyAt_) / sr_ > 20.0) closeKeypad();   // forgotten: the bars come back, nothing changes
    }
    void closeKeypad() { if (getBool(kKeypad)) show(kKeypad, 0.0f); if (keysOpen_) { keysOpen_ = false; typed_ = 0; viewCount_.fetch_add(1); } }
    // The main encoder works on a parameter without a meaning of its own (Wheel, Track Wheel). Only its movement counts:
    // one step per click, whatever its size. The MPC adds each click either to the value it reads back or to its own
    // copy, which can be older. So the value stays where the MPC put it, and goes back to the middle only from far out.
    // Then the smaller of the two possible movements is the real one.
    struct Encoder { float last = 0.5f, before = 0.5f; long long at = 0; };
    static int btWheel(int i) { static const int p[4] = {kBtStyleWheel, kBtWheel, kGrWheel, kGrStyleWheel}; return p[i]; }
    int clicks(Encoder& e, int p)
    {
        const float v = getNormalised(p);
        if (v != e.last)
        {
            float d = v - e.last;
            if (std::fabs(v - e.before) < std::fabs(d)) d = v - e.before;
            e.last = e.before = v; e.at = clock_;
            if (v < 0.15f || v > 0.85f) centre(e, p);
            return d > 1e-4f ? 1 : d < -1e-4f ? -1 : 0;
        }
        if (std::fabs(v - 0.5f) > 0.2f && (double)(clock_ - e.at) > 0.7 * sr_) centre(e, p);   // in a pause
        return 0;
    }
    void centre(Encoder& e, int p) { e.before = e.last; showN(p, 0.5f); e.last = getNormalised(p); }
    void hearTrack(int t) { if (getBool(kTrackSound)) audition_.fetch_or(1u << t, std::memory_order_relaxed); }   // a track was chosen: it plays once, unless SETUP says no
    void chooseTrack(int t)
    {
        t = mpc::clamp(t, 0, kTracks - 1);
        if (t == track_) return;
        hearTrack(t);
        select(t, bar_);
    }
    void readSelection()   // the Bar knob, the main encoder and the drum list
    {
        const int turned = getInt(kBars);
        if (turned != lenShown_) turnLength(turned - lenShown_);
        else if (const int typed = getInt(kLenNum); typed != lenShown_) { setLength(typed); if (getBool(kLenMode)) show(kLenMode, 0.0f); }
        if (const int d = clicks(lenEncoder_, kLenWheel))   // one step for a click. Turned fast, it goes on in bars
        {
            const double pause = (double)(clock_ - lenTurnedAt_) / sr_;
            lenTurnedAt_ = clock_; lenFast_ = pause < 0.07 && d == lenWay_ ? lenFast_ + 1 : 0; lenWay_ = d;
            closeKeypad();
            if (getBool(kLenMode)) show(kLenMode, 0.0f);   // turned instead of a pad: the pads set steps again
            if (lenFast_ < 4 || (d < 0 && lenShown_ <= kSteps)) setLength(lenShown_ + d); else turnLength(d * kSteps);
        }
        if (const int d = clicks(fileEncoder_, kWheel)) wheel_.fetch_add(d);
        for (int i = 0; i < 4; ++i) if (const int d = clicks(btEncoder_[i], btWheel(i))) btMoves_[i].fetch_add(d);
        if (const int d = clicks(trackEncoder_, kTrackWheel)) chooseTrack(track_ + d);
        for (int t = 0; t < kTracks; ++t) if (tapped(kTrackTap1 + t)) { hearTrack(t); chooseTrack(t); }
        for (int t = 0; t < kTracks; ++t)
        {
            if (!tapped(kListTap1 + t)) continue;
            const bool twice = t == listTap_ && (double)(clock_ - listTapAt_) < 0.4 * sr_;   // two quick taps on the same drum: its name
            listTap_ = twice ? -1 : t; listTapAt_ = clock_;
            if (twice) { show(kTrNameOpen, 1.0f); continue; }
            hearTrack(t); chooseTrack(t);
        }
        if (getInt(kTrack) != track_) show(kTrack, (float)track_);   // only shows the choice, the MPC can't set it
        const int b = getInt(kBar) - 1;
        if (b != bar_) select(track_, b);
    }

    // ------------------------------------------------------------------------------------------------ audio thread: pads
    // Which step a note belongs to. Until Learn Pads was used: notes 36-51 (chromatic pads), or the default notes of
    // pads 1-16 on a plugin track.
    static int scaleNote(int s) { static const int n[kSteps] = {72, 74, 76, 77, 79, 81, 83, 84, 86, 88, 89, 91, 93, 95, 96, 98}; return n[s]; }
    int padOf(int note) const
    {
        const bool learned = noteMap_[0] >= 0;
        for (int s = 0; s < kSteps; ++s)
            if (learned ? noteMap_[s] == note : (note == 36 + s || note == scaleNote(s))) return s;
        return -1;
    }
    uint32_t sameName(int note) const   // the pads that the MPC lights together with this one: C with every C and so on
    {
        uint32_t pads = 0;
        for (int s = 0; s < kSteps; ++s)
        {
            const int n = noteMap_[0] >= 0 ? noteMap_[s].load() : note < 52 ? 36 + s : scaleNote(s);
            if ((n - note) % 12 == 0) pads |= 1u << s;
        }
        return pads;
    }
    void handlePad(const mpc::MidiEvent& ev)
    {
        if (cameBack(ev)) return;
        if (ev.isAllNotesOff()) liveLetGo();   // NOTE REPEAT ends too
        if (ev.isAllNotesOff()) { if (held_ != 0) { held_ = 0; showKnobs(nullptr); } return; }
        if (!ev.isNoteOn() && !ev.isNoteOff()) return;
        const int note = ev.note();
        if (getBool(kLearn)) { if (held_ != 0) { held_ = 0; showKnobs(nullptr); } if (ev.isNoteOn()) learn(note); else for (Hand& h : hand_) h.up(note); return; }
        learnAt_ = 0;
        const int s = padOf(note);
        if (padsMute() && ev.isNoteOn())   // MIX/FX with PADS on MUTE, also while LIVE is on. Letting go is for what was pressed before, on another page
        {
            lastNote_ = note; lastChannel_ = ev.channel() & 15; lastPad_ = s;
            if (s < 0) return;
            flipMute(s);
            flash_ = sameName(note);
            padEvents_.fetch_add(1, std::memory_order_release);
            return;
        }
        if (live_ && !songPage() && !getBool(kLenMode) && !getBool(kStepCopy))   // LIVE: any pad plays the chosen drum, or each pad its own
        {
            if (getBool(kLivePads)) { if (ev.isNoteOn()) { lastNote_ = note; lastPad_ = s; } if (s < 0) return; }   // another bank of pads
            if (liveEvents_ < kLiveEvents) live_ev_[liveEvents_++] = {ev.sampleOffset, note, ev.isNoteOn() ? (getBool(kFullVel) ? 127 : std::max(1, (int)ev.velocity())) : 0};
            flash_ = sameName(note);
            padEvents_.fetch_add(1, std::memory_order_release);
            return;
        }
        if (ev.isNoteOff()) for (Hand& h : hand_) h.up(note);
        if (ev.isNoteOn()) { lastNote_ = note; lastChannel_ = ev.channel() & 15; lastPad_ = s; }
        if (songPage() && !(s >= 0 && held_ >> s & 1)) return;   // there, the pads do nothing: the mutes are keys on the screen
        if (s < 0) return;
        flash_ = sameName(note);
        padEvents_.fetch_add(1, std::memory_order_release);
        const uint32_t bit = 1u << s;
        if (ev.isNoteOn() && padsPlay()) { liveSound(s, getBool(kFullVel) ? 127 : std::max(1, (int)ev.velocity()), nullptr); return; }   // the page LIVE with 16 TRACKS, LIVE off: only to be heard
        if (ev.isNoteOn() && getBool(kLenMode))   // LENGTH was tapped: this pad is the last step
        {
            show(kLenMode, 0.0f);
            setLength(bar_ * kSteps + s + 1);
            note_ = nLength;
            return;
        }
        if (ev.isNoteOn() && locked(bar_ * kSteps + s)) { note_ = nLocked; return; }
        if (getBool(kStepCopy))   // the first pad is the step to copy, the ones after it are where it goes
        {
            if (ev.isNoteOn()) copyTap(s);
            else held_ = held_ & ~bit;
            return;
        }
        if (ev.isNoteOn())
        {
            edited_ &= ~bit; fresh_ &= ~bit;
            if (!cur(s).on) { setStep(s, true, getBool(kFullVel) ? 127 : ev.velocity()); fresh_ |= bit; }
            if (getBool(kPadSound))   // as if it was played live: with the velocity of the hit, and with the locks of the step
            {
                Hit h;
                hitOf(track_, &cur(s), h, time_);
                const float vel = getBool(kFullVel) ? 127.0f : (float)std::max(1, (int)ev.velocity());
                const double len = lengthInSteps((int)std::lround(h.v[lLength])) * stepFrames_;
                hitAt_[track_] = time_; ++hitNo_[track_];
                choke(track_);
                startVoice(track_, h, vel, len);
                playNote(track_, h, vel, len > 0 ? len : stepFrames_);
                padHit_ = bar_ * kSteps + s; padHitAt_ = clock_; padDrum_ = track_;
            }
            pressedAt_[s] = clock_;
            held_ = held_ | bit;
            focus_ = s;
            showKnobs(&cur(s));
        }
        else if (held_ & bit)
        {
            held_ = held_ & ~bit;
            // A short tap on a step that was already on, with no knob turned, clears it.
            const bool tap = (double)(clock_ - pressedAt_[s]) < 0.4 * sr_;
            if (tap && !(edited_ & bit) && !(fresh_ & bit)) setStep(s, false, 0);
            if (held_ == 0) { showKnobs(nullptr); return; }
            int f = focus_;
            if (f == s) for (f = 0; !(held_ & (1u << f)); ++f) {}
            focus_ = f; showKnobs(&cur(f));
        }
    }
    // Who plays the pads in time hits them just before their step comes. It must not sound twice then.
    bool playedByHand(int t, int at) const { return at == padHit_ && t == padDrum_ && (double)(clock_ - padHitAt_) < 0.1 * sr_; }
    // ------------------------------------------------------------------------------------------------ audio thread: LIVE
    // While LIVE is on, Steg runs, with the MPC or on its own, and any pad plays the chosen drum and sets a step where the drum is now.
    // A step holds one hit. What lies between two steps becomes Micro Timing, and what is closer together than the steps Ratchets.
    static int gridTicks(int choice) { static const int n[7] = {0, 96, 48, 24, 12, 32, 16}; return n[mpc::clamp(choice, 0, 6)]; }
    void readLive(bool mpcPlays)
    {
        // STOP on the MPC ends LIVE too. If the MPC stood still, the transport doesn't change, but the MPC prepares its plugins anew at
        // each STOP (seen on a Live II, see NOTES.md of open-mpc/mpc-vst-plugins). When PLAY did that, the MPC would run a moment later.
        if (mpcPlays) stopAt_ = -1;
        if (live_ && ((wasMpc_ && !mpcPlays) || (stopAt_ >= 0 && (double)(clock_ - stopAt_) > 0.06 * sr_))) { show(kLive, 0.0f); stopAt_ = -1; }
        if (!live_) stopAt_ = -1;
        wasMpc_ = mpcPlays;
        const bool on = getBool(kLive);
        if (on != live_)
        {
            live_ = on; songRun_ = -1; liveWait_ = on && getBool(kLiveCountIn) ? 4.0 : 0.0; liveShow_ = on && liveWait_ > 0.0 ? 4 : 0;
            liveLetGo();
            takeUntil_ = -1e9;
            if (held_ != 0) { held_ = 0; showKnobs(nullptr); }
            if (on) { liveFollows_ = !getBool(kFollow); if (liveFollows_) show(kFollow, 1.0f); }   // the bars and pads go along, and afterwards it is as before
            else if (liveFollows_) { liveFollows_ = false; show(kFollow, 0.0f); }
            if (on) { closeKeypad(); if (getBool(kStepCopy)) show(kStepCopy, 0.0f); if (getBool(kLenMode)) show(kLenMode, 0.0f); note_ = nNone; }
            else liveEvents_ = 0;
        }
        if (const bool mute = getBool(kMxPads); mute != mixPads_) { mixPads_ = mute; mixPage_.tapAt = nowMs(); }   // a key of that page: so it is on the screen
        if (const bool each = getBool(kLivePads); each != liveEach_) { livePage_.tapAt = nowMs(); liveEach_ = each; liveLetGo(); takeUntil_ = -1e9; }
        if (track_ != liveTrack_) { liveTrack_ = track_; if (!liveEach_) { hand_[0].from = -1; takeUntil_ = -1e9; } }   // another drum: another take
        if (!getBool(kFollow)) liveFollows_ = false;   // switched off by hand
        if (!live_ || run_ < 0) liveBeat_ = 0;
    }
    // What is held on the pads, for each drum that they play: only the first one while all pads play the chosen drum.
    struct Hand
    {
        uint64_t down[2] = {}; int vel = 100, earlyVel = 0; long long from = -1, earlyAt = -1000000; bool pending = false;
        bool held() const { return (down[0] | down[1]) != 0; }
        void up(int note) { down[note >> 6 & 1] &= ~(1ull << (note & 63)); }
    };
    int drumOf(const Hand& h) const { return liveEach_ ? (int)(&h - hand_) : track_.load(); }
    bool liveHeld() const { for (const Hand& h : hand_) if (h.held()) return true; return false; }
    void liveLetGo() { for (Hand& h : hand_) h = Hand(); }
    bool playedLive(int t, long long due) const { for (const Skip& x : skip_) if (x.track == t && x.due == due) return true; return false; }
    void skipOnce(int t, long long due) { skip_[skips_++ % kSkips] = {t, due}; }   // it was heard from the pad already
    void liveNotes()
    {
        const int n = liveEvents_;
        liveEvents_ = 0;
        const int every = gridTicks(getInt(kLiveRepeat));
        for (int i = 0; i < n; ++i)
        {
            const LiveEvent& e = live_ev_[i];
            const int pad = liveEach_ ? padOf(e.note) : 0;
            if (pad < 0) continue;
            Hand& h = hand_[pad];
            if (e.vel == 0) { h.up(e.note); if (!h.held()) h.from = -1; continue; }
            const bool more = h.held();
            h.down[e.note >> 6 & 1] |= 1ull << (e.note & 63); h.vel = e.vel;
            if (!more) h.from = -1;
            if (run_ < 0 || liveWait_ > 0.0)   // LIVE or the MPC counts in, or starts right now: a hit just before the first step belongs to it
            {
                liveSound(drumOf(h), e.vel, nullptr);
                h.earlyAt = clock_ + e.at; h.earlyVel = e.vel;
                continue;
            }
            const double now = std::max(0.0, (time_ + e.at / stepFrames_) * kTicks);
            if (every == 0) { liveTap(drumOf(h), now, gridTicks(getInt(kLiveGrid)), e.vel, true); continue; }
            if (more && !h.pending) continue;   // the hits go on, now with this velocity
            const long long last = (long long)std::floor(now / every) * every;
            if (now - last < every * 0.3) { h.pending = false; liveRepeat(h, last, every); }   // a bit late: at once
            else h.pending = true;                                                            // else with the grid
        }
    }
    void liveTick(long long ticks, int at)
    {
        if (!live_) return;
        if (liveWait_ > 0.0)   // COUNT-IN while the MPC plays: LIVE begins with the next bar
        {
            const long long bar = kSteps * kTicks, in = ticks % bar;
            if (in != 0)
            {
                const int left = (int)((bar - in + kNormal * kTicks - 1) / (kNormal * kTicks));
                liveShow_ = left;
                if (in % (kNormal * kTicks) == 0 && clicks_ < kClicks) click_[clicks_++] = {at, false};
                return;
            }
            liveWait_ = 0.0; liveShow_ = 0;
        }
        if (ticks % (kNormal * kTicks) == 0)
        {
            liveBeat_ = (int)(ticks / (kNormal * kTicks) % 4);
            if (getBool(kLiveClick) && clicks_ < kClicks) click_[clicks_++] = {at, ticks % (kSteps * kTicks) == 0};
        }
        const int every = gridTicks(getInt(kLiveRepeat));
        for (Hand& h : hand_)
        {
            if ((double)(clock_ + at - h.earlyAt) < 0.15 * sr_) liveTap(drumOf(h), (double)ticks, 1, h.earlyVel, false);
            else if (every > 0 && ticks % every == 0 && (h.held() || h.pending)) { h.pending = false; liveRepeat(h, ticks, every); }
            h.earlyAt = -1000000;
        }
    }
    void liveSound(int t, int vel, const Step* st, double late = 0.0)   // with the locks that the step has from before; late: in frames, for NOTE REPEAT with swing and groove
    {
        Hit h;
        hitOf(t, st, h, time_ + late / stepFrames_);
        const double len = lengthInSteps((int)std::lround(h.v[lLength])) * stepFrames_ * ticksOf(speed_[t]) / kTicks;
        rolls_[t].left = 0;
        for (int i = t * 2; i < t * 2 + 2; ++i) if (waits_[i].on && !waits_[i].live && waits_[i].in < 0.1 * sr_) waits_[i].on = false;   // the step that this hit was meant for
        if (late >= 1.0)   // as a step that waits for its swing
        {
            Roll x;
            x.hit = h; x.hit.vel = vel; x.hit.v[lLength] = (float)len; x.hit.v[lRamp] = 0.0f; x.count = 1; x.every = len > 0 ? len : stepFrames_; x.next = x.every; x.index = 1; x.left = 0;
            Wait* w = &waits_[t * 2];
            const int i = w[0].on ? 1 : 0;
            if (w[i].on) begin(t * 2 + i);
            w[i] = {true, late, x, true};
            return;
        }
        if (t == 0) beats_.fetch_add(1, std::memory_order_relaxed);
        litHits_[t].fetch_add(1, std::memory_order_relaxed);
        hitAt_[t] = time_ + frame_ / stepFrames_; ++hitNo_[t];
        choke(t);
        startVoice(t, h, (float)vel, len);
        playNote(t, h, (float)vel, len > 0 ? len : stepFrames_);
    }
    double liveShift(int t, long long due, bool off, int vel, int size) const   // how much later the step plays through swing and groove, in steps
    {
        double x = off ? (swing_[t] - kNoSwing) * 0.02 : 0.0;
        if (const float depth = feel_.drum[t]; depth > 0.0f) x += beats::at(feel_.groove, (double)due / kTicks, vel, depth).shift * kTicks / size;
        return x;
    }
    double liveLate(int t, long long due, int vel, int size) const { return std::max(0.0, liveShift(t, due, place(due, t).off, vel, size)) * stepFrames_ * size / kTicks; }   // in frames
    float ownOf(const Step& st, int t, int k) const { return param(lockParam(k)).toPlain(st.locks >> k & 1 ? unpack(st.v[k]) : base_[t][k].load()); }
    void lockTo(Step& st, int k, float plain) { st.v[k] = pack(param(lockParam(k)).toNormalised(plain)); st.locks = st.locks | 1u << k; }
    void freeLock(Step& st, int k) { st.locks = st.locks & ~(1u << k); }
    void showStep(int t, int at)
    {
        const int s = at % kSteps;
        if (t != track_ || at / kSteps != bar_) return;
        const bool on = step(track_, 0, at).on != 0;
        wasOn_[s] = on;
        if (getBool(kStep1 + s) != on) show(kStep1 + s, on ? 1.0f : 0.0f);
    }
    void takeGoesOn() { takeUntil_ = nowMs() + std::max(2000.0, (kSteps + 2) * stepFrames_ * 1000.0 / sr_); note_ = nNone; }
    void share(Step& st, int t, int count, int length)   // Ratchets, evenly over a Length, which is a choice of its knob: 5 = 1 STEP
    {
        lockTo(st, lRatchet, (float)count);
        if (length != 5 || ownOf(st, t, lLength) != 0.0f) lockTo(st, lLength, (float)length);
        if (ownOf(st, t, lMicro) != 0.0f) lockTo(st, lMicro, 0.0f);
    }
    void renew(Step& st, int vel)   // one hit, on the step; what else is locked stays
    {
        st.vel = (uint8_t)vel;
        if (!st.on) st.locks = 0;
        for (int k : {(int)lRatchet, (int)lMicro}) freeLock(st, k);
        st.on = 1;
    }
    // Sets the step for a hit. now: where it was, in ticks; grid: 0 = leave it there.
    void liveTap(int t, double now, int grid, int vel, bool sound, bool repeat = false, double late = 0.0)   // late: how much later NOTE REPEAT sounds it, in frames
    {
        const int size = ticksOf(speed_[t]);
        const double to = grid > 0 ? std::floor(now / grid + 0.5) * grid : now;
        long long i = (long long)std::floor(to / size);
        double micro = to / size - (double)i;
        const bool free = grid == 0 || micro > 1e-6;
        if (free)   // between two steps: the nearer one, counting where swing and groove put them
        {
            auto away = [&](long long k) { return to / size - (double)k - liveShift(t, k * size, place(k * size, t).off, vel, size); };
            const double a = away(i), b = away(i + 1);
            if (std::fabs(b) < std::fabs(a) - 0.01) { ++i; micro = b; } else micro = a;
            micro = mpc::clamp(micro, -0.5, 0.5);
        }
        const int at = place(i * size, t).at;
        Step& st = step(t, 0, at);
        if (sound) liveSound(t, vel, st.on ? &st : nullptr, late > 0.0 ? late : repeat && !free ? liveLate(t, i * size, vel, size) : 0.0);
        auto move = [&](double m) { if (free || m != 0.0) lockTo(st, lMicro, (float)(m * 100.0)); else freeLock(st, lMicro); };
        if (!st.on) { st.locks = 0; st.vel = (uint8_t)vel; move(micro); st.on = 1; }
        else if (ownOf(st, t, lRatchet) < 1.5f)
        {
            const double was = ownOf(st, t, lMicro) * 0.01, first = std::min(was, micro);
            if (std::fabs(micro - was) < 0.3) { st.vel = (uint8_t)vel; move(micro); }   // the same hit again
            else { share(st, t, 2, 5); if (first != 0.0) lockTo(st, lMicro, (float)(first * 100.0)); }
        }
        skipOnce(t, i * size);
        showStep(t, at); takeGoesOn();
    }
    // NOTE REPEAT: a hit on its grid. Where it is finer than the steps of the drum, a group of hits becomes Ratchets as soon as that is exact.
    void liveRepeat(Hand& h, long long now, int every)
    {
        const int t = drumOf(h), size = ticksOf(speed_[t]), vel = h.vel;
        if (h.from < 0) h.from = now;
        int steps = 1;
        if (every < size) while (steps < 4 && size * steps % every != 0) ++steps;
        const int whole = size * steps, count = whole / every;
        const long long from = now - now % whole;
        const int at = place(from, t).at, nth = (int)((now - from) / every);
        const double late = liveLate(t, from, vel, size);
        if (every >= size || whole % every != 0 || count > 16 || at + steps > lengthOf(t) || place(from + whole - 1, t).at != at + steps - 1) { liveTap(t, (double)now, every, vel, true, true); return; }
        Step& st = step(t, 0, at);
        const bool there = st.on && std::lround(ownOf(st, t, lRatchet)) == count && (steps == 1 || std::lround(ownOf(st, t, lLength)) == steps + 4) && std::fabs(ownOf(st, t, lMicro)) < 0.5f;
        if (there || nth == 0 || (steps == 1 && h.from <= from))
        {
            const double next = liveLate(t, from + whole, vel, size);
            if ((double)(nth * every) + (late - next) / stepFrames_ * kTicks < whole - 0.05) liveSound(t, vel, st.on ? &st : nullptr, late);   // the next step ends the Ratchets of a swung one
            if (nth == 0) { if (there) st.vel = (uint8_t)vel; else { if (st.locks >> lRatchet & 1) freeLock(st, lLength); renew(st, vel); } }
            else if (!there)   // as much of the step as there are hits, if a Length fits; otherwise the whole step
            {
                int length = 1;
                while (length < 5 && (lengthInSteps(length) * count < nth + 1 || std::fmod(lengthInSteps(length) * count, 1.0) != 0.0)) ++length;
                share(st, t, (int)std::lround(lengthInSteps(length) * count), length);
            }
            skipOnce(t, from);
            for (int k = 1; k < steps; ++k) if (there) skipOnce(t, from + k * size);
            showStep(t, at); takeGoesOn();
            return;
        }
        if (nth < count - 1 || h.from > from) { liveTap(t, (double)now + late / stepFrames_ * kTicks, late > 0.0 ? 0 : every, vel, true, true, late); return; }
        liveSound(t, vel, nullptr, late);   // the last one of the group: now it is complete
        for (int k = 1; k < steps; ++k) { Step& x = step(t, 0, at + k); x.on = 0; x.locks = 0; showStep(t, at + k); }
        share(st, t, count, steps + 4);
        takeGoesOn();
    }
    bool liveCounts(double beats, double bpm)   // COUNT-IN while the MPC stands still: four beats, always with clicks, then Steg starts
    {
        if (!live_ || liveWait_ <= 0.0) return false;
        const double was = liveWait_;
        liveWait_ -= beats;
        for (int m = 4; m >= 1; --m) if (m <= was + 1e-9 && m > liveWait_ + 1e-9 && clicks_ < kClicks) click_[clicks_++] = {std::max(0, (int)((was - m) * 60.0 / bpm * sr_)), m == 4};
        if (liveWait_ > 1e-6) { liveShow_ = (int)std::ceil(liveWait_ - 1e-6); return true; }
        liveWait_ = 0.0; liveShow_ = 0;
        return false;
    }
    void liveClicks(mpc::ProcessContext& ctx)   // the metronome, after everything else, so that it changes nothing in the mix
    {
        if (clicks_ == 0 && clickEnv_ < 1e-4f) return;
        const float loud = 0.5f * std::pow(get(kLiveLoud) * 0.01f, 2.0f), fall = (float)std::exp(-1.0 / (0.008 * sr_));
        for (int i = 0, c = 0; i < ctx.numFrames; ++i)
        {
            if (c < clicks_ && click_[c].at <= i) { clickPhase_ = 0.0; clickStep_ = 6.283185307 * (click_[c].first ? 1760.0 : 1175.0) / sr_; clickEnv_ = click_[c].first ? 1.0f : 0.7f; ++c; }
            if (clickEnv_ < 1e-4f) continue;
            const float x = (float)std::sin(clickPhase_) * clickEnv_ * loud;
            clickPhase_ += clickStep_; clickEnv_ *= fall;
            ctx.outputs[0][i] += x; ctx.outputs[1][i] += x;
        }
    }
    void copyTap(int s)
    {
        if (!copyReady_)
        {
            if (!cur(s).on) { note_ = nNoSource; return; }
            stepClip_[0].copyFrom(cur(s)); stepAway_[0] = 0; stepClips_ = 1;
            copyReady_ = true; note_ = nStepCopied;
            return;
        }
        reachBar(track_);
        cur(s).copyFrom(stepClip_[0]);
        showView(); note_ = nStepPasted;
    }
    void learn(int note)
    {
        const int at = learnAt_;
        for (int s = 0; s < at; ++s) if (learnNotes_[s] == note) return;   // the same pad twice
        learnNotes_[at] = note;
        if (at + 1 < kSteps) { learnAt_ = at + 1; return; }
        for (int s = 0; s < kSteps; ++s) noteMap_[s] = learnNotes_[s];
        learnAt_ = 0;
        show(kLearn, 0.0f);
    }

    // ------------------------------------------------------------------------------------------------ audio thread: sound
    // The loader puts a finished sound in pending_; the replaced one goes to bin_, which the loader empties.
    bool binHasRoom() const { return binW_.load(std::memory_order_relaxed) - binR_.load(std::memory_order_acquire) < kBin; }
    void retire(Sound* s)
    {
        if (!s) return;
        for (Voice& v : voices_) if (v.snd == s) { v.active = false; v.snd = nullptr; }
        const uint32_t w = binW_.load(std::memory_order_relaxed);
        bin_[w % kBin] = s;
        binW_.store(w + 1, std::memory_order_release);
    }
    void takeSounds()
    {
        for (int t = 0; t < kTracks; ++t)
            if (pending_[t].load(std::memory_order_relaxed) && binHasRoom())
                if (Sound* s = pending_[t].exchange(nullptr, std::memory_order_acq_rel)) { seen_[t].store(nullptr); retire(sound_[t]); sound_[t] = s; }   // in this order: see stretchLoop()
        if (dropTrial_.load(std::memory_order_acquire))
        {
            for (int t = 0; t < kTracks; ++t) if (trial_[t] && binHasRoom()) { retire(trial_[t]); trial_[t] = nullptr; }
            bool left = false;
            for (Sound* s : trial_) left = left || s;
            if (!left) dropTrial_.store(false, std::memory_order_release);
        }
        else for (int t = 0; t < kTracks; ++t)
            if (pendingTrial_[t].load(std::memory_order_relaxed) && binHasRoom())
                if (Sound* s = pendingTrial_[t].exchange(nullptr, std::memory_order_acq_rel)) { retire(trial_[t]); trial_[t] = s; }
        if (pendingPreview_.load(std::memory_order_relaxed) && binHasRoom())
            if (Sound* s = pendingPreview_.exchange(nullptr, std::memory_order_acq_rel)) { retire(preview_); preview_ = s; previewPos_ = 0.0; }
        takeCopies();
    }
    // ---- Stretch. The stretch thread decides what is in copy_ and hands over one copy at a time; the audio thread puts it in its
    // place. A copy that still sounds may ring out (old_), then the loader deletes it like all sounds.
    static constexpr float kDuck = 0.35f;   // about 9 dB quieter
    static constexpr int kCopies = 48, kOld = 12;
    struct Copy { stretch::Key key; Sound* sound = nullptr; };
    struct Order { int slot; Copy copy; };
    int stretchOf(float n) const { return (int)std::lround(param(kStretch).toPlain(n)); }
    int tuneOf(float n, const Sound& s) const { return (int)std::lround((param(kTune).toPlain(n) + s.tune) * 100.0f); }
    // What is stretched is the part between Start and End of the drum. A step that locks Start or End plays its place in that, so that
    // a loop can be cut into slices that all keep its speed. A step with another Stretch than its drum stretches its own part.
    // The numbers are 0..1, as they are stored.
    stretch::Key keyOf(int t, const Sound& s, float stretchN, float tuneN, float startN, float endN, int tempo) const
    {
        auto cut = [&](float a, float b) { return cutOf(s, param(kStart).toPlain(a), param(kEnd).toPlain(b)); };
        const int choice = stretchOf(stretchN);
        Cut c = cut(startN, endN);
        size_t whole = c.to - c.from;
        if (choice == stretchOf(base_[t][lStretch]))
            if (const Cut d = cut(base_[t][lStart], base_[t][lEnd]); d.to > d.from)
            {
                whole = d.to - d.from;
                if (c.from >= d.from && c.to <= d.to) c = d;
            }
        return {s.id, choice, tuneOf(tuneN, s), tempo, c.from, c.to, whole};
    }
    const Copy* stretched(const stretch::Key& k, bool other) const   // the best copy that is there; other = also of another part
    {
        const Copy* best = nullptr;
        int off = 1 << 30;
        for (const Copy& c : copy_)
            if (c.sound && c.key.sound == k.sound && c.key.choice == k.choice && (other || c.key.samePart(k)))
                if (const int d = std::abs(c.key.tune - k.tune) + std::abs(c.key.tempo - k.tempo) + (c.key.samePart(k) ? 0 : 1 << 28); d < off) { off = d; best = &c; }
        return best;
    }
    static int tempoOf(float bpm) { return (int)std::lround(bpm * 100.0f); }
    void takeCopies()
    {
        for (int t = 0; t < kTracks; ++t) seen_[t].store(sound_[t], std::memory_order_seq_cst);
        int room = -1;
        for (int i = 0; i < kOld; ++i)
        {
            if (Sound* s = old_[i])
            {
                bool sounds = false;
                for (const Voice& v : voices_) sounds = sounds || (v.active && v.snd == s);
                if (!sounds && binHasRoom()) { retire(s); old_[i] = nullptr; }
            }
            if (!old_[i]) room = i;
        }
        Order* o = room < 0 ? nullptr : order_.exchange(nullptr, std::memory_order_acq_rel);
        if (!o) return;
        old_[room] = copy_[o->slot].sound;
        copy_[o->slot] = o->copy;
        orderDone_.store(o, std::memory_order_release);
    }
    static constexpr double kSoft = 0.010;   // seconds: every sound ends with this fade, and begins with it where Start cuts into the sample
    void fadeOut(Voice& v, float step) { if (v.active && v.fadeStep == 0.0f) v.fadeStep = step; }
    void fadeOut(Voice& v) { fadeOut(v, -1.0f / (0.003f * (float)sr_)); }   // 3 ms: another hit takes its place

    float levelOf(int t) const { return param(kLevel).toPlain(base_[t][lLevel].load(std::memory_order_relaxed)) * 0.01f; }
    template <typename S> void hitOf(int t, const S* s, Hit& h, double when) const   // when: in steps, for the LFOs
    {
        float by[kLocks + 1] = {};
        const uint32_t moved = lfoSum(t, when, true, by);
        for (int k = 0; k < kLocks; ++k)
        {
            const bool own = s && (s->locks & (1u << k));
            h.n[k] = own ? unpack(s->v[k]) : base_[t][k].load();
            const float n = own ? h.n[k] : baseNow(t, k);
            h.v[k] = param(lockParam(k)).toPlain(moved >> k & 1 ? mpc::clamp(n + by[k], 0.0f, 1.0f) : n);
        }
        h.vel = mpc::clamp((s ? (int)s->vel : 100) + (int)std::lround(by[kLocks] * 127.0f), 1, 127);
        h.locks = s ? (uint32_t)s->locks : 0u;
        h.ownLevel = h.locks >> lLevel & 1;
    }
    static double lengthInSteps(int choice)   // 0 = ring out
    {
        static const double part[6] = {0.0, 0.125, 0.25, 0.5, 0.75, 1.0};
        return choice < 6 ? part[std::max(0, choice)] : choice - 4;
    }
    static bool conditionMet(int c, long long pass)   // pass 0 = the first time
    {
        if (c <= 0) return true;
        if (c == 1) return pass == 0;
        if (c == 2) return pass != 0;
        for (int b = 2, i = 3; b <= 8; i += b, ++b) if (c < i + b) return pass % b == c - i;
        return true;
    }

    void stopClock() { for (Skip& x : skip_) x.track = -1; run_ = -1; songRun_ = -1; tick_ = 0; for (long long& e : earlyAt_) e = -1; jumped_ = false; expected_ = -1.0; }
    // The MPC's sequence can be shorter than the pattern: when it loops, the pattern goes on, in step with the MPC's bars.
    // So run_ counts steps from where Play was pressed and never goes back. Returns false if this step has been played.
    bool nextStep(long long k, long long now)
    {
        if (run_ < 0) { run_ = first_ = k; jumped_ = false; ++plays_; loopStarts(); }
        else if (jumped_)
        {
            jumped_ = false;
            const bool sameSpot = (run_ - k) % kSteps == 0 && now - stepAt_ < (long long)(stepFrames_ * 0.5);   // the end of the loop is its start
            if (sameSpot) { lastK_ = k; return false; }
            long long r = run_ + 1;
            while ((r - k) % kSteps != 0) ++r;
            run_ = r;
        }
        else if (k <= lastK_) return false;
        else run_ += k - lastK_;
        lastK_ = k; stepAt_ = now;
        return true;
    }
    void playTick(long long ticks)
    {
        playing_ = &feel_;
        if (const Pattern* b = beat_.load(std::memory_order_acquire)) { playBeat(b, ticks); return; }
        if (songPlays()) { playSong(ticks); return; }
        for (int t = 0; t < kTracks; ++t)
        {
            const int size = ticksOf(speed_[t]), over = (int)(ticks % size);
            if (over != 0 && over != size / 2) continue;
            const bool ahead = over != 0;   // half a step before the next one: only what plays early
            const long long due = ticks + over;
            const Place w = place(due, t);
            const Step& st = step(t, 0, w.at);
            if (st.on && heard(t) && !playedByHand(t, w.at) && !playedLive(t, due)) hit(t, &st, w.loop ? loopPass(due, t, w.at) : w.pass - place(first_ * kTicks, lengthOf(t), getInt(kRestart), size).pass, due, (double)due / kTicks, ahead, size, w.off ? swingNow(t, swing_[t]) : (int)kNoSwing);
        }
    }
    // Plays a step, if its condition and its probability say so. due: its place in ticks; where: its place in the bar or the song part, in sixteenths; size: how many ticks a step of this drum has.
    template <typename S> void hit(int t, const S* st, long long pass, long long due, double where, bool ahead, int size, int swing)
    {
        Roll x;
        hitOf(t, st, x.hit, (double)due / kTicks);
        double micro = (swing - kNoSwing) * 0.02 + (std::fabs(x.hit.v[lMicro]) < 0.5f ? 0.0 : x.hit.v[lMicro] * 0.01);   // in steps; swing: 75 % = half a step
        if (const float depth = grooveNow(t); depth > 0.0f)
        {
            const beats::Moved m = beats::at(playing_->groove, where, x.hit.vel, depth);
            x.hit.vel = m.vel;
            micro = mpc::clamp(micro + m.shift * kTicks / size, -0.5, 1.0);   // as far as swing and Micro Timing alone can go
        }
        if (ahead ? micro >= 0.0 : earlyAt_[t] == due) return;   // not yet, or it has had its turn
        if (ahead) earlyAt_[t] = due;
        const double frames = stepFrames_ * size / kTicks;
        if (!conditionMet((int)std::lround(x.hit.v[lCond]), pass)) return;
        rng_ = rng_ * 1664525u + 1013904223u;
        if ((float)(rng_ >> 8) * (100.0f / 16777216.0f) >= x.hit.v[lProb]) return;
        // Ratchets share the whole length evenly; without a length they share one step.
        const double len = lengthInSteps((int)std::lround(x.hit.v[lLength])) * frames;
        x.count = mpc::clamp((int)std::lround(x.hit.v[lRatchet]), 1, 16);
        x.every = (len > 0 ? len : frames) / x.count;
        x.next = x.every; x.index = 1; x.left = x.count - 1;
        x.hit.v[lLength] = (float)len;   // from here on in frames
        // Swing and Micro Timing together: up to a whole step late, so the next one can come while this one waits. Two places are enough.
        Wait* w = &waits_[t * 2];
        for (int i = 0; i < 2; ++i) if (w[i].on && w[i].in < 1.0) begin(t * 2 + i);
        int i = w[0].on ? 1 : 0;
        if (w[i].on) { i = w[0].in <= w[1].in ? 0 : 1; begin(t * 2 + i); }
        w[i] = {true, std::max(0.0, ahead ? 0.5 + micro : micro) * frames, x};
        if (w[i].in < 0.5) begin(t * 2 + i);
    }
    void begin(int i)   // the step that waits sounds now
    {
        const int t = i / 2;
        const Roll& x = waits_[i].x;
        waits_[i].on = false;
        if (t == 0) beats_.fetch_add(1, std::memory_order_relaxed);
        litHits_[t].fetch_add(1, std::memory_order_relaxed);
        hitAt_[t] = time_ + frame_ / stepFrames_; ++hitNo_[t];   // LFOs that begin with each hit
        choke(t);
        startVoice(t, x.hit, ratchetVel(x, 0), x.hit.v[lLength]);
        playNote(t, x.hit, ratchetVel(x, 0), x.every);
        rolls_[t] = x;
    }
    void dropRolls() { for (Roll& x : rolls_) x.left = 0; for (Wait& w : waits_) w.on = false; }
    // ------------------------------------------------------------------------------------------------ audio thread: LFOs
    // 8 LFOs for all drums, so that several things can move in the same time. A list of up to 32 connections says what each of
    // them moves: an LFO, a drum or all, a parameter, and how much. 100 % = the parameter's whole range, half of it on each side
    // of its value; EXP FALL and EXP RISE only go to one side, like an envelope. The offset moves the whole curve up or down: with an
    // offset as large as the depth, a sine only goes to one side.
    struct Lfo { int wave, speed, restart, phase; };
    // track: 0 = all drums, 1 to 16 = one drum, from 17 on = an LFO; goal: see goal(), and for an LFO oSpeed to oOffset; offset: moves the zero line of the LFO
    struct Mod { int lfo, track, goal, depth, offset = 0; };
    enum { oSpeed, oDepth, oPhase, oShape, oOffset, kLfoGoals };   // what an LFO can move of another one. These numbers are saved.
    static uint32_t pack4(const Lfo& l) { return (uint32_t)l.wave << 24 | (uint32_t)l.speed << 16 | (uint32_t)l.restart << 12 | (uint32_t)l.phase; }
    static uint32_t pack4(const Mod& m)   // the offset in the bits that LFO and drum leave free, so that a connection always changes as a whole
    {
        const uint32_t o = (uint32_t)m.offset & 0xFF;
        return o >> 3 << 27 | (uint32_t)m.lfo << 24 | (o & 7) << 21 | (uint32_t)m.track << 16 | (uint32_t)m.goal << 8 | (uint32_t)(m.depth + 100);
    }
    static Lfo unpackLfo(uint32_t v) { return {std::min((int)(v >> 24), kWaves - 1), std::min((int)(v >> 16 & 0xFF), 11), (int)(v >> 12 & 3), std::min((int)(v & 0xFFF), 359)}; }
    static Mod unpackMod(uint32_t v)
    {
        const int track = std::min((int)(v >> 16 & 31), kTracks + kLfos);
        return {(int)(v >> 24 & 7), track, std::min((int)(v >> 8 & 0xFF), (track > kTracks ? (int)kLfoGoals : (int)kGoals) - 1), std::min((int)(v & 0xFF), 200) - 100,
                mpc::clamp((int)(int8_t)(v >> 27 << 3 | (v >> 21 & 7)), -100, 100)};
    }
    static uint32_t firstLfo(int i)   // one of each kind to begin with
    {
        static const Lfo l[kLfos] = {{0, 7, 0, 0}, {1, 8, 0, 0}, {2, 5, 0, 0}, {3, 5, 0, 0}, {4, 3, 0, 0}, {5, 1, 0, 0}, {6, 5, 3, 0}, {7, 7, 1, 0}};
        return pack4(l[i]);
    }
    // What can be moved. These numbers are saved: new ones go at the end. First what moves while a drum sounds, then what a
    // step takes along when it starts. The last one is the velocity.
    static int goal(int g)
    {
        static const int k[kGoals] = {lCutoff, lReso, lLevel, lPan, lTune, lSend1, lSend2, lSend3, lDrive, lBits, lRate, lMicro, lDecay, lAttack, lStart, lEnd, lReverse,
                                      lFType, lFEnv, lFDecay, lLength, lRatchet, lRamp, lProb, lCond, kLocks};
        return k[g];
    }
    static constexpr uint32_t kCurved = 1u << lCutoff | 1u << lReso | 1u << lPan | 1u << lTune | 1u << lSend1 | 1u << lSend2 | 1u << lSend3 | 1u << lDrive | 1u << lBits | 1u << lRate;   // what a curve moves in a drum that sounds; its volume is one for the drum
    static constexpr uint32_t kFlowing = 1u << lCutoff | 1u << lReso | 1u << lLevel | 1u << lPan | 1u << lTune | 1u << lSend1 | 1u << lSend2 | 1u << lSend3 | 1u << lDrive | 1u << lBits | 1u << lRate;
    std::string goalName(int g) const { return param(knob(goal(g))).name; }
    std::string modName(int track, int g) const
    {
        static const char* const own[kLfoGoals] = {"Speed", "Depth", "Phase", "Shape", "Offset"};
        return track > kTracks ? own[mpc::clamp(g, 0, kLfoGoals - 1)] : goalName(g);
    }
    static float chance(uint32_t a, uint32_t b, uint32_t c)   // -1..1, always the same for the same numbers
    {
        uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u ^ c * 0xC2B2AE3Du;
        h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
        return (float)(h >> 8) * (2.0f / 16777215.0f) - 1.0f;
    }
    // The LFO at a moment. t: the drum it moves, for LFOs that begin with each hit. fresh: a hit begins right now.
    // by: what other LFOs add to its speed, depth, phase, shape and offset, each -1..1, or nullptr; drift: how many turns it is
    // ahead by now, because its speed was moved.
    float lfoAt(int i, int t, double when, bool fresh, const float* by = nullptr, double drift = 0.0) const
    {
        Lfo l = lfoNow(i);
        if (by) l.wave = mpc::clamp(l.wave + (int)std::lround(by[oShape] * (kWaves - 1)), 0, kWaves - 1);
        uint32_t from = 0;   // which start this is, so that RANDOM is new each time
        double x = std::max(0.0, when);
        if (l.restart == 1) { const double bar = std::floor(x / kSteps + 1e-9); from = (uint32_t)bar; x = std::max(0.0, x - bar * kSteps); }
        if (l.restart >= 2) { from = hitNo_[t] + (fresh ? 1 : 0); x = fresh ? 0.0 : std::max(0.0, when - hitAt_[t]); }
        x /= lfoSize(l);
        if (by) x = std::max(0.0, x + drift);
        if (l.restart == 3) x = std::min(x, 1.0 - 1e-6);   // once around, then it stays at its end
        x += l.phase / 360.0 + 1e-9;
        if (by) x += by[oPhase] + 1.0;
        const double turn = std::floor(x);
        const float f = (float)(x - turn), v = lfoWave(l, i, t, f, (uint32_t)(long long)turn, from);
        const float x1 = by ? v * std::max(0.0f, 1.0f + 2.0f * by[oDepth]) + 2.0f * by[oOffset] : v;
        return autoL_ == 0 ? x1 : lfoScaled(i, x1);
    }
    static double lfoSize(const Lfo& l)   // one turn, in steps
    {
        static const double size[12] = {0.5, 1, 4 / 3.0, 2, 8 / 3.0, 4, 8, 16, 32, 64, 128, 256};
        return size[l.speed];
    }
    float lfoWave(const Lfo& l, int i, int t, float f, uint32_t turn, uint32_t from) const
    {
        switch (l.wave)
        {
            case 0: return std::sin(6.2831853f * f);
            case 1: return f < 0.25f ? 4.0f * f : f < 0.75f ? 2.0f - 4.0f * f : 4.0f * f - 4.0f;
            case 2: return 2.0f * f - 1.0f;
            case 3: return 1.0f - 2.0f * f;
            case 4: return f < 0.5f ? 1.0f : -1.0f;
            case 5: return chance((uint32_t)i + 1 + (l.restart >= 2 ? 16u * (uint32_t)t : 0u), turn, from + 7919u * plays_);
            case 6: return 2.0f * (std::exp(-5.0f * f) - 0.0067379f) / 0.9932621f;
            default: return 2.0f * (std::exp(5.0f * f) - 1.0f) / 147.41316f;
        }
    }
    // LFOs that move LFOs. Before each piece of sound, every LFO that another one moves takes in what the others were a moment ago
    // (kChunk frames). So a circle, LFO 1 moves 2 and 2 moves 1, is only a feedback with a short delay: nothing waits for itself, and
    // as all that comes in is kept within -1..1, nothing can grow. If one of them begins with each hit, each drum has its own set.
    struct Inputs { float by[kLfos][kLfoGoals]; };
    void takeIn(const float (&was)[kLfos], Inputs& in) const
    {
        std::memset(&in, 0, sizeof in);
        const int n = modCount_.load(std::memory_order_relaxed);
        for (int k = 0; k < n; ++k)
        {
            const Mod m = unpackMod(mod_[k].load(std::memory_order_relaxed));
            if (m.track > kTracks) in.by[m.track - kTracks - 1][m.goal] += (float)m.depth * 0.005f * was[m.lfo] + (float)m.offset * 0.005f;
        }
        for (auto& l : in.by) for (float& x : l) x = mpc::clamp(x, -1.0f, 1.0f);
    }
    void runLfos(double when, double steps)   // audio thread, before each piece of sound
    {
        uint32_t moves = 0, moved = 0;
        const int n = modCount_.load(std::memory_order_relaxed);
        for (int k = 0; k < n; ++k)
            if (const Mod m = unpackMod(mod_[k].load(std::memory_order_relaxed)); m.track > kTracks && (m.depth != 0 || m.offset != 0)) { moves |= 1u << m.lfo; moved |= 1u << (m.track - kTracks - 1); }
        const bool first = lfoMoved_ == 0 || plays_ != lfoPlay_;
        lfoMoved_ = moved; lfoPlay_ = plays_;
        if (moved == 0) return;
        bool each = false;   // one set for each drum
        for (int i = 0; i < kLfos; ++i) if ((moves | moved) >> i & 1) each = each || lfoNow(i).restart >= 2;
        const bool anew = first || each != lfoEach_;
        lfoEach_ = each;
        if (anew) { std::memset(lfoDrift_, 0, sizeof lfoDrift_); std::memset(lfoWas_, 0, sizeof lfoWas_); }
        const double bar = std::floor(std::max(0.0, when) / kSteps + 1e-9);
        const bool newBar = bar != lfoBar_;
        lfoBar_ = bar;
        for (int t = 0; t < (each ? (int)kTracks : 1); ++t)
        {
            const bool hit = hitNo_[t] != lfoHit_[t];
            lfoHit_[t] = hitNo_[t];
            takeIn(lfoWas_[t], lfoIn_[t]);
            for (int i = 0; i < kLfos; ++i)
            {
                if (!((moves | moved) >> i & 1)) continue;
                const Lfo l = lfoNow(i);
                double& drift = lfoDrift_[t][i];
                if ((l.restart == 1 && newBar) || (l.restart >= 2 && hit)) drift = 0.0;
                lfoWas_[t][i] = lfoAt(i, t, when, false, lfoIn_[t].by[i], drift);
                drift += steps / lfoSize(l) * (std::exp2(4.0 * lfoIn_[t].by[i][oSpeed]) - 1.0);
            }
        }
    }
    uint32_t lfoSum(int t, double when, bool fresh, float (&by)[kLocks + 1]) const   // adds up what moves this drum; returns which values
    {
        uint32_t moved = 0;
        const int n = modCount_.load(std::memory_order_relaxed), set = lfoEach_ ? t : 0;
        Inputs now;
        bool ready = false;
        for (int i = 0; i < n; ++i)
        {
            const Mod m = unpackMod(mod_[i].load(std::memory_order_relaxed));
            if ((m.depth == 0 && m.offset == 0) || (m.track != 0 && m.track != t + 1)) continue;
            const int k = goal(m.goal);
            if (!fresh && (k == kLocks || !(kFlowing >> k & 1))) continue;
            float x;
            if (!(lfoMoved_ >> m.lfo & 1)) x = lfoAt(m.lfo, t, when, fresh);
            else if (!fresh) x = lfoWas_[set][m.lfo];
            else
            {
                // A hit begins: LFOs that start with it are at their beginning, so what they do to others is worked out for this moment.
                auto at = [&](int j, const float* in) {
                    const int restart = lfoNow(j).restart;
                    const bool anew = restart >= 2 || (restart == 1 && std::floor(std::max(0.0, when) / kSteps + 1e-9) != lfoBar_);
                    return lfoAt(j, t, when, true, in, anew ? 0.0 : lfoDrift_[set][j]); };
                if (!ready)
                {
                    float was[kLfos];
                    std::copy(lfoWas_[set], lfoWas_[set] + kLfos, was);
                    now = lfoIn_[set];
                    for (int round = 0; round < 2; ++round)
                    {
                        for (int j = 0; j < kLfos; ++j) if (lfoNow(j).restart >= 2) was[j] = at(j, now.by[j]);
                        takeIn(was, now);
                    }
                    ready = true;
                }
                x = at(m.lfo, now.by[m.lfo]);
            }
            by[k] += (float)m.depth * 0.005f * x + (float)m.offset * 0.005f;
            moved |= 1u << k;
        }
        return moved;
    }
    void chooseLfo(int i)
    {
        lfoSel_ = i;
        const Lfo l = unpackLfo(lfo_[i]);
        const int v[4] = {l.wave, l.speed, l.restart, l.phase};
        for (int k = 0; k < 4; ++k) { if (getInt(kLfoWave + k) != v[k]) show(kLfoWave + k, (float)v[k]); lfoKnob_[k] = v[k]; }
    }
    // From a drum to an LFO or back, the parameter begins again with the first: the two have nothing in common.
    static Mod fitting(Mod m, int trackWas)
    {
        if ((m.track > kTracks) != (trackWas > kTracks)) m.goal = 0;
        if (m.track > kTracks) m.goal = std::min(m.goal, kLfoGoals - 1);
        return m;
    }
    static int modParam(int k) { return k == 4 ? kModOffset : kModLfo + k; }
    void chooseMod(int i)
    {
        const int n = modCount_;
        modSel_ = n == 0 ? -1 : mpc::clamp(i, 0, n - 1);
        int top = modTop_;
        if (modSel_ >= 0) top = mpc::clamp(top, modSel_ - kModRows + 1, modSel_.load());
        modTop_ = mpc::clamp(top, 0, std::max(0, n - 1));
        const Mod m = n == 0 ? Mod{lfoSel_, track_ + 1, 0, 0} : unpackMod(mod_[modSel_]);
        showMod(m);
        chooseLfo(m.lfo);
    }
    void chooseLfoAndMod(int lfo)   // with what it moves: the knobs below never belong to another LFO than the one that is shown
    {
        const int n = modCount_;
        int found = -1;
        for (int i = n - 1; i >= 0; --i)
            if (const Mod m = unpackMod(mod_[i]); m.lfo == lfo && (found < 0 || m.track == track_ + 1 || unpackMod(mod_[found]).track != track_ + 1)) found = i;
        if (found >= 0) { chooseMod(found); return; }
        modSel_ = -1;
        modTop_ = std::max(0, n - kModRows + 1);
        showMod(Mod{lfo, track_ + 1, 0, 0});
        chooseLfo(lfo);
    }
    void showMod(const Mod& m)
    {
        const int v[5] = {m.lfo + 1, m.track, m.goal, m.depth, m.offset};
        for (int k = 0; k < 5; ++k) { if (std::lround(get(modParam(k))) != v[k]) show(modParam(k), (float)v[k]); modKnob_[k] = v[k]; }
    }
    void readLfos()
    {
        for (int i = 0; i < kLfos; ++i) if (tapped(kLfoTap1 + i)) chooseLfoAndMod(i);
        bool turned = false;
        for (int k = 0; k < 4; ++k) if (const int v = getInt(kLfoWave + k); v != lfoKnob_[k]) { lfoKnob_[k] = v; turned = true; }
        if (turned) lfo_[lfoSel_] = pack4(Lfo{lfoKnob_[0], lfoKnob_[1], lfoKnob_[2], lfoKnob_[3]});
        turned = false;
        int knobs = 0;
        const int trackWas = modKnob_[1];
        for (int k = 0; k < 5; ++k) if (const int v = (int)std::lround(get(modParam(k))); v != modKnob_[k]) { modKnob_[k] = v; turned = true; knobs |= 1 << k; }
        if (turned && modSel_ < 0)   // this LFO moves nothing yet: turning Drum, Parameter, Depth or Offset connects it
        {
            if (const int n = modCount_; knobs != 1 && n < kMods)
            {
                mod_[n] = pack4(fitting(Mod{lfoSel_, modKnob_[1], modKnob_[2], knobs & 8 ? modKnob_[3] : 50, modKnob_[4]}, trackWas));
                modCount_ = n + 1;
                chooseMod(n);
            }
            else chooseLfoAndMod(modKnob_[0] - 1);
        }
        else if (turned)
        {
            if (modSel_ >= 0) mod_[modSel_] = pack4(fitting(Mod{modKnob_[0] - 1, modKnob_[1], modKnob_[2], modKnob_[3], modKnob_[4]}, trackWas));
            chooseMod(modSel_);
        }
        if (const int d = clicks(modEncoder_, kModWheel)) chooseMod(modSel_ + d);
        for (int i = 0; i < kModRows; ++i) if (tapped(kModRow1 + i) && modTop_ + i < modCount_) chooseMod(modTop_ + i);
        for (int k = 0; k < 2; ++k) if (tapped(kModPrev + k)) chooseMod(modSel_ + (k == 0 ? -kModRows : (int)kModRows));
        if (tapped(kModAdd) && modCount_ < kMods)   // the chosen LFO moves the cutoff of the chosen drum
        {
            const int n = modCount_;
            mod_[n] = pack4(Mod{lfoSel_, track_ + 1, 0, 50});
            modCount_ = n + 1;
            chooseMod(n);
        }
        if (tapped(kModRemove) && modSel_ >= 0)
        {
            const int n = modCount_ - 1;
            for (int i = modSel_; i < n; ++i) mod_[i] = mod_[i + 1].load();
            modCount_ = n;
            chooseMod(modSel_);
        }
    }

    static float ratchetVel(const Roll& x, int i)   // the ramp goes between a tenth and all of the step's velocity
    {
        const float r = x.hit.v[lRamp] * 0.01f, at = x.count > 1 ? (float)i / (float)(x.count - 1) : 1.0f;
        return (float)x.hit.vel * (1.0f - 0.9f * std::fabs(r) * (r >= 0 ? 1.0f - at : x.count > 1 ? at : 0.0f));
    }
    void renderTo(mpc::ProcessContext& ctx, int from, int to)   // renders, starting ratchets and shifted steps on their exact frame
    {
        while (from < to)
        {
            int end = to;
            for (const Roll& x : rolls_) if (x.left > 0) end = std::min(end, from + std::max(0, (int)std::ceil(x.next)));
            for (const Wait& w : waits_) if (w.on) end = std::min(end, from + std::max(0, (int)std::lround(w.in)));
            if (end > from)
            {
                render(ctx, from, end);
                for (Wait& w : waits_) if (w.on) w.in -= end - from;
                for (Roll& x : rolls_) if (x.left > 0) x.next -= end - from;
                from = end;
            }
            if (from >= to) break;   // a ratchet right on the block's end starts with the next block
            frame_ = from;
            for (int i = 0; i < kTracks * 2; ++i) if (waits_[i].on && waits_[i].in < 0.5) begin(i);
            for (int t = 0; t < kTracks; ++t)
            {
                Roll& x = rolls_[t];
                if (x.left <= 0 || x.next > 0.0) continue;
                const double len = x.hit.v[lLength];
                startVoice(t, x.hit, ratchetVel(x, x.index), len > 0 ? len - x.index * x.every : 0.0);
                playNote(t, x.hit, ratchetVel(x, x.index), x.every);
                litHits_[t].fetch_add(1, std::memory_order_relaxed);
                x.next += x.every; ++x.index; --x.left;
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ the page AUTO
    // Curves that parameters follow: up to 16 for TRACKS, which a pattern takes along like its groove, and up to 16 for the song. The
    // curve of a drum is as long as that drum, all others are as long as the longest one. Where nothing is drawn, the knob counts. A
    // step's own lock wins over a curve, and in the song its curve wins over that of a pattern. The knobs on the pages stay where they are.
    static const int* autoGlobals()   // their order is saved
    {
        static const int p[automation::kGlobals] = {kVolume, kPuAttack, kPuSustain, kPuBoom, kPuTune, kPuShack, kPuShift, kPuSpace, kPuSize, kPuSqueeze, kPuDirt, kPuMore, kPuLevel,
                                                    kCoOn, kCoThreshold, kCoRatio, kCoAttack, kCoRelease, kCoMakeup, kCoMix, kCoSide, kCoHz, kLiOn, kLiGain, kLiCeiling, kGrAmount, kMxAll};
        return p;
    }
    static int autoParam(int target)   // the parameter whose range and words count
    {
        using namespace automation;
        if (many(target)) target -= kMany;   // all tracks have the same range
        if (target < kGlobal) { const int t = target / 64, k = target % 64; return k < kLocks ? lockParam(k) : k == dSwing ? (int)kSwing : (k == dGroove ? kGrDepth1 : k == dMix ? kMxVol1 : kMxSend1) + t; }
        if (target < kLfo) return autoGlobals()[target - kGlobal];
        static const int p[5] = {kLfoSpeed, kModDepth, kLfoPhase, kLfoWave, kModOffset};
        return p[(target - kLfo) % 5];
    }
    static int leadOf(const automation::Lane& l)   // one track of several, for the knob that is shown
    {
        const int x = l.target;
        if (!automation::many(x)) return x;
        const uint32_t m = l.tracks;
        int t = 0;
        while (t < kTracks - 1 && !(m >> t & 1)) ++t;
        return t * 64 + x - automation::kMany;
    }
    float autoBase(const automation::Lane& l) const { return autoBase(leadOf(l)); }
    float autoBase(int target) const   // where the knob stands, 0 to 1
    {
        using namespace automation;
        if (target < 0) return 0.0f;
        if (target < kGlobal && target % 64 < kLocks) return base_[target / 64][target % 64];
        if (target < kGlobal && target % 64 == dSwing) return param(kSwing).toNormalised((float)swing_[target / 64]);
        if (target < kLfo) return getNormalised(autoParam(target));
        const Lfo l = unpackLfo(lfo_[(target - kLfo) / 5]);
        const int g = (target - kLfo) % 5;
        return g == oSpeed ? param(kLfoSpeed).toNormalised((float)l.speed) : g == oPhase ? param(kLfoPhase).toNormalised((float)l.phase) : g == oShape ? param(kLfoWave).toNormalised((float)l.wave) : 0.5f;
    }
    std::string autoValue(int target, float n)   // as its knob shows it
    {
        if (target < 0) return " ";
        if (automation::many(target)) target -= automation::kMany;
        if (target >= automation::kLfo && (target - automation::kLfo) % 5 == oDepth) return std::to_string((int)std::lround(n * 200.0f)) + " %";
        const int i = autoParam(target);
        const float plain = param(i).toPlain(n);
        std::string s;
        if (target >= automation::kLfo && (target - automation::kLfo) % 5 == oOffset) return signedText((int)std::lround(plain));
        if (formatValue(i, plain, s)) return s;
        s = param(i).display(plain);
        return param(i).unit.empty() ? s : s + " " + param(i).unit;
    }
    std::string autoName(int target) const   // the parameter alone
    {
        using namespace automation;
        static const char* const own[4] = {"Swing", "Groove Depth", "Mixer Volume", "Punch Level"};
        static const char* const lfo[5] = {"Speed", "Depth", "Phase", "Shape", "Offset"};
        if (target < 0) return " ";
        if (many(target)) target -= kMany;
        if (target < kGlobal && target % 64 >= kLocks) return own[target % 64 - dSwing];
        if (target == kGlobal) return "Master Volume";
        if (target == kGlobal + kGrooveAmount) return "Groove Amount";
        if (target == kGlobal + 12) return "Punch Output";
        if (target == kGlobal + 13) return "Comp On";
        if (target == kGlobal + 22) return "Limiter On";
        if (target >= kLfo) return lfo[(target - kLfo) % 5];
        return param(autoParam(target)).name;
    }
    static std::string tracksText(uint32_t m, size_t most)   // ALL TRACKS, TRACKS 1, 3, 5 or 9 TRACKS
    {
        if (m == kAllTracks) return "ALL TRACKS";
        std::string s; int n = 0;
        for (int t = 0; t < kTracks; ++t) if (m >> t & 1) { s += (n++ ? ", " : "") + std::to_string(t + 1); }
        return s.size() + 7 <= most ? "TRACKS " + s : std::to_string(n) + " TRACKS";
    }
    std::string autoWho(const automation::Lane& l, size_t most) { const int x = l.target; return automation::many(x) ? tracksText(l.tracks, std::max<size_t>(most, 16)) : autoWho(x, most); }
    std::string autoWho(int target, size_t most)
    {
        if (target < 0) return " ";
        if (const int t = automation::drumOf(target); t >= 0) return std::to_string(t + 1) + "  " + trackName(t, most);
        return target >= automation::kLfo ? "LFO " + std::to_string((target - automation::kLfo) / 5 + 1) : "ALL TRACKS";
    }

    // ---- how long and where
    int wholeLen() const   // of TRACKS, in sixteenths: until the longest drum with steps is through once
    {
        const uint32_t used = usedMask_;
        int n = 1;
        for (int t = 0; t < kTracks; ++t) if (used == 0 || used >> t & 1) n = std::max(n, (lengthOf(t) * ticksOf(speed_[t]) + kTicks - 1) / kTicks);
        return std::min(n, (int)kLenMax);
    }
    int songSteps() const { int n = 0; for (int i = 0; i < partCount_; ++i) n += unpackPart(part_[i]).bars * kSteps; return mpc::clamp(n, (int)kSteps, kAutoSong); }
    int autoSteps(int scope, int target) const { return scope == 1 ? songSteps() : target >= 0 && target < automation::kGlobal ? lengthOf(target / 64) : wholeLen(); }
    int autoSize(int scope, int target) const { return scope == 0 && target >= 0 && target < automation::kGlobal ? ticksOf(speed_[target / 64]) : (int)kTicks; }   // ticks for a step of the curve
    static double autoPlace(double ticks, int len, int restart, int size)   // in steps of the curve
    {
        const long long n = (long long)(ticks / size);
        return (double)place(n * size, std::max(1, len), restart, size).at + (ticks - (double)(n * size)) / size;
    }
    double autoHere(double ticks, int speed, int len, int size) const   // the same on TRACKS, where bars can loop
    {
        const long long n = (long long)(ticks / size);
        const Loop* l = loopNow(speed, n / kSteps);
        return l ? (double)loopAt(*l, l->barAt(n / kSteps), (int)(n % kSteps), std::max(1, len), size) + (ticks - (double)(n * size)) / size : autoPlace(ticks, len, getInt(kRestart), size);
    }
    // ---- audio thread: what the curves say now
    void autoSet(int target, uint32_t tracks, float n)
    {
        if (!automation::many(target)) { autoSet(target, n); return; }
        for (int t = 0; t < kTracks; ++t) if (tracks >> t & 1) autoSet(t * 64 + target - automation::kMany, n);
    }
    void autoSet(int target, float n)
    {
        using namespace automation;
        if (n < 0.0f) return;
        autoAny_ = true;
        if (target < kGlobal) { autoN_[target / 64][target % 64] = n; autoOn_[target / 64] |= 1u << (target % 64); }
        else if (target < kLfo) { autoGN_[target - kGlobal] = param(autoParam(target)).toPlain(n); autoG_ |= 1u << (target - kGlobal); }
        else { autoLN_[(target - kLfo) / 5][(target - kLfo) % 5] = n; autoL_ |= 1ull << (target - kLfo); }
    }
    float held(int param) const   // a parameter of all drums, or what its curve makes of it
    {
        if (autoG_ == 0) return get(param);
        const int g = autoIndex_[param];
        return g >= 0 && autoG_ >> g & 1 ? autoGN_[g] : get(param);
    }
    float drumNow(int t, int k, int index) const { return autoOn_[t] >> k & 1 ? param(index).toPlain(autoN_[t][k]) : get(index); }   // mixer, groove
    float baseNow(int t, int k) const { return autoOn_[t] >> k & 1 ? autoN_[t][k] : base_[t][k].load(std::memory_order_relaxed); }
    int swingNow(int t, int own) const { return autoOn_[t] >> automation::dSwing & 1 ? (int)std::lround(param(kSwing).toPlain(autoN_[t][automation::dSwing])) : own; }
    float grooveNow(int t) const
    {
        const bool all = autoG_ >> automation::kGrooveAmount & 1, own = autoOn_[t] >> automation::dGroove & 1;
        if (!all && !own) return playing_->drum[t];
        return (all ? autoGN_[automation::kGrooveAmount] : (float)playing_->amount) * (own ? autoN_[t][automation::dGroove] * 100.0f : (float)playing_->depth[t]) * 0.0001f;
    }
    Lfo lfoNow(int i) const
    {
        Lfo l = unpackLfo(lfo_[i].load(std::memory_order_relaxed));
        if (const uint32_t on = (uint32_t)(autoL_ >> (i * 5)) & 31)
        {
            if (on >> oSpeed & 1) l.speed = (int)param(kLfoSpeed).toPlain(autoLN_[i][oSpeed]);
            if (on >> oPhase & 1) l.phase = (int)param(kLfoPhase).toPlain(autoLN_[i][oPhase]);
            if (on >> oShape & 1) l.wave = (int)param(kLfoWave).toPlain(autoLN_[i][oShape]);
        }
        return l;
    }
    float lfoScaled(int i, float v) const
    {
        const uint32_t on = (uint32_t)(autoL_ >> (i * 5)) & 31;
        if (on >> oDepth & 1) v *= 2.0f * autoLN_[i][oDepth];
        if (on >> oOffset & 1) v += 4.0f * autoLN_[i][oOffset] - 2.0f;
        return v;
    }
    void runAuto(double when)   // before each piece of sound and before the steps of a tick; when: in sixteenths since PLAY
    {
        if (autoAny_) { std::fill(autoOn_, autoOn_ + kTracks, 0u); autoG_ = 0; autoL_ = 0; autoAny_ = false; }
        if (run_ < 0 || beat_.load(std::memory_order_relaxed)) { autoAt_ = -1.0f; return; }
        const bool song = songPlays();
        const Pattern* p = nullptr;
        const double ticks = std::max(0.0, when) * kTicks + 0.005;
        double songAt = -1.0;
        if (song)
        {
            const Spot s = spotAt((long long)(ticks / kTicks));
            const double inside = ticks - std::floor(ticks / kTicks) * kTicks;
            p = pat_[s.what.pattern].load();
            songAt = (double)s.step + inside / kTicks;
            if (p) for (int own = 0; own < 2; ++own) for (const automation::Curve& c : p->curves)   // those that tracks share first: a track's own one wins
            {
                if (!c.on || automation::many(c.target) != (own == 0)) continue;
                const int t = automation::drumOf(c.target), size = t < 0 ? (int)kTicks : ticksOf(p->speed[t]), len = t < 0 ? p->whole : p->len[t];
                autoSet(c.target, c.tracks, automation::read([&](int i) { return c.at(i); }, len * automation::kDots, autoPlace(songAt * kTicks, len, p->restart, size) * automation::kDots));
            }
            for (int i = 0; i < s.part; ++i) songAt += (double)unpackPart(part_[i]).bars * kSteps;
        }
        const int scope = song ? 1 : 0, whole = song ? 0 : autoLanes_[0] > 0 ? wholeLen() : 1, chosen = autoScope_ == scope ? autoSel_[scope].load() : -1;
        if (autoLanes_[scope] > 0) for (int own = 0; own < 2; ++own) for (int i = 0; i < automation::kLanes; ++i)
        {
            const automation::Lane& l = lane_a_[scope][i];
            const int target = l.target.load(std::memory_order_relaxed);
            if (target < 0 || automation::many(target) != (own == 0) || (!l.on && i != chosen)) continue;
            const int t = automation::drumOf(target), len = song ? songSteps() : t < 0 ? whole : lengthOf(t), size = autoSize(scope, target);
            const double at = song ? songAt : autoHere(ticks, t < 0 ? (int)kNormal : speed_[t].load(), len, size);
            if (i == chosen) { autoAt_ = (float)(at / len); if (autoRec_ != 0 && autoClock_ <= 0.0) recordAuto(i, ticks, at, len, size); }
            if (l.on && at < len) autoSet(target, l.tracks, automation::read([&](int k) { return l.at(k); }, len * automation::kDots, at * automation::kDots));
            if (i == chosen && autoRec_ == 2 && (autoWrites() || autoFresh_)) autoSet(target, l.tracks, autoVal_);   // what is heard is what is written
        }
        if (chosen < 0) autoAt_ = -1.0f;
    }
    // ---- recording: exactly one time through the whole length, from the start, so that the end never runs over the beginning again.
    // The curve stays as it was until the knob is touched. From then on the knob writes, up to the end.
    enum { aNone, aNoLane, aNoSong, aRecorded, aStopped, aFull, aAdded, aThere, aCopied, aPasted, aNoBar, aCleared, aRemoved, aSmooth, aLearn, aLearned, aOther, aNoTrack };
    void autoSay(int n) { autoNote_ = n; autoNoteAt_ = nowMs(); }
    void recordAuto(int lane, double ticks, double at, int len, int size)
    {
        automation::Lane& l = lane_a_[autoScope_][lane];
        if (autoRec_ == 1)   // the sequencer runs already: with COUNT-IN it waits for the start, or in the song for the next bar
        {
            const int unit = autoScope_ == 1 ? (int)kSteps : len;
            const double here = autoScope_ == 1 ? std::fmod(at, (double)kSteps) : at;
            if (!getBool(kAuCountIn) || here < 0.02 || here < autoLast_ - 0.5) startTake(l, ticks, at);
            else { const int beats = (int)std::ceil((unit - here) * size / (4.0 * kTicks) - 1e-6); autoShow_ = beats <= 4 ? beats : 5; }
            autoLast_ = here;
            if (autoRec_ == 1) return;
        }
        double gone = (ticks - autoFrom_) / size;
        if (gone < -0.01) { autoRec_ = 1; autoLast_ = 1e9; return; }   // the MPC began anew
        if (gone >= len - 0.002)
        {
            if (getBool(kAuPass)) { endAuto(aRecorded); return; }
            autoFrom_ += (double)len * size; autoFresh_ = false;
        }
        const bool writes = autoWrites();
        if (!writes && !autoFresh_)
        {
            const float here = automation::read([&](int i) { return l.at(i); }, len * automation::kDots, at * automation::kDots);
            autoVal_ = here >= 0.0f ? here : autoBase(l);
        }
        const int n = len * automation::kDots, to = mpc::clamp((int)(at * automation::kDots), 0, n - 1);
        const int from = autoIdx_ < 0 ? to : autoIdx_, steps = (to - from + n) % n;
        if (steps > n / 2 || steps > 4 * automation::kDots) { autoIdx_ = to; return; }
        if (autoFirst_ < 0) autoFirst_ = to;
        const bool round = getBool(kAuPass) && gone > len * 0.5;   // then it ends before the point where it began
        const uint16_t v = automation::pack(autoVal_);
        bool any = false;
        for (int k = 0; k <= steps; ++k)
        {
            const int i = (from + k) % n;
            if (round && i == autoFirst_) break;
            if (!(writes || (autoFresh_ && l.at(i) == automation::kNone)) || l.at(i) == v) continue;
            l.put(i, v); any = true;
        }
        autoIdx_ = to;
        if (any) autoCount_.fetch_add(1);
        takeUntil_ = nowMs() + 1000.0;
    }
    void startTake(automation::Lane& l, double ticks, double at)
    {
        const float there = automation::read([&](int i) { return l.at(i); }, std::max(1, autoSteps(autoScope_, l.target) * automation::kDots), at * automation::kDots);
        autoRec_ = 2; autoFrom_ = ticks; autoIdx_ = autoFirst_ = -1; autoTouched_ = false; autoFresh_ = l.used == 0; autoShow_ = 0;
        autoBaseWas_ = autoBase(l);
        autoVal_ = there >= 0.0f ? there : autoBaseWas_;
        showN(kAuKnob1, autoVal_); autoKnob_[0] = getNormalised(kAuKnob1);
        for (int i = 0; i < kSteps; ++i) { showN(kAuDraw1 + i, autoVal_); autoDraw_[i] = getNormalised(kAuDraw1 + i); }
        if (!l.on) l.on = true;
        autoCount_.fetch_add(1);
    }
    void beginAuto()
    {
        const int i = autoSel_[autoScope_];
        if (i < 0) { autoSay(aNoLane); return; }
        if (autoScope_ == 1 && partCount_ == 0) { autoSay(aNoSong); return; }
        if (live_) show(kLive, 0.0f);
        if (autoScope_ == 1 && !getBool(kSongOn)) show(kSongOn, 1.0f);
        if (getBool(kAuLearn)) show(kAuLearn, 0.0f);
        autoRec_ = 1; autoLast_ = autoMpc_ && run_ >= 0 ? -1.0 : 1e9; autoIdx_ = -1; autoNote_ = aNone; songRun_ = -1;
        autoClock_ = autoMpc_ ? 0.0 : getBool(kAuCountIn) ? 4.0 : 1e-9;   // beats to count while the MPC stands still
        autoShow_ = autoClock_ > 0.5 ? 4 : 5;
        dropRolls();
    }
    void endAuto(int why)
    {
        if (autoRec_ == 0) return;
        autoSay(autoRec_ == 2 ? why : (int)aStopped);
        autoRec_ = 0; autoShow_ = 0; autoClock_ = 0.0; songRun_ = -1; takeUntil_ = -1e9; autoStop_ = -1;
        autoSeen_ = ~0u; autoCount_.fetch_add(1);
    }
    bool autoCounts(double beats, double bpm)   // Steg runs on its own: counts four beats, then it starts
    {
        if (autoRec_ != 1 || autoClock_ <= 0.0) return false;
        const double was = autoClock_;
        autoClock_ -= beats;
        for (int m = 4; m >= 1; --m) if (m <= was + 1e-9 && m > autoClock_ + 1e-9 && was > 0.5 && clicks_ < kClicks) click_[clicks_++] = {std::max(0, (int)((was - m) * 60.0 / bpm * sr_)), m == 4};
        autoShow_ = (int)std::ceil(std::max(autoClock_, 0.001));
        if (autoClock_ > 0.0) return true;
        autoClock_ = 0.0; autoLast_ = 1e9;
        return false;
    }
    // ---- the lanes
    void autoLanesChanged() { for (int s = 0; s < 2; ++s) { int n = 0; for (const auto& l : lane_a_[s]) n += l.target >= 0; autoLanes_[s] = n; } autoCount_.fetch_add(1); }
    int laneNo(int scope, int row) const { for (int i = 0; i < automation::kLanes; ++i) if (lane_a_[scope][i].target >= 0 && row-- == 0) return i; return -1; }   // -1 = no such row
    int rowOfLane(int scope, int lane) const { int n = 0; for (int i = 0; i < lane; ++i) n += lane_a_[scope][i].target >= 0; return n; }
    void chooseLane(int scope, int lane)
    {
        autoSel_[scope] = lane;
        if (lane >= 0) { const int r = rowOfLane(scope, lane); autoTop_[scope] = mpc::clamp(autoTop_[scope].load(), std::max(0, r - kAuRows + 1), r); }
        autoCount_.fetch_add(1);
    }
    bool addLane(int target, uint32_t tracks = 0)
    {
        const int scope = autoScope_;
        int free = -1;
        for (int i = automation::kLanes - 1; i >= 0; --i) { const int t = lane_a_[scope][i].target; if (t == target && (!automation::many(t) || lane_a_[scope][i].tracks == tracks)) { chooseLane(scope, i); autoSay(aThere); return false; } if (t < 0) free = i; }
        if (free < 0) { autoSay(aFull); return false; }
        automation::Lane& l = lane_a_[scope][free];
        l.clear(); l.on = true; l.tracks = tracks; l.target = target;
        autoLanesChanged(); chooseLane(scope, free); autoSay(aAdded);
        return true;
    }
    void dropLane(int scope, int lane)
    {
        automation::Lane& l = lane_a_[scope][lane];
        const int row = rowOfLane(scope, lane);
        l.target = -1; l.clear();
        autoLanesChanged();
        const int n = autoLanes_[scope];
        chooseLane(scope, n == 0 ? -1 : laneNo(scope, std::min(row, n - 1)));
    }
    void takeCurves(int scope, const std::vector<automation::Curve>& c)
    {
        for (int i = 0; i < automation::kLanes; ++i) { automation::Lane& l = lane_a_[scope][i]; if (i < (int)c.size()) l.take(c[(size_t)i]); else { l.target = -1; l.clear(); } }
        autoLanesChanged();
        const int was = autoSel_[scope];
        chooseLane(scope, was >= 0 && was < (int)c.size() ? was : c.empty() ? -1 : 0);
        autoLearning_ = false; autoSeen_ = ~0u;
    }
    void giveCurves(int scope, std::vector<automation::Curve>& c) const
    {
        for (const automation::Lane& l : lane_a_[scope]) if (l.target >= 0) c.push_back(l.give(l.room));
    }
    void doubleCurves(int drums, int wasWhole)   // DOUBLE on TRACKS: the second half gets the same curves
    {
        for (automation::Lane& l : lane_a_[0])
        {
            const int target = l.target, t = automation::drumOf(target);
            if (target < 0 || (t >= 0 ? !(drums >> t & 1) : wholeLen() != wasWhole * 2)) continue;
            const int n = autoSteps(0, target) / 2 * automation::kDots;
            for (int i = 0; i < n; ++i) l.put(n + i, l.at(i));
        }
        autoCount_.fetch_add(1);
    }
    // ---- the page: taps, knobs and what the finger draws
    static int autoPick(int kind, int i, int drum, int lfo)   // key i on ADD; -1 = free, -2 = chooses an LFO
    {
        using namespace automation;
        static const int d[26] = {lLevel, lPan, lTune, lCutoff, lReso, lFEnv, lFDecay, lFType, lAttack, lDecay, lStart, lEnd, lReverse, lDrive, lBits, lRate, lSend1, lSend2, lSend3, lProb, lCond, lLength, lRatchet, lRamp, lMicro, dSwing};
        switch (kind)
        {
            case 0: return i < 26 ? drum * 64 + d[i] : -1;
            case 1: return i < 3 ? drum * 64 + (i == 0 ? (int)dMix : i == 1 ? (int)dPunch : (int)dGroove) : -1;
            case 2: return i < 12 ? kGlobal + 1 + i : i == 12 ? kGlobal + 26 : -1;
            case 3: return i < 12 ? kGlobal + 13 + i : -1;
            case 4: return i < kLfos ? -2 : i < kLfos + 5 ? kLfo + lfo * 5 + i - kLfos : -1;
            default: return i == 0 ? kGlobal + kGrooveAmount : i == 1 ? kGlobal : -1;
        }
    }
    // For which tracks: one, which is the chosen one, or several that were tapped. Several share one curve, which is as long as the
    // longest track. Every one of them gets the same value.
    static constexpr uint32_t kAllTracks = 0xFFFF, kOneTrack = ~0u;
    uint32_t getMany() const { const uint32_t m = autoMany_; return m == kOneTrack ? 1u << track_ : m; }
    static int manyOf(int x, uint32_t m)   // a value of track 1 to 16, for the tracks m
    {
        if (m == 0 || x < 0 || x >= automation::kGlobal) return x;
        if (m & (m - 1)) return automation::kMany + x % 64;
        int t = 0;
        while (!(m >> t & 1)) ++t;
        return t * 64 + x % 64;
    }
    void learnAuto()   // the first knob that moves gets a curve
    {
        const bool on = getBool(kAuLearn);
        if (!on) { if (autoLearning_ && autoNote_ == aLearn) autoNote_ = aNone; autoLearning_ = false; return; }
        const bool fresh = !autoLearning_ || autoLearnTrack_ != track_ || held_ != 0;
        if (!autoLearning_) autoSay(aLearn);
        autoLearning_ = true; autoLearnTrack_ = track_; autoNoteAt_ = nowMs();
        const int sel = modSel_, n = modCount_, lfo = lfoSel_;
        const Mod m = sel >= 0 ? unpackMod(mod_[sel]) : Mod{0, 0, 0, 0, 0};
        int hit = -1;
        for (int x = 0; x < automation::kEnd; ++x)
        {
            if (!automation::valid(x) || (x < automation::kGlobal && x % 64 < automation::dGroove && x / 64 != track_) || (x >= automation::kLfo && (x - automation::kLfo) / 5 != lfo)) continue;
            const float v = autoBase(x);
            if (!fresh && std::fabs(v - autoWas_[x]) > 1e-4f && hit < 0) hit = x;
            autoWas_[x] = v;
        }
        if (!fresh && lfo != autoLearnLfo_ && hit >= automation::kLfo) hit = -1;
        if (!fresh && hit < 0 && sel >= 0 && sel == autoLearnMod_ && n == autoLearnMods_)
            hit = m.depth != autoLearnDepth_ ? automation::kLfo + m.lfo * 5 + oDepth : m.offset != autoLearnOffset_ ? automation::kLfo + m.lfo * 5 + oOffset : -1;
        autoLearnMod_ = sel; autoLearnMods_ = n; autoLearnLfo_ = lfo; autoLearnDepth_ = m.depth; autoLearnOffset_ = m.offset;
        if (hit < 0) return;
        show(kAuLearn, 0.0f); autoLearning_ = false;
        if (addLane(hit)) autoSay(aLearned);
    }
    bool autoZoom() const { return getBool(kAuZoom); }
    void autoStepTo(automation::Lane& l, int step, float n) { for (int i = 0; i < automation::kDots; ++i) l.put(step * automation::kDots + i, automation::pack(n)); }
    float autoStepAt(const automation::Lane& l, int step) const { const uint16_t v = l.at(step * automation::kDots); return v == automation::kNone ? autoBase(l) : automation::unpack(v); }
    float autoZone(const automation::Lane& l, int from, int to) const   // the middle value of a part of the curve
    {
        const float base = autoBase(l);
        float sum = 0.0f; int n = 0;
        for (int i = from; i < to; i += std::max(1, (to - from) / 16), ++n) { const uint16_t v = l.at(i); sum += v == automation::kNone ? base : automation::unpack(v); }
        return n > 0 ? sum / (float)n : base;
    }
    void readAuto(bool mpcPlays)
    {
        if (mpcPlays) autoStop_ = -1;
        if (autoRec_ != 0 && ((autoMpc_ && !mpcPlays) || (autoStop_ >= 0 && (double)(clock_ - autoStop_) > 0.06 * sr_) || live_)) endAuto(aStopped);   // STOP, as with LIVE
        if (autoRec_ == 0) autoStop_ = -1;
        if (mpcPlays) autoClock_ = 0.0;
        autoMpc_ = mpcPlays;
        const int scope = getInt(kAuScope);
        if (scope != autoScope_) { endAuto(aStopped); autoScope_ = scope; autoSeen_ = ~0u; autoCount_.fetch_add(1); }
        learnAuto();
        const int rows = autoLanes_[scope];
        if (const int d = clicks(autoEncoder_, kAuWheel); d && rows > 0) { endAuto(aStopped); chooseLane(scope, laneNo(scope, mpc::clamp((autoSel_[scope] < 0 ? 0 : rowOfLane(scope, autoSel_[scope])) + d, 0, rows - 1))); }
        for (int r = 0; r < kAuRows; ++r)
        {
            const int i = laneNo(scope, autoTop_[scope] + r);
            if (tapped(kAuRow1 + r) && i >= 0 && i != autoSel_[scope]) { endAuto(aStopped); chooseLane(scope, i); }
            if (tapped(kAuTap1 + r) && i >= 0) { lane_a_[scope][i].on = !lane_a_[scope][i].on; autoCount_.fetch_add(1); }
        }
        const int sel = autoSel_[scope], target = sel >= 0 ? lane_a_[scope][sel].target.load() : -1, steps = autoSteps(scope, target), bars = (steps + kSteps - 1) / kSteps;
        int bar = mpc::clamp(autoBar_.load(), 0, bars - 1);
        if (tapped(kAuPrev)) bar = std::max(0, bar - 1);
        if (tapped(kAuNext)) bar = std::min(bars - 1, bar + 1);
        if (bar != autoBar_) { autoBar_ = bar; autoCount_.fetch_add(1); }
        if (tapped(kAuRec)) { if (autoRec_ != 0) endAuto(aStopped); else beginAuto(); }
        const bool smooth = tapped(kAuSmooth), copy = tapped(kAuCopy), paste = tapped(kAuPaste), clear = tapped(kAuClear), remove = tapped(kAuRemove);
        if (sel < 0) { if (smooth || copy || paste || clear || remove) autoSay(aNoLane); }
        else if (smooth || copy || paste || clear || remove)
        {
            endAuto(aStopped);
            automation::Lane& l = lane_a_[scope][sel];
            constexpr int size = kSteps * automation::kDots;
            const int n = steps * automation::kDots;
            if (copy) { for (int i = 0; i < size; ++i) autoClip_[i] = l.at(bar * size + i); autoClipped_ = true; autoSay(aCopied); }
            if (paste && !autoClipped_) autoSay(aNoBar);
            else if (paste) { for (int i = 0; i < size && bar * size + i < n; ++i) l.put(bar * size + i, autoClip_[i]); autoSay(aPasted); }
            if (clear) { l.clear(); autoSay(aCleared); }
            if (smooth) { smoothLane(l, n); autoSay(aSmooth); }
            if (remove) { dropLane(scope, sel); autoSay(aRemoved); }
            autoCount_.fetch_add(1);
        }
        for (int c = 0; c < kAuCats; ++c) if (tapped(kAuCat1 + c)) { autoKind_ = c; autoCount_.fetch_add(1); }
        for (int i = 0; i < kAuPicks; ++i)
            if (tapped(kAuPick1 + i))
            {
                const int x = autoPick(autoKind_, i, track_, autoLfo_);
                if (x == -2) { autoLfo_ = i; autoCount_.fetch_add(1); }
                else if (x >= 0 && autoKind_ < 2 && getMany() == 0) autoSay(aNoTrack);
                else if (x >= 0) { endAuto(aStopped); const uint32_t m = autoKind_ < 2 ? getMany() : 0; addLane(manyOf(x, m), m); }
            }
        for (int t = 0; t < kTracks; ++t) if (tapped(kAuTrack1 + t))
        {
            if (autoMany_ == kOneTrack) { hearTrack(t); chooseTrack(t); }
            else autoMany_ = autoMany_ ^ 1u << t;
            autoNote_ = aNone;
        }
        if (tapped(kAuAll)) { autoMany_ = autoMany_ == kAllTracks ? kOneTrack : kAllTracks; autoNote_ = aNone; }
        if (tapped(kAuSeveral)) { autoMany_ = autoMany_ == kOneTrack || autoMany_ == kAllTracks ? 1u << track_ : kOneTrack; autoNote_ = aNone; }
        autoKnobs(scope);
    }
    void smoothLane(automation::Lane& l, int n)   // the mean of each point and two on both sides, three times over. Parts without a curve stay so
    {
        for (int round = 0; round < 3; ++round)
        {
            int before[2] = {automation::kNone, automation::kNone};
            for (int i = 0; i < n; ++i)
            {
                const int own = l.at(i);
                if (own != automation::kNone)
                {
                    int sum = own, m = 1;
                    for (int v : {before[0], before[1], i + 1 < n ? (int)l.at(i + 1) : (int)automation::kNone, i + 2 < n ? (int)l.at(i + 2) : (int)automation::kNone}) if (v != automation::kNone) { sum += v; ++m; }
                    l.put(i, (uint16_t)(sum / m));
                }
                before[0] = before[1]; before[1] = own;
            }
        }
    }
    void autoKnobs(int scope)   // Q-Links 1 to 16: the steps of the bar that was chosen. The finger: what is under it. While it records, the first one is the value
    {
        const int sel = autoSel_[scope];
        automation::Lane* const l = sel >= 0 ? &lane_a_[scope][sel] : nullptr;
        const int steps = autoSteps(scope, l ? l->target.load() : -1), bar = autoBar_, points = steps * automation::kDots;
        auto zone = [&](int i) { return (int)((long long)points * i / kSteps); };
        if (autoRec_ == 2 && l) if (const float b = autoBase(*l); std::fabs(b - autoBaseWas_) > 1e-5f) { autoTake(b, autoBaseWas_); autoBaseWas_ = b; }   // its own knob, on another page
        for (int i = 0; i < kSteps * 2; ++i)
        {
            const bool finger = i >= kSteps;
            const int k = i % kSteps, index = (finger ? kAuDraw1 : kAuKnob1) + k;
            float& was = (finger ? autoDraw_ : autoKnob_)[k];
            const float v = getNormalised(index);
            if (std::fabs(v - was) <= 1e-5f) continue;
            const float before = was;
            was = v;
            if (!l) { autoSeen_ = ~0u; continue; }
            if (autoRec_ != 0) { if (autoRec_ == 2 && (finger || k == 0)) autoTake(v, before); continue; }
            if (!finger || autoZoom()) { if (bar * kSteps + k < steps) autoStepTo(*l, bar * kSteps + k, v); else autoSeen_ = ~0u; }
            else
            {
                const float base = autoBase(*l);
                for (int p = zone(k); p < zone(k + 1); ++p) { const uint16_t x = l->at(p); l->put(p, automation::pack((x == automation::kNone ? base : automation::unpack(x)) + v - before)); }
            }
            autoCount_.fetch_add(1);
        }
        if (autoRec_ == 2 && l && !autoWrites()) autoFollow();
        if (autoRec_ != 0) return;
        const float base = l ? autoBase(*l) : 0.0f;
        uint32_t now = autoCount_ * 31u + (uint32_t)steps * 7u + (autoZoom() ? 1u : 0u); { uint32_t b; std::memcpy(&b, &base, 4); now ^= b * 2654435761u; }
        if (now == autoSeen_) return;
        autoSeen_ = now;
        for (int i = 0; i < kSteps; ++i)
        {
            const bool in = l && bar * kSteps + i < steps;
            const float step = in ? autoStepAt(*l, bar * kSteps + i) : 0.0f, draw = !l ? 0.0f : autoZoom() ? step : autoZone(*l, zone(i), zone(i + 1));
            if (std::fabs(getNormalised(kAuKnob1 + i) - step) > 2e-5f) showN(kAuKnob1 + i, step);
            if (std::fabs(getNormalised(kAuDraw1 + i) - draw) > 2e-5f) showN(kAuDraw1 + i, draw);
            autoKnob_[i] = getNormalised(kAuKnob1 + i); autoDraw_[i] = getNormalised(kAuDraw1 + i);
        }
    }
    // ONE PASS writes from the first touch to the end, ROUND AND ROUND only while the knob moves.
    bool autoWrites() const { return autoTouched_ && (getBool(kAuPass) || (double)(clock_ - autoMoved_) < 0.35 * sr_); }
    // A turn moves the value that is there now, so it never jumps: after a pause, that is the curve (autoVal_ follows it, see
    // recordAuto()). If the knob stands somewhere else, the way to the end of its range fits the way that the value has left.
    void autoTake(float v, float before)
    {
        const float d = v - before, is = autoVal_, left = d > 0.0f ? 1.0f - is : is, own = d > 0.0f ? 1.0f - before : before;
        autoVal_ = mpc::clamp(is + d * mpc::clamp(left / std::max(1e-6f, own), 0.0f, 4.0f), 0.0f, 1.0f);
        autoTouched_ = true; autoMoved_ = clock_;
    }
    void autoFollow()   // while nothing is written, Q-Link 1 goes along with the curve, and the places for the finger now and then
    {
        const bool all = (double)(clock_ - autoFollowed_[1]) >= 0.4 * sr_;
        if (!all && (double)(clock_ - autoFollowed_[0]) < 0.03 * sr_) return;
        autoFollowed_[0] = clock_;
        if (all) autoFollowed_[1] = clock_;
        for (int i = 0; i < (all ? 1 + kSteps : 1); ++i)
        {
            const int index = i == 0 ? (int)kAuKnob1 : kAuDraw1 + i - 1;
            if (std::fabs(getNormalised(index) - autoVal_) > 5e-4f) { showN(index, autoVal_); (i == 0 ? autoKnob_[0] : autoDraw_[i - 1]) = getNormalised(index); }
        }
    }
    // ---- worker: what the page shows
    void autoText(int i, const std::string& s) { setText(autoSays_[i - kAuKnob1], s.empty() ? " " : s, i); }
    void showAuto(double t)
    {
        const bool page = t - autoSeenAt_ < 1200.0, add = t - autoAddAt_ < 1200.0;
        if (!page && !add) { if (getBool(kAuAdd)) show(kAuAdd, 0.0f); return; }   // whoever comes back sees the curves
        const int tap[10] = {autoScope_, autoSel_[autoScope_], autoLanes_[autoScope_], autoTop_[autoScope_], autoBar_, autoZoom() ? 1 : 0, autoNote_, autoKind_, page ? 1 : 0, add ? 1 : 0};
        if (t - autoShown_ < 45.0 && std::memcmp(tap, autoTap_, sizeof tap) == 0) return;   // the answer to a tap doesn't wait
        autoShown_ = t; std::memcpy(autoTap_, tap, sizeof tap);
        if (autoNote_ != aNone && autoNote_ != aLearn && t - autoNoteAt_ > 3000.0) autoNote_ = aNone;
        const int scope = autoScope_, sel = autoSel_[scope], rows = autoLanes_[scope], target = sel >= 0 ? lane_a_[scope][sel].target.load() : -1, rec = autoRec_;
        const std::string named = target < 0 ? "" : autoName(target);
        std::string say;
        switch (autoNote_.load())
        {
            case aNoLane: say = "ADD A PARAMETER FIRST"; break;
            case aNoTrack: say = "TAP THE TRACKS FIRST"; break;
            case aNoSong: say = "THE SONG HAS NO PARTS YET"; break;
            case aRecorded: say = "RECORDED"; break;
            case aStopped: say = "STOPPED"; break;
            case aFull: say = "16 CURVES ARE THE LIMIT"; break;
            case aAdded: case aLearned: say = "ADDED: " + upper(named); break;
            case aThere: say = "ALREADY THERE"; break;
            case aCopied: say = "BAR COPIED"; break;
            case aPasted: say = "BAR PASTED"; break;
            case aNoBar: say = "COPY A BAR FIRST"; break;
            case aCleared: say = "CURVE CLEARED"; break;
            case aRemoved: say = "REMOVED"; break;
            case aSmooth: say = "SMOOTHER"; break;
            case aLearn: say = "LEARN: TURN ANY KNOB OF STEG"; break;
            default: say = rows == 0 ? "ADD CHOOSES A PARAMETER" : rec == 1 ? "GET READY" : rec == 2 ? "TURN Q-LINK 1" : target >= 0 && lane_a_[scope][sel].used == 0 ? "NO CURVE YET: THE KNOB COUNTS" : "THE LIGHT: CURVE ON OR OFF";
        }
        autoText(kAuText, say);
        if (add) { showPicks(scope, say); if (!page) return; }
        autoText(kAuCount, std::to_string(rows) + " OF " + std::to_string((int)automation::kLanes));
        const int steps = autoSteps(scope, target), points = steps * automation::kDots, bars = (steps + kSteps - 1) / kSteps, bar = std::min(autoBar_.load(), bars - 1);
        const bool zoom = autoZoom();
        const int from = zoom ? bar * kSteps * automation::kDots : 0, span = zoom ? (int)(kSteps * automation::kDots) : points;
        autoText(kAuTitle, target < 0 ? "NOTHING CHOSEN" : autoWho(lane_a_[scope][sel], 14) + " :  " + named);
        const float at = autoAt_;
        std::string right = "BAR " + std::to_string(bar + 1) + " OF " + std::to_string(bars);
        if (rec == 2 || at >= 0.0f)
        {
            const float n = target < 0 ? -1.0f : rec == 2 && (autoTouched_ || autoFresh_) ? autoVal_.load() : automation::read([&](int i) { return lane_a_[scope][sel].at(i); }, points, at * (float)points);
            const std::string v = target < 0 ? "" : autoValue(target, n < 0.0f ? autoBase(lane_a_[scope][sel]) : n);
            right = (rec == 2 ? "REC  " : "") + v + "   BAR " + std::to_string((int)(std::max(at, 0.0f) * (float)steps) / kSteps + 1) + "/" + std::to_string(bars);
        }
        if (rec == 1) right = "ONE PASS: " + (steps % kSteps == 0 ? Steg::bars(bars) : std::to_string(steps) + " STEPS");
        autoText(kAuValue, right);
        autoText(kAuWhere, zoom ? "BAR " + std::to_string(bar + 1) + " IN VIEW" : "BAR " + std::to_string(bar + 1) + ",  STEPS 1 - " + std::to_string(std::max(1, std::min((int)kSteps, steps - bar * kSteps))));
        showIfNew(kAuRecLook, (float)rec);
        showIfNew(kAuBig, (float)(rec == 1 ? autoShow_.load() : 0));
        // the curve: 144 columns, each as high as its value
        const automation::Lane* const l = sel >= 0 ? &lane_a_[scope][sel] : nullptr;
        for (int c = 0; c < kAuCols; ++c)
        {
            const int p = from + (int)(((long long)c * 2 + 1) * span / (kAuCols * 2));
            const uint16_t v = l && p < points ? l->at(p) : automation::kNone;
            showIfNew(kAuCol1 + c, v == automation::kNone ? 0.0f : 1.0f + std::round(automation::unpack(v) * (float)(kAuHeights - 2)));
        }
        int band[kAuBits] = {};
        const int view[6] = {scope, sel, target, from, span, steps};
        if (std::memcmp(view, autoMarked_, sizeof view) != 0 || t - autoMarkedAt_ >= autoMarkEvery_)
        {
            autoMarkedAt_ = t; std::memcpy(autoMarked_, view, sizeof view);
            markLocks(scope, l, from, span, steps);
            autoMarkEvery_ = std::max(200.0, 50.0 * (nowMs() - t));   // a long song has many steps to look at: never more than a fiftieth of the time
        }
        for (int c = 0; c < kAuCols; ++c) if (const int p = from + (int)((long long)c * span / kAuCols); p / (kSteps * automation::kDots) == bar && p < points) band[c / 8] |= 128 >> (c & 7);
        for (int i = 0; i < kAuBits; ++i) { showIfNew(kAuLock1 + i, (float)autoLocks_[i]); showIfNew(kAuBand1 + i, (float)band[i]); }
        const float x = at < 0.0f ? -1.0f : (at * (float)points - (float)from) / (float)span * (float)(kAuBlocks * 32);
        const float x0 = rec != 2 ? -1.0f : x;
        for (int b = 0; b < kAuBlocks; ++b)
        {
            showIfNew(kAuPlay1 + b, x >= 0.0f && (int)x / 32 == b ? (float)((int)x % 32 + 1) : 0.0f);
            showIfNew(kAuWash1 + b, x0 < 0.0f ? 0.0f : (float)mpc::clamp((int)x0 - b * 32, 0, 32));
        }
        for (int i = 0; i < kAuTicks; ++i)
        {
            const int s = (from + span * i / kAuTicks) / automation::kDots;
            autoText(kAuTick1 + i, zoom ? std::to_string(s % kSteps + 1) : s % kSteps == 0 ? std::to_string(s / kSteps + 1) : steps < kSteps * 8 && s > 0 && steps / kAuTicks < 4 ? " " : std::to_string(s / kSteps + 1) + "." + std::to_string(s % kSteps + 1));
        }
        for (int r = 0; r < kAuRows; ++r)
        {
            const int i = laneNo(scope, autoTop_[scope] + r), to = i < 0 ? -1 : lane_a_[scope][i].target.load();
            const automation::Lane* const x = to < 0 ? nullptr : &lane_a_[scope][i];
            showIfNew(kAuState1 + r, to < 0 ? 0.0f : i == sel ? 2.0f : 1.0f);
            showIfNew(kAuOn1 + r, to < 0 ? 0.0f : x->on ? 2.0f : 1.0f);
            autoText(kAuName1 + r, to < 0 ? " " : autoName(to)); autoText(kAuWho1 + r, to < 0 ? " " : autoWho(*x, 11));
            const int n = autoSteps(scope, to) * automation::kDots;
            for (int c = 0; c < kAuMini; ++c) { const uint16_t v = x ? x->at((int)(((long long)c * 2 + 1) * n / (kAuMini * 2))) : automation::kNone; showIfNew(kAuMini1 + r * kAuMini + c, v == automation::kNone ? 0.0f : 1.0f + std::round(automation::unpack(v) * 15.0f)); }
        }
    }
    // The marks below the curve: a step that plays there has a lock of its own for this value, and the lock wins. With a curve for several
    // tracks it is any of them that follows this curve, in the song the steps of the patterns that play there.
    void markLocks(int scope, const automation::Lane* l, int from, int span, int steps)
    {
        std::fill(autoLocks_, autoLocks_ + kAuBits, 0);
        const int target = l ? l->target.load() : -1, one = automation::drumOf(target);
        if (target < 0 || (one < 0 && !automation::many(target))) return;
        const int k = automation::many(target) ? target - automation::kMany : target % 64;
        if (k >= kLocks) return;
        uint32_t tracks = one >= 0 ? 1u << one : l->tracks.load();
        if (one < 0) for (const automation::Lane& x : lane_a_[scope]) if (const int o = x.target; x.on && automation::drumOf(o) >= 0 && o % 64 == k) tracks &= ~(1u << o / 64);   // follows its own curve
        auto mark = [&](double at)   // in steps of the curve
        {
            const double c = (at * automation::kDots - from) * kAuCols / span;
            if (c > -1e-6 && c < kAuCols) for (int i = (int)(c + 1e-6), e = std::min((int)kAuCols, i + 2); i < e; ++i) autoLocks_[i / 8] |= 128 >> (i & 7);
        };
        if (scope == 0)
        {
            for (int t = 0; t < kTracks; ++t) if (tracks >> t & 1)
            {
                const int size = one >= 0 ? (int)kTicks : ticksOf(speed_[t]);   // its own curve goes at its own speed
                for (int n = 0; n * size < steps * kTicks; ++n) { const Step& x = step(t, 0, one >= 0 ? n : place((long long)n * size, lengthOf(t), getInt(kRestart), size).at); if (x.on && x.locks >> k & 1) mark((double)n * size / kTicks); }
            }
            return;
        }
        std::lock_guard<std::mutex> g(stateM_);   // no other project comes in between
        for (int i = 0, begin = 0; i < partCount_ && begin < steps; ++i)
        {
            const Part part = unpackPart(part_[i]);
            const int length = part.bars * kSteps;
            if (const Pattern* p = pat_[part.pattern].load()) for (int t = 0; t < kTracks; ++t) if (tracks >> t & 1 && p->len[t] > 0)
            {
                const int size = ticksOf(p->speed[t]);
                for (int n = 0; n * size < std::min(length, steps - begin) * kTicks; ++n) if (const SavedStep* x = p->at(t, place((long long)n * size, p->len[t], p->restart, size).at); x && x->locks >> k & 1) mark(begin + (double)n * size / kTicks);
            }
            begin += length;
        }
    }
    void showPicks(int scope, const std::string& say)   // the page ADD
    {
        const int kind = autoKind_, track = track_, lfo = autoLfo_;
        autoText(kAuAddText, autoNote_ != aNone ? say : kind < 2 && autoMany_ != kOneTrack ? (getMany() == 0 ? "TAP THE TRACKS" : "FOR " + tracksText(getMany(), 27)) : kind < 2 ? "FOR TRACK " + std::to_string(track + 1) + ":  " + trackName(track, 18) : kind == 4 ? "FOR LFO " + std::to_string(lfo + 1) : "FOR ALL TRACKS");
        for (int t = 0; t < kTracks; ++t) showIfNew(kAuTrackState1 + t, (float)(getMany() >> t & 1));
        showIfNew(kAuAllState, autoMany_ == kAllTracks ? 1.0f : 0.0f); showIfNew(kAuSeveralState, autoMany_ != kOneTrack && autoMany_ != kAllTracks ? 1.0f : 0.0f);
        for (int c = 0; c < kAuCats; ++c) showIfNew(kAuCatState1 + c, c == kind ? 1.0f : 0.0f);
        for (int i = 0; i < kAuPicks; ++i)
        {
            const uint32_t m = kind < 2 ? getMany() : 0;
            const int x = manyOf(autoPick(kind, i, track, lfo), m);
            bool there = false;
            if (x >= 0) for (const automation::Lane& l : lane_a_[scope]) there = there || (l.target == x && (!automation::many(x) || l.tracks == m));
            showIfNew(kAuPickState1 + i, x == -1 ? 0.0f : x == -2 ? (i == lfo ? 3.0f : 1.0f) : there ? 2.0f : 1.0f);
            autoText(kAuPickText1 + i, x == -1 ? " " : x == -2 ? "LFO " + std::to_string(i + 1) : autoName(x));
        }
    }
    // ---- saving: at the end of the state, only if there is a curve, so that a project without AUTO is the same as before
    void writeCurves(std::vector<uint8_t>& out)
    {
        bool any = autoLanes_[0] > 0 || autoLanes_[1] > 0;
        for (const auto& q : pat_) if (const Pattern* p = q.load()) any = any || !p->curves.empty();
        if (!any) return;
        for (char c : {'A', 'U', 'T', '1'}) out.push_back((uint8_t)c);
        const uint32_t now = autoCount_;
        if (autoBlob_.empty() || now != autoBlobAt_)   // UNDO looks four times a second
        {
            autoBlobAt_ = now; autoBlob_.clear();
            for (int s = 0; s < 2; ++s)
            {
                const size_t at = autoBlob_.size();
                autoBlob_.push_back(0);
                for (const automation::Lane& l : lane_a_[s]) if (l.target >= 0) { automation::write(l, l.used, autoBlob_); ++autoBlob_[at]; }
            }
        }
        out.insert(out.end(), autoBlob_.begin(), autoBlob_.end());
        for (const auto& q : pat_) if (const Pattern* p = q.load()) { out.push_back((uint8_t)p->curves.size()); for (const automation::Curve& c : p->curves) automation::write(c, (int)c.v.size(), out); }
    }

    // ------------------------------------------------------------------------------------------------ audio thread: MIDI out
    // 16 CH: each drum on its own channel, C3 plus Tune, so a drum can play a melody on another instrument.
    // CH 10: all drums on channel 10, on the notes of the pads 1-16 of a drum track. Those depend on the track's Pad Note Map:
    // 36-51 in a row (Chromatic C1), or in the order of the old MPCs (Classic MPC).
    static int classicNote(int t) { static const int n[kTracks] = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53}; return n[t]; }
    struct Note { int channel = 0, note = -1; double left = 0; };   // the sounding note of a track, -1 = none
    struct Sent { long long on = -1000000, off = -1000000; uint8_t vel = 0; bool back = false; };
    void readMidiMode()
    {
        const int m = midi_.ready() ? getInt(kMidiOut) : 0;
        if (m != midiMode_) { endNotes(); midiMode_ = m; }
    }
    int64_t dueAt(double frame) const { return blockAt_ + (int64_t)(frame * 1e9 / sr_); }
    void endNote(int t, double frame)
    {
        Note& x = notes_[t];
        if (x.note < 0) return;
        midi_.put(x.channel, x.note, 0, dueAt(frame));
        sent_[x.channel][x.note].off = clock_;
        x.note = -1;
    }
    void endNotes() { for (int t = 0; t < kTracks; ++t) endNote(t, frame_); }
    void playNote(int t, const Hit& h, float vel, double frames)
    {
        if (midiMode_ == 0) return;
        const bool own = midiMode_ == 1;
        const int channel = own ? t : 9, note = own ? mpc::clamp(60 + (int)std::lround(h.v[lTune]), 0, 127) : getBool(kClassic) ? classicNote(t) : 36 + t;
        const int v = mpc::clamp((int)std::lround(vel), 1, 127);
        endNote(t, frame_);
        if (!midi_.put(channel, note, v, dueAt(frame_) + 300000)) return;   // 0.3 ms after the end of the note before
        Sent& s = sent_[channel][note];
        s.on = clock_; s.vel = (uint8_t)v;
        // A little short of the next step, so that two equal notes stay two notes.
        notes_[t] = {channel, note, frame_ + std::max(0.003 * sr_, frames - 0.004 * sr_)};
    }
    void countNotes(int n)   // at the end of a block: ends the notes that end in the next one
    {
        for (int t = 0; t < kTracks; ++t)
        {
            Note& x = notes_[t];
            if (x.note < 0) continue;
            x.left -= n;
            if (x.left < n) endNote(t, n + std::max(0.0, x.left));
        }
    }
    // The MPC may send the port's notes back to this very track. They must not set steps: a note that left with the same
    // channel, note and velocity in the last 0.15 s is taken for that note.
    bool cameBack(const mpc::MidiEvent& ev)
    {
        if (!ev.isNoteOn() && !ev.isNoteOff()) return false;
        Sent& s = sent_[ev.channel() & 15][ev.note() & 127];
        const long long soon = (long long)(0.15 * sr_);
        if (ev.isNoteOn())
        {
            if (s.vel != ev.velocity() || clock_ - s.on > soon) return false;
            s.vel = 0; s.back = true; backAt_ = nowMs();
            return true;
        }
        if (!s.back || clock_ - s.off > soon) return false;
        s.back = false;
        return true;
    }

    // ------------------------------------------------------------------------------------------------ audio thread: voices
    int groupOf(int t) const { return trial_[t] ? trial_[t]->group : choke_[t].load(std::memory_order_relaxed); }   // a kit that is tried out has its own
    void choke(int t)   // a drum that starts ends the others of its mute group
    {
        const int g = groupOf(t);
        for (int u = 0; u < kTracks && g > 0; ++u) if (u != t && groupOf(u) == g) stopDrum(u);
    }
    // A drum that is chosen while Steg plays: heard on two voices of its own, so it cuts off nothing. The rest is quieter
    // meanwhile. After 1.5 s it fades out, so that a long loop does not go on over the song.
    void cue(uint32_t drums)
    {
        int t = 0;
        while (!(drums >> t & 1)) ++t;
        const Sound* snd = trial_[t] ? trial_[t] : sound_[t];
        if (!snd || snd->l.empty()) return;
        Hit h;
        hitOf(t, (const Step*)nullptr, h, time_);
        startVoice(t, h, 100.0f, 0.0, true);
        cueLeft_ = (long long)(1.5 * sr_);
        recPlays_ = false;
    }

    // ------------------------------------------------------------------------------------------------ audio thread: page RECORD
    // REC writes what a Steg Send hands over into take_. When it ends, the loader saves it as a file and puts it on the drum.
    void endPlay()   // PLAY on RECORD, and a drum that was chosen
    {
        for (Voice* v = voices_ + kTracks * 2; v != std::end(voices_); ++v) fadeOut(*v);
        recPlays_ = false;
    }
    void readRecord(bool plays)
    {
        if (tapped(kRecPlay))
        {
            if (recPlays_) endPlay();
            else if (recState_ == rReady)
            {
                cue(1u << track_);
                cueLeft_ = 1LL << 40;   // to its end
                recPlays_ = voices_[kTracks * 2].active || voices_[kTracks * 2 + 1].active;
            }
        }
        if (tapped(kRecMonitor) && recHears_) recIn_.askMonitor(!recIn_.monitor());
        if (!tapped(kRec)) return;
        const int begin = getInt(kRecBegin);
        switch (recState_)
        {
            case rReady:
                if (!take_.load(std::memory_order_acquire) || !recHears_) break;   // the page says NO INPUT
                endPlay();
                recTrack_ = track_.load(); recLen_ = 0; recBarAt_ = -1;
                recState_ = begin == 0 ? rRuns : rWaits;
                break;
            case rWaits: recState_ = rReady; break;
            case rRuns: if (begin == 2 && plays) recState_ = rEnds; else recState_ = rSaving; break;
            case rEnds: recState_ = rSaving; break;
            default: break;
        }
    }
    void keep(Take& k, float l, float r)
    {
        const uint32_t n = recLen_.load(std::memory_order_relaxed);
        if (n >= k.size()) return;
        k.l[n] = l; k.r[n] = r;
        std::atomic<float>& p = k.peak[n / Take::kPart];
        const float a = std::max(std::fabs(l), std::fabs(r));
        if (n % Take::kPart == 0 || a > p.load(std::memory_order_relaxed)) p.store(a, std::memory_order_relaxed);
        recLen_.store(n + 1, std::memory_order_release);
    }
    void record(const mpc::ProcessContext& ctx, bool plays)
    {
        readRecord(plays);
        const bool sounding = voices_[kTracks * 2].active || voices_[kTracks * 2 + 1].active;
        if (recPlays_ && !sounding) recPlays_ = false;
        if (recPlays_) for (const Voice* v = voices_ + kTracks * 2; v != std::end(voices_); ++v) if (v->active && v->fadeStep == 0.0f) recPlace_ = v->placeFrom + (float)(v->pos / (double)v->snd->l.size()) * (v->placeTo - v->placeFrom);
        if (const uint64_t c = trim_.exchange(0, std::memory_order_acq_rel))   // Start, End and Reverse of a new recording, from the loader
        {
            const int t = (int)(c >> 48 & 15), k[3] = {lStart, lEnd, lReverse};
            for (int i = 0; i < 3; ++i)
            {
                const float v = unpack((uint16_t)(c >> (16 * i)));
                base_[t][k[i]] = v;
                if (t == track_ && held_ == 0) showKnob(k[i], v);
            }
            for (int i = 0; i < 2; ++i) fade_[i][t] = trimFade_[i].load();
            showFades();
        }
        const int state = recState_;
        if (!recPage_ && (state == rReady || state == rSaving)) { recHears_ = false; return; }
        const mpc::Transport& t = ctx.transport;
        if (plays)
        {
            const double inc = t.bpm / 60.0 / ctx.sampleRate, bar = t.timeSigNumerator > 0 && t.timeSigDenominator > 0 ? 4.0 * t.timeSigNumerator / t.timeSigDenominator : 4.0;
            const double next = t.barStartPpq + std::ceil((t.ppqPos - t.barStartPpq) / bar - 1e-6) * bar;
            // The sound of this moment only arrives here a little later. By one block more if the effect runs after Steg, which
            // can't be known: then the recording begins that much early, which is better than without its first moment.
            if (next < t.ppqPos + ctx.numFrames * inc - 1e-9) recBarAt_ = clock_ + std::max(0LL, (long long)std::lround((next - t.ppqPos) / inc)) + std::max(0, recIn_.lag() - ctx.numFrames);
        }
        Take* const k = take_.load(std::memory_order_acquire);
        const int input = getInt(kRecInput);
        const int n = std::min((int)kRecBlock, ctx.numFrames);   // always the whole block at once: the reader stays one block behind
        {
            float* const l = recNow_[0];
            float* const r = recNow_[1];
            const bool any = recIn_.read(l, r, (uint32_t)n);
            recIdle_ = any ? 0 : recIdle_ + n;
            const float gain = std::pow(10.0f, get(kRecGain) * 0.05f);
            for (int i = 0; i < n; ++i)
            {
                recGain_ += 0.005f * (gain - recGain_);
                l[i] *= recGain_; r[i] *= recGain_;
                if (input == 1) r[i] = l[i]; else if (input == 2) l[i] = r[i]; else if (input == 3) l[i] = r[i] = 0.5f * (l[i] + r[i]);
                recTop_[0] = std::max(recTop_[0] * recFall_, std::fabs(l[i])); recTop_[1] = std::max(recTop_[1] * recFall_, std::fabs(r[i]));
                const bool bar = recBarAt_ >= 0 && clock_ + i >= recBarAt_;
                if (bar) recBarAt_ = -1;
                int s = recState_;
                if (s == rEnds && (bar || !plays)) recState_ = s = rSaving;
                if (s == rWaits && getInt(kRecBegin) == 1 && std::max(std::fabs(l[i]), std::fabs(r[i])) > kRecFrom)
                {
                    for (int b = 0; k && b < kRecBefore; ++b) keep(*k, recPast_[0][(recPastAt_ + b) % kRecBefore], recPast_[1][(recPastAt_ + b) % kRecBefore]);   // the very beginning of the attack
                    recState_ = s = rRuns;
                }
                if (s == rWaits && getInt(kRecBegin) != 1 && (bar || getInt(kRecBegin) == 0)) recState_ = s = rRuns;
                if ((s == rRuns || s == rEnds) && k)
                {
                    keep(*k, l[i], r[i]);
                    if (recLen_ >= k->size()) recState_ = rSaving;
                }
                recPast_[0][recPastAt_] = l[i]; recPast_[1][recPastAt_] = r[i]; recPastAt_ = (recPastAt_ + 1) % kRecBefore;
            }
        }
        recHears_ = recIdle_ < (int)(0.5 * sr_);
        if (!recHears_ && (recState_ == rRuns || recState_ == rEnds)) recState_ = rSaving;   // the effect was taken away
        recMonitor_ = recHears_ && recIn_.monitor();
        recLevel_[0] = recTop_[0]; recLevel_[1] = recTop_[1];
    }
    void startVoice(int t, const Hit& h, float vel, double frames, bool aside = false)
    {
        const Sound* snd = trial_[t] ? trial_[t] : sound_[t];   // a kit that is being tried out, or the track's own sound
        if (!snd || snd->l.empty()) return;
        // The part from Start to End, on zero crossings.
        Cut cut = cutOf(*snd, h.v[lStart], h.v[lEnd]);
        const size_t whole = snd->l.size();
        const bool cutFront = h.v[lReverse] > 0.5f ? cut.to < whole : cut.from > 0;
        float placeFrom = 0.0f, placeTo = 1.0f;
        double perMs = snd->rate * 0.001;
        if (stretchOf(h.n[lStretch]) > 0)
        {
            const stretch::Key k = keyOf(t, *snd, h.n[lStretch], h.n[lTune], h.n[lStart], h.n[lEnd], tempoOf(bpm_.load(std::memory_order_relaxed)));
            // Until the copy of a new Start or End is ready, the one from before plays: it has the right length.
            const bool drums = h.n[lStart] == base_[t][lStart] && h.n[lEnd] == base_[t][lEnd];
            if (const Copy* made = stretched(k, drums))
            {
                const double size = (double)made->sound->l.size(), part = (double)(made->key.to - made->key.from), f = size / part;
                auto at = [&](size_t x) { return mpc::clamp(((double)x - (double)made->key.from) * f, 0.0, size); };
                if (!made->key.samePart(k) || (cut.from == k.from && cut.to == k.to)) cut = {0, made->sound->l.size()};
                else cut = cutAt(*made->sound, std::min(at(cut.from), size * 0.99), at(cut.to));   // a slice of it, or an LFO moves Start or End
                placeFrom = (float)((double)made->key.from / (double)whole); placeTo = (float)((double)made->key.to / (double)whole);
                snd = made->sound; perMs *= f;
            }
        }
        const int pair = aside ? (int)kTracks : t;
        fadeOut(voices_[pair * 2 + lane_[pair]]);
        lane_[pair] ^= 1;
        Voice& v = voices_[pair * 2 + lane_[pair]];
        v.snd = snd; v.track = t; v.active = true; v.placeFrom = placeFrom; v.placeTo = placeTo;
        v.level = h.ownLevel ? param(kLevel).toPlain(h.n[lLevel]) * 0.01f : -1.0f; v.wave = -1.0f;
        v.fade = 1.0f; v.fadeStep = 0.0f; v.env = 1.0f;
        const double soft = std::min(kSoft * sr_, std::min(frames > 0 ? frames : 1e9, (double)(cut.to - cut.from) / std::max(0.01, std::pow(2.0, (h.v[lTune] + snd->tune) / 12.0) * snd->rate / sr_)) * 0.25);
        v.ending = -1.0f / (float)std::max(1.0, soft);
        v.stopAt = frames > 0 ? std::max(1LL, (long long)(frames - soft)) : -1;
        std::copy(h.v, h.v + kLocks, v.plain); std::copy(h.n, h.n + kLocks, v.still); std::copy(h.n, h.n + kLocks, v.own);
        v.locks = h.locks; v.glides = 0; v.curves = aside ? 0u : autoOn_[t] & kCurved & ~h.locks;
        if (v.curves != 0) for (int k = 0; k < kLocks; ++k) if (v.curves >> k & 1) v.still[k] = autoN_[t][k];
        v.back = h.v[lReverse] > 0.5f; v.moved = false; v.open = (v.curves & (1u << lCutoff | 1u << lReso)) != 0;
        v.amp = vel / 127.0f; v.amp *= v.amp;
        v.sweep = std::fabs(h.v[lFEnv]) < 0.5f ? 0.0f : h.v[lFEnv] * 0.06f;   // up to 6 octaves
        v.sweepMul = std::exp(-4.6f * kChunk / (h.v[lFDecay] * 0.001f * (float)sr_));
        setTone(v);
        const double tail = soft * std::fabs(v.inc);
        v.pos = v.back ? (double)cut.to - 1.0 : (double)cut.from;
        v.stopPos = v.back ? (double)cut.from + tail : (double)cut.to - tail;
        double in = trial_[t] ? 0.0 : fadeMs(fade_[0][t]) * perMs, out = trial_[t] ? 0.0 : fadeMs(fade_[1][t]) * perMs;
        if ((v.fades = in > 0.0 || out > 0.0))
        {
            fitFades(in, out, (double)(cut.to - cut.from));
            const double way = v.back ? -1.0 : 1.0;
            v.inAt = v.pos; v.inBy = in > 0.0 ? way / in : 0.0;
            v.outAt = v.back ? (double)cut.from : (double)cut.to; v.outBy = out > 0.0 ? way / out : 0.0;
        }
        const float decay = h.v[lDecay];
        v.attackStep = h.v[lAttack] < 1.02f ? (cutFront && !(v.fades && v.inBy != 0.0) ? 1.0f / (float)std::max(1.0, soft) : 0.0f) : 1.0f / (h.v[lAttack] * 0.001f * (float)sr_);
        v.attack = v.attackStep > 0.0f ? 0.0f : 1.0f;
        v.envMul = decay > 7900.0f ? 1.0f : std::exp(-6.9f / (decay * 0.001f * (float)sr_));   // -60 dB after Decay
        v.hold = 1.0f; v.heldL = v.heldR = 0.0f;
        v.fl.reset(); v.fr.reset();
    }
    void setTone(Voice& v)   // what an LFO can also change while the drum sounds
    {
        const Sound* snd = v.snd;
        const float* p = v.plain;
        v.inc = std::pow(2.0, (p[lTune] + snd->tune) / 12.0) * snd->rate / sr_ * (v.back ? -1.0 : 1.0);
        const float pan = p[lPan] * 0.02f, glide = v.moved ? 0.35f : 1.0f;   // no clicks where an LFO jumps
        v.gl += glide * (v.amp * snd->gainL * std::min(1.0f, 1.0f - pan) - v.gl);
        v.gr += glide * (v.amp * snd->gainR * std::min(1.0f, 1.0f + pan) - v.gr);
        for (int k = 0; k < SendBus::kSends; ++k) v.send[k] += glide * (p[lSend1 + k] * 0.01f - v.send[k]);
        const float cut = p[lCutoff], res = p[lReso] * 0.0095f;
        // OPEN means no filter, for every type. Only a low pass can still have a resonance or an envelope that closes it.
        v.mode = (mpc::dsp::SVF::Mode)mpc::clamp((int)std::lround(p[lFType]), 0, 2);
        v.filter = cut < 17800.0f || (v.mode == mpc::dsp::SVF::Mode::Lowpass && (res > 0.001f || v.sweep < 0.0f || v.open));
        v.cutoff = cut; v.reso = res;
        if (v.filter) { v.fl.set(cut, res); v.fr.set(cut, res); }
        const float d = p[lDrive] * 0.01f;
        v.drive = d < 0.005f ? 0.0f : 12.0f * d * std::sqrt(d);
        v.driveGain = v.drive > 0.0f ? 1.0f / std::tanh(v.drive) : 1.0f;
        v.bits = p[lBits] > 15.5f ? 0.0f : std::pow(2.0f, p[lBits] - 1.0f);
        v.holdStep = p[lRate] > 47000.0f ? 1.0f : std::min(1.0f, p[lRate] / (float)sr_);
        v.crush = v.bits > 0.0f || v.holdStep < 1.0f;
    }
    static float read(const std::vector<float>& d, double pos)   // cubic between the samples
    {
        const long i = (long)pos;
        return cubic(d.data(), i, (long)d.size(), (float)(pos - (double)i));
    }
    static float cubic(const float* d, long i, long n, float f)
    {
        float a, b, c, e;
        if (i >= 1 && i + 2 < n) { d += i; a = d[-1]; b = d[0]; c = d[1]; e = d[2]; }
        else
        {
            auto at = [&](long j) { return j < 0 || j >= n ? 0.0f : d[j]; };
            a = at(i - 1); b = at(i); c = at(i + 1); e = at(i + 2);
        }
        return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - e + f * (3.0f * (b - c) + e - a)));
    }
    void render(mpc::ProcessContext& ctx, int from, int to)
    {
        for (; from < to; from += kChunk)
        {
            const int n = std::min(kChunk, to - from);
            // Two groups of drums: those that the compressor works on, and the others. While it is off, all are in the first.
            float mix[2][2][kChunk] = {}, wet[2][2][kChunk] = {}, key[kChunk] = {}, send[SendBus::kSends][2][kChunk] = {};
            // MIDI ONLY: the drums' own sounds are silent, but only while notes really go out, and not while a kit is tried out.
            const bool silent = midiMode_ != 0 && getBool(kMidiOnly) && !previewing_;
            runAuto(time_ + from / stepFrames_);
            const float volume = held(kVolume) * 0.01f;
            for (int t = 0; t < kTracks; ++t) smooth_[t] += 0.2f * ((autoOn_[t] >> lLevel & 1 ? param(kLevel).toPlain(autoN_[t][lLevel]) * 0.01f : levelOf(t)) - smooth_[t]);
            readMixer();
            runLfos(time_ + from / stepFrames_, n / stepFrames_);
            const bool squeezed = coBlend_ > 0.0f;
            const int listen = (int)std::lround(held(kCoSide)) - 1;
            bool punched[2] = {};
            float peak[kTracks] = {};
            open_ += 0.2f * ((silent ? 0.0f : 1.0f) - open_);
            const Voice* const aside = voices_ + kTracks * 2;
            if ((aside[0].active || aside[1].active) && cueLeft_ > 0 && (cueLeft_ -= n) <= 0)
                for (Voice* v = voices_ + kTracks * 2; v != std::end(voices_); ++v) if (v->active) v->fadeStep = -1.0f / (0.15f * (float)sr_);
            duck_ += ((aside[0].active || aside[1].active) && cueLeft_ > 0 ? 0.15f : 0.03f) * ((aside[0].active || aside[1].active) && cueLeft_ > 0 ? kDuck - duck_ : 1.0f - duck_);
            for (Voice& v : voices_)
            {
                if (!v.active) continue;
                float loud = v.level >= 0.0f ? v.level : smooth_[v.track], by[kLocks + 1] = {};
                if (const uint32_t curves = &v < aside ? autoOn_[v.track] & kCurved & ~v.locks : 0u; (curves | v.curves | (uint32_t)v.glides) != 0)
                {
                    bool other = false;
                    for (uint32_t m = curves | v.curves; m != 0; m &= m - 1)   // where a curve ends, the knob counts again
                    {
                        const int k = __builtin_ctz(m);
                        const float n = curves >> k & 1 ? autoN_[v.track][k] : v.own[k];
                        if (n == v.still[k]) continue;
                        v.still[k] = n; v.plain[k] = param(lockParam(k)).toPlain(n); other = true;
                    }
                    v.curves = curves;
                    if (other) { v.glides = 12; v.moved = true; }
                    if (v.glides > 0) { --v.glides; v.open = v.open || (curves & (1u << lCutoff | 1u << lReso)) != 0; setTone(v); }
                }
                if (const uint32_t moved = modCount_ == 0 ? 0u : lfoSum(v.track, time_ + from / stepFrames_, false, by) & kFlowing)
                {
                    v.moved = true; v.open = (moved & (1u << lCutoff | 1u << lReso)) != 0;
                    for (int k = 0; k < kLocks; ++k) if (moved >> k & 1) v.plain[k] = param(lockParam(k)).toPlain(mpc::clamp(v.still[k] + by[k], 0.0f, 1.0f));
                    setTone(v);
                    if (moved >> lLevel & 1)
                    {
                        const float to = param(kLevel).toPlain(mpc::clamp((v.level >= 0.0f ? v.still[lLevel] : baseNow(v.track, lLevel)) + by[lLevel], 0.0f, 1.0f)) * 0.01f;
                        loud = v.wave = v.wave < 0.0f ? to : v.wave + 0.35f * (to - v.wave);
                    }
                }
                const Sound& s = *v.snd;
                const bool stereo = !s.r.empty();
                const double end = (double)s.l.size();
                const float level = open_ * loud * (&v >= aside ? 1.0f : duck_);
                const bool drum = &v < aside;   // not what is only tried out
                const float strip = drum ? mxVol_[v.track] : 1.0f, in = drum ? mxSend_[v.track].load(std::memory_order_relaxed) : 0.0f;
                const int group = squeezed && !(drum && mxOwn_[v.track]) ? 1 : 0;
                const bool heardBy = squeezed && drum && v.track == listen;
                auto& out = mix[group]; auto& into = wet[group];
                punched[group] = punched[group] || in > 0.0f;
                float top = 0.0f;
                if (v.filter && v.sweep != 0.0f)
                {
                    const float c = std::min(18000.0f, v.cutoff * std::exp2(v.sweep));
                    v.fl.set(c, v.reso); v.fr.set(c, v.reso);
                    v.sweep = std::fabs(v.sweep) < 0.002f ? 0.0f : v.sweep * v.sweepMul;
                }
                // Everything that moves with each frame is kept in locals: the compiler can't know that the buffers below aren't part of v.
                double pos = v.pos;
                const double inc = v.inc;
                float attack = v.attack, env = v.env, fade = v.fade, fadeStep = v.fadeStep;
                const float *const dl = s.l.data(), *const dr = stereo ? s.r.data() : dl;
                const long size = (long)s.l.size();
                const float dry = 1.0f - in;
                mpc::dsp::SVF fl = v.fl, fr = v.fr;
                auto tone = [mode = v.mode](mpc::dsp::SVF& f, float x) { float lp, bp, hp; f.processAll(x, lp, bp, hp); return mode == mpc::dsp::SVF::Mode::Lowpass ? lp : mode == mpc::dsp::SVF::Mode::Bandpass ? bp : hp; };
                int sendTo[SendBus::kSends], sends = 0;
                for (int k = 0; k < SendBus::kSends; ++k) if (v.send[k] != 0.0f) sendTo[sends++] = k;
                for (int i = 0; i < n; ++i)
                {
                    const long at = (long)pos;
                    const float f = (float)(pos - (double)at);
                    float l = cubic(dl, at, size, f), r = stereo ? cubic(dr, at, size, f) : l;
                    if (v.crush)
                    {
                        if (v.hold >= 1.0f)
                        {
                            v.hold -= 1.0f;
                            v.heldL = v.bits > 0.0f ? std::round(l * v.bits) / v.bits : l;
                            v.heldR = v.bits > 0.0f ? std::round(r * v.bits) / v.bits : r;
                        }
                        v.hold += v.holdStep;
                        l = v.heldL; r = v.heldR;
                    }
                    if (v.drive > 0.0f) { l = std::tanh(l * v.drive) * v.driveGain; r = stereo ? std::tanh(r * v.drive) * v.driveGain : l; }
                    if (v.filter) { l = tone(fl, l); r = stereo ? tone(fr, r) : l; }
                    float g = attack * env * fade * level;
                    if (v.fades)
                    {
                        if (v.inBy != 0.0) g *= fadeCurve((float)((pos - v.inAt) * v.inBy));
                        if (v.outBy != 0.0) g *= fadeCurve((float)((v.outAt - pos) * v.outBy));
                    }
                    l *= g * v.gl; r *= g * v.gr;
                    l *= strip; r *= strip;
                    out[0][i] += l * dry; out[1][i] += r * dry;
                    if (in > 0.0f) { into[0][i] += l * in; into[1][i] += r * in; }
                    if (heardBy) key[i] += 0.5f * (l + r);
                    top = std::max(top, std::max(std::fabs(l), std::fabs(r)));
                    for (int j = 0; j < sends; ++j) { const int k = sendTo[j]; send[k][0][i] += l * v.send[k]; send[k][1][i] += r * v.send[k]; }
                    pos += inc;
                    if (attack < 1.0f) attack = std::min(1.0f, attack + v.attackStep); else env *= v.envMul;   // Decay begins after the attack
                    fade += fadeStep;
                    if (fadeStep == 0.0f && ((v.stopAt > 0 && --v.stopAt == 0) || (v.back ? pos <= v.stopPos : pos >= v.stopPos))) fadeStep = v.ending;
                    if (pos >= end || pos < 0.0 || fade <= 0.0f || env < 1e-4f) { v.active = false; break; }
                }
                v.pos = pos; v.attack = attack; v.env = env; v.fade = fade; v.fadeStep = fadeStep; v.fl = fl; v.fr = fr;
                if (drum) peak[v.track] += top;
            }
            if (preview_ && previewPos_ < (double)preview_->l.size())
            {
                const Sound& p = *preview_;
                for (int i = 0; i < n; ++i, previewPos_ += p.rate / sr_)
                {
                    const float l = read(p.l, previewPos_);
                    mix[squeezed][0][i] += 0.7f * l; mix[squeezed][1][i] += 0.7f * (p.r.empty() ? l : read(p.r, previewPos_));
                }
            }
            for (int t = 0; t < kTracks; ++t) if (peak[t] > mxPeak_[t].load(std::memory_order_relaxed)) mxPeak_[t].store(peak[t], std::memory_order_relaxed);
            for (int g = 0; g < 2; ++g)
            {
                if (punched[g]) puLeft_[g] = (int)(4.0 * sr_);   // the room rings out
                if (puLeft_[g] <= 0) continue;
                puLeft_[g] -= n;
                punch_[g].run(wet[g][0], wet[g][1], n, puSet_);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) mix[g][c][i] += wet[g][c][i];
            }
            if (squeezed)
            {
                if (listen < 0) for (int i = 0; i < n; ++i) key[i] = 0.5f * (mix[0][0][i] + mix[0][1][i]);
                mixer::Compressor::Set c = coSet_;
                c.mix *= coBlend_;
                comp_.run(mix[0][0], mix[0][1], key, n, c);
                for (int c2 = 0; c2 < 2; ++c2) for (int i = 0; i < n; ++i) mix[0][c2][i] += mix[1][c2][i];
            }
            else comp_.cut = 0.0f;
            coCut_.store(comp_.cut, std::memory_order_relaxed);
            for (int i = 0; i < n; ++i)
            {
                vol_ += 0.002f * (volume - vol_);
                mix[0][0][i] *= vol_; mix[0][1][i] *= vol_;
                for (int k = 0; k < SendBus::kSends; ++k) bus_.put(k, (uint32_t)(from + i), send[k][0][i] * vol_, send[k][1][i] * vol_);
            }
            if (held(kLiOn) >= 0.5f) limit_.run(mix[0][0], mix[0][1], n, mixer::toGain(held(kLiGain)), mixer::toGain(held(kLiCeiling))); else limit_.cut = 1.0f;
            liCut_.store(-mixer::toDb(limit_.cut), std::memory_order_relaxed);
            for (int c = 0; c < 2; ++c) std::copy(mix[0][c], mix[0][c] + n, ctx.outputs[c] + from);
        }
    }

    // ------------------------------------------------------------------------------------------------ loading a project
    bool parseState(const uint8_t* d, size_t n, State& st)
    {
        size_t p = 1;
        bool ok = n > 1;
        auto raw = [&](void* to, size_t c) { if (!ok || c > n - p) { ok = false; std::memset(to, 0, c); return; } std::memcpy(to, d + p, c); p += c; };
        auto i32 = [&] { int32_t v; raw(&v, 4); return (int)v; };
        auto f32 = [&](float lo, float hi, float def) { float v; raw(&v, 4); return v >= lo && v <= hi ? v : def; };   // NaN -> def
        auto str = [&] {
            const int c = i32();
            if (!ok || c < 0 || c > 4096 || (size_t)c > n - p) { ok = false; return std::string(); }
            std::string s(reinterpret_cast<const char*>(d + p), (size_t)c); p += (size_t)c; return s;
        };
        for (int t = 0; t < kTracks; ++t)
        {
            st.vel[t] = 100;
            for (int k = 0; k < kLocks; ++k) st.base[t][k] = param(lockParam(k)).toNormalised(param(lockParam(k)).def);
        }
        Source src[kTracks];
        if (!ok) return false;
        if (d[0] == 1)   // version 0.1: velocity, locks, note, tune, decay for 16 steps, 3 knob values, "a pad was held"
        {
            int vel[kSteps], locks[kSteps]; float tune[kSteps], decay[kSteps], base[3];
            for (int& v : vel) v = i32();
            for (int& v : locks) v = i32();
            for (int& v : st.note) v = i32();
            for (float& v : tune) v = f32(-24, 24, 0);
            for (float& v : decay) v = f32(40, 1500, 350);
            for (float& v : base) v = f32(-24, 1500, 100);
            st.oldHeld = i32() != 0;
            if (!ok) return false;
            st.old = true;
            src[0].path = "kick"; src[0].name = "Kick";
            st.base[0][lTune] = param(kTune).toNormalised(base[0]);
            st.base[0][lDecay] = param(kDecay).toNormalised(base[1]);
            st.vel[0] = mpc::clamp((int)base[2], 1, 127);
            for (int s = 0; s < kSteps; ++s)
            {
                SavedStep x{};
                x.at = (uint16_t)s; x.vel = (uint8_t)mpc::clamp(vel[s], 1, 127); x.locks = (uint32_t)(locks[s] & 3);   // same two bits
                x.v[lTune] = pack(param(kTune).toNormalised(tune[s])); x.v[lDecay] = pack(param(kDecay).toNormalised(decay[s]));
                st.steps.push_back(x);
            }
        }
        else if (d[0] >= 2 && d[0] <= 10)   // 2 = version 0.2: one length for all tracks, in bars; 3 = version 0.3.0: no Attack
        {
            st.track = mpc::clamp(i32(), 0, kTracks - 1); st.bar = mpc::clamp(i32(), 0, kBarMax - 1); 
            if (d[0] == 2) st.common = kSteps * mpc::clamp(i32(), 1, kBarMax);
            else
            {
                st.common = mpc::clamp(i32(), 1, kLenMax); const int how = i32(); st.own = how & 1; st.restart = mpc::clamp(i32(), 0, 6);
                for (int& v : st.len) v = mpc::clamp(i32(), 0, kLenMax);
                if (how == 0) { st.restart = 0; for (int& v : st.len) v = 0; }   // sounds as it was saved: see kFreeLen
            }
            for (int& v : st.note) v = i32();
            for (int t = 0; t < kTracks; ++t)
            {
                Source& s = src[t];
                s.path = str(); s.name = str();
                s.tune = f32(-72, 72, 0); s.gain = f32(0, 8, 1); s.pan = f32(0, 1, 0.5f);
                s.start = f32(0, 1e9f, 0); s.end = f32(0, 1e9f, 0); s.reverse = i32() != 0; s.group = i32();
                const float level = f32(0, 100, 80); st.vel[t] = mpc::clamp(i32(), 1, 127);
                for (int k = 0; k < (d[0] < 4 ? 14 : d[0] < 6 ? 15 : d[0] < 8 ? 24 : d[0] < 9 ? 25 : (int)kLocks); ++k) st.base[t][k] = f32(0, 1, st.base[t][k]);
                if (d[0] == 9) st.base[t][lStretch] = stretch::fromOld(st.base[t][lStretch]);
                if (d[0] < 6) st.base[t][lLevel] = param(kLevel).toNormalised(level);   // it could not be locked before
            }
            const int count = i32();
            if (!ok || count < 0 || count > kTracks * kBarMax * kSteps) return false;
            st.steps.reserve((size_t)count);
            for (int i = 0; i < count && ok; ++i)
            {
                SavedStep x{};
                raw(&x.at, 2); raw(&x.vel, 1);
                if (d[0] < 6) { uint16_t old = 0; raw(&old, 2); x.locks = old; } else raw(&x.locks, 4);
                x.vel = (uint8_t)mpc::clamp((int)x.vel, 1, 127);
                for (int k = 0; k < kLocks; ++k) if (x.locks & (1u << k)) raw(&x.v[k], 2);
                if (d[0] == 9 && x.locks & (1u << lStretch)) x.v[lStretch] = pack(stretch::fromOld(unpack(x.v[lStretch])));
                if (x.at < kTracks * kBarMax * kSteps) st.steps.push_back(x);
            }
            for (int t = 0; t < kTracks; ++t) st.choke[t] = src[t].group;   // before 0.5 only the kits had groups
            if (d[0] >= 5)
            {
                for (int& v : st.mix) v = mpc::clamp(i32(), 0, 2);
                for (int& v : st.choke) v = mpc::clamp(i32(), 0, (int)kGroups);
            }
            fitGroups(st.choke);
            const int patterns = d[0] >= 7 ? i32() : 0;
            if (!ok || patterns < 0 || patterns > kPatterns) return false;
            std::vector<int> slots;
            for (int i = 0; i < patterns && ok; ++i)
            {
                std::unique_ptr<Pattern> p(new Pattern());
                const int slot = i32();
                const int how = i32(); p->own = how & 1; p->restart = mpc::clamp(i32(), 0, 6);
                if (how == 0) p->restart = 0;
                for (int& v : p->len) v = mpc::clamp(i32(), 1, (int)kLenMax);
                const int steps = i32();
                if (!ok || slot < 0 || slot >= kPatterns || steps < 0 || steps > kTracks * kBarMax * kSteps) return false;
                for (int s = 0; s < steps && ok; ++s)
                {
                    SavedStep x{};
                    raw(&x.at, 2); raw(&x.vel, 1); raw(&x.locks, 4);
                    x.vel = (uint8_t)mpc::clamp((int)x.vel, 1, 127);
                    for (int k = 0; k < kLocks; ++k) if (x.locks & (1u << k)) raw(&x.v[k], 2);
                    if (d[0] == 9 && x.locks & (1u << lStretch)) x.v[lStretch] = pack(stretch::fromOld(unpack(x.v[lStretch])));
                    if (x.at < kTracks * kBarMax * kSteps) p->steps.push_back(x);
                }
                p->finish();
                if (st.pattern[slot]) return false;
                st.pattern[slot] = std::move(p); slots.push_back(slot);
            }
            const int parts = d[0] >= 7 ? i32() : 0;
            if (!ok || parts < 0 || parts > kParts) return false;
            std::vector<int> place;   // of each part that is kept, for the loops at the end
            for (int i = 0; i < parts; ++i)
            {
                Part p = unpackPart((uint32_t)i32());
                p.bars = mpc::clamp(p.bars, 1, (int)kBarMax);
                if (p.pattern < kPatterns && st.pattern[p.pattern]) { p.loop = false; st.song.push_back(packPart(p)); place.push_back(i); }
            }
            st.hasLayout = d[0] >= 8;
            if (st.hasLayout) for (int& v : st.layout) v = mpc::clamp(i32(), 0, (int)kTargets - 1);
            if (st.hasLayout) for (uint32_t& v : st.lfo) v = pack4(unpackLfo((uint32_t)i32()));
            const int mods = st.hasLayout ? i32() : 0;
            if (!ok || mods < 0 || mods > kMods) return false;
            for (int i = 0; i < mods; ++i) { Mod m = unpackMod((uint32_t)i32()); m.offset = 0; st.mods.push_back(pack4(m)); }
            if (ok && n - p >= 8)
            {
                const uint32_t low = (uint32_t)i32(), loops[2] = {low, (uint32_t)i32()};
                for (size_t i = 0; i < place.size(); ++i) if (loops[place[i] / 32] >> (place[i] % 32) & 1) st.song[i] |= 1u << 31;
            }
            if (ok && n - p >= 4u * (size_t)(kTracks * (1 + patterns) + parts))
            {
                auto timing = [&](int& speed, int& swing) { const int v = i32(); speed = mpc::clamp(v & 0xFF, 0, kSpeeds - 1); swing = mpc::clamp(v >> 8 & 0xFF, (int)kNoSwing, 75); };
                for (int t = 0; t < kTracks; ++t) timing(st.speed[t], st.swing[t]);
                std::sort(slots.begin(), slots.end());   // saved in this order
                for (int slot : slots) for (int t = 0; t < kTracks; ++t) timing(st.pattern[slot]->speed[t], st.pattern[slot]->swing[t]);
                std::vector<int> swings;
                for (int i = 0; i < parts; ++i) swings.push_back(i32());
                for (size_t i = 0; i < place.size(); ++i) { Part x = unpackPart(st.song[i]); const int v = swings[(size_t)place[i]]; x.swing = (v & 0xFF) < kNoSwing ? 0 : std::min(v & 0xFF, 75); x.solos = (uint32_t)v >> 8 & 0xFFFFu; x.mutes &= ~x.solos; st.song[i] = packPart(x); }
            }
            if (ok && mods > 0 && n - p >= 4u * (size_t)mods) for (uint32_t& v : st.mods) { Mod m = unpackMod(v); m.offset = mpc::clamp(i32(), -100, 100); v = pack4(m); }
            if (ok && n - p >= 8u * kNameWords * (size_t)patterns)
                for (int slot : slots)
                {
                    char b[8 * kNameWords] = {};
                    raw(b, sizeof b);
                    b[kPatNameMax] = 0;
                    for (size_t i = 0, end = std::strlen(b); i < sizeof b; ++i) if (i >= end) b[i] = 0; else if ((unsigned char)b[i] < 32 || (unsigned char)b[i] > 126) b[i] = '-';
                    std::memcpy(st.name[slot].data(), b, sizeof b);
                }
            if (ok && patterns > 0 && n - p >= (size_t)(kSteps * 2 + 1 + kTracks) * (size_t)patterns)
                for (int slot : slots)
                {
                    Feel& f = st.pattern[slot]->feel;
                    int8_t b[kSteps * 2 + 1 + kTracks];
                    raw(b, sizeof b);
                    for (int i = 0; i < kSteps; ++i) { f.groove.vel[i] = (int8_t)mpc::clamp((int)b[i], -100, 100); f.groove.time[i] = (int8_t)mpc::clamp((int)b[kSteps + i], -50, 50); }
                    f.amount = mpc::clamp((int)b[kSteps * 2], 0, 100);
                    for (int t = 0; t < kTracks; ++t) f.depth[t] = mpc::clamp((int)b[kSteps * 2 + 1 + t], 0, 100);
                    f.finish();
                    st.pattern[slot]->grooved = true;
                }
            if (ok && n - p >= 6 && std::memcmp(d + p, "AUT1", 4) == 0)   // the curves
            {
                p += 4;
                auto lanes = [&](std::vector<automation::Curve>& to, int most) {
                    if (p >= n || d[p] > automation::kLanes) return false;
                    for (int i = d[p++]; i > 0; --i) { automation::Curve c; if (!automation::parse(d, n, p, most, c)) return false; if (automation::valid(c.target) && (!automation::many(c.target) || c.tracks)) to.push_back(std::move(c)); }
                    return true; };
                bool good = lanes(st.curves[0], kLenMax * automation::kDots) && lanes(st.curves[1], kAutoSong * automation::kDots);
                for (int slot : slots) good = good && lanes(st.pattern[slot]->curves, kLenMax * automation::kDots);
            }
            if (ok && n - p >= 4 + sizeof st.fade && std::memcmp(d + p, "FAD1", 4) == 0)
            {
                p += 4;
                for (auto& f : st.fade) for (float& x : f) x = f32(0.0f, 100.0f, 0.0f);
            }
            if (!ok) return false;
        }
        else return false;
        for (int t = 0; t < kTracks; ++t) sourcesIn_[t] = src[t];
        return true;
    }
    bool applyState()   // audio thread (or before audio runs)
    {
        if (!statePending_) return false;
        std::unique_lock<std::mutex> g(stateM_, std::try_to_lock);
        if (!g.owns_lock() || !statePending_) return false;   // the next block tries again
        State& st = *state_;
        const bool past = st.kind == sPast;        // the view, mutes, chosen things and the place in the song stay
        const int patWas = patSel_, partWas = partSel_, lfoWas = lfoSel_, modWas = modSel_;
        if (past) for (size_t i = 0; i < st.knobs.size(); ++i) showIfNew(pastKnobs()[i], st.knobs[i]);
        if (st.kind == sFresh)   // RESET: the knobs, switches and lists too
        {
            for (int i = 0; i < kNumParams; ++i) if (const float n = param(i).toNormalised(param(i).def); getNormalised(i) != n) showN(i, n);
            clipBar_ = 0; stepClips_ = 0;
            for (Voice& v : voices_) v.active = false;
        }
        for (int i = 0; i < kTracks * kBarMax * kSteps; ++i) { steps_[(size_t)i].on = 0; steps_[(size_t)i].locks = 0; }
        for (const SavedStep& x : st.steps)
        {
            Step& s = steps_[x.at];
            s.on = st.old ? (uint8_t)getBool(kStep1 + x.at) : 1;   // 0.1 kept on/off in the Step parameters
            s.vel = x.vel; s.locks = s.on ? x.locks : 0;
            for (int k = 0; k < kLocks; ++k) s.v[k] = x.v[k];
        }
        for (int s = 0; s < kSteps; ++s) noteMap_[s] = st.note[s];
        for (int t = 0; t < kTracks; ++t)
        {
            baseVel_[t] = st.vel[t];
            for (int k = 0; k < kLocks; ++k) base_[t][k] = st.base[t][k];
        }
        if (!past) { liveFollows_ = false; endLoop(); }
        for (float& x : punchWas_) x = -1.0f;   // loaded, not turned
        if (st.kind == sProject && getBool(kLive)) show(kLive, 0.0f);   // a project never opens playing
        if (st.old && !st.oldHeld) { base_[0][lTune] = getNormalised(kTune); base_[0][lDecay] = getNormalised(kDecay); baseVel_[0] = getInt(kVel); }
        if (!past) { track_ = st.track; bar_ = st.bar; }
        held_ = 0;
        fileEncoder_.last = fileEncoder_.before = getNormalised(kWheel); trackEncoder_.last = trackEncoder_.before = getNormalised(kTrackWheel); lenEncoder_.last = lenEncoder_.before = getNormalised(kLenWheel);
        if (getInt(kSure) != sNo) show(kSure, 0.0f);
        if (getBool(kStepCopy)) show(kStepCopy, 0.0f);
        mixPressed_ = getBool(kMixPress);
        for (int i = 0; i < kNumParams; ++i) { pushed_[i] = getBool(i); pushedAt_[i] = 0; }   // saved while a key was pushed in: no tap
        common_ = st.common;
        for (int t = 0; t < kTracks; ++t) { len_[t] = st.len[t]; if (!past) mix_[t] = st.mix[t]; choke_[t] = st.choke[t]; speed_[t] = st.speed[t]; swing_[t] = st.swing[t]; fade_[0][t] = st.fade[0][t]; fade_[1][t] = st.fade[1][t]; }
        show(kOwnLen, (float)st.own); wasOwn_ = st.own != 0;
        show(kRestart, (float)st.restart);
        for (int i = 0; i < kPatterns; ++i)
        {
            if (Pattern* p = st.pattern[i].get(); p && !p->grooved) { readGroove(p->feel); p->grooved = true; }   // up to 1.1.2, all patterns played with the groove of the page
            patSpeed_[i] = st.pattern[i] ? st.pattern[i]->commonSpeed() : (int)kNormal;
            patBars_[i] = st.pattern[i] ? st.pattern[i]->bars() : 0;
            for (int w = 0; w < kNameWords; ++w) patName_[i][w] = st.name[i][(size_t)w];
            st.pattern[i].reset(pat_[i].exchange(st.pattern[i].release()));   // only changes hands, nothing is freed: see State
        }
        bool sameSong = past && partCount_ == (int)st.song.size();
        for (size_t i = 0; i < st.song.size(); ++i) { sameSong = sameSong && part_[i] == st.song[i]; part_[i] = st.song[i]; }
        partCount_ = (int)st.song.size();
        if (!sameSong) songRun_ = -1;
        playing_ = &feel_;
        if (!st.hasLayout) factoryLayout(st.layout, true);   // a project from before 1.0 keeps the knobs it had
        for (int i = 0; i < kSlots; ++i) slot_[i] = st.layout[i];
        for (int i = 0; i < kLfos; ++i) lfo_[i] = st.lfo[i];
        autoRec_ = 0; autoShow_ = 0; autoClock_ = 0.0; autoStop_ = -1;
        takeCurves(0, st.curves[0]); takeCurves(1, st.curves[1]);
        autoEncoder_.last = autoEncoder_.before = getNormalised(kAuWheel);
        for (int i = 0; i < kSteps; ++i) { autoKnob_[i] = getNormalised(kAuKnob1 + i); autoDraw_[i] = getNormalised(kAuDraw1 + i); }
        if (getBool(kAuLearn)) show(kAuLearn, 0.0f);
        modCount_ = (int)st.mods.size();
        for (size_t i = 0; i < st.mods.size(); ++i) mod_[i] = st.mods[i];
        modEncoder_.last = modEncoder_.before = getNormalised(kModWheel); modTop_ = 0;
        lfoSel_ = past ? lfoWas : 0; chooseMod(past ? modWas : 0);
        layoutChanged();
        forgetTold();
        for (int i = 0; i < kSlots; ++i) slotSeen_[i] = slotHost_[i] = getNormalised(slotAt(i));   // what the MPC loaded is no turn of a knob
        patEncoder_.last = patEncoder_.before = getNormalised(kPatWheel); partEncoder_.last = partEncoder_.before = getNormalised(kPartWheel);
        patTop_ = partTop_ = 0; dropped_ = created_ = toEdit_ = 0;
        for (int i = 0; i < 4; ++i) btEncoder_[i].last = btEncoder_[i].before = getNormalised(btWheel(i));
        if (getInt(kBtAsk) != 0) show(kBtAsk, 0.0f);
        if (getInt(kGrAsk) != 0) show(kGrAsk, 0.0f);
        for (int p : {(int)kNameOpen, (int)kLayOpen, (int)kTrNameOpen}) if (getBool(p)) show(p, 0.0f);
        grLoaded_ = true;
        choosePattern(past && patWas >= 0 && patBars_[patWas] > 0 ? patWas : patternAt(0)); choosePart(past ? partWas : 0);
        if (getInt(kAsk) != 0) show(kAsk, 0.0f);
        showView();
        if (st.kind != sProject) note_ = st.note_;
        if (past && held_ == 0) showKnobs(nullptr);
        statePending_ = false;
        return true;
    }

    // ------------------------------------------------------------------------------------------------ loader thread
    void addJob(const Job& j) { std::lock_guard<std::mutex> l(jobM_); if (jobs_.size() < 32) jobs_.push_back(j); }
    void say(const std::string& s)
    {
        { std::lock_guard<std::mutex> l(messageM_); message_ = Browser::fit(s); }
        textCount_.fetch_add(1);
    }
    void emptyBin()
    {
        uint32_t r = binR_.load(std::memory_order_relaxed);
        while (r != binW_.load(std::memory_order_acquire))
        {
            for (const auto& u : inUse_) if (u.load() == bin_[r % kBin] && !quit_) return;   // the stretch thread still reads it
            delete bin_[r % kBin];
            binR_.store(++r, std::memory_order_release);
        }
    }
    bool give(int t, const Source& s, LastWav* last = nullptr)
    {
        Sound* snd = loadSound(s, last);
        const bool ok = snd != nullptr;
        if (!ok) snd = new Sound();
        delete pending_[t].exchange(snd, std::memory_order_acq_rel);   // not yet taken: still ours
        std::lock_guard<std::mutex> l(sourceM_);
        missing_[t] = !ok;
        return ok;
    }
    // ---- the stretch thread
    // Which copies the drums need: for the knobs of each drum and for each step with a lock, on TRACKS and in the patterns.
    void wantedCopies(std::vector<Copy>& want, const Sound* const (&snd)[kTracks], int tempo)
    {
        want.clear();
        auto add = [&](int t, float n, float tune, float start, float end)
        {
            const int choice = stretchOf(n);
            if (choice == 0 || !snd[t] || snd[t]->l.size() < 64 || want.size() >= kCopies) return;
            const stretch::Key k = keyOf(t, *snd[t], n, tune, start, end, tempo);
            if (stretch::length(k, snd[t]->rate) == 0) return;
            for (const Copy& c : want) if (c.key == k) return;
            want.push_back({k, const_cast<Sound*>(snd[t])});
        };
        constexpr uint32_t bits = 1u << lStretch | 1u << lTune | 1u << lStart | 1u << lEnd;
        float n[kTracks], tune[kTracks], start[kTracks], end[kTracks];
        for (int t = 0; t < kTracks; ++t) { n[t] = base_[t][lStretch]; tune[t] = base_[t][lTune]; start[t] = base_[t][lStart]; end[t] = base_[t][lEnd]; add(t, n[t], tune[t], start[t], end[t]); }
        auto with = [&](int t, uint32_t l, auto value) { auto v = [&](int k, float own) { return l >> k & 1 ? unpack(value(k)) : own; }; add(t, v(lStretch, n[t]), v(lTune, tune[t]), v(lStart, start[t]), v(lEnd, end[t])); };
        for (int i = 0; i < kTracks * kBarMax * kSteps; ++i)
        {
            const Step& s = steps_[(size_t)i];
            const uint32_t l = s.locks;
            const int t = i / (kBarMax * kSteps);
            if (s.on && l & bits) with(t, l, [&](int k) -> uint16_t { return s.v[k]; });
        }
        std::lock_guard<std::mutex> g(songM_);
        for (const auto& q : pat_)
            if (const Pattern* p = q.load())
                for (const SavedStep& s : p->steps)
                    if (const int t = s.at / (kBarMax * kSteps); s.locks & bits) with(t, s.locks, [&](int k) -> uint16_t { return s.v[k]; });
    }
    void stretchLoop()
    {
        std::vector<Copy> want, before;
        Copy have[kCopies];                       // the same as copy_, for this thread
        size_t bytes[kCopies] = {};
        Order& order = made_;                     // outlives this thread, see ~Steg()
        bool out = false;                         // the order is on its way
        while (!quit_)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(want.empty() ? 200 : 60));
            if (out) { if (orderDone_.load(std::memory_order_acquire) != &order) continue; orderDone_ = nullptr; out = false; }
            // The sounds that are read here must not be deleted meanwhile; see emptyBin()
            const Sound* snd[kTracks];
            bool same = true;
            for (int t = 0; t < kTracks; ++t) { snd[t] = seen_[t].load(); inUse_[t].store(snd[t]); same = same && seen_[t].load() == snd[t]; }
            if (same)
            {
                wantedCopies(want, snd, tempoOf(bpm_));
                bool calm = want.size() == before.size();   // a knob that still turns, or a tempo that still changes, is left alone
                for (size_t i = 0; calm && i < want.size(); ++i) calm = want[i].key == before[i].key;
                before = want;
                size_t all = 0;
                for (size_t b : bytes) all += b;
                auto needed = [&](const Copy& c) { for (const Copy& w : want) if (w.key == c.key) return true; return false; };
                auto send = [&](int slot, const stretch::Key& key, Sound* s)
                {
                    order = {slot, {key, s}}; have[slot] = order.copy;
                    bytes[slot] = s ? (s->l.size() + s->r.size()) * sizeof(float) : 0;
                    orderDone_ = nullptr; out = true;
                    order_.store(&order, std::memory_order_release);
                };
                for (size_t i = 0; calm && !out && i < want.size(); ++i)
                {
                    bool there = false;
                    for (const Copy& c : have) there = there || (c.key == want[i].key && c.key.choice != 0);
                    if (there) continue;
                    int slot = -1;                // the copy that this one replaces, else a free place
                    for (int k = 0; k < kCopies; ++k)
                        if (have[k].key.choice != 0 && !needed(have[k]) && have[k].key.sound == want[i].key.sound && have[k].key.choice == want[i].key.choice) slot = k;
                    for (int k = 0; slot < 0 && k < kCopies; ++k) if (have[k].key.choice == 0 || !needed(have[k])) slot = k;
                    const Sound& from = *want[i].sound;
                    const size_t size = stretch::length(want[i].key, from.rate) * sizeof(float) * (from.r.empty() ? 1 : 2);
                    std::unique_ptr<Sound> made;
                    if (slot >= 0 && all - bytes[slot] + size <= kCopyBytes) made = stretch::make(from, want[i].key, [this] { return quit_.load(); });
                    if (made) send(slot, want[i].key, made.release());
                }
                for (int k = 0; calm && !out && k < kCopies; ++k) if (have[k].sound && !needed(have[k])) send(k, {}, nullptr);   // not needed any more
            }
            for (auto& u : inUse_) u.store(nullptr);
        }
    }

    void loaderLoop()
    {
        browser_.open(Browser::kAll);
        if (browser_.empty()) browser_.open("");
        textCount_.fetch_add(1);
        while (!quit_)
        {
            emptyBin();
            Job j{};
            bool have = false;
            {
                std::lock_guard<std::mutex> l(jobM_);
                if (!jobs_.empty()) { j = jobs_.front(); jobs_.pop_front(); have = true; }
            }
            if (!have && recState_ == rSaving) { saveTake(); textCount_.fetch_add(1); continue; }
            if (!have && recPage_) lookAtSound();
            if (!have && wantPreview_)   // only once the encoder rests
            {
                const bool run = running_;
                const int t = track_;
                wantPreview_ = false;
                preview();
                if (previewing_ && (running_ != run || track_ != t)) wantPreview_ = true;   // Play or another track was pressed while it loaded
                continue;
            }
            if (!have)
                if (const int seen = browser_.lookOn()) { if (seen == 2) textCount_.fetch_add(1); continue; }
            if (!have)
                if (const int seen = Covers::get().work()) { if (seen == 2) say("NEW PICTURES: AFTER A RESTART"); continue; }
            if (!have) { std::this_thread::sleep_for(std::chrono::milliseconds(15)); continue; }
            switch (j.type)
            {
                case Job::Open: silence(); browser_.open(j.path); break;
                case Job::Up: silence(); browser_.up(); break;
                case Job::PageUp: browser_.page(-1); break;
                case Job::PageDown: browser_.page(1); break;
                case Job::Move: if (browser_.move(j.arg)) wantPreview_ = true; break;
                case Job::Load: loadPicked(); break;
                case Job::Again: wantPreview_ = previewing_.load(); break;
                case Job::Quiet: silence(); break;
                case Job::Row: tapRow(j.arg); break;
                case Job::Reload: reload(j.arg); break;
                case Job::Undo: undoTake(); break;
                case Job::Crop: case Job::Normalize: editSound(j.type == Job::Crop, j.arg); break;
                case Job::Rename: renameTake(j.arg); break;
            }
            textCount_.fetch_add(1);
        }
    }
    // ---- MIXER
    static constexpr float kMxOff = -60.0f;      // a volume that far down is silence
    static constexpr int kMxBars = 24, kMxTones = 60;
    static float toneHz(int i) { return i <= 0 ? 0.0f : 40.0f * std::exp2((float)(i - 1) / 7.0f); }   // 40 Hz to 14 kHz, 0 = everything
    float mxGain(int i) const { const float db = drumNow(i, automation::dMix, kMxVol1 + i); return db <= kMxOff + 0.01f ? 0.0f : db == 0.0f ? 1.0f : mixer::toGain(db); }
    void prepareMixer()
    {
        punch_.reset(new mixer::Punch[2]);
        for (int g = 0; g < 2; ++g) punch_[g].prepare((float)sr_);
        comp_.prepare((float)sr_); limit_.prepare((float)sr_);
    }
    // PUNCH ALL is added to the level of each drum, which itself stays as it is. So what waits at 0 or 100 % finds back to its distance.
    float punchNow(int t) const { return mpc::clamp(drumNow(t, automation::dPunch, kMxSend1 + t) + held(kMxAll), 0.0f, 100.0f); }
    void readPunch()   // once per block. If a level waits at an end and its own knob turns back, it moves at once: it begins anew from what is shown
    {
        const float all = get(kMxAll);
        for (int t = 0; t < kTracks; ++t)
        {
            const float now = get(kMxSend1 + t), was = punchWas_[t];
            punchWas_[t] = now;
            if (now == was || was < 0.0f || all == 0.0f || (was + all >= 0.0f && was + all <= 100.0f)) continue;
            punchWas_[t] = mpc::clamp(mpc::clamp(was + all, 0.0f, 100.0f) + now - was - all, 0.0f, 100.0f);
            if (punchWas_[t] != now) { show(kMxSend1 + t, punchWas_[t]); punchWas_[t] = get(kMxSend1 + t); }
        }
    }
    void readMixer()   // once per chunk: the knobs, a little smoothed
    {
        auto near = [](float& x, float to) { x += 0.2f * (to - x); if (std::fabs(x - to) < 1e-4f) x = to; };
        for (int t = 0; t < kTracks; ++t) { near(mxVol_[t], mxGain(t)); { float x = mxSend_[t]; near(x, punchNow(t) * 0.01f); mxSend_[t] = x; } mxOwn_[t] = getBool(kMxComp1 + t); }
        mixer::Punch::Set& p = puSet_;
        auto pct = [&](float& x, int i) { near(x, held(i) * 0.01f); };
        pct(p.attack, kPuAttack); pct(p.sustain, kPuSustain); pct(p.boom, kPuBoom); pct(p.shack, kPuShack); pct(p.shift, kPuShift); pct(p.space, kPuSpace); pct(p.squeeze, kPuSqueeze);
        pct(p.dirt, kPuDirt); pct(p.more, kPuMore); p.size = held(kPuSize) * 0.01f; p.tune = held(kPuTune); near(p.level, mixer::toGain(held(kPuLevel)));
        mixer::Compressor::Set& c = coSet_;
        c.threshold = held(kCoThreshold); c.ratio = held(kCoRatio); c.attack = held(kCoAttack); c.release = held(kCoRelease); near(c.makeup, held(kCoMakeup)); near(c.mix, held(kCoMix) * 0.01f); c.hz = toneHz((int)std::lround(held(kCoHz)));
        near(coBlend_, held(kCoOn) >= 0.5f ? 1.0f : 0.0f);
    }
    void showMixer()   // worker, while the page is on the screen
    {
        auto bars = [](float x) { return (float)mpc::clamp((int)std::lround((mixer::toDb(x) + 48.0f) * 0.5f), 0, (int)kMxBars); };   // 2 dB each
        for (int t = 0; t < kTracks; ++t) { mxShown_[t] = std::max(bars(mxPeak_[t].exchange(0.0f)), mxShown_[t] - 1.0f); showIfNew(kMxMeter1 + t, std::max(0.0f, mxShown_[t])); showIfNew(kMxPunch1 + t, std::round(mxSend_[t] * 100.0f)); }
        showIfNew(kCoMeter, (float)mpc::clamp((int)std::lround(coCut_.load()), 0, (int)kMxBars));
        showIfNew(kLiMeter, (float)mpc::clamp((int)std::lround(liCut_.load()), 0, (int)kMxBars));
    }
    // ---- UNDO and REDO
    // The MPC does not tell a plugin about its own UNDO key. So the worker looks a few times a second whether anything has changed
    // and keeps how it was before. That way every change counts, wherever it was made, and a turned knob or a played bar is one step.
    struct Past
    {
        std::vector<uint8_t> state; std::vector<float> knobs;
        size_t size() const { return state.size() + knobs.size() * 4; }
    };
    static const std::vector<int>& pastKnobs()   // what belongs to the project, but is not in the state
    {
        static const std::vector<int> all = [] {
            std::vector<int> v{kVolume, kLights, kClassic, kPadSound, kTrackSound, kCountIn, kMidiOut, kMidiOnly};
            for (int i = kGrAmount; i < kGrTime1 + kSteps; ++i) v.push_back(i);
            for (int i = kMxVol1; i < kMxMute1; ++i) v.push_back(i);
            for (int i = kPuAttack; i <= kLiCeiling; ++i) if (i != kCoMeter) v.push_back(i);
            v.push_back(kMxAll);
            return v;
        }();
        return all;
    }
    static bool samePast(const Past& a, const Past& b)
    {
        constexpr size_t own = 1 + 3 * 4;   // where writeState() puts the switch ALL / TRACK: moving it is no change to the beat
        if (a.knobs != b.knobs || a.state.size() != b.state.size()) return false;
        return std::equal(a.state.begin(), a.state.begin() + own, b.state.begin()) && std::equal(a.state.begin() + own + 4, a.state.end(), b.state.begin() + own + 4);
    }
    Past lookPast() { Past x; { std::lock_guard<std::mutex> g(stateM_); writeState(x.state, true); } for (int i : pastKnobs()) x.knobs.push_back(get(i)); return x; }
    void keepPast(Past&& x)   // it is a step of its own from now on
    {
        undoes_.push_back(std::move(now_)); now_ = std::move(x); redoes_.clear(); moving_ = false;
        size_t all = 0; for (const Past& o : undoes_) all += o.size();
        while (undoes_.size() > 1 && (undoes_.size() > kPast || all > (8u << 20))) { all -= undoes_.front().size(); undoes_.pop_front(); }
    }
    void pastJobs(double t)
    {
        if (statePending_ || held_ != 0 || toEdit_ != 0 || created_ != 0 || dropped_ != 0) return;
        const bool undo = tapped(kUndo), redo = tapped(kRedo);
        if (!undo && !redo && t - pastAt_ < 250.0) return;
        pastAt_ = t;
        const bool taking = nowMs() < takeUntil_.load();   // LIVE: a whole take is one step
        Past x = lookPast();
        if (statePending_) return;                 // a project came just now
        if (forget_.exchange(false)) { undoes_.clear(); redoes_.clear(); now_ = Past(); }
        if (now_.state.empty() || settle_) { now_ = std::move(x); settle_ = false; moving_ = false; }
        else if (!samePast(x, now_))
        {
            if (!moving_) { moving_ = true; movingSince_ = t; seenPast_ = x; if (!undo && !redo) return showPast(); }
            if (!undo && !redo && (taking || (!samePast(x, seenPast_) && t - movingSince_ < 4000.0))) { seenPast_ = std::move(x); return showPast(); }
            keepPast(std::move(x));
        }
        else { now_ = std::move(x); moving_ = false; }
        if (undo || redo)
        {
            std::deque<Past>&from = undo ? undoes_ : redoes_, &to = undo ? redoes_ : undoes_;
            if (from.empty()) note_ = undo ? nNoUndo : nNoRedo;
            else
            {
                to.push_back(std::move(now_)); now_ = std::move(from.back()); from.pop_back();
                takeState(now_.state.data(), now_.state.size(), sPast, now_.knobs, undo ? nUndone : nRedone);
                settle_ = true;
            }
        }
        showPast();
    }
    void showPast() { showIfNew(kUndoState, !undoes_.empty() || moving_); showIfNew(kRedoState, !redoes_.empty() && !moving_); }
    // ---- the page RECORD
    void tellRec(const std::string& s) { { std::lock_guard<std::mutex> l(messageM_); recSays_ = s; } recSaidAt_ = nowMs(); }
    struct Trim { float start = 0.0f, end = 1.0f, reverse = 0.0f, fade[2] = {}; };   // what belongs to a sound on its drum
    Trim trimOf(int t) const { return {base_[t][lStart], base_[t][lEnd], base_[t][lReverse], {fade_[0][t], fade_[1][t]}}; }
    void giveTrim(int t, const Trim& x)   // for record(), which has taken the one from before
    {
        for (int i = 0; i < 2; ++i) trimFade_[i] = x.fade[i];
        trim_ = 1ull << 63 | (uint64_t)t << 48 | (uint64_t)pack(x.reverse) << 32 | (uint64_t)pack(x.end) << 16 | pack(x.start);
    }
    // Recordings are kept in a folder of their own beside "VST2 Plugins", so they stay when the plugin is replaced.
    // Each has a number at the end of its name that no other has. The user can change the rest (page NAME): a project that was
    // saved before then still finds it by its number.
    static bool isRecording(const std::string& path) { return path.find("/Steg/Recordings/") != std::string::npos || path.find(" - VST - Steg/Recordings/") != std::string::npos; }
    static int numberOf(const std::string& file)   // "Vox 0012.wav": 12; 0 = no recording
    {
        const size_t dot = file.size() < 9 ? 0 : file.size() - 4, space = dot ? file.rfind(' ', dot - 1) : std::string::npos;
        if (!dot || !Browser::endsWith(file, ".wav") || space == std::string::npos || dot - space < 5 || dot - space > 8) return 0;
        for (size_t i = space + 1; i < dot; ++i) if (file[i] < '0' || file[i] > '9') return 0;
        return std::atoi(file.c_str() + space + 1);
    }
    static std::string recordingWith(const std::string& folder, int number, int* last = nullptr)
    {
        std::string found;
        if (DIR* d = opendir(folder.c_str()))
        {
            while (dirent* e = readdir(d))
                if (const int n = e->d_name[0] == '.' ? 0 : numberOf(e->d_name)) { if (n == number) found = folder + "/" + e->d_name; if (last) *last = std::max(*last, n); }
            closedir(d);
        }
        return found;
    }
    static std::string withNumber(const std::string& name, int n) { char b[16]; std::snprintf(b, sizeof b, " %04d", n); return name + b; }
    static std::string newRecording(const std::string& folder)   // the next free name: numbers are not used again while a higher one is there
    {
        int last = 0;
        recordingWith(folder, -1, &last);
        return withNumber("Steg Rec", last + 1);
    }
    static void findRenamed(Source& s)
    {
        if (!isRecording(s.path) || mpc::detail::fileExists(s.path)) return;
        const size_t cut = s.path.rfind('/');
        const int n = numberOf(s.path.substr(cut + 1));
        const std::string now = n ? recordingWith(s.path.substr(0, cut), n) : std::string();
        if (!now.empty()) s.path = now;
    }
    void renameTake(int t)   // the file of a recording gets the name of its drum
    {
        std::string folder;
        {
            std::lock_guard<std::mutex> l(sourceM_);
            const std::string from = source_[t].path;
            const size_t cut = from.rfind('/');
            const int n = isRecording(from) ? numberOf(from.substr(cut + 1)) : 0;
            if (n == 0) return;                           // a sample of the user's own only has another name here
            folder = from.substr(0, cut);
            std::string name = source_[t].name;
            if (numberOf(name + ".wav") == n) name.resize(name.rfind(' '));
            const std::string to = folder + "/" + withNumber(name, n) + ".wav";
            if (to == from || mpc::detail::fileExists(to) || std::rename(from.c_str(), to.c_str()) != 0) return;
            for (Source& s : source_) if (s.path == from) s.path = to;
            if (undo_.other.path == from) undo_.other.path = to;
            if (undo_.here == from) undo_.here = to;
        }
        browser_.changed(folder);
    }
    void saveTake()
    {
        Take& k = *take_.load();
        const uint32_t n = recLen_;
        const int t = recTrack_;
        struct Done { std::atomic<int>& s; ~Done() { s = rReady; } } done{recState_};
        if (n < (uint32_t)(0.01 * sr_)) { tellRec("NOTHING RECORDED"); return; }
        // No click where it was cut: 2 ms at the end, but only 0.25 ms at the beginning, so that an attack stays as it is.
        const uint32_t in = std::min(n / 2, (uint32_t)(0.00025 * sr_)), end = std::min(n / 2, (uint32_t)(0.002 * sr_));
        for (uint32_t i = 0; i < in; ++i) { const float g = (float)i / (float)in; k.l[i] *= g; k.r[i] *= g; }
        for (uint32_t i = 0; i < end; ++i) { const float g = (float)i / (float)end; k.l[n - 1 - i] *= g; k.r[n - 1 - i] *= g; }
        // Up to here the recording can be louder than a file can hold, nothing is cut off yet. AUTO LEVEL makes all of it as loud as
        // it can be, without pumping. Without it, only peaks that are too loud are held down.
        std::string more;
        const float top = peakOf(k.l.data(), k.r.data(), n);
        if (getBool(kRecAuto) && top > 1e-4f)
        {
            const float g = std::min(kFullLevel / top, 63.1f);   // at most 36 dB, as with the knob
            for (uint32_t i = 0; i < n; ++i) { k.l[i] *= g; k.r[i] *= g; }
            more = decibels(g * mpc::dsp::dbToGain(get(kRecGain)));
        }
        else if (top > 1.0f) { holdPeaks(k.l.data(), k.r.data(), n, kFullLevel, sr_); more = "   PEAKS LIMITED"; }
        const bool stereo = std::memcmp(k.l.data(), k.r.data(), n * sizeof(float)) != 0;
        Source s;
        if (putOnDrum(t, s, "", k.l.data(), stereo ? k.r.data() : nullptr, n, sr_, Trim(), false)) tellRec("ON TRACK " + std::to_string(t + 1) + more);
    }
    static std::string decibels(float gain) { char b[24]; std::snprintf(b, sizeof b, "   %+.0f dB", 20.0f * std::log10(gain) + 0.0f); return b; }
    // Writes the sound as a new file and puts it on the drum. The file from before stays as it is, so UNDO and other projects still have it.
    bool putOnDrum(int t, Source s, const std::string& name, const float* l, const float* r, uint32_t n, double rate, const Trim& trim, bool edit)
    {
        s.path.clear(); s.start = s.end = 0.0; s.reverse = false;
        for (const std::string& f : layoutFiles("x"))
        {
            const std::string home = f.substr(0, f.find_last_of('/')), folder = home + "/Recordings";
            ::mkdir(home.c_str(), 0755); ::mkdir(folder.c_str(), 0755);   // fails if it is there, which is fine
            std::string file = newRecording(folder);
            if (name.empty()) s.name = file; else { s.name = name; file = fileName(name) + file.substr(file.rfind(' ')); }
            s.path = folder + "/" + file + ".wav";
            if (writeWav24(s.path, l, r, n, (uint32_t)std::lround(rate))) break;
            s.path.clear();
        }
        Sound* snd = s.path.empty() ? nullptr : loadSound(s);
        if (!snd) { tellRec("CAN'T SAVE: IS THE DRIVE FULL?"); return false; }   // the drum keeps its sound
        {
            std::lock_guard<std::mutex> g(sourceM_);
            undo_ = {t, source_[t], s.path, trimOf(t), false, edit};
            source_[t] = s; missing_[t] = false;
        }
        delete pending_[t].exchange(snd, std::memory_order_acq_rel);
        giveTrim(t, trim);
        browser_.changed(s.path.substr(0, s.path.rfind('/')));
        return true;
    }
    static std::string fileName(std::string n)   // a name that every drive takes
    {
        for (char& c : n) if ((unsigned char)c < 32 || std::strchr("/\\:*?\"<>|", c)) c = '-';
        while (!n.empty() && (n[0] == '.' || n[0] == ' ')) n.erase(0, 1);
        if (numberOf(n + ".wav")) n.resize(n.rfind(' '));
        if (n.size() > 60) { n.resize(60); while (!n.empty() && ((unsigned char)n.back() & 0xC0) == 0x80) n.pop_back(); if (!n.empty() && (unsigned char)n.back() >= 0xC0) n.pop_back(); }
        while (!n.empty() && n.back() == ' ') n.pop_back();
        return n.empty() ? "Steg Rec" : n;
    }
    // CROP: the part from Start to End becomes the sound. NORMALIZE: the loudest place of the sound comes to the highest level.
    void editSound(bool crop, int t)
    {
        const Sound* from = nullptr;
        for (int i = 0; i < 100 && !quit_ && (pending_[t].load() || trim_.load()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));   // the one from before is on its way
        for (int i = 0; i < 100 && !quit_ && !(from = seen_[t].load()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!from || from->l.size() < 2 || pending_[t].load()) { tellRec("NO SOUND ON THIS TRACK"); return; }
        Source s;
        { std::lock_guard<std::mutex> g(sourceM_); s = source_[t]; }
        const size_t whole = from->l.size();
        const float top = peakOf(from->l.data(), from->r.empty() ? nullptr : from->r.data(), (uint32_t)whole);
        Cut c{0, whole};
        if (crop)
        {
            c = cutOf(*from, base_[t][lStart] * 100.0f, base_[t][lEnd] * 100.0f);
            if (c.from == 0 && c.to == whole) { tellRec("SET START OR END FIRST"); return; }
        }
        else if (top < 1e-5f) { tellRec("THIS SOUND IS SILENT"); return; }
        else if (std::fabs(top - kFullLevel) < 0.012f) { tellRec("ALREADY AS LOUD AS IT CAN BE"); return; }
        const size_t n = c.to - c.from;
        std::vector<float> l(from->l.begin() + (long)c.from, from->l.begin() + (long)c.to), r;
        if (!from->r.empty()) r.assign(from->r.begin() + (long)c.from, from->r.begin() + (long)c.to);
        float g = 1.0f;
        if (!crop) g = kFullLevel / top;
        else if (top > 1.0f) { g = kFullLevel / top; s.gain /= g; }   // a float file can be louder than ours: it sounds as before
        const size_t in = c.from > 0 ? std::min(n / 2, (size_t)(0.00025 * from->rate)) : 0, end = c.to < whole ? std::min(n / 2, (size_t)(0.002 * from->rate)) : 0;   // no click, as after a recording
        for (std::vector<float>* v : {&l, &r})
        {
            if (v->empty()) continue;
            if (g != 1.0f) for (float& x : *v) x *= g;
            for (size_t i = 0; i < in; ++i) (*v)[i] *= (float)i / (float)in;
            for (size_t i = 0; i < end; ++i) (*v)[n - 1 - i] *= (float)i / (float)end;
        }
        const double rate = from->rate;
        Trim trim = trimOf(t);
        if (crop) { trim.start = 0.0f; trim.end = 1.0f; }
        const bool ok = putOnDrum(t, s, s.name.empty() ? "Sound" : s.name, l.data(), r.empty() ? nullptr : r.data(), (uint32_t)n, rate, trim, true);
        if (!ok) return;
        char b[32];
        if (crop) std::snprintf(b, sizeof b, "CROPPED TO %.2f s", (double)n / rate); else std::snprintf(b, sizeof b, "NORMALIZED%s", decibels(g).c_str());
        tellRec(b);
    }
    // The sound from before, and with another tap the recording again.
    void undoTake()
    {
        Source s;
        int t;
        {
            std::lock_guard<std::mutex> l(sourceM_);
            t = undo_.track;
            if (undoState(track_) == 0) return;
            const Trim now = trimOf(t);
            giveTrim(t, undo_.trim);
            undo_.trim = now;
            s = undo_.other;
            undo_.other = source_[t]; undo_.here = s.path; undo_.back = !undo_.back;
            source_[t] = s;
        }
        give(t, s);
        tellRec(undo_.back ? "THE SOUND FROM BEFORE" : undo_.edit ? "THE CHANGED SOUND" : "THE RECORDING");
    }
    int undoState(int t) const { return undo_.track != t || source_[t].path != undo_.here ? 0 : undo_.back ? 2 : 1; }   // with sourceM_
    // The picture of the chosen drum's sound. Only this thread deletes sounds, so it can read one that the audio thread has shown.
    void lookAtSound()
    {
        if (!take_.load()) take_.store(new Take(sr_), std::memory_order_release);
        const int t = track_;
        const Sound* s = seen_[t].load();
        if (!s || s->id == lookId_) return;
        lookId_ = s->id;
        const size_t n = s->l.size();
        for (int c = 0; c < kColumns; ++c)
        {
            float top = 0.0f;
            const size_t a = n * (size_t)c / kColumns, b = std::max(a + 1, n * (size_t)(c + 1) / kColumns), by = std::max<size_t>(1, (b - a) / 4000);
            for (size_t i = a; i < b && i < n; i += by) top = std::max(top, std::max(std::fabs(s->l[i]), s->r.empty() ? 0.0f : std::fabs(s->r[i])));
            look_[c].store(n ? top : -1.0f, std::memory_order_relaxed);
        }
        lookSeconds_ = (float)(n / s->rate);
    }
    // ---- worker thread: the page NAME, a keyboard for the name of the chosen drum's sound. What is typed counts at once; the file
    // of a recording is renamed when the page is left.
    static constexpr size_t kNameMax = 20, kPatNameMax = 16;
    static constexpr int kFileNames = 200;   // the user's own beat that is chosen, and + 1 the groove
    std::string nameText()
    {
        std::lock_guard<std::mutex> l(sourceM_);
        const Source& s = source_[track_];
        return s.path.empty() ? "THIS TRACK HAS NO SOUND" : s.name + "_";
    }
    std::string patternNameText()
    {
        const int p = patSel_;
        if (p < 0 || patBars_[p] == 0) return "THERE IS NO PATTERN YET";
        return (nameFresh_ ? patternName(p) : givenName(p)) + "_";
    }
    static constexpr int kPatternNames = 100;
    std::string named(int what)
    {
        if (what >= kFileNames) { std::lock_guard<std::mutex> l(btM_); return fileNaming_; }
        if (what >= kPatternNames) return givenName(what - kPatternNames);
        std::lock_guard<std::mutex> l(sourceM_);
        return source_[what].name;
    }
    void setNamed(int what, const std::string& n)
    {
        if (what >= kFileNames) { { std::lock_guard<std::mutex> l(btM_); fileNaming_ = n; } bump(what == kFileNames ? kBtNameText : kGrNameText); return; }
        if (what >= kPatternNames) { giveName(what - kPatternNames, n); songView(); }
        else { std::lock_guard<std::mutex> l(sourceM_); source_[what].name = n; }
        bump(what >= kPatternNames ? kPatNameText : kNameText); if (what < kPatternNames) bump(kTrNameText);
        textCount_.fetch_add(1);
    }
    bool hasThing(int what)   // a sound, or a pattern
    {
        if (what >= kFileNames) return !filePath(what).empty();
        if (what >= kPatternNames) return patBars_[what - kPatternNames] > 0;
        std::lock_guard<std::mutex> l(sourceM_);
        return !source_[what].path.empty();
    }
    std::string soundName(int t)   // as its file is called
    {
        std::lock_guard<std::mutex> l(sourceM_);
        std::string n = source_[t].path;
        n = n.substr(n.find_last_of('/') + 1);
        const size_t dot = n.rfind('.');
        return dot == std::string::npos || dot == 0 ? "" : n.substr(0, dot);
    }
    void nameJobs(double t)
    {
        static const char letters[] = "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM";
        static const char* const words[2][kNameKeys - kLetters] = {{"Kick", "Snare", "Hat", "Clap", "Perc", "Bass", "Vox", "Loop"}, {"Intro", "Verse", "Chorus", "Bridge", "Break", "Build", "Drop", "Outro"}};
        // The keyboard belongs to the page that was seen last when it opened. It closes with DONE, and by itself when another page is there.
        // Over TRACKS it has a switch of its own, because the MPC asks for the text of TRACKS on other pages too: it closes when one of them begins to ask.
        const double elsewhere[10] = {songSeenAt_, btSeenAt_, grSeenAt_, recSeenAt_, autoSeenAt_, mxSeenAt_, browseSeenAt_, laySeenAt_[0], laySeenAt_[1], nameSeenAt_[3]};
        if (getBool(kTrNameOpen))
        {
            if (!trOpen_) { trOpen_ = true; trOpenAt_ = t; for (int i = 0; i < 10; ++i) trStray_[i] = t - elsewhere[i] < 1200.0; }
            bool left = getBool(kNameOpen);
            for (int i = 0; i < 10; ++i) left = left || (!trStray_[i] && elsewhere[i] > trOpenAt_);
            if (left) { show(kTrNameOpen, 0.0f); trOpen_ = false; }
        }
        else trOpen_ = false;
        const bool open = getBool(kNameOpen);
        if (open && !nameOpen_)
        {
            const double seen[4] = {songSeenAt_, btSeenAt_, grSeenAt_, recSeenAt_};
            nameWho_ = (int)(std::max_element(seen, seen + 4) - seen);
            nameOpenAt_ = t; nameLast_ = -1e9;
        }
        if (!open && nameOpen_) bump(kSongText);
        nameOpen_ = open;
        double other = std::max({infoSeenAt_.load(), hereSeenAt_.load(), autoSeenAt_.load(), mxSeenAt_.load(), browseSeenAt_.load()});   // no page with a keyboard asks for these
        for (int i = 0; i < 4; ++i) if (i != nameWho_) other = std::max(other, nameSeenAt_[i].load());
        const bool gone = open && layerLeft(t, nameOpenAt_, nameSeenAt_[nameWho_], other, nameLast_, nameAsks_);
        if (gone) { show(kNameOpen, 0.0f); nameOpen_ = false; }
        const int who = trOpen_ ? 3 : nameWho_, sel = patSel_, own = kFileNames + who - 1;
        const bool file = who == 1 || who == 2, pattern = who != 3;   // a beat gets the same whole words as a pattern
        const int now = !nameOpen_ && !trOpen_ ? -1 : file ? (filePath(own).empty() ? -1 : own) : pattern ? (sel < 0 ? -1 : kPatternNames + sel) : (int)track_;
        if (nameOf_ >= 0 && now != nameOf_)   // done with this one
        {
            const int was = nameOf_;
            nameOf_ = -1;
            if (hasThing(was))
            {
                std::string n = named(was);
                while (!n.empty() && (n.back() == ' ' || n.back() == '-')) n.pop_back();
                if (n.empty() && was < kPatternNames) n = soundName(was);                    // the name of the sample again
                if (n.empty() && (was < kPatternNames || was >= kFileNames)) n = nameOld_;   // a pattern without a name is "PATTERN 1" again
                setNamed(was, n);
                if (was < kPatternNames) addJob({Job::Rename, was, {}});
                if (was >= kFileNames && n != nameOld_) renameFile(was, n);
            }
        }
        if (now >= kFileNames && nameOf_ < 0) setNamed(now, nameOfFile(now));
        if (now >= 0 && nameOf_ < 0) { nameOf_ = now; nameOld_ = named(now); nameFresh_ = true; }
        for (int k = 0; k < kNameKeys + 4; ++k)
        {
            if (!tapped(kNameKey1 + k) || nameOf_ < 0 || !hasThing(nameOf_)) continue;
            const size_t most = pattern && !file ? kPatNameMax : kNameMax;
            std::string n = named(nameOf_);
            if (k < kNameKeys + 1 && nameFresh_) n.clear();   // the first letter begins a new name
            if (k == kNameKeys + 1 && nameFresh_ && pattern && !file) n = patternName(nameOf_ - kPatternNames);
            nameFresh_ = false;
            if (k < kLetters) { if (n.size() < most) n += n.empty() || n.back() == ' ' || n.back() == '-' ? letters[k] : (char)std::tolower(letters[k]); }
            else if (k < kNameKeys)
            {
                const std::string more = (n.empty() || n.back() == ' ' ? "" : " ") + std::string(words[pattern][k - kLetters]);
                if (n.size() + more.size() <= most) n += more;
            }
            else if (k == kNameKeys) { if (!n.empty() && n.back() != ' ' && n.size() < most) n += ' '; }
            else if (k == kNameKeys + 1) { while (!n.empty() && ((unsigned char)n.back() & 0xC0) == 0x80) n.pop_back(); if (!n.empty()) n.pop_back(); }
            else if (k == kNameKeys + 2) n.clear();
            else { n = nameOld_; nameFresh_ = true; }
            setNamed(nameOf_, n);
        }
    }
    std::string recText()
    {
        char b[60];
        switch (recState_)
        {
            case rWaits: return getInt(kRecBegin) == 1 ? "WAITING FOR A SOUND" : "WAITING FOR THE NEXT BAR";
            case rRuns: std::snprintf(b, sizeof b, "RECORDING   %.1f s", recLen_ / sr_); return b;
            case rEnds: std::snprintf(b, sizeof b, "UNTIL THE BAR ENDS   %.1f s", recLen_ / sr_); return b;
            case rSaving: return "SAVING";
            default: break;
        }
        if (nowMs() - recSaidAt_ < 3000.0) { std::lock_guard<std::mutex> l(messageM_); return recSays_; }
        return recHears_ ? "READY" : "NO INPUT. STEG SEND: RECORD?";
    }
    void showRecord()
    {
        const int state = recState_, t = track_;
        showIfNew(kRecState, (float)state);
        showIfNew(kRecMonitorState, recMonitor_ ? 1.0f : 0.0f);
        showIfNew(kRecPlays, recPlays_ ? 1.0f : 0.0f);
        { std::lock_guard<std::mutex> l(sourceM_); showIfNew(kRecUndoState, (float)undoState(t)); }
        for (int c = 0; c < 2; ++c)
        {
            const float db = 20.0f * std::log10(std::max(1e-5f, recHears_ ? recLevel_[c].load() : 0.0f));
            showIfNew(kRecLeft + c, (float)mpc::clamp((int)std::ceil((db + 48.0f) / 48.0f * kMeter), 0, (int)kMeter));
        }
        const Take* k = take_.load(std::memory_order_acquire);
        const bool runs = k && (state == rRuns || state == rEnds || state == rSaving);
        const uint32_t n = recLen_.load(std::memory_order_acquire);
        uint32_t whole = (uint32_t)(4.0 * sr_);           // while it records, the picture shows 4 s, then 8, 16 ...
        while (whole < n) whole *= 2;
        const float from = get(kStart) * 0.0099f, to = std::max(get(kEnd) * 0.01f, from + 0.01f);
        const bool back = getBool(kReverse);
        const double long1 = std::max(1e-6, (double)lookSeconds_ * 1000.0);
        double fades[2] = {fadeMs(get(kFadeIn)) / long1, fadeMs(get(kFadeOut)) / long1};
        fitFades(fades[0], fades[1], to - from);
        for (int c = 0; c < kColumns; ++c)
        {
            float top = -1.0f;
            int kind = 0;                                 // dim, bright, or where it is now
            if (state == rWaits) {}
            else if (runs)
            {
                const uint32_t a = (uint32_t)((uint64_t)whole * (uint32_t)c / kColumns), b = (uint32_t)((uint64_t)whole * (uint32_t)(c + 1) / kColumns);
                if (a < n) { for (uint32_t i = a / Take::kPart; i <= (std::min(b, n) - 1) / Take::kPart; ++i) top = std::max(top, k->peak[i].load(std::memory_order_relaxed)); kind = b >= n ? 2 : 1; }
            }
            else
            {
                top = look_[c].load(std::memory_order_relaxed);
                const float x = (c + 0.5f) / kColumns, p = recPlace_;
                if (top > 0.0f && x >= from && x <= to)   // the picture shows the fades
                {
                    if (fades[back] > 0.0) top *= fadeCurve((float)((x - from) / fades[back]));
                    if (fades[!back] > 0.0) top *= fadeCurve((float)((to - x) / fades[!back]));
                }
                kind = recPlays_ && (int)(p * kColumns) == c ? 2 : x >= from && x <= to ? 1 : 0;
            }
            showIfNew(kColumn1 + c, top < 0.0f ? 0.0f : (float)(kind * 16 + mpc::clamp((int)std::lround(15.0f * std::pow(top, 0.7f)), 1, 15)));
        }
    }
    void reload(int which = 0xFFFF)
    {
        int bad = 0;
        for (int t = 0; t < kTracks && !quit_; ++t)
        {
            if (!(which >> t & 1)) continue;
            Source s;
            { std::lock_guard<std::mutex> l(sourceM_); findRenamed(source_[t]); s = source_[t]; }
            if (!give(t, s)) ++bad;
        }
        if (bad) say(std::to_string(bad) + " SAMPLES NOT FOUND");
    }
    void tapRow(int r)
    {
        Browser::Entry e;
        if (!browser_.row(r, e)) return;
        browser_.pick(r);
        if (e.kind == Browser::Folder) { silence(); browser_.open(e.path); } else wantPreview_ = true;
    }
    void loadPicked()
    {
        Browser::Entry e;
        if (!browser_.picked(e)) { say("CHOOSE A KIT OR SAMPLE FIRST"); return; }
        if (e.kind == Browser::Folder) { silence(); browser_.open(e.path); return; }
        if (e.kind == Browser::Wav) loadWavOn(track_, e); else loadKit(e);
        silence();
    }
    // Pre-listening. While the MPC plays, the pattern plays with the new sounds. While it is stopped, a kit plays its
    // preview file, or its sounds one after another. Nothing is loaded until LOAD.
    bool jobsWaiting() { std::lock_guard<std::mutex> l(jobM_); return !jobs_.empty() || quit_; }
    void playPreview(Sound* s) { delete pendingPreview_.exchange(s, std::memory_order_acq_rel); }
    void silence()
    {
        for (auto& p : pendingTrial_) delete p.exchange(nullptr, std::memory_order_acq_rel);
        dropTrial_.store(true, std::memory_order_release);
        playPreview(new Sound());
        previewing_ = false;
    }
    void preview()
    {
        Browser::Entry e;
        silence();
        if (!browser_.picked(e) || e.kind == Browser::Folder) { say(""); return; }
        const bool live = running_;
        Source src[kTracks];
        if (e.kind == Browser::Wav) { Source& s = src[live ? track_.load() : 0]; s.path = e.path; s.name = e.name; }
        else
        {
            Source file;
            const size_t cut = e.path.rfind('/');
            file.path = e.path.substr(0, cut) + "/[Previews]" + e.path.substr(cut) + ".wav";
            if (!live) if (Sound* s = loadSound(file)) { playPreview(s); previewing_ = true; say("PREVIEW"); return; }
            int used = 0, bad = 0;
            std::string why;
            if (e.kind == Browser::Keys) { say("AN INSTRUMENT, NOT A DRUM KIT"); return; }
            if (!readKit(e, src, used, bad, why)) { say(why); return; }
        }
        std::unique_ptr<Sound> got[kTracks];
        LastWav last;
        int found = 0;
        for (int t = 0; t < kTracks; ++t)
        {
            if (jobsWaiting()) return;   // the user has gone on
            if (e.kind == Browser::Wav && src[t].path.empty()) continue;
            got[t].reset(loadSound(src[t], &last));
            if (!got[t]) got[t].reset(new Sound());
            if (!got[t]->l.empty()) ++found;
        }
        if (found == 0) { say("CAN'T LOAD THIS FILE"); return; }
        if (live)
        {
            while (dropTrial_ && !jobsWaiting()) std::this_thread::sleep_for(std::chrono::milliseconds(3));
            for (int t = 0; t < kTracks; ++t) if (got[t]) delete pendingTrial_[t].exchange(got[t].release(), std::memory_order_acq_rel);
            say("IN YOUR PATTERN. LOAD KEEPS IT");
        }
        else { playPreview(oneAfterAnother(got)); say("PREVIEW"); }
        previewing_ = true;
    }
    static Sound* oneAfterAnother(const std::unique_ptr<Sound> (&got)[kTracks])   // a new sound every 0.3 s, each at most 0.9 s, a single one up to 10 s
    {
        int found = 0, at = 0;
        for (const auto& g : got) if (g && !g->l.empty()) ++found;
        const int gap = 13230, most = found > 1 ? 39690 : 441000;
        Sound* mix = new Sound();
        for (const auto& g : got)
        {
            if (!g || g->l.empty()) continue;
            const double inc = std::pow(2.0, g->tune / 12.0) * g->rate / 44100.0;
            const int n = (int)std::min((double)most, (double)g->l.size() / inc);
            if (mix->l.size() < (size_t)(at + n)) { mix->l.resize((size_t)(at + n)); mix->r.resize((size_t)(at + n)); }
            for (int i = 0; i < n; ++i)
            {
                const float f = std::min(1.0f, (float)(n - i) / 400.0f), l = read(g->l, i * inc);
                mix->l[(size_t)(at + i)] += f * g->gainL * l;
                mix->r[(size_t)(at + i)] += f * g->gainR * (g->r.empty() ? l : read(g->r, i * inc));
            }
            at += gap;
        }
        return mix;
    }
    void loadWavOn(int t, const Browser::Entry& e)
    {
        Source s;
        s.path = e.path; s.name = e.name;
        say("LOADING");
        Sound* snd = loadSound(s);
        if (!snd) { say("CAN'T LOAD THIS FILE"); return; }   // the track keeps its sound
        {
            std::lock_guard<std::mutex> l(sourceM_);
            source_[t] = s; missing_[t] = false;
        }
        delete pending_[t].exchange(snd, std::memory_order_acq_rel);
        audition_.fetch_or(1u << t);
        say("LOADED ON TRACK " + std::to_string(t + 1));
    }
    // Finds the samples of a kit. Returns false, with the reason, if there is nothing to play.
    static bool readKit(const Browser::Entry& e, Source (&src)[kTracks], int& used, int& bad, std::string& why)
    {
        kit::Pad pads[kTracks];
        if (!kit::load(e.path, pads, why)) return false;
        const std::string dir = e.path.substr(0, e.path.rfind('/')), data = e.path.substr(0, e.path.size() - 4) + (Browser::endsWith(e.path, ".xtd") ? "_[TrackData]" : "_[ProgramData]");
        int locked = 0;
        for (int t = 0; t < kTracks; ++t)
        {
            const kit::Pad& p = pads[t];
            if (p.sample.empty()) continue;
            ++used;
            Source& s = src[t];
            s.name = p.sample; s.tune = p.tune; s.gain = p.gain; s.pan = p.pan; s.reverse = p.reverse; s.group = p.group;
            s.start = p.start; s.end = p.end;
            const std::string f = p.file.empty() ? p.sample + ".wav" : p.file;
            const std::string tries[] = {data + "/" + f, dir + "/" + f, data + "/" + p.sample + ".wav", dir + "/" + p.sample + ".wav",
                                         data + "/" + p.sample + ".WAV", dir + "/" + p.sample + ".WAV"};
            for (const std::string& c : tries) if (mpc::detail::fileExists(c)) { s.path = c; break; }
            if (!s.path.empty() && p.slice < 128) kit::sliceOf(s.path, p.slice, s.start, s.end);   // a chopped sample: this pad plays one piece of it
            if (s.path.empty())
            {
                for (const std::string& d : {data, dir}) if (mpc::detail::fileExists(d + "/" + p.sample + ".xwt")) { ++locked; break; }
                s.path = tries[0]; ++bad;
            }
        }
        if (used == 0) why = "NO SAMPLES ON PADS 1-16";
        else if (bad == used) why = locked ? "THIS KIT IS PROTECTED" : "THE KIT'S SAMPLES ARE MISSING";
        return bad < used;
    }
    void loadKit(const Browser::Entry& e)
    {
        if (e.kind == Browser::Keys) { say("AN INSTRUMENT, NOT A DRUM KIT"); return; }
        say("LOADING KIT");
        Source src[kTracks];
        int used = 0, bad = 0;
        std::string why;
        if (!readKit(e, src, used, bad, why)) { say(why); return; }
        {
            std::lock_guard<std::mutex> l(sourceM_);
            for (int t = 0; t < kTracks; ++t) { source_[t] = src[t]; missing_[t] = false; }
        }
        int groups[kTracks];
        for (int t = 0; t < kTracks; ++t) groups[t] = src[t].group;
        fitGroups(groups);
        for (int t = 0; t < kTracks; ++t) choke_[t] = groups[t];
        viewCount_.fetch_add(1);
        bad = 0;
        LastWav last;
        for (int t = 0; t < kTracks && !quit_; ++t) if (!give(t, src[t], &last)) ++bad;
        say(std::to_string(used - bad) + " SOUNDS LOADED" + (bad ? ", " + std::to_string(bad) + " MISSING" : ""));
    }

    // ------------------------------------------------------------------------------------------------ texts, worker thread
    std::string trackName(int t, size_t max)
    {
        std::lock_guard<std::mutex> l(sourceM_);
        if (source_[t].path.empty()) return "-";
        return Browser::fit((missing_[t] ? "? " : "") + source_[t].name, max);
    }
    static std::string steps(int n) { return n % kSteps == 0 && n > kSteps ? std::to_string(n / kSteps) + " BARS" : std::to_string(n) + (n == 1 ? " STEP" : " STEPS"); }
    std::string sendText()
    {
        if (!bus_.ok()) return "NOT POSSIBLE HERE";
        // All Stegs that run feed the returns, also one whose track is muted in the MPC.
        std::string s = stegs_ > 1 ? std::to_string(stegs_) + " STEGS   " : "";
        for (int k = 0; k < SendBus::kSends; ++k) s += std::to_string(k + 1) + (sendSeen_[k] ? ": OK" : ": --") + (k < 2 ? "   " : "");
        return s;
    }
    std::string sendRow(int k)   // on SETUP
    {
        if (k == SendBus::kSends) return !bus_.ok() ? "NOT POSSIBLE HERE" : stegs_ > 1 ? std::to_string(stegs_) + " STEGS" : " ";
        return bus_.ok() && sendSeen_[k] ? "STEG SEND IS THERE" : "--";
    }
    std::string midiText()
    {
        if (getInt(kMidiOut) == 0) return getBool(kMidiOnly) ? "CHOOSE 16 CH OR CH 10 FIRST" : "OFF";
        if (midi_.failed()) return "NOT POSSIBLE ON THIS MPC";
        if (!midi_.ready()) return "OPENING";
        if (nowMs() - backAt_ < 3000.0) return "NOTES COME BACK: GLOBAL OFF!";
        return midi_.name() + (getInt(kMidiOut) == 1 ? ": CH 1 - 16" : getBool(kClassic) ? ": CH 10, CLASSIC" : ": CH 10, 36-51");
    }
    std::string layoutText()
    {
        const int msg = layNote_, layer = getInt(kLayLayer);
        if (msg == 1) return "SAVED FOR EVERY NEW STEG";
        if (msg == 2) return "COULD NOT SAVE HERE";
        if (msg == 3) return "NO STANDARD SAVED YET";
        return "Q-LINK " + std::to_string(layer * kPlaces + place_ + 1) + ": " + targetName(slot_[layer * kPlaces + place_]);
    }
    std::string songText()
    {
        const int n = partCount_, at = playPart_;
        if (n == 0) return patternCount() == 0 ? "CREATE A PATTERN ON TRACKS" : "PICK A PATTERN, TAP ADD TO SONG";
        if (at >= 0 && at < n) return "PART " + std::to_string(at + 1) + " OF " + std::to_string(n) + "  BAR " + std::to_string(playPartBar_) + " OF " + std::to_string(unpackPart(part_[at]).bars) + (anyLoop() ? "  LOOP" : "");
        return std::to_string(n) + (n == 1 ? " PART    " : " PARTS    ") + (anyLoop() ? "LOOP: " : "") + bars(songBars());
    }
    std::string infoText()
    {
        char b[80];
        const int note = lastNote_, pad = lastPad_, s = focus_;
        if (const int asks = getInt(kSure); asks != sNo) std::snprintf(b, sizeof b, "%s", asks == sBar ? "CLEAR THIS BAR ON ALL TRACKS?" : asks == sLocks ? "CLEAR LOCKS ON ALL TRACKS?" : asks == sReset ? "RESET ALL OF STEG?" : "CLEAR ALL 16 TRACKS?");
        else if (getBool(kLearn)) std::snprintf(b, sizeof b, "LEARN: HIT PAD %d", learnAt_ + 1);
        else if (getBool(kStepCopy) && note_ != nLocked)   // says what to do next
            std::snprintf(b, sizeof b, note_ == nNoSource ? "THIS STEP IS EMPTY" : note_ == nStepPasted ? "STEP PASTED, TAP MORE OR END" : copyReady_ ? "COPIED: TAP WHERE IT GOES" : "TAP THE STEP TO COPY");
        else if (note_ == nMade) std::snprintf(b, sizeof b, "PATTERN %d CREATED", patSel_ + 1);
        else if (note_ >= nStepCopied)
        {
            const int n = stepClips_;
            switch (note_.load())
            {
                case nUndone: std::snprintf(b, sizeof b, "UNDONE"); break;
                case nRedone: std::snprintf(b, sizeof b, "REDONE"); break;
                case nLooped: std::snprintf(b, sizeof b, "%s", loopText().c_str()); break;
                case nNoUndo: std::snprintf(b, sizeof b, "NOTHING TO UNDO"); break;
                case nTrackCleared: std::snprintf(b, sizeof b, "TRACK %d CLEARED", track_ + 1); break;
                case nNoRedo: std::snprintf(b, sizeof b, "NOTHING TO REDO"); break;
                case nFresh: std::snprintf(b, sizeof b, "STEG IS AS NEW"); break;
                case nNoSteps: std::snprintf(b, sizeof b, "NO STEPS YET"); break;
                case nAllUsed: std::snprintf(b, sizeof b, "ALL %d PATTERNS ARE USED", (int)kPatterns); break;
                case nOpened: std::snprintf(b, sizeof b, "%s IS NOW HERE", patternName(patSel_).c_str()); break;
                case nBeat: { std::lock_guard<std::mutex> l(btM_); std::snprintf(b, sizeof b, "%s IS NOW HERE", btLoaded_.c_str()); break; }
                case nStepCopied: std::snprintf(b, sizeof b, n == 1 ? "STEP COPIED" : "%d STEPS COPIED", n); break;
                case nStepPasted: std::snprintf(b, sizeof b, n == 1 ? "STEP PASTED" : "%d STEPS PASTED", n); break;
                case nNoStep: std::snprintf(b, sizeof b, "HOLD A STEP AND TAP COPY FIRST"); break;
                case nStepCleared: std::snprintf(b, sizeof b, "STEP CLEARED"); break;
                case nBarUnlocked: std::snprintf(b, sizeof b, "LOCKS OF THIS BAR CLEARED"); break;
                default: std::snprintf(b, sizeof b, "LOCKS CLEARED, STEP KEPT");
            }
        }
        else if (held_ != 0)
        {
            int locks = 0;
            for (int k = 0; k < kLocks; ++k) locks += (cur(s).locks >> k) & 1;
            std::snprintf(b, sizeof b, "STEP %d  VEL %d  LOCKS %d", s + 1, (int)cur(s).vel, locks);
        }
        else if (note >= 0 && pad < 0) std::snprintf(b, sizeof b, "NOTE %d: USE LEARN PADS", note);
        else
        {
            const int c = clipBar_;
            switch (note_.load())
            {
                case nCopied: std::snprintf(b, sizeof b, "BAR %d COPIED", c); break;
                case nPasted: std::snprintf(b, sizeof b, "BAR %d PASTED HERE", c); break;
                case nCleared: std::snprintf(b, sizeof b, "BAR CLEARED"); break;
                case nNothing: std::snprintf(b, sizeof b, "COPY A BAR FIRST"); break;
                case nDoubled: std::snprintf(b, sizeof b, "DOUBLED TO %d BARS", barsOf(track_)); break;
                case nFull: std::snprintf(b, sizeof b, "128 BARS IS THE LIMIT"); break;
                case nAllCleared: std::snprintf(b, sizeof b, "ALL 16 TRACKS CLEARED"); break;
                case nLocked: std::snprintf(b, sizeof b, "LAST STEP IS %d", lengthOf(track_)); break;
                case nLength: std::snprintf(b, sizeof b, "LAST STEP IS %d", lengthOf(track_)); break;
                default:
                    if (playPart_ >= 0) { std::snprintf(b, sizeof b, "SONG PLAYS: PART %d OF %d", playPart_ + 1, partCount_.load()); break; }
                    std::snprintf(b, sizeof b, "BAR %d OF %d%s", bar_ + 1, barsOf(track_), midiMode_ != 0 && getBool(kMidiOnly) ? "    MIDI ONLY" : "");
            }
        }
        return b;
    }
    void bump(int i) { show(i, (float)((getInt(i) + 1) % 1000)); }   // a new value makes the MPC read the text again
    // ------------------------------------------------------------------------------------------------ the user's own Q-Link layout
    // Only the key SAVE AS MY STANDARD writes a file, and only LOAD MY STANDARD reads it. It is in a folder "Steg" beside the
    // folder "VST2 Plugins", so that it stays when the plugin is replaced. If that can't be written to, it goes into the plugin's own.
    static constexpr const char* kStandardFile = "Steg Q-Links.txt";
    static std::vector<std::string> layoutFiles(const std::string& name)
    {
        const std::string dir = mpc::pluginFolder();
        std::vector<std::string> f;
        if (dir.empty()) return f;
        const size_t cut = dir.find_last_of('/'), up = cut == std::string::npos || cut == 0 ? std::string::npos : dir.find_last_of('/', cut - 1);
        if (up != std::string::npos) f.push_back(dir.substr(0, up) + "/Steg/" + name);
        f.push_back(dir + "/" + name);
        if (cut != std::string::npos && cut > 0) f.push_back(dir.substr(0, cut) + "/" + name);   // where versions up to 1.0 had it
        return f;
    }
    bool readStandard(int (&to)[kSlots]) const { return readLayoutFile(kStandardFile, to); }
    bool readLayoutFile(const char* name, int (&to)[kSlots]) const   // one line for each Q-Link with the id of its parameter
    {
        for (const std::string& f : layoutFiles(name))
        {
            std::string all;
            if (!mpc::readTextFile(f, all) || all.size() > 4096 || all.find('\n') == std::string::npos || all.compare(0, 14, "steg-q-links 1") != 0) continue;
            int found[kSlots] = {};
            size_t at = all.find('\n');
            for (int i = 0; i < kSlots && at != std::string::npos; ++i)
            {
                const size_t end = all.find('\n', at + 1);
                std::string id = all.substr(at + 1, end == std::string::npos ? end : end - at - 1);
                if (!id.empty() && id.back() == '\r') id.pop_back();
                for (int a = 1; a < kTargets; ++a) if (id == targetId(a)) found[i] = a;   // an unknown one is free
                at = end;
            }
            std::copy(found, found + kSlots, to);
            return true;
        }
        return false;
    }
    bool writeLayoutFile(const char* name) const
    {
        std::string all = "steg-q-links 1\n";
        for (const auto& s : slot_) all += std::string(s == 0 ? "-" : targetId(s)) + "\n";
        return writeOwnFile(name, all);
    }
    static bool writeOwnFile(const char* name, const std::string& all)
    {
        std::vector<std::string> to = layoutFiles(name);
        if (to.size() > 2) to.resize(2);   // never loose among the plugins
        for (const std::string& f : to)
        {
            const std::string folder = f.substr(0, f.find_last_of('/'));
            if (folder.size() > 5 && folder.compare(folder.size() - 5, 5, "/Steg") == 0) ::mkdir(folder.c_str(), 0755);   // fails if it is there, which is fine
            const std::string fresh = f + ".new";   // first a new file, then the name: never half a layout
            FILE* o = std::fopen(fresh.c_str(), "wb");
            if (!o) continue;
            bool ok = std::fwrite(all.data(), 1, all.size(), o) == all.size();
            ok = std::fflush(o) == 0 && fsync(fileno(o)) == 0 && ok;
            ok = std::fclose(o) == 0 && ok;
            if (ok && std::rename(fresh.c_str(), f.c_str()) == 0) return true;
            std::remove(fresh.c_str());
        }
        return false;
    }
    // ---- the accent colour, chosen on SETUP. It belongs to the user, not to a project: all Stegs show the same one, and a small file keeps it.
    static constexpr const char* kAccentFile = "Steg Colour.txt";
    static const char* accentName(int i) { static const char* n[kAccents] = {"PINK", "ORANGE", "BLUE", "GREY"}; return n[i]; }
    static std::atomic<int>& accent() { static std::atomic<int> a{-1}; return a; }   // -1: not read yet
    void accentJobs()
    {
        std::atomic<int>& a = accent();
        if (a < 0)
        {
            int found = 0;
            for (const std::string& f : layoutFiles(kAccentFile))
            {
                std::string all;
                if (!mpc::readTextFile(f, all) || all.compare(0, 14, "steg-colour 1\n") != 0) continue;
                for (int i = 0; i < kAccents; ++i) if (all.compare(14, std::strlen(accentName(i)), accentName(i)) == 0) found = i;
                break;
            }
            a = found;
        }
        for (int i = 0; i < kAccents; ++i) if (tapped(kAccentTap1 + i) && a != i) { a = i; writeOwnFile(kAccentFile, std::string("steg-colour 1\n") + accentName(i) + "\n"); }
        showIfNew(kAccent, (float)a.load());   // also after a project was loaded that was saved with another one
    }
    // LFO page: the texts of the rows, and what the keys show. Called ten times a second.
    std::string drumName(int track, size_t max) { return track == 0 ? "ALL TRACKS" : track > kTracks ? "LFO " + std::to_string(track - kTracks) : std::to_string(track) + "  " + trackName(track - 1, max); }
    static std::string signedText(int v) { return (v > 0 ? "+" : "") + std::to_string(v) + " %"; }
    void showLfos()
    {
        uint32_t used = 0;
        const int n = modCount_, sel = modSel_, top = modTop_;
        for (int i = 0; i < n; ++i) used |= 1u << unpackMod(mod_[i]).lfo;
        auto say = [&](int i, const std::string& s) { { std::lock_guard<std::mutex> l(lfoM_); std::string& old = lfoSays_[i - kLfoText1]; if (old == s) return; old = s; } bump(i); };
        for (int i = 0; i < kLfos; ++i)
        {
            const Lfo l = unpackLfo(lfo_[i]);
            showIfNew(kLfoKey1 + i, i == lfoSel_ ? 2.0f : used >> i & 1 ? 1.0f : 0.0f);
            showIfNew(kLfoWave1 + i, (float)l.wave);
            say(kLfoText1 + i, param(kLfoSpeed).choices[(size_t)l.speed]);
        }
        say(kLfoTitle, "LFO " + std::to_string(lfoSel_ + 1));
        for (int r = 0; r < kModRows; ++r)
        {
            const int i = top + r;
            showIfNew(kModState1 + r, i >= n ? 0.0f : i == sel ? 2.0f : 1.0f);
            const Mod m = unpackMod(mod_[std::min(i, kMods - 1)]);
            say(kModFrom1 + r, i < n ? "LFO " + std::to_string(m.lfo + 1) : " ");
            say(kModTo1 + r, i < n ? drumName(m.track, 24) + " :  " + modName(m.track, m.goal) : sel < 0 && i == n ? "ADD connects LFO " + std::to_string(lfoSel_ + 1) + " to track " + std::to_string(track_ + 1) : " ");
            say(kModBy1 + r, i < n ? signedText(m.depth) + (m.offset ? "     OFFSET " + signedText(m.offset) : "") : " ");
        }
    }
    void say(int note, double t) { layNote_ = note; layNoteAt_ = t; }
    // The name of a knob follows the layout. The MPC reads it again when it is asked to (newNames). Until it has done so, the
    // value says which parameter the knob turns.
    std::string slotName(int i)
    {
        const int a = slot_[i];
        told_[i] = a;
        return a == 0 ? "Q-Link " + std::to_string(i + 1) : targetName(a);
    }
    void newNames(double t)   // the MPC builds its page anew for this, so not on LAYOUT, but once when that is left
    {
        bool same = true, still = true;
        for (int i = 0; i < kSlots; ++i)
        {
            const int a = slot_[i];
            same = same && a == asked_[i]; still = still && a == lately_[i];
            lately_[i] = a;
        }
        if (!still) changedAt_ = t;
        if (same || layoutPage() || t - changedAt_ < 300.0) return;
        std::copy(lately_, lately_ + kSlots, asked_);
        requestDisplayUpdate();
    }
    void layoutJobs(double t)
    {
        newNames(t);
        if (tapped(kLaySave)) say(writeLayoutFile(kStandardFile) ? 1 : 2, t);
        if (layNote_ != 0 && t - layNoteAt_ > 3000.0) layNote_ = 0;
        const uint32_t c = layCount_;
        const int note = layNote_;
        if (c != laySeen_ || note != layNoteSeen_)
        {
            laySeen_ = c; layNoteSeen_ = note;
            bump(kLayText); bump(kLayText2);
            const int first = getInt(kLayLayer) * kPlaces, chosen = slot_[first + place_];
            uint32_t used = 0;
            for (int i = 0; i < kSlots; ++i)
            {
                const int a = slot_[i];
                used |= 1u << a;
                if (a != nameSeen_[i]) { nameSeen_[i] = a; bump(kSlotName1 + i); bump(kSlotText1 + i); }
            }
            for (int i = 0; i < kPlaces; ++i) { bump(kPlaceText1 + i); showIfNew(kPlaceState1 + i, i == place_ ? 1.0f : 0.0f); }
            for (int a = 0; a < kTargets; ++a) showIfNew(pickState(a), a == chosen ? 2.0f : used >> a & 1 ? 1.0f : 0.0f);
        }
        for (int i = 0; i < kSlots; ++i)
        {
            const float v = slot_[i] == 0 ? 0.0f : getNormalised(target(slot_[i]));
            if (v != textSeen_[i]) { textSeen_[i] = v; bump(kSlotText1 + i); }
        }
    }
    bool layoutPage() const { return getBool(kLayOpen) && nowMs() - std::max(laySeenAt_[0].load(), laySeenAt_[1].load()) < 1200.0; }
    // Is the page below an open layer no longer there? `own` is when the MPC last asked for the text of the layer, `other` when for one that only
    // other pages have. One stray question for another page doesn't close the layer, and neither does a MPC that doesn't ask for a while: only
    // another page that is there while the layer's own text stays unasked, or the layer's text coming back after a long time away, or that it isn't asked
    // for any more after it was several times: then the person is on a page of the MPC.
    static bool layerLeft(double t, double openAt, double own, double other, double& last, int& asks)
    {
        const double since = std::max(openAt, own);
        const bool back = last > openAt && own - last >= 2000.0;
        if (last <= openAt) asks = 0;
        if (own > openAt && own - last > 100.0) ++asks;
        last = own;
        return back || (asks >= 3 && t - own >= 2500.0) || (other > since && t - since >= 700.0);
    }
    // LAYOUT is a layer on the two pages Q-LINKS. It closes with DONE, and by itself when another page is there.
    void layerJobs(double t)
    {
        const bool lay = getBool(kLayOpen);
        if (lay && !layOpen_) { layOpenAt_ = t - 50.0; layLast_ = -1e9; layWho_ = -1; }   // the MPC can have asked before this thread saw it
        layOpen_ = lay;
        if (!lay) return;
        const double seen[2] = {laySeenAt_[0], laySeenAt_[1]};
        const double other = std::max({hereSeenAt_.load(), songSeenAt_.load(), btSeenAt_.load(), grSeenAt_.load(), recSeenAt_.load(), autoSeenAt_.load(), mxSeenAt_.load(), browseSeenAt_.load()});
        if (layWho_ < 0 && std::max(seen[0], seen[1]) > layOpenAt_) { layWho_ = seen[1] > seen[0]; showIfNew(kLayLayer, (float)layWho_); }   // it begins with the 16 that were on the page
        const int w = std::max(0, layWho_);
        if (layerLeft(t, layOpenAt_, seen[w], std::max(other, seen[1 - w]), layLast_, layAsks_)) { show(kLayOpen, 0.0f); layOpen_ = false; }
    }

    // ------------------------------------------------------------------------------------------------ worker thread: patterns
    Pattern* patternFromTracks()   // nullptr if there are no steps
    {
        std::unique_ptr<Pattern> p(new Pattern());
        p->own = getBool(kOwnLen); p->restart = getInt(kRestart);
        readGroove(p->feel); p->grooved = true;
        giveCurves(0, p->curves);
        for (int t = 0; t < kTracks; ++t)
        {
            p->speed[t] = speed_[t]; p->swing[t] = swing_[t];
            p->len[t] = mpc::clamp(lengthOf(t), 1, (int)kLenMax);
            for (int s = 0; s < p->len[t]; ++s)
            {
                const Step& from = step(t, 0, s);
                if (!from.on) continue;
                SavedStep x{};
                x.at = (uint16_t)(t * kBarMax * kSteps + s); x.vel = from.vel; x.locks = from.locks;
                for (int k = 0; k < kLocks; ++k) x.v[k] = from.v[k];
                p->steps.push_back(x);
            }
        }
        if (p->steps.empty()) return nullptr;
        p->finish();
        return p.release();
    }
    void putPattern(int slot, Pattern* p)
    {
        patSpeed_[slot] = p ? p->commonSpeed() : (int)kNormal;
        patBars_[slot] = p ? p->bars() : 0;
        if (Pattern* old = pat_[slot].exchange(p)) oldPatterns_.push_back({old, blocks_.load()});
    }
    void patternJobs(double t)
    {
        // The audio thread may still read a pattern in the block that is running, but not two blocks later.
        if (!oldPatterns_.empty())
        {
            std::lock_guard<std::mutex> l(songM_);
            for (size_t i = oldPatterns_.size(); i-- > 0;) if (blocks_.load() >= oldPatterns_[i].second + 2) { delete oldPatterns_[i].first; oldPatterns_.erase(oldPatterns_.begin() + (long)i); }
        }
        if (statePending_ || dropped_ != 0 || toEdit_ != 0 || layoutIn_) return;   // the audio thread is not done with the last one
        if (tapped(kNewPattern))
        {
            int slot = 0;
            while (slot < kPatterns && patBars_[slot] > 0) ++slot;
            if (slot == kPatterns) note_ = nAllUsed;
            else if (Pattern* p = patternFromTracks()) { giveName(slot, ""); putPattern(slot, p); patSel_ = slot; created_ = slot + 1; note_ = nNone; note_ = nMade; }
            else note_ = nNoSteps;
        }
        // EDIT, UPDATE and DELETE, and another Q-Link layout, replace something, so they ask first.
        for (int k = 1; k <= 5; ++k)
        {
            if (!tapped(k <= 3 ? kPatEdit + k - 1 : kLayLoad + k - 4)) continue;
            const int slot = patSel_;
            if (k <= 3 && (slot < 0 || patBars_[slot] == 0)) continue;
            if (getInt(kAsk) != k) { show(kAsk, (float)k); songAskedAt_ = t; continue; }
            if (t - songAskedAt_ < 400.0) continue;   // a double tap is no yes
            show(kAsk, 0.0f);
            if (k == 1) toEdit_ = slot + 1;
            else if (k == 2) { if (Pattern* p = patternFromTracks()) { putPattern(slot, p); songView(); } }
            else if (k == 3) { putPattern(slot, nullptr); giveName(slot, ""); dropped_ = slot + 1; }
            else
            {
                int l[kSlots];
                factoryLayout(l);
                if (k == 4 && !readStandard(l)) { say(3, t); continue; }
                for (int i = 0; i < kSlots; ++i) newLayout_[i] = l[i];
                layoutIn_ = true;
            }
        }
        if (getInt(kAsk) != 0 && t - songAskedAt_ > 4000.0) show(kAsk, 0.0f);
    }
    // ------------------------------------------------------------------------------------------------ worker thread: the page BEATS
    // Beats that come with Steg (see Beats.h) and the user's own as files. A tap plays a beat with the loaded sounds, in place of
    // TRACKS; nothing is changed until LOAD or NEW PATTERN. Leaving the page ends it.
    struct BeatRow { std::string name, path, info; int number; };   // number: its place in beats::kBeats, -1 = a file
    struct BeatStyle { std::string name; std::vector<BeatRow> rows; };
    struct GrooveRow { beats::Groove g; std::string path; };
    static std::string upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32); return s; }
    void setRow(int p, const std::string& s)
    {
        { std::lock_guard<std::mutex> l(btM_); if (rowSays_[p - kBtStyleText1] == s) return; rowSays_[p - kBtStyleText1] = s; }
        bump(p);
    }
    void setText(std::string& to, const std::string& s, int p) { { std::lock_guard<std::mutex> l(btM_); if (to == s) return; to = s; } bump(p); }
    // The user's files are beside "VST2 Plugins", as the recordings are, so they stay when the plugin is replaced.
    static std::vector<std::string> ownFiles(const char* folder, const char* end)
    {
        std::vector<std::string> all;
        for (const std::string& f : layoutFiles(folder)) for (std::string& p : beats::filesIn(f, end)) all.push_back(std::move(p));
        return all;
    }
    static std::string writeOwn(const char* folder, const std::string& name, const char* end, const std::function<std::string(const std::string&)>& text)   // returns the path, "" = not possible
    {
        for (const std::string& f : layoutFiles(folder))
        {
            ::mkdir(f.substr(0, f.find_last_of('/')).c_str(), 0755); ::mkdir(f.c_str(), 0755);   // fails if it is there, which is fine
            const std::string path = beats::freePath(f, name, end);
            if (!path.empty() && beats::writeFile(path, text(baseName(path, end)))) return path;
        }
        return "";
    }
    static std::string baseName(const std::string& path, const char* end) { const size_t cut = path.find_last_of('/') + 1; return path.substr(cut, path.size() - cut - std::strlen(end)); }
    static std::string beatInfo(const beats::Beat& b) { return std::to_string(b.bpm) + " BPM   " + bars(b.bars()); }
    void readBeats()   // the styles, once, and the user's own beats
    {
        beats::Beat b;
        if (btStyles_.empty())
        {
            btStyles_.push_back({"MY BEATS", {}});
            int n = 0;
            for (const char* text : beats::kBeats)
            {
                const int number = n++;
                if (!beats::parse(text, b, true)) continue;
                size_t i = 1;
                while (i < btStyles_.size() && btStyles_[i].name != upper(b.style)) ++i;
                if (i == btStyles_.size()) btStyles_.push_back({upper(b.style), {}});
                btStyles_[i].rows.push_back({b.name, "", beatInfo(b), number});
            }
        }
        std::vector<BeatRow>& own = btStyles_[0].rows;
        own.clear();
        for (const std::string& p : ownFiles("Beats", beats::kBeatEnd))
        {
            std::string text;
            if (beats::readFile(p, text, 8 << 20) && beats::parse(text.c_str(), b, true)) own.push_back({b.name.empty() ? baseName(p, beats::kBeatEnd) : b.name, p, beatInfo(b), -1});
        }
    }
    BeatRow* chosenBeat() { return btStyle_ < (int)btStyles_.size() && btSel_ >= 0 && btSel_ < (int)btStyles_[(size_t)btStyle_].rows.size() ? &btStyles_[(size_t)btStyle_].rows[(size_t)btSel_] : nullptr; }
    static bool readBeat(const BeatRow& r, beats::Beat& b)
    {
        if (r.number >= 0) return beats::parse(beats::kBeats[r.number], b);
        std::string text;
        return beats::readFile(r.path, text, 8 << 20) && beats::parse(text.c_str(), b);
    }
    void soundNames(std::string (&name)[kTracks])
    {
        std::lock_guard<std::mutex> l(sourceM_);
        for (int t = 0; t < kTracks; ++t) name[t] = source_[t].path.empty() ? "" : source_[t].name;
    }
    Pattern* patternFromBeat(const beats::Beat& b)   // with the drums where the loaded sounds have them; also says which are missing
    {
        std::string name[kTracks];
        soundNames(name);
        std::string says;
        if (std::all_of(name, name + kTracks, [](const std::string& n) { return n.empty(); }))
        {
            static const char* const usual[] = {"Kick", "Snare", "Hat Closed", "Hat Open", "Clap", "Rim", "Tom Low", "Tom Mid", "Tom High", "Crash", "Ride", "Shaker", "Cowbell", "Perc"};
            std::copy(std::begin(usual), std::end(usual), name);
            says = "NO SOUNDS: LOAD A KIT";
        }
        const beats::Fit f = beats::fit(b, name);
        if (says.empty() && f.missing)
        {
            for (int r = 0; r < beats::kRoles; ++r) if (f.missing >> r & 1) says += (says.empty() ? "NOT IN THIS KIT: " : ", ") + std::string(beats::roleName(r));
        }
        if (says.empty() && f.guessed) says = "NAMES UNCLEAR: DRUMS GUESSED";
        setText(btMissing_, Browser::fit(says, 44), kBtMissing);
        const beats::Placed w = beats::place(b, f, kNormal);
        std::unique_ptr<Pattern> p(new Pattern());
        p->own = w.own || getBool(kOwnLen); p->restart = mpc::clamp(w.restart, 0, 6);
        for (int t = 0; t < kTracks; ++t)
        {
            p->len[t] = mpc::clamp(w.len[t], 1, (int)kLenMax); p->speed[t] = mpc::clamp(w.speed[t], 0, kSpeeds - 1); p->swing[t] = mpc::clamp(w.swing[t], (int)kNoSwing, 75);
            for (const beats::Hit& h : w.hits[t])
            {
                SavedStep x{};
                x.at = (uint16_t)(t * kBarMax * kSteps + h.at); x.vel = (uint8_t)mpc::clamp(h.vel, 1, 127);
                if (h.micro != 0) { x.locks |= 1u << lMicro; x.v[lMicro] = pack(param(kMicro).toNormalised((float)h.micro)); }
                for (const beats::Lock& k : h.locks)
                {
                    const int at = k.k == kLongStretch ? (int)lStretch : k.k;
                    if (at < kLocks) { x.locks |= 1u << at; x.v[at] = k.k == lStretch ? pack(stretch::fromOld(unpack(k.v))) : k.v; }
                }
                if (h.at < p->len[t]) p->steps.push_back(x);
            }
        }
        if (p->steps.empty()) return nullptr;
        p->finish();
        return p.release();
    }
    beats::Beat beatFromPattern(const Pattern& p, const std::string& name) const
    {
        beats::Beat b;
        b.name = name; b.style = "My Beats"; b.bpm = mpc::clamp((int)std::lround(bpm_.load()), 20, 400); b.restart = p.restart;
        b.steps = *std::max_element(p.len, p.len + kTracks);
        for (int t = 0; t < kTracks; ++t)
        {
            beats::Line d;
            d.pad = t; d.len = p.len[t]; d.speed = p.speed[t]; d.swing = p.swing[t];
            for (int i = 0; i < p.len[t]; ++i)
                if (const SavedStep* s = p.at(t, i))
                {
                    beats::Hit h;
                    h.at = i; h.vel = s->vel;
                    for (int k = 0; k < kLocks; ++k) if (s->locks >> k & 1)
                    {
                        if (k != lStretch) h.locks.push_back({k, s->v[k]});
                        else if (stretch::choiceOf(unpack(s->v[k])) > stretch::kOldTop) h.locks.push_back({kLongStretch, s->v[k]});
                        else h.locks.push_back({k, pack(stretch::toOld(unpack(s->v[k])))});
                    }
                    d.hits.push_back(std::move(h));
                }
            if (!d.hits.empty()) b.lines.push_back(std::move(d));
        }
        return b;
    }
    void hearBeat(Pattern* p, int bpm)   // nullptr = stop
    {
        if (p) { beatBpm_ = (float)bpm; beatStart_.fetch_add(1); if (getBool(kLive)) show(kLive, 0.0f); }
        if (Pattern* old = beat_.exchange(p, std::memory_order_acq_rel)) oldPatterns_.push_back({old, blocks_.load()});
    }
    void playChosen()
    {
        beats::Beat b;
        const BeatRow* r = chosenBeat();
        if (!r) { btTell("CHOOSE A BEAT FIRST"); return; }
        Pattern* p = readBeat(*r, b) ? patternFromBeat(b) : nullptr;
        if (!p) btTell(b.lines.empty() ? "CAN'T READ THIS FILE" : "THIS KIT HAS NONE OF ITS DRUMS");
        hearBeat(p, b.bpm);
    }
    void btTell(const std::string& s) { btMsg_ = s; btSaidAt_ = nowMs(); }
    void chooseBeat(int i, bool play)
    {
        const int n = (int)btStyles_[(size_t)btStyle_].rows.size();
        btSel_ = n == 0 ? -1 : mpc::clamp(i, 0, n - 1);
        if (btSel_ >= 0) btTop_ = mpc::clamp(btTop_, btSel_ - kBtRows + 1, btSel_);
        if (play && btSel_ >= 0) { btMsg_.clear(); playChosen(); }
    }
    void chooseStyle(int i)
    {
        btStyle_ = mpc::clamp(i, 0, (int)btStyles_.size() - 1);
        btStyleTop_ = mpc::clamp(btStyleTop_, std::max(0, btStyle_ - kBtRows + 1), btStyle_);
        btSel_ = -1; btTop_ = 0;
    }
    void chooseOwnBeat(const std::string& path)
    {
        chooseStyle(0);
        const std::vector<BeatRow>& own = btStyles_[0].rows;
        for (size_t i = 0; i < own.size(); ++i) if (own[i].path == path) chooseBeat((int)i, false);
    }
    bool anySteps() { for (int i = 0; i < kTracks * kBarMax * kSteps; ++i) if (steps_[(size_t)i].on.load(std::memory_order_relaxed)) return true; return false; }
    bool sure(int ask, int k, double& at, double t)   // the first tap asks, the second one means yes; a double tap doesn't
    {
        if (getInt(ask) != k) { show(ask, (float)k); at = t; return false; }
        if (t - at < 400.0) return false;
        show(ask, 0.0f);
        return true;
    }
    void beatJobs(double t)
    {
        if (beatGiven_ && !beatIn_.load(std::memory_order_acquire)) { oldPatterns_.push_back({beatGiven_, blocks_.load()}); beatGiven_ = nullptr; }
        const bool page = t - btSeenAt_ < 1200.0;
        if (!page)
        {
            if (beat_.load()) hearBeat(nullptr, 0);
            if (btOpen_) { btOpen_ = false; btMsg_.clear(); showIfNew(kBtAsk, 0.0f); showIfNew(kBtPlays, 0.0f); }
            return;
        }
        if (!btOpen_)
        {
            btOpen_ = true;
            const BeatRow* r = chosenBeat();
            const std::string path = r ? r->path : "";
            readBeats();
            if (!path.empty()) chooseOwnBeat(path);
            setText(btMissing_, "", kBtMissing);
        }
        const int styles = (int)btStyles_.size();
        if (const int d = btMoves_[0].exchange(0)) chooseStyle(btStyle_ + d);
        if (const int d = btMoves_[1].exchange(0)) chooseBeat(btSel_ + d, true);
        for (int i = 0; i < kBtRows; ++i) if (tapped(kBtStyleRow1 + i) && btStyleTop_ + i < styles) chooseStyle(btStyleTop_ + i);
        const int count = (int)btStyles_[(size_t)btStyle_].rows.size();
        for (int i = 0; i < kBtRows; ++i)
        {
            if (!tapped(kBtRow1 + i) || btTop_ + i >= count) continue;
            if (btTop_ + i == btSel_ && beat_.load()) hearBeat(nullptr, 0); else chooseBeat(btTop_ + i, true);   // another tap stops it
        }
        for (int k = 0; k < 2; ++k)   // the arrows go a page back or on
        {
            const int by = k == 0 ? -kBtRows : (int)kBtRows;
            if (tapped(kBtStylePrev + k)) btStyleTop_ = mpc::clamp(btStyleTop_ + by, 0, (styles - 1) / kBtRows * kBtRows);
            if (tapped(kBtPrev + k)) btTop_ = mpc::clamp(btTop_ + by, 0, std::max(0, count - 1) / kBtRows * kBtRows);
        }
        if (tapped(kBtPlay)) { if (beat_.load()) hearBeat(nullptr, 0); else playChosen(); }
        const bool busy = statePending_ || dropped_ != 0 || toEdit_ != 0 || beatGiven_;   // the audio thread is not done with the last one
        const bool load = tapped(kBtLoad), make = tapped(kBtNew);
        if ((load || make) && !busy)
        {
            beats::Beat b;
            const BeatRow* r = chosenBeat();
            int slot = 0;
            while (slot < kPatterns && patBars_[slot] > 0) ++slot;
            if (!r) btTell("CHOOSE A BEAT FIRST");
            else if (make && slot == kPatterns) btTell("ALL " + std::to_string((int)kPatterns) + " PATTERNS ARE USED");
            else if (load && anySteps() && !sure(kBtAsk, 1, btAskedAt_, t)) btTell("LOAD REPLACES STEPS ON TRACKS");
            else if (Pattern* p = readBeat(*r, b) ? patternFromBeat(b) : nullptr)
            {
                btMsg_.clear();
                if (load)
                {
                    { std::lock_guard<std::mutex> l(btM_); btLoaded_ = r->name; }
                    beatGiven_ = p; beatIn_.store(p, std::memory_order_release);
                    hearBeat(nullptr, 0);
                    btTell("IT IS ON TRACKS NOW");
                }
                else
                {
                    std::string name = r->name.substr(0, kPatNameMax);
                    if (r->name.size() > kPatNameMax && r->name[kPatNameMax] != ' ' && name.find(' ') != std::string::npos) name.resize(name.rfind(' '));   // no half words
                    for (char& c : name) if ((unsigned char)c < 32 || (unsigned char)c > 126) c = '-';
                    readGroove(p->feel); p->grooved = true;   // as it was just heard
                    giveName(slot, name); putPattern(slot, p); patSel_ = slot; created_ = slot + 1;
                    btTell("PATTERN " + std::to_string(slot + 1) + " CREATED, SEE SONG");
                }
            }
            else btTell(b.lines.empty() ? "CAN'T READ THIS FILE" : "THIS KIT HAS NONE OF ITS DRUMS");
        }
        if (tapped(kBtSave))
        {
            std::unique_ptr<Pattern> p(patternFromTracks());
            std::string path;
            if (p)
            {
                std::string name[kTracks]; int role[kTracks];
                soundNames(name); beats::rolesOf(name, role);
                path = writeOwn("Beats", "My Beat", beats::kBeatEnd, [&](const std::string& n) { beats::Beat b = beatFromPattern(*p, n); for (beats::Line& d : b.lines) d.role = role[d.pad]; return beats::write(b); });
            }
            if (!p) btTell("NO STEPS ON TRACKS YET");
            else if (path.empty()) btTell("CAN'T SAVE: IS THE DRIVE FULL?");
            else { hearBeat(nullptr, 0); readBeats(); chooseOwnBeat(path); btTell("SAVED. RENAME GIVES IT A NAME"); }
        }
        if (tapped(kBtDelete))
        {
            const BeatRow* r = chosenBeat();
            if (!r || r->path.empty()) btTell("ONLY FOR YOUR OWN BEATS");
            else if (sure(kBtAsk, 2, btAskedAt_, t))
            {
                hearBeat(nullptr, 0);
                const int was = btSel_;
                std::remove(r->path.c_str());
                readBeats(); chooseBeat(was, false); btTell("DELETED");
            }
        }
        if (getInt(kBtAsk) != 0 && t - btAskedAt_ > 4000.0) { show(kBtAsk, 0.0f); btMsg_.clear(); }
        // what the page shows
        const bool plays = beat_.load() != nullptr;
        showIfNew(kBtPlays, plays ? 1.0f : 0.0f);
        const std::vector<BeatRow>& rows = btStyles_[(size_t)btStyle_].rows;
        for (int i = 0; i < kBtRows; ++i)
        {
            const int a = btStyleTop_ + i, b = btTop_ + i;
            const BeatRow* r = b < (int)rows.size() ? &rows[(size_t)b] : nullptr;
            setRow(kBtStyleText1 + i, a < styles ? btStyles_[(size_t)a].name : "");
            setRow(kBtText1 + i, r ? r->name : i == 1 && btStyle_ == 0 && rows.empty() ? "SAVE TRACKS puts one here" : i == 0 && rows.empty() ? "No beats of your own yet" : "");
            setRow(kBtInfo1 + i, r ? r->info : "");
            showIfNew(kBtStyleState1 + i, a >= styles ? 0.0f : a == btStyle_ ? 2.0f : 1.0f);
            showIfNew(kBtState1 + i, !r ? 0.0f : b != btSel_ ? 1.0f : plays ? 3.0f : 2.0f);
        }
        const BeatRow* r = chosenBeat();
        const bool said = !btMsg_.empty() && t - btSaidAt_ < 4000.0;
        setText(btSays_, said ? btMsg_ : r ? upper(r->name) : "TAP A BEAT TO HEAR IT", kBtText);
    }
    // ------------------------------------------------------------------------------------------------ worker thread: the page GROOVE
    // The 16 steps on the page are parameters, saved with the project. The list puts a groove into them; what the user changes after
    // that is only lost with a project that is not saved: another groove from the list keeps it as LAST EDIT.
    void tableOf(const beats::Groove& g, int (&v)[kSteps * 2]) const { for (int i = 0; i < kSteps; ++i) { v[i] = g.vel[i]; v[kSteps + i] = g.time[i]; } }
    void tableNow(int (&v)[kSteps * 2]) const { for (int i = 0; i < kSteps * 2; ++i) v[i] = getInt(kGrVel1 + i); }
    bool changed() const
    {
        int now[kSteps * 2], was[kSteps * 2] = {};
        tableNow(now);
        if (grSel_ >= 0) tableOf(grooves_[(size_t)grSel_].g, was);
        return !std::equal(now, now + kSteps * 2, was);
    }
    beats::Groove grooveNow(const std::string& name, const std::string& style) const
    {
        beats::Groove g;
        std::snprintf(g.name, sizeof g.name, "%s", name.c_str()); std::snprintf(g.style, sizeof g.style, "%s", style.c_str());
        for (int i = 0; i < kSteps; ++i) { g.vel[i] = (int8_t)getInt(kGrVel1 + i); g.time[i] = (int8_t)getInt(kGrTime1 + i); }
        return g;
    }
    static constexpr const char* kLastEdit = "Last Edit";
    void readGrooves()
    {
        GrooveRow edit;
        for (const GrooveRow& r : grooves_) if (r.path.empty() && !std::strcmp(r.g.name, kLastEdit)) edit = r;
        grooves_.assign(1, {});
        std::strcpy(grooves_[0].g.name, "No Groove");
        if (edit.g.name[0]) grooves_.push_back(edit);
        for (const std::string& p : ownFiles("Grooves", beats::kGrooveEnd))
        {
            std::string text;
            GrooveRow r;
            if (!beats::readFile(p, text) || !beats::parse(text.c_str(), r.g)) continue;
            if (!r.g.name[0]) std::snprintf(r.g.name, sizeof r.g.name, "%s", beats::clean(baseName(p, beats::kGrooveEnd), 24).c_str());
            std::strcpy(r.g.style, "My Grooves"); r.path = p;
            grooves_.push_back(r);
        }
        for (const char* text : beats::kGrooves) { GrooveRow r; if (beats::parse(text, r.g)) grooves_.push_back(r); }
        grStyles_ = {"No Groove", "My Grooves"};
        for (size_t i = 1; i < grooves_.size(); ++i) if (styleOf((int)i) == (int)grStyles_.size()) grStyles_.push_back(grooves_[i].g.style);
    }
    int styleOf(int i) const   // as many as there are: a new one
    {
        if (i <= 0) return 0;
        if (!grooves_[(size_t)i].path.empty() || !std::strcmp(grooves_[(size_t)i].g.name, kLastEdit)) return 1;
        return (int)(std::find(grStyles_.begin() + 2, grStyles_.end(), grooves_[(size_t)i].g.style) - grStyles_.begin());
    }
    std::vector<int> styleRows() const   // the grooves of the style at the left
    {
        std::vector<int> rows;
        for (size_t i = 1; i < grooves_.size(); ++i) if (styleOf((int)i) == grStyle_) rows.push_back((int)i);
        return rows;
    }
    void seeStyle(int s) { grStyle_ = s; grStyleTop_ = mpc::clamp(grStyleTop_, std::max(0, s - kGrRows + 1), s); }
    void seeGroove(int i)   // -1 = the steps on the page are none of the list
    {
        grSel_ = i;
        const int s = i >= 0 ? styleOf(i) : 1;
        if (s != grStyle_) { seeStyle(s); grTop_ = 0; }
        const std::vector<int> rows = styleRows();
        const int at = (int)(std::find(rows.begin(), rows.end(), i) - rows.begin());
        if (at < (int)rows.size()) grTop_ = mpc::clamp(grTop_, std::max(0, at - kGrRows + 1), at);
    }
    void findGroove(const std::string& path)   // the one with this path, or with the steps that are on the page
    {
        int now[kSteps * 2], v[kSteps * 2], found = -1;
        tableNow(now);
        for (size_t i = 0; i < grooves_.size() && found < 0; ++i)
        {
            tableOf(grooves_[i].g, v);
            if (path.empty() ? std::equal(now, now + kSteps * 2, v) : grooves_[i].path == path) found = (int)i;
        }
        seeGroove(found);
    }
    void putGroove(int i)   // onto the page, -1 = a new one where nothing is set
    {
        i = mpc::clamp(i, -1, (int)grooves_.size() - 1);
        const beats::Groove to = i < 0 ? beats::Groove() : grooves_[(size_t)i].g;
        if (changed() && (i != grSel_ || i < 0))
        {
            const beats::Groove edit = grooveNow(kLastEdit, "Not Saved");
            if (grooves_.size() > 1 && grooves_[1].path.empty() && !std::strcmp(grooves_[1].g.name, kLastEdit)) { grooves_[1].g = edit; if (i == 1) i = -1; }   // the two change places
            else { grooves_.insert(grooves_.begin() + 1, GrooveRow{edit, ""}); if (i >= 1) ++i; }
        }
        seeGroove(i);
        int v[kSteps * 2];
        tableOf(to, v);
        for (int k = 0; k < kSteps * 2; ++k) showIfNew(kGrVel1 + k, (float)v[k]);
        tableNow(grWas_);
        grStep_ = -1; grMsg_.clear();
    }
    void grTell(const std::string& s) { grMsg_ = s; grSaidAt_ = nowMs(); }
    void hereJobs(double t)   // on top of TRACKS, at the right: the groove of TRACKS. It stands still, also while a song plays, whose patterns have their own
    {
        if (t - hereSeenAt_ > 1200.0 || t - hereAt_ < 200.0) return;
        hereAt_ = t;
        int v[kSteps * 2], g[kSteps * 2], deep = 0;
        tableNow(v);
        for (int i = 0; i < kTracks; ++i) deep = std::max(deep, getInt(kGrDepth1 + i));
        std::string name = "NO GROOVE";
        if (getInt(kGrAmount) > 0 && deep > 0 && !std::all_of(v, v + kSteps * 2, [](int x) { return x == 0; }))
        {
            if (grooves_.empty()) readGrooves();
            name.clear();
            if (!grLoaded_ && grSel_ > 0) { tableOf(grooves_[(size_t)grSel_].g, g); name = grooves_[(size_t)grSel_].g.name; if (!std::equal(v, v + kSteps * 2, g)) name += " +"; }   // + = changed on the page
            for (size_t i = 1; i < grooves_.size() && name.empty(); ++i) { tableOf(grooves_[i].g, g); if (std::equal(v, v + kSteps * 2, g)) name = grooves_[i].g.name; }
            name = "GROOVE: " + (name.empty() ? "MY OWN" : upper(name));
        }
        setText(hereGroove_, name, kHereText);
    }
    static int grooveTarget(int turn) { return turn == 0 ? kGrDepth1 : turn == 1 ? kGrVel1 : kGrTime1; }
    // The 16 Q-Links of GROOVE turn the depths, the velocities or the timing. They follow what they turn, and a click that is too small
    // for a whole per cent stays in the knob, so that several of them count.
    void grooveKnobs(bool fresh)
    {
        const int turn = getInt(kGrTurn);
        fresh = fresh || turn != grTurn_;
        grTurn_ = turn;
        for (int i = 0; i < kSteps; ++i)
        {
            const int p = grooveTarget(turn) + i, has = getInt(p);
            float n = getNormalised(kGrKnob1 + i);
            const int says = (int)std::lround(param(p).toPlain(n));
            if (!fresh && n != grKnob_[i] && says != has) show(p, (float)says);
            else if (fresh || says != has) showN(kGrKnob1 + i, n = param(p).toNormalised((float)has));
            grKnob_[i] = n;
        }
    }
    void grooveJobs(double t)
    {
        const bool page = t - grSeenAt_ < 1200.0;
        if (!page) { grPressed_ = getBool(kGrPress); if (grOpen_) { grOpen_ = false; grMsg_.clear(); showIfNew(kGrAsk, 0.0f); } return; }
        const bool loaded = grLoaded_.exchange(false);   // another project
        const bool fresh = !grOpen_ || loaded;
        if (fresh)
        {
            const bool here = !loaded && grSel_ >= 0;
            const std::string path = here ? grooves_[(size_t)grSel_].path : "", name = here ? grooves_[(size_t)grSel_].g.name : "";
            grOpen_ = true;
            readGrooves();
            findGroove(path);
            if (grSel_ < 0 && here) for (size_t i = 0; i < grooves_.size(); ++i) if (name == grooves_[i].g.name) { seeGroove((int)i); break; }   // it was changed on the page
            tableNow(grWas_); grStep_ = -1;
        }
        const int styles = (int)grStyles_.size();
        int style = -1;
        if (const int d = btMoves_[3].exchange(0)) style = mpc::clamp(grStyle_ + d, 0, styles - 1);
        for (int i = 0; i < kGrRows; ++i) if (tapped(kGrStyleRow1 + i) && grStyleTop_ + i < styles) style = grStyleTop_ + i;
        if (style == 0) { if (grSel_ != 0 || changed()) putGroove(0); else seeGroove(0); }   // NO GROOVE
        else if (style > 0)   // only shows its grooves
        {
            if (style != grStyle_) { seeStyle(style); grTop_ = 0; }
            if (grSel_ >= 0 && styleOf(grSel_) == style) seeGroove(grSel_);
            else if (styleRows().empty()) grTell("NONE YET. TAP NEW GROOVE");
        }
        const std::vector<int> rows = styleRows();
        const int count = (int)rows.size();
        int want = -1;
        if (const int d = btMoves_[2].exchange(0); d != 0 && count > 0)
        {
            const int at = (int)(std::find(rows.begin(), rows.end(), grSel_) - rows.begin());
            want = rows[(size_t)mpc::clamp((at < count ? at : -1) + d, 0, count - 1)];
        }
        for (int i = 0; i < kGrRows; ++i) if (tapped(kGrRow1 + i) && grTop_ + i < count) want = rows[(size_t)(grTop_ + i)];
        for (int k = 0; k < 2; ++k)   // the arrows go a page back or on
        {
            const int by = k == 0 ? -kGrRows : (int)kGrRows;
            if (tapped(kGrStylePrev + k)) grStyleTop_ = mpc::clamp(grStyleTop_ + by, 0, (styles - 1) / kGrRows * kGrRows);
            if (tapped(kGrPrev + k)) grTop_ = mpc::clamp(grTop_ + by, 0, std::max(0, count - 1) / kGrRows * kGrRows);
        }
        if (want >= 0) putGroove(want);
        if (tapped(kGrNew)) { putGroove(-1); grTell("NEW: SET THE 16 PLACES"); }
        if (getBool(kGrPress) != grPressed_) { grPressed_ = !grPressed_; const int p = kGrDepth1 + track_; show(p, getInt(p) > 0 ? 0.0f : 100.0f); }
        grooveKnobs(fresh);
        int now[kSteps * 2];
        tableNow(now);
        for (int i = 0; i < kSteps * 2; ++i) if (now[i] != grWas_[i]) { grWas_[i] = now[i]; grStep_ = i % kSteps; grTell(""); }
        const bool own = grSel_ >= 0 && !grooves_[(size_t)grSel_].path.empty(), edited = changed();
        if (tapped(kGrSave))
        {
            std::string path, base = grSel_ < 0 ? "" : grooves_[(size_t)grSel_].g.name;
            if (std::all_of(now, now + kSteps * 2, [](int v) { return v == 0; })) grTell("NOTHING TO SAVE YET");
            else if (own && !edited) grTell("IT IS SAVED ALREADY");
            else
            {
                if (own) { path = grooves_[(size_t)grSel_].path; if (!beats::writeFile(path, beats::write(grooveNow(base, "My Grooves")))) path.clear(); }
                else
                {
                    base = base.empty() || base == kLastEdit || base == "No Groove" ? "My Groove" : beats::clean("My " + base, 24);
                    path = writeOwn("Grooves", base, beats::kGrooveEnd, [&](const std::string& n) { return beats::write(grooveNow(n, "My Grooves")); });
                }
                if (path.empty()) grTell("CAN'T SAVE: IS THE DRIVE FULL?");
                else { readGrooves(); findGroove(path); grTell("SAVED IN MY GROOVES"); }
            }
        }
        if (tapped(kGrDelete))
        {
            if (!own) grTell("ONLY FOR YOUR OWN GROOVES");
            else if (sure(kGrAsk, 1, grAskedAt_, t)) { std::remove(grooves_[(size_t)grSel_].path.c_str()); readGrooves(); grSel_ = -1; findGroove(""); grTell("DELETED. ITS STEPS STAY HERE"); }
        }
        if (getInt(kGrAsk) != 0 && t - grAskedAt_ > 4000.0) show(kGrAsk, 0.0f);
        const std::vector<int> list = styleRows();   // after all that changed above
        for (int i = 0; i < kGrRows; ++i)
        {
            const int k = grTop_ + i < (int)list.size() ? list[(size_t)(grTop_ + i)] : -1, s = grStyleTop_ + i;
            setRow(kGrText1 + i, k >= 0 ? grooves_[(size_t)k].g.name : "");
            showIfNew(kGrState1 + i, k < 0 ? 0.0f : k == grSel_ ? 2.0f : 1.0f);
            setRow(kGrInfo1 + i, s < (int)grStyles_.size() ? upper(grStyles_[(size_t)s]) : "");
            showIfNew(kGrStyleState1 + i, s >= (int)grStyles_.size() ? 0.0f : s == grStyle_ ? 2.0f : 1.0f);
        }
        showIfNew(kGrSaveNew, grSel_ >= 0 && !grooves_[(size_t)grSel_].path.empty() ? 0.0f : 1.0f);
        std::string says = grMsg_;
        if (t - grSaidAt_ >= 4000.0) { says.clear(); grStep_ = -1; }
        if (says.empty() && grStep_ >= 0) says = "STEP " + std::to_string(grStep_ + 1) + ":  " + displayText(kGrVel1 + grStep_) + ",  " + displayText(kGrTime1 + grStep_);
        else if (says.empty() && songPlays()) says = "SONG: EACH PATTERN HAS ITS OWN";
        else if (says.empty()) says = changed() ? "CHANGED. SAVE KEEPS IT" : grSel_ < 0 ? "NEW GROOVE" : upper(grooves_[(size_t)grSel_].g.name);
        setText(grSays_, says, kGrText);
    }
    // ---- the names of the user's own beats and grooves, on the keyboard page
    std::string filePath(int what)
    {
        if (what == kFileNames) { const BeatRow* r = btStyles_.empty() ? nullptr : chosenBeat(); return r ? r->path : ""; }
        return grSel_ >= 0 && grSel_ < (int)grooves_.size() ? grooves_[(size_t)grSel_].path : "";
    }
    std::string nameOfFile(int what)
    {
        if (what == kFileNames) { const BeatRow* r = chosenBeat(); return r ? r->name : ""; }
        return grSel_ >= 0 ? grooves_[(size_t)grSel_].g.name : "";
    }
    std::string fileNameText(int what)   // UI thread
    {
        std::lock_guard<std::mutex> l(btM_);
        return nameOf_ == what ? fileNaming_ + "_" : what == kFileNames ? "CHOOSE YOUR OWN BEAT FIRST" : "CHOOSE YOUR OWN GROOVE FIRST";
    }
    void renameFile(int what, const std::string& name)
    {
        const std::string from = filePath(what);
        std::string text, out;
        if (from.empty() || !beats::readFile(from, text, 8 << 20)) return;
        const bool beat = what == kFileNames;
        const char* const end = beat ? beats::kBeatEnd : beats::kGrooveEnd;
        const std::string to = beats::freePath(from.substr(0, from.find_last_of('/')), name, end);
        const std::string final = to.empty() ? "" : baseName(to, end);
        beats::Beat b;
        beats::Groove g;
        if (beat && beats::parse(text.c_str(), b)) { b.name = final; out = beats::write(b); }
        if (!beat && beats::parse(text.c_str(), g)) { std::snprintf(g.name, sizeof g.name, "%s", final.c_str()); out = beats::write(g); }
        if (final.empty() || out.empty() || !beats::writeFile(to, out)) return;
        std::remove(from.c_str());
        if (beat) { readBeats(); chooseOwnBeat(to); }
        else { readGrooves(); findGroove(to); }
    }
    void nameSeen(int page) { nameSeenAt_[page].store(nowMs()); if (getBool(kNameOpen)) seenAt_.store(nowMs()); }
    // Is SONG on the screen? The MPC asks for its text every 0.4 seconds while it is there. It can ask for texts of other pages too, so these don't count
    // against it. Only a tap on a key that SONG doesn't have does, until SONG is opened anew or one of its own keys is tapped.
    bool songPage() const { const double s = songSeenAt_; return nowMs() - s < 900.0 && !(otherTapAt_ > songTapAt_ && otherTapAt_ > songOpenAt_); }
    void songSeen() { const double now = nowMs(); if (now - songSeenAt_ >= 900.0) songOpenAt_ = now; songSeenAt_ = now; }
    // The same for LIVE and for the four pages of MIX/FX, each with an empty text of its own. One stray question doesn't make a page: it takes a
    // second one a moment later, or a tap on one of its keys. Should the MPC ask for both pages, the one that was opened last is there.
    struct Page
    {
        std::atomic<double> seenAt{-1e9}, openAt{-1e9}, tapAt{-1e9}, otherAt{-1e9};
        void asked(double now) { if (now - seenAt >= 900.0) openAt = now; seenAt = now; }
        bool there(double now) const { return now - seenAt < 900.0 && (seenAt - openAt >= 150.0 || tapAt > openAt) && !(otherAt > tapAt && otherAt > openAt); }
        bool before(const Page& x, double now) const { return there(now) && !(x.there(now) && x.openAt > openAt); }
    };
    bool padsPlay() const { return getBool(kLivePads) && !live_ && !getBool(kLive) && !getBool(kLenMode) && !getBool(kStepCopy) && !songPage() && livePage_.before(mixPage_, nowMs()); }   // on LIVE while it is off: each pad plays its track
    bool padsMute() const { return getBool(kMxPads) && !songPage() && mixPage_.before(livePage_, nowMs()); }   // on MIX/FX: each pad mutes its track
    void tapSeen(int i)   // which page a tap belongs to
    {
        const bool mixer = (i >= kMxMute1 && i < kMxMute1 + kTracks) || (i >= kMxSolo1 && i < kMxSolo1 + kTracks);
        (mixer ? mixPage_.tapAt : mixPage_.otherAt) = nowMs();
        if (i == kLiveClear) livePage_.tapAt = nowMs();
        else if (i != kUndo && i != kRedo && !(i >= kTrackTap1 && i < kTrackTap1 + kTracks)) livePage_.otherAt = nowMs();   // these are on LIVE and on other pages
        if (i >= kNameKey1 && i < kNameKey1 + kNameKeys + 4) return;   // the keyboard lies over several pages
        const bool song = (i >= kPatRow1 && i < kPatRow1 + kSongRows) || (i >= kPartRow1 && i < kPartRow1 + kSongRows) || (i >= kPartLoop1 && i < kPartLoop1 + kSongRows) || (i >= kMuteTap1 && i < kMuteTap1 + kTracks);
        for (int k : {(int)kPatPrev, (int)kPatPrev + 1, (int)kPartPrev, (int)kPartPrev + 1, (int)kPatAdd, (int)kPatEdit, (int)kPatUpdate, (int)kPatDelete, (int)kBarsLess, (int)kBarsMore, (int)kPartSwingLess, (int)kPartSwingMore, (int)kPartUp, (int)kPartDown, (int)kPartRemove})
            if (i == k) { songTapAt_ = nowMs(); return; }
        (song ? songTapAt_ : otherTapAt_) = nowMs();
    }
    void showSong()
    {
        const int sel = partSel_, play = playPart_, n = partCount_;
        for (int i = 0; i < kSongRows; ++i)
        {
            const int p = patternAt(patTop_ + i), k = partTop_ + i;
            showIfNew(kPatState1 + i, p < 0 ? 0.0f : p == patSel_ ? 2.0f : 1.0f);
            showIfNew(kPartState1 + i, k >= n ? 0.0f : 1.0f + (k == sel ? 1.0f : 0.0f) + (k == play ? 2.0f : 0.0f));
            showIfNew(kPartLoopState1 + i, k >= n ? 0.0f : part_[k] >> 31 & 1 ? 2.0f : 1.0f);
        }
        showHits(nowMs());
    }
    // While the song plays, the lights in the mute keys are dim, and each hit of a drum lights its own up. They fade softly. Hits in quick
    // succession, as of a hi-hat or of Ratchets, keep it at one steady brightness, so that nothing flickers.
    static int glow(double since, bool dense)   // milliseconds since the last hit
    {
        if (dense) return since < 200.0 ? 3 : since < 290.0 ? 2 : since < 400.0 ? 1 : 0;
        return since < 80.0 ? 4 : since < 160.0 ? 3 : since < 260.0 ? 2 : since < 400.0 ? 1 : 0;
    }
    void seeHits(double t)
    {
        for (int k = 0; k < kTracks; ++k)
        {
            const uint32_t c = litHits_[k].load(std::memory_order_relaxed);
            if (c != litSeen_[k]) { litDense_[k] = t - litAt_[k] < 200.0 || c - litSeen_[k] > 1; litSeen_[k] = c; litAt_[k] = t; }
        }
    }
    bool padsAreDrums() const { return padsPlay() || liveDrums(); }
    bool liveDrums() const { return getBool(kLive) && getBool(kLivePads) && !getBool(kLenMode) && !getBool(kStepCopy); }   // LIVE with a drum on each pad
    void showHits(double t)
    {
        const int sel = partSel_, n = partCount_;
        const bool plays = playPart_ >= 0;
        const Part chosen = sel >= 0 && sel < n ? unpackPart(part_[sel]) : Part{0, 1, 0};
        for (int k = 0; k < kTracks; ++k)
        {
            const int look = sel < 0 ? 0 : muteLook(chosen, k);
            showIfNew(kMuteState1 + k, (float)(plays && (look == 1 || look == 3) ? (look == 1 ? 5 : 10) + glow(t - litAt_[k], litDense_[k]) : look));
        }
    }
    void workerLoop()
    {
        // A new Steg reports its empty lights once. They stand on the values a parameter begins with, so nothing would be said
        // about them, and the MPC could go on showing those of a Steg that was on this track before.
        for (int t = 0; t < kTracks; ++t) { chokeSeen_[t] = -1; for (int p : {(int)kDrumState1, (int)kMixOf1, (int)kUsed1}) dirty_[p + t] = true; }
        for (int g = 0; g < kGroups; ++g) dirty_[kGroupKey1 + g] = true;
        dirty_[kMix] = true;
        double lastMx = 0.0, lastBt = 0.0, lastRec = 0.0, lastRecText = 0.0, lastBeat = 0.0, lastBars = 0.0, lastSend = 0.0, lastLfos = 0.0, noteAt = 0.0;
        uint32_t sendCount[SendBus::kSends] = {};
        int lens[kTracks] = {};
        uint32_t lastBeats = 0;
        double beatAt = -1e9;
        uint32_t lastHeld = 0, lastText = ~0u, lastView = ~0u;
        uint32_t lastPadEvent = 0, lastSong = ~0u, lastWhere = ~0u;
        double flashUntil = 0.0;
        bool lastRun = false;
        int lastTrack = 0;
        int lastSeenNote = -1, lastLearn = -1, lastMsg = 0, lastGroup = -1, next = 0;
        while (!quit_)
        {
            const double t = nowMs();
            if (wantFresh_.exchange(false)) { addJob({Job::Quiet, 0, {}}); takeState(asNew_.data(), asNew_.size(), sFresh, {}, nFresh); }
            pastJobs(t);
            if (getInt(kMidiOut) != 0 && !midi_.ready() && !midi_.failed()) midi_.open();
            static const int fileButtons[4] = {kUp, kPageUp, kPageDown, kLoad};
            static const Job::Type fileJobs[4] = {Job::Up, Job::PageUp, Job::PageDown, Job::Load};
            for (int i = 0; i < 4; ++i) if (tapped(fileButtons[i])) addJob({fileJobs[i], 0, {}});
            if (tapped(kAllExpansions)) addJob({Job::Open, 0, Browser::kAll});
            if (tapped(kDrives)) addJob({Job::Open, 0, {}});
            for (int r = 0; r < Browser::kRows; ++r) if (tapped(kRow1 + r)) addJob({Job::Row, r, {}});

            if (const int moves = wheel_.exchange(0)) addJob({Job::Move, moves, {}});
            const bool run = running_;
            const int track = track_;
            if (run != lastRun || track != lastTrack) { if (previewing_) addJob({Job::Again, 0, {}}); lastRun = run; lastTrack = track; }
            if (previewing_ && t - browseSeenAt_ > 1500.0) { previewing_ = false; addJob({Job::Quiet, 0, {}}); }   // another page is open
            patternJobs(t);
            layoutJobs(t);
            accentJobs();
            layerJobs(t);
            nameJobs(t);
            beatJobs(t);
            grooveJobs(t); hereJobs(t);
            showAuto(t);
            const bool recPage = t - recSeenAt_ < 1200.0;
            recPage_ = recPage;
            if (tapped(kRecUndo) && recState_ == rReady) addJob({Job::Undo, 0, {}});
            if (tapped(kRecCrop) && recState_ == rReady) addJob({Job::Crop, track_, {}});
            if (tapped(kRecNorm) && recState_ == rReady) addJob({Job::Normalize, track_, {}});
            if (const bool a = getBool(kRecAuto); a != autoLevel_) { autoLevel_ = a; const float g = std::round(get(kRecGain) * 100.0f) * 0.01f; show(kRecGain, a ? g + (g > 0.0f ? -0.002f : 0.002f) : g); }   // the knob says AUTO: the MPC reads its text again only if it moves a little
            if (recPage && t - lastRec >= 40.0) { lastRec = t; showRecord(); }
            if (t - mxSeenAt_ < 1200.0 && t - lastMx >= 50.0) { lastMx = t; showMixer(); }
            if (t - lastRecText >= (recPage ? 100.0 : 400.0)) { lastRecText = t; bump(kRecText); for (int p : {(int)kNameText, (int)kPatNameText, (int)kBtNameText, (int)kGrNameText, (int)kTrNameText}) bump(p); }
            if (t - lastBt >= 400.0) { lastBt = t; for (int p : {(int)kBtText, (int)kGrText, (int)kMxText, (int)kLvText, (int)kAuText, (int)kAuAddText}) bump(p); }
            if (const uint32_t c = songCount_, where = (uint32_t)(playPart_ * 1000 + playPartBar_); c != lastSong || where != lastWhere)
            {
                if (c != lastSong) for (int i = 0; i < kSongRows; ++i) { bump(kPatText1 + i); bump(kPatInfo1 + i); bump(kPartText1 + i); bump(kPartInfo1 + i); }
                lastSong = c; lastWhere = where;
                bump(kSongText); showSong();
            }

            const uint32_t held = held_, text = textCount_, view = viewCount_;
            const int msg = note_;
            if (msg != lastMsg) { lastMsg = msg; noteAt = t; lastBeat = 0.0; }
            else if (msg != nNone && t - noteAt > 2500.0) note_ = nNone;
            if (held != lastHeld || lastNote_ != lastSeenNote || learnAt_ != lastLearn || view != lastView || t - lastBeat >= 400.0)
            {
                lastBeat = t; lastHeld = held; lastSeenNote = lastNote_; lastLearn = learnAt_;
                bump(kInfo); bump(kHereText); bump(kLightInfo); bump(kNoteInfo); bump(kSongText); bump(kLayText); bump(kLayText2);
                if (previewing_) bump(kWhere);
            }
            if (text != lastText || view != lastView)
            {
                bump(kTrackText); bump(kLenText); bump(kSpeedText); bump(kSwingText);
                for (int i = 0; i < kTracks; ++i) if (const int l = lengthOf(i) * kSpeeds + speed_[i]; l != lens[i]) { lens[i] = l; bump(kLenOf1 + i); bump(kName1 + i); }
                if (const int g = group_ * 2 + keysOpen_; g != lastGroup) { lastGroup = g; bump(kBarInfo); for (int i = 0; i < kShownBars; ++i) bump(kBarText1 + i); }
                if (text != lastText)
                {
                    for (int i = 0; i < kTracks; ++i) { bump(kName1 + i); bump(kGrName1 + i); bump(kMxName1 + i); }
                    for (int i = 0; i < Browser::kRows; ++i) { bump(kRowText1 + i); showIfNew(kRowKind1 + i, (float)browser_.rowKind(i)); showIfNew(kCover1 + i, (float)browser_.rowCover(i)); }
                    showIfNew(kListKind, browser_.inExpansions() ? 0.0f : 1.0f);
                    bump(kWhere); bump(kPageText); bump(kMessage);
                    showIfNew(kCursor, (float)browser_.cursorRow());
                }
                lastText = text; lastView = view; lastBars = 0.0;
            }
            if (t - lastBars >= 100.0) { lastBars = t; showBars(); }
            if (t - lastLfos >= 100.0) { lastLfos = t; showLfos(); }
            if (t - lastSend >= 500.0)   // is a Steg Send effect listening?
            {
                lastSend = t;
                for (int k = 0; k < SendBus::kSends; ++k) { const uint32_t c = bus_.readerCount(k); sendSeen_[k] = c != sendCount[k]; sendCount[k] = c; }
                stegs_ = bus_.writers();
                bump(kSendInfo); bump(kMidiInfo); for (int k = 0; k <= SendBus::kSends; ++k) bump(kSendText1 + k);
            }

            // The MPC redraws for each report, so a big change goes out in portions, the two cursors first.
            int sent = 0;
            // The heart monitor on TRACKS beats with each hit of drum 1: 30 ms for each picture, the first one is the flat line.
            if (const uint32_t c = beats_; c != lastBeats) { lastBeats = c; beatAt = t; }
            const int picture = 1 + (int)((t - beatAt) / 30.0);
            const bool there = t - seenAt_ < 1200.0 && !songPage() && !layoutPage() && !recPage;
            if ((getBool(kLive) || autoRec_ != 0) && beat_.load()) hearBeat(nullptr, 0);   // LIVE and a recording on AUTO take over from a beat that is tried out
            showIfNew(kLiveCount, (float)liveShow_.load());
            { const int b = liveBeat_; showIfNew(kLiveLight, !getBool(kLive) ? 0.0f : b % 2 == 0 ? 2.0f : 1.0f); }   // LIVE blinks like SONG
            const bool mutes = padsMute();
            if (songPage() || mutes || padsAreDrums()) seeHits(t);
            if (songPage()) showHits(t);
            showIfNew(kSongLight, playPart_ < 0 ? 0.0f : songBeat_ == 0 ? 2.0f : 1.0f);   // SONG blinks at half the tempo: a beat bright, a beat dim
            showIfNew(kBeat, there && t - beatAt < 1000.0 && picture < kBeatFrames ? (float)picture : 0.0f);
            for (int p : {(int)kBeat, (int)kTrack, (int)kCursor, (int)kRecState, (int)kRecLeft, (int)kRecRight}) if (dirty_[p].exchange(false, std::memory_order_acq_rel)) { notifyHostParameterChanged(p); ++sent; }
            for (int b = 0; b < kAuBlocks; ++b) if (dirty_[kAuPlay1 + b].exchange(false, std::memory_order_acq_rel)) { notifyHostParameterChanged(kAuPlay1 + b); ++sent; }   // the line that runs over the curve doesn't wait for the rest of the page
            // The Q-Links don't wait behind the hundreds of little lights that another bar can change: the MPC counts on from what it was told
            // last. The middle is told as such, because a click can have come in between, and the knob would stay at its end.
            for (int i = 0; i < kSlots; ++i)
            {
                const bool middle = slotMiddle_[i].exchange(false, std::memory_order_acq_rel), changed = dirty_[slotAt(i)].exchange(false, std::memory_order_acq_rel);
                if (middle && host_ && effect_) { host_(effect_, audioMasterAutomate, slotAt(i), 0, nullptr, 0.5f); ++sent; }
                else if (changed) { notifyHostParameterChanged(slotAt(i)); ++sent; }
            }
            // Then what says which bar is there, so that it follows the knob at once. The lights for the steps of all drums come after that.
            auto first = [&](int from, int count) { for (int p = from; p < from + count && sent < 20; ++p) if (dirty_[p].exchange(false, std::memory_order_acq_rel)) { notifyHostParameterChanged(p); ++sent; } };
            first(kBar, 1); first(kBarState1, kShownBars); first(kBarOver1, kShownBars); first(kBarText1, kShownBars); first(kBarInfo, 1); first(kInfo, 1); first(kSlotText1, kSlots); first(kStep1, kSteps);
            sent = std::min(sent, 5);   // the rest of the page goes on too
            for (int i = 0; i < kNumParams && sent < 10 && !quit_; ++i)
            {
                const int p = (next + i) % kNumParams;
                if (dirty_[p].exchange(false, std::memory_order_acq_rel)) { notifyHostParameterChanged(p); if (++sent == 10) next = p + 1; }
            }
            uint32_t colours[kSteps];
            for (int s = 0; s < kSteps; ++s) colours[s] = colourOf(s, held);
            lights_.paint(colours, getInt(kLights), t - seenAt_ < 1200.0 || songPage() || layoutPage() || mutes, held != 0, t);
            for (int i = 0; i < 4; ++i)   // 10 ms, with a quick look at the pads in between
            {
                std::this_thread::sleep_for(std::chrono::microseconds(2500));
                const uint32_t e = padEvents_.load(std::memory_order_acquire);
                const double now = nowMs();
                if (e != lastPadEvent) { lastPadEvent = e; flashUntil = now + 150.0; }
                if (now >= flashUntil || (i & 1)) continue;
                for (int s = 0; s < kSteps; ++s) colours[s] = colourOf(s, held_);
                lights_.repaint(colours, flash_);
            }
        }
    }
    void showBars()   // the bars of the shown track, and which tracks have steps
    {
        const int t = track_, bars = barsOf(t), play = playBar_, first = group_ * kShownBars;
        for (int i = 0; i < kShownBars; ++i)
        {
            const int b = first + i;
            bool used = false;
            for (int s = 0; s < kSteps && !used; ++s) used = step(t, b, s).on != 0;
            const int state = b == bar_ ? 4 : b >= bars ? 0 : b + 1 == play ? 3 : used ? 2 : 1;
            if (getInt(kBarState1 + i) != state) show(kBarState1 + i, (float)state);
            showIfNew(kBarOver1 + i, (float)((looped(b) ? b < 99 ? 2 : 4 : 0) + (b == bar_ && b + 1 == play)));
            for (int k = 0; k < kTracks; ++k)   // the steps of all drums in this bar, up to the end of each drum
                for (int half = 0; half < 2; ++half)
                {
                    int dots = 0;
                    for (int s = half * 8; s < half * 8 + 8; ++s) if (b * kSteps + s < lengthOf(k) && step(k, b, s).on.load(std::memory_order_relaxed)) dots |= 128 >> (s & 7);
                    showIfNew(kBarDots1 + (i * kTracks + k) * 2 + half, (float)dots);
                }
        }
        showIfNew(kLoopOn, anyBarLoop() ? 1.0f : 0.0f);
        showIfNew(kMix, (float)mix_[t]);
        const int shown = shownGroup_;
        bool members[kGroups + 1] = {};
        for (int k = 0; k < kTracks; ++k)
        {
            const int c = choke_[k];
            showIfNew(kMixOf1 + k, (float)mix_[k]);
            showIfNew(kDrumState1 + k, c == 0 ? 0.0f : c == shown ? 2.0f : 1.0f);
            if (c != chokeSeen_[k]) { chokeSeen_[k] = c; bump(kDrumText1 + k); }
            members[c] = true;
        }
        for (int g = 1; g <= kGroups; ++g) showIfNew(kGroupKey1 + g - 1, g == shown ? 2.0f : members[g] ? 1.0f : 0.0f);
        uint32_t mask = 0;
        for (int k = 0; k < kTracks; ++k)
        {
            bool used = false;
            for (int i = 0, n = lengthOf(k); i < n && !used; ++i) used = step(k, 0, i).on.load(std::memory_order_relaxed) != 0;
            if (used) mask |= 1u << k;
            used = used && getInt(kMixOf1 + k) == 0;   // the same light is red or yellow for a muted or soloed drum
            if (getBool(kUsed1 + k) != used) show(kUsed1 + k, used ? 1.0f : 0.0f);
        }
        usedMask_ = mask;
    }
    // A dark pad inside the length of an earlier step glows faintly in that step's colour.
    uint32_t covered(int s)
    {
        const int t = track_, at = bar_ * kSteps + s;
        for (int d = 1; d < kSteps && d <= at; ++d)
        {
            const Step& st = step(t, (at - d) / kSteps, (at - d) % kSteps);
            if (!st.on) continue;
            const bool own = st.locks & (1u << lLength);
            const int choice = (int)std::lround(param(kLength).toPlain(own ? unpack(st.v[lLength]) : base_[t][lLength].load()));
            if (lengthInSteps(choice) <= d) return 0;
            return st.locks ? PadLights::rgb(4, 0, 9) : PadLights::rgb(8, 4, 0);
        }
        return 0;
    }
    uint32_t colourOf(int s, uint32_t held)
    {
        if (songPage()) return 0;   // nothing of TRACKS is seen on SONG
        if (padsMute())
        {
            if (mix_[s] == mMute) return PadLights::rgb(90, 0, 0);                     // muted: red, as its key
            if (mix_[s] != mSolo && !heard(s)) return PadLights::rgb(6, 6, 6);         // silent, because others are solo
            if (nowMs() - litAt_[s] < 110.0) return PadLights::rgb(110, 110, 110);     // it plays: white
            return mix_[s] == mSolo ? PadLights::rgb(80, 60, 0) : seen_[s].load() || (usedMask_ >> s & 1) ? PadLights::rgb(0, 60, 20) : PadLights::rgb(0, 6, 2);
        }
        if (padsAreDrums())
        {
            if (nowMs() - litAt_[s] < 110.0) return PadLights::rgb(110, 110, 110);     // it plays: white
            return s == track_ ? PadLights::rgb(0, 90, 30) : seen_[s].load() || (usedMask_ >> s & 1) ? PadLights::rgb(44, 22, 0) : PadLights::rgb(5, 3, 0);   // the chosen one: green
        }
        const bool here = getInt(kPlayhead) == s + 1;
        const Step& st = cur(s);
        const int at = bar_ * kSteps + s, len = lengthOf(track_);
        if (getBool(kLenMode)) return at + 1 == len ? PadLights::rgb(110, 110, 110) : at < len ? PadLights::rgb(0, 20, 60) : PadLights::rgb(24, 0, 0);   // choosing the last step
        if (held & (1u << s)) return PadLights::rgb(0, 110, 20);                       // held: green
        if (locked(at)) return PadLights::rgb(24, 0, 0);                               // behind the last step: dark red, no function
        if (at >= len) return st.on ? PadLights::rgb(6, 3, 0) : 0;                     // a bar behind the end: a step here adds the bar
        if (!st.on && here) return PadLights::rgb(12, 12, 12);                         // the running light
        if (!st.on) return covered(s);
        if (here) return PadLights::rgb(110, 110, 110);                                // playing now: white
        const int b = 25 + st.vel * 85 / 127;                                          // brighter = harder hit
        return st.locks ? PadLights::rgb(b * 9 / 20, 0, b) : PadLights::rgb(b, b / 2, 0);   // violet = has a lock, amber = plain
    }

    // ------------------------------------------------------------------------------------------------ data
    static constexpr int kChunk = 64;
    static constexpr uint32_t kBin = 64;
    enum { nNone, nCopied, nPasted, nCleared, nNothing, nDoubled, nFull, nLength, nLocked, nAllCleared, nStepCopied, nStepPasted, nNoStep, nUnlocked, nStepCleared, nBarUnlocked, nNoSource, nMade, nNoSteps, nAllUsed, nOpened, nBeat, nFresh, nUndone, nRedone, nNoUndo, nNoRedo, nTrackCleared, nLooped };

    double sr_ = 44100.0;
    long long clock_ = 0, pressedAt_[kSteps] = {};
    long long run_ = -1, first_ = 0, lastK_ = 0, stepAt_ = 0;   // the running step; where Play started; the MPC's own step
    double expected_ = -1.0, stepFrames_ = 5512.5;
    bool jumped_ = false;
    uint32_t rng_ = 0x5EED1234u;

    std::unique_ptr<Step[]> steps_;                     // [track][bar][step]
    Step clip_[kTracks][kSteps];                        // the copied bar
    std::atomic<int> clipBar_{0}, note_{nNone};
    Step stepClip_[kSteps];                             // copied single steps, and how far each is from the first
    int stepAway_[kSteps] = {};
    std::atomic<int> stepClips_{0};
    uint32_t clipHas_ = 0;                              // the drums that had this bar
    int clipTrack_ = -1;                                // the copied track, -1 = all
    std::atomic<int> common_{kSteps}, len_[kTracks], speed_[kTracks], swing_[kTracks];    // pattern lengths in steps: for all, and each track's own (0 = the one for all)
    int lenShown_ = kSteps;
    bool wasOwn_ = true;
    std::atomic<float> base_[kTracks][kLocks];
    std::atomic<int> baseVel_[kTracks], noteMap_[kSteps];
    std::atomic<int> track_{0}, bar_{0}, group_{0}, playBar_{0};
    bool wasOn_[kSteps] = {};
    Wait waits_[kTracks * 2];                           // two for each drum
    int tick_ = 0;                                      // the last tick of the running step
    long long earlyAt_[kTracks] = {};                   // which step of a drum had its turn early; reset() sets it to none
    // The Q-Links: which parameter each slot turns (see target()), what the plugin knows of the slot, and the page LAYOUT.
    std::atomic<int> slot_[kSlots] = {}, place_{0}, layNote_{0};
    float slotSeen_[kSlots] = {}, slotHost_[kSlots] = {}, slotWrote_[kSlots] = {}, slotMoved_[kSlots] = {};
    long long slotAt_[kSlots] = {};
    static constexpr int kTold = 4;
    long long slotRest_[kSlots] = {};
    float slotTold_[kSlots][kTold] = {};   // where the plugin put the Bar's knob and the MPC has not yet counted from, -1 = none
    std::atomic<bool> slotMiddle_[kSlots] = {};   // to the MPC: this knob goes back to the middle
    int wasLayer_ = 0, newLayout_[kSlots] = {};
    std::atomic<bool> layoutIn_{false};
    std::atomic<uint32_t> layCount_{0};
    std::atomic<double> laySeenAt_[2] = {{-1e9}, {-1e9}};
    bool layOpen_ = false;           // worker, with the next two
    int layWho_ = -1;                                  // the page under LAYOUT: 0 = Q-Links 1 to 16, 1 = 17 to 32
    double layOpenAt_ = -1e9, layLast_ = -1e9; int layAsks_ = 0;
    double layNoteAt_ = 0.0;                            // worker only, down to textSeen_
    uint32_t laySeen_ = ~0u;
    int layNoteSeen_ = -1, nameSeen_[kSlots] = {};
    float textSeen_[kSlots] = {};
    int named_[kSlots];                                 // the parameters that gave the slots their names in the list
    std::atomic<int> told_[kSlots];                     // the parameters whose names the MPC has read last
    int asked_[kSlots], lately_[kSlots] = {};           // worker only, as the next
    double changedAt_ = 0.0;
    float targetWas_[kTargets] = {};                    // audio thread: after the last block
    // Patterns and the song. The worker makes and deletes patterns; the audio thread owns the song and what is chosen.
    std::atomic<Pattern*> pat_[kPatterns] = {};
    std::atomic<int> patBars_[kPatterns] = {}, patSpeed_[kPatterns] = {};          // 0 = no pattern here
    std::vector<std::pair<Pattern*, uint32_t>> oldPatterns_;   // replaced ones, with the block in which that happened
    std::mutex songM_;                                  // worker and project saving, never the audio thread
    std::atomic<uint64_t> part_[kParts] = {};
    std::atomic<uint32_t> blocks_{0}, songCount_{0};
    std::atomic<int> partCount_{0}, patSel_{-1}, partSel_{-1}, patTop_{0}, partTop_{0}, playPart_{-1}, playPartBar_{0}, songBeat_{0};
    std::atomic<int> created_{0}, dropped_{0}, toEdit_{0};     // from the worker to the audio thread: pattern number + 1
    std::atomic<double> songSeenAt_{-1e9}, songOpenAt_{-1e9}, songTapAt_{-1e9}, otherTapAt_{-1e9};
    double songAskedAt_ = 0.0;
    int barsShown_ = 1, partSwingShown_ = kNoSwing - 1, speedShown_ = kNormal, swingShown_ = kNoSwing;
    long long songRun_ = -1, songStep_ = 0;             // the last step of the song: its number since Play, its part, its place in it
    int songAt_ = 0;
    bool wasSong_ = false;
    std::atomic<bool> copyReady_{false};                // STEP COPY: the step to copy was chosen
    bool wasStepCopy_ = false;
    // LIVE
    static constexpr int kLiveEvents = 64, kSkips = 64, kClicks = 8;
    struct LiveEvent { int at, note, vel; } live_ev_[kLiveEvents] = {};   // vel 0: let go
    struct Skip { int track = -1; long long due = 0; } skip_[kSkips];
    struct Click { int at; bool first; } click_[kClicks] = {};
    int liveEvents_ = 0, skips_ = 0, clicks_ = 0, liveTrack_ = 0;
    long long stopAt_ = -1;
    double liveWait_ = 0.0;                             // COUNT-IN: beats to go, more than 0 until LIVE begins
    std::atomic<int> liveShow_{0};                      // the beat that the key LIVE shows while it counts
    bool live_ = false, liveFollows_ = false, wasMpc_ = false, liveEach_ = false, mixPads_ = false;
    Hand hand_[kTracks];
    double clickPhase_ = 0.0, clickStep_ = 0.0;
    float clickEnv_ = 0.0f;
    std::atomic<int> liveBeat_{0};
    std::atomic<double> takeUntil_{-1e9};
    float shown_[kLocks + 1] = {};                      // the knob values the plugin knows about
    std::atomic<uint32_t> held_{0}, viewCount_{0}, textCount_{0}, audition_{0};
    uint32_t edited_ = 0, fresh_ = 0;
    std::atomic<int> focus_{0}, lastNote_{-1}, lastChannel_{0}, lastPad_{-1}, learnAt_{0};
    int learnNotes_[kSteps] = {};

    std::atomic<int> mix_[kTracks], choke_[kTracks], shownGroup_{1};   // mute or solo, and the mute group (0 = none) of each drum
    int chokeSeen_[kTracks] = {};
#ifdef STEG_TEST
    double pushMs_ = 0;                                  // most tests tap faster than that
#else
    static constexpr double pushMs_ = 220;
#endif
    Loop loop_[kSpeeds][2];                             // for each speed: the loop of bars, and the one before it
    std::atomic<uint64_t> loopMask_[2] = {};            // the chosen bars
    int barTap_ = -1; long long barTapAt_ = -1000000;
    std::atomic<bool> pushed_[kNumParams] = {};         // see tapped()
    std::atomic<double> pushedAt_[kNumParams] = {};
    bool mixPressed_ = false, grPressed_ = false;       // see readMix(); the second one is the worker's
    MidiOut midi_;
    std::atomic<int> midiMode_{0};
    int frame_ = 0;                      // frame_: where in the block the next hit starts
    int64_t blockAt_ = 0;
    Note notes_[kTracks];
    Sent sent_[16][128];
    std::atomic<double> backAt_{-1e9};

    Voice voices_[kTracks * 2 + 2];                    // two for each drum, the last two for the drum that is chosen while Steg plays
    long long cueLeft_ = 0, padHitAt_ = -1000000;
    int padHit_ = -1, padDrum_ = 0;
    float duck_ = 1.0f;
    int lane_[kTracks + 1] = {};
    float smooth_[kTracks] = {}, open_ = 1.0f, vol_ = 0.0f;
    Roll rolls_[kTracks];
    SendBus bus_;
    std::atomic<bool> sendSeen_[SendBus::kSends] = {};
    std::atomic<int> stegs_{0};                         // how many run and write to the sends
    Copy copy_[kCopies];                               // audio thread: the stretched copies
    Sound* old_[kOld] = {};
    Order made_{};
    std::atomic<Order*> order_{nullptr}, orderDone_{nullptr};
    std::atomic<const Sound*> seen_[kTracks] = {}, inUse_[kTracks] = {};
    std::atomic<float> bpm_{120.0f};
    static constexpr size_t kCopyBytes = 160u << 20;
    std::thread stretcher_;
    CountIn countIn_;
    bool wasPlaying_ = false;
    int autoBars_ = 1;
    Sound* sound_[kTracks] = {};
    std::atomic<Sound*> pending_[kTracks] = {};
    Sound* trial_[kTracks] = {};                        // sounds that are only being tried out
    std::atomic<Sound*> pendingTrial_[kTracks] = {}, pendingPreview_{nullptr};
    Sound* preview_ = nullptr;
    double previewPos_ = 0.0;
    std::atomic<bool> dropTrial_{false}, previewing_{false}, running_{false};
    bool wantPreview_ = false;                          // loader thread only
    std::atomic<int> wheel_{0};
    long long askedAt_ = 0;                             // when CLEAR ALL asked
    long long lenTurnedAt_ = 0; int lenFast_ = 0, lenWay_ = 0;
    std::atomic<bool> keysOpen_{false}; std::atomic<int> typed_{0}; long long keyAt_ = 0;
    Encoder fileEncoder_, trackEncoder_, lenEncoder_, patEncoder_, partEncoder_, modEncoder_;
    // The LFOs and what they move
    std::atomic<uint32_t> lfo_[kLfos] = {}, mod_[kMods] = {};
    std::atomic<int> modCount_{0}, lfoSel_{0}, modSel_{-1}, modTop_{0};
    int lfoKnob_[4] = {0, 7, 0, 0}, modKnob_[5] = {1, 0, 0, 0, 0};
    double time_ = 0.0, hitAt_[kTracks] = {};           // the start of this block in steps, and of each drum's last hit
    uint32_t hitNo_[kTracks] = {}, plays_ = 0;
    // LFOs that another LFO moves, see runLfos: what each was last, what comes in, and how far ahead it is; one set, or one for each drum
    float lfoWas_[kTracks][kLfos] = {};
    double lfoDrift_[kTracks][kLfos] = {}, lfoBar_ = -1.0;
    Inputs lfoIn_[kTracks] = {};
    uint32_t lfoMoved_ = 0, lfoPlay_ = 0, lfoHit_[kTracks] = {};
    bool lfoEach_ = false;
    std::mutex lfoM_;
    // AUTO: the curves of TRACKS [0] and of the song [1], and what they say for the piece of sound that is rendered now
    automation::Lane lane_a_[2][automation::kLanes];
    std::atomic<int> autoLanes_[2] = {}, autoSel_[2] = {{-1}, {-1}}, autoTop_[2] = {}, autoScope_{0}, autoBar_{0}, autoRec_{0}, autoShow_{0}, autoNote_{0}, autoKind_{0}, autoLfo_{0};
    std::atomic<uint32_t> autoCount_{0}, usedMask_{0};
    std::atomic<float> autoAt_{-1.0f}, autoVal_{0.0f};
    std::atomic<double> autoNoteAt_{0.0}, autoSeenAt_{-1e9}, autoAddAt_{-1e9};
    std::atomic<bool> autoTouched_{false}, autoFresh_{false};
    bool autoAny_ = false, autoMpc_ = false, autoClipped_ = false, autoLearning_ = false;   // audio thread, down to autoClip_
    uint32_t autoOn_[kTracks] = {}, autoG_ = 0, autoSeen_ = ~0u;
    uint64_t autoL_ = 0;
    float autoN_[kTracks][automation::kOwn] = {}, autoGN_[automation::kGlobals] = {}, autoLN_[kLfos][5] = {}, autoKnob_[kSteps] = {}, autoDraw_[kSteps] = {}, autoWas_[automation::kEnd] = {}, autoBaseWas_ = 0.0f;
    double autoClock_ = 0.0, autoFrom_ = 0.0, autoLast_ = 0.0;
    long long autoStop_ = -1, autoMoved_ = 0, autoFollowed_[2] = {};
    int autoIdx_ = -1, autoFirst_ = -1, autoLearnTrack_ = 0, autoLearnMod_ = -1, autoLearnMods_ = 0, autoLearnLfo_ = 0, autoLearnDepth_ = 0, autoLearnOffset_ = 0;
    std::atomic<uint32_t> autoMany_{kOneTrack};
    int autoLocks_[kAuBits] = {}, autoMarked_[6] = {-1, -1, -1, -1, -1, -1};   // worker
    double autoMarkedAt_ = -1e9, autoMarkEvery_ = 200.0;
    int autoTap_[10] = {-1};                            // worker: what was shown the last time
    uint16_t autoClip_[kSteps * automation::kDots] = {};
    Encoder autoEncoder_;
    int8_t autoIndex_[kNumParams];
    double autoShown_ = -1e9;                           // worker
    std::string autoSays_[kNumParams - kAuKnob1];       // with btM_
    std::vector<uint8_t> autoBlob_;                     // with stateM_: the curves as they are saved
    uint32_t autoBlobAt_ = 0;
    std::string lfoSays_[kModState1 - kLfoText1];
    std::atomic<uint32_t> flash_{0}, padEvents_{0};     // the pads the MPC has just lit, and a count of pad hits
    std::atomic<double> browseSeenAt_{-1e9};
    Sound* bin_[kBin] = {};
    std::atomic<uint32_t> binW_{0}, binR_{0};

    std::mutex stateM_, sourceM_, jobM_, messageM_;
    std::unique_ptr<State> state_;
    std::vector<uint8_t> lastBlob_;
    std::atomic<bool> statePending_{false}, wantFresh_{false};
    std::mutex loadM_;                                  // one state after the other: the MPC's or that of RESET
    std::vector<uint8_t> asNew_;                        // what a new Steg saves
    Source sourcesIn_[kTracks], source_[kTracks];       // sourcesIn_: UI thread only
    bool missing_[kTracks] = {};
    std::deque<Job> jobs_;
    std::string message_;
    Browser browser_;

    // BEATS and GROOVE. The worker owns the lists; the texts of the rows are behind btM_.
    Feel feel_;                                         // audio thread: the groove of the page, and the one that plays now
    const Feel* playing_ = &feel_;
    std::atomic<Pattern*> beat_{nullptr}, beatIn_{nullptr};   // the beat that is tried out, and the one on its way onto TRACKS
    Pattern* beatGiven_ = nullptr;                      // worker: what is in beatIn_
    std::atomic<float> beatBpm_{120.0f};
    std::atomic<uint32_t> beatStart_{0};
    uint32_t beatSeen_ = 0;                             // audio thread, down to beatPpq_
    bool wasAlone_ = false;
    double beatPpq_ = 0.0;
    Encoder btEncoder_[4];
    std::atomic<int> btMoves_[4] = {};
    std::atomic<double> btSeenAt_{-1e9}, grSeenAt_{-1e9};
    std::mutex btM_;
    std::string rowSays_[kBtStylePrev - kBtStyleText1], btSays_, btMissing_, btLoaded_, grSays_, hereGroove_ = "NO GROOVE", fileNaming_;
    std::vector<BeatStyle> btStyles_;                   // worker only, to the end
    int btStyle_ = 1, btSel_ = -1, btStyleTop_ = 0, btTop_ = 0;
    std::string btMsg_, grMsg_;
    double btAskedAt_ = 0.0, grAskedAt_ = 0.0, btSaidAt_ = -1e9, grSaidAt_ = -1e9;
    bool btOpen_ = false, grOpen_ = false;
    std::vector<GrooveRow> grooves_;
    double hereAt_ = -1e9;
    std::vector<std::string> grStyles_;              // NO GROOVE, MY GROOVES, then the styles of Steg
    int grStyle_ = 0, grStyleTop_ = 0;               // the style whose grooves are in the list; grTop_ counts in that list
    int grSel_ = -1, grTop_ = 0, grStep_ = -1, grWas_[kSteps * 2] = {};
    int grTurn_ = -1;                                  // worker: what the Q-Links of GROOVE turned, and where they stood
    float grKnob_[kSteps] = {};
    std::atomic<bool> grLoaded_{true};

    std::atomic<bool> dirty_[kNumParams] = {};
    std::atomic<uint32_t> litHits_[kTracks] = {};       // hits of each drum, for the lights on SONG
    uint32_t litSeen_[kTracks] = {};                    // worker
    double litAt_[kTracks] = {}; bool litDense_[kTracks] = {};
    std::atomic<uint32_t> beats_{0};                    // hits of drum 1
    std::atomic<double> seenAt_{-1e9};
    std::atomic<bool> quit_{false};
    PadLights lights_;
    // The page RECORD: what the audio thread does with the input, the recording itself, and the sound from before
    enum { rReady, rWaits, rRuns, rEnds, rSaving };
    static constexpr int kRecBlock = 4096, kRecBefore = 256;
    static constexpr float kFullLevel = 0.966f;         // -0.3 dB: NORMALIZE, AUTO LEVEL and the limiter
    static constexpr float kRecFrom = 0.02f;            // BY SOUND begins at -34 dB
    struct Undo { int track = -1; Source other; std::string here; Trim trim; bool back = false, edit = false; };
    bool autoLevel_ = false;                            // worker
    RecIn recIn_;
    std::atomic<Take*> take_{nullptr};
    std::atomic<int> recState_{rReady}, recTrack_{0};
    std::atomic<uint32_t> recLen_{0};
    std::atomic<bool> recPage_{false}, recMonitor_{false}, recHears_{false}, recPlays_{false};
    std::atomic<float> recLevel_[2] = {}, recPlace_{0.0f}, look_[kColumns] = {}, lookSeconds_{0.0f};
    std::atomic<uint64_t> trim_{0};
    std::atomic<float> trimFade_[2] = {}, fade_[2][kTracks] = {};
    float fadeShown_[2] = {};
    std::atomic<double> recSeenAt_{-1e9}, recSaidAt_{-1e9};
    long long recBarAt_ = -1;                           // audio thread, down to recFall_
    int recIdle_ = 1 << 20, recPastAt_ = 0;
    float recNow_[2][kRecBlock] = {}, recPast_[2][kRecBefore] = {}, recTop_[2] = {}, recFall_ = 0.9999f, recGain_ = 1.0f;
    uint32_t lookId_ = 0;                               // loader only
    std::string recSays_;
    std::atomic<uint64_t> patName_[kPatterns][kNameWords] = {};
    std::atomic<double> infoSeenAt_{-1e9}, hereSeenAt_{-1e9}, nameSeenAt_[4] = {{-1e9}, {-1e9}, {-1e9}, {-1e9}};   // the names of patterns, beats, grooves and sounds
    bool nameOpen_ = false;                                         // worker, with the next two
    bool trOpen_ = false, trStray_[10] = {}; double trOpenAt_ = -1e9;   // worker: the keyboard over TRACKS
    int listTap_ = -1; long long listTapAt_ = -1000000;              // audio thread: the last tap in the list on TRACKS
    int nameWho_ = 0;                                               // whose keyboard is open, in the same order
    double nameOpenAt_ = -1e9, nameLast_ = -1e9; int nameAsks_ = 0;
    std::atomic<int> nameOf_{-1};                                   // worker: the drum that gets a name, or kPatternNames + the pattern
    std::string nameOld_;
    std::atomic<bool> nameFresh_{true};                 // nothing typed yet
    static constexpr size_t kPast = 64;
    Past now_, seenPast_;                               // worker only, as the next
    std::deque<Past> undoes_, redoes_;
    double pastAt_ = 0.0, movingSince_ = 0.0;
    bool moving_ = false, settle_ = false;
    std::atomic<bool> forget_{false};                   // another project: nothing to undo
    float punchWas_[kTracks] = {};
    std::atomic<float> mxSend_[kTracks] = {};
    float mxVol_[kTracks] = {}, coBlend_ = 0.0f;   // audio thread, as the next
    bool mxOwn_[kTracks] = {};
    std::unique_ptr<mixer::Punch[]> punch_{new mixer::Punch[2]}; mixer::Punch::Set puSet_; mixer::Compressor comp_; mixer::Compressor::Set coSet_; mixer::Limiter limit_;
    int puLeft_[2] = {};
    std::atomic<float> mxPeak_[kTracks] = {}, coCut_{0.0f}, liCut_{0.0f};
    std::atomic<double> mxSeenAt_{-1e9};
    Page livePage_, mixPage_;
    float mxShown_[kTracks] = {};                       // worker
    Undo undo_;                                         // with sourceM_
    std::thread worker_, loader_;
};

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)   // as MPC_PLUGIN_ENTRY(Steg)
{
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    AEffect* const e = mpc::detail::createEffect(new Steg(), host);
    if (e) e->dispatcher = &Steg::dispatch;
    return e;
}
