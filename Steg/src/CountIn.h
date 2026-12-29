// CountIn.h - keeps what plays by itself silent during the MPC's count-in.
//
// The MPC does not tell a plugin that it is counting in. Measured on an MPC Live II (saustin2010/mpc-vst-plugins,
// docs/NOTES.md, October 2026), a count-in looks like playing:
//  - Recording: "playing" and "recording" are on, the position runs on from some old place (1.43 to 5.42) while the start of
//    the bar (barStartPos) stands still, then the position jumps to where the recording begins.
//  - Play without recording: "playing" is on, the position runs on from an old place, may jump once part-way, and jumps
//    again at the real start.
// An MPC XL with 3.11 reports the same when recording (134 BPM): 12.20 onwards, then 0.00 after 1.788 s, one bar.
// Both last whole bars, counted from the first block that says "playing". While stopped, barStartPos is the bar the song
// will start in. A plain start inside that bar looks the same as a count-in, so the user says what the MPC is set to.
#pragma once
#include <algorithm>
#include <cmath>

class CountIn
{
public:
    struct In
    {
        bool playing, recording;
        double ppq, barStart, bar;                    // quarter notes
        double beats;                                 // length of this block
        int bars;                                     // what the MPC is set to: 0 off, 1 or 2
        bool onPlay;                                  // it also counts in without recording
    };

    // Once per block. True while the band has to wait.
    bool waits(const In& t)
    {
        const bool fresh = t.playing && !playing_ && stopped_;   // not when the plugin is put into a running song
        playing_ = t.playing;
        if (!t.playing) { stopped_ = true; waiting_ = false; parked_ = t.barStart; return false; }
        if (fresh)
        {
            waiting_ = t.bars > 0 && (t.recording || t.onPlay);
            gone_ = 0.0;
            last_ = from_ = t.ppq;
            moved_ = stray_ = false;
            wasBefore_ = t.ppq < -1.0e-6;
        }
        else if (waiting_ && over(t)) waiting_ = false;
        if (waiting_) { last_ = t.ppq + t.beats; gone_ += t.beats; }
        if (t.ppq < -1.0e-6) return true;             // before the song: nothing to play, whatever the setting
        return waiting_;
    }
    bool waiting() const { return waiting_; }

private:
    bool over(const In& t)
    {
        const double full = t.bars * t.bar;
        if (wasBefore_ && t.ppq >= -1.0e-6) return true;
        // a position that stands still is still counting; it is over when it moves
        if (!moved_)
        {
            if (std::fabs(t.ppq - from_) < 1.0e-9) return false;
            moved_ = true;
            if (gone_ > 0.5) return true;
        }
        // the jump to the real start comes at the end of a bar; an earlier one is part of the count-in
        const double nth = std::max(1.0, std::round(gone_ / t.bar));
        if (std::fabs(t.ppq - last_) > 0.25 && gone_ > nth * t.bar - 0.3) return true;
        if (gone_ < full - 0.5 * t.beats) return false;
        // no jump: the old place ran straight into the start
        if (std::fabs(gone_ - nth * t.bar) < 0.1 && t.ppq >= parked_ - 1.0e-3 && t.ppq < parked_ + 0.25) return true;
        // no jump, and the bar moves along: a recording without a count-in. Come in with this bar.
        if (t.recording && t.barStart > parked_ + 0.5 && t.ppq >= t.barStart - 1.0e-3 && t.ppq < t.barStart + 0.1) return true;
        if (gone_ < full + 0.1) return false;
        // Time is up. Is the MPC still counting (the user set too few bars)? Then the
        // position is not in the bar the MPC names.
        stray_ |= t.recording && (t.ppq > t.barStart + t.bar + 0.05 || t.ppq < t.barStart - 0.05);
        return !stray_ || gone_ > std::max(2.0 * t.bar, full) + 0.1;
    }

    bool playing_ = false, stopped_ = false, waiting_ = false, wasBefore_ = false, moved_ = false, stray_ = false;
    double gone_ = 0.0, last_ = 0.0, from_ = 0.0, parked_ = 0.0;
};
