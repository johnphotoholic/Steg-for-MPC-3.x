# Steg

**The Elektron-style sequencing workflow, now on your MPC.** Steg is a full step sequencer with 16 sample tracks, parameter locks, and pattern and song mode. Your 16 pads are the steps. By yourmind music.

[![Watch the Steg tutorial on YouTube](docs/screenshots/tutorial.jpg)](https://youtu.be/hdB9zkR_fhs)

**▶ [Watch the tutorial on YouTube](https://youtu.be/hdB9zkR_fhs)**

![Steg's first page: 16 drums, the bars of the pattern and the heart monitor](docs/screenshots/tracks.png)

## What it does

- **Parameter locks**: hold a step and turn a Q-Link, and only this step changes. Tune, filter, sends, sample start, ratchets, volume and more: 26 parameters can be locked, on every step
- **Real pads as steps**, with velocity: hit a pad to set a step
- **Up to 128 bars** in one pattern
- **Pattern and song mode**: 32 patterns, songs of 64 parts, with names, loops, and mute, solo and swing for each part
- **Each drum on its own**: length, speed, swing, mute, solo and mute group
- **Trig conditions, probability, ratchets and micro timing** for each step
- **8 LFOs** with up to 32 connections, in time with the MPC
- **Your kits and samples**: listen to a drum kit inside your running beat before you load it
- **Record straight onto a drum**: from the MPC's inputs or from another track, with undo
- **Stretch**: a loop of any tempo fits, for a whole drum or a single step, without changing its pitch
- **MIDI out**, so that the steps play other tracks or your gear
- **Steg Send**, a small effect that brings Steg's three sends to the MPC's reverbs and delays, and the MPC's inputs to Steg

There are other step sequencers for the MPC. As far as we know, Steg is the first plugin that brings this whole workflow together in one place: steps on the pads, your own samples, parameter locks, conditions, patterns and songs. In some points it goes further than the machines that inspired it. A pattern can have 128 bars, for example.

Steg is for standalone MPCs with MPC OS 3.10.1 or later. It was made and tested on an MPC XL with MPC OS 3.11. Other models have not been tried yet.

## The name

"Steg" is Swedish for "step". The name is a play on words and a tribute to Elektron, the Swedish company whose sequencers have given so much to electronic music. Thank you!

Steg is a free project by a music hobbyist, made for fun and not for profit. It is not affiliated with, endorsed by or supported by Elektron. Elektron is a name of Elektron Music Machines, used here only to describe the way of working.

**Contents:** [Install](#install) · [The first beat](#the-first-beat) · [Sends](#sends) · [Record](#record) · [MIDI out](#midi-out) · [The pages](#the-pages) · [If something does not work](#if-something-does-not-work) · [Manual](docs/MANUAL.md)

## Install

1. On the MPC, open **Preferences > Enhancements (Beta)**. Switch on **Enable Enhancements** and **External Plugin Support**.
2. Download `Steg-and-Steg-Send-1.1.0.zip` from the [releases](../../releases) and unpack it.
3. Copy both folders, `yourmind music - VST - Steg` and `yourmind music - VST - Steg Send`, into a folder named `VST2 Plugins` at the top of your MPC's drive, a USB drive or an SD card. Make `VST2 Plugins` if it is not there. Copy the whole folders, not only what is inside them.
4. Restart the MPC and put Steg on a new plugin track. It is in the browser under **External Plugins**.
5. **Important:** open the settings of the Steg track and set **MIDI Input Port** to the pads. As long as it stands on All Ports, a connected keyboard can set steps too, because to Steg its notes look like pads.

**To update:** replace both folders with the new ones and restart the MPC.

External plugins run inside the MPC's software. Save your project before you try a new one.

## The first beat

1. Page **SOUNDS**: open the folder of an expansion, tap a kit to listen to it, then tap **LOAD**.
2. Page **TRACKS**: choose a drum in the list with the main encoder and set its steps with the pads. Press Play.
3. Hold a lit pad and turn a Q-Link: only this step changes.
4. Tap **CREATE PATTERN** to keep the beat, and build a song from your patterns on the page **SONG**.

A new Steg is empty: no sounds, no steps. Everything you set is saved with the project.

## Sends

The MPC plays only the first stereo output of a plugin. The sends reach the MPC's effects through Steg Send:

1. In the mixer, open Return 1 and put **Steg Send** in an insert slot before the reverb. Set it to Send 1.
2. On Steg's SETUP page, Sends should show `1: OK`. Turn up Send 1 of a drum: you hear it through the reverb.
3. For Send 2 and Send 3, put more Steg Sends on the other returns.

![Steg Send](docs/screenshots/send.png)

## Record

![The RECORD page](docs/screenshots/record.png)

1. Make an audio track, choose its input, and set its **Monitor** to **In**.
2. Put **Steg Send** on this track and set its Mode to **RECORD**.
3. In Steg, press the SOUNDS button below the screen again until RECORD shows. Choose a drum and tap **REC**.

You only hear the input while MONITOR is on. Everything else is in the [manual](docs/MANUAL.md#record-a-sample-onto-a-drum-record-page).

## MIDI out

Steg can play other tracks of the MPC, or gear, with its steps: every drum on a channel of its own, or all 16 drums on channel 10 for the pads of another drum track. The [manual](docs/MANUAL.md#midi-out-play-other-tracks-with-the-steps) shows how to connect it.

## The pages

- **TRACKS**: the 16 drums, bars, length, speed, swing, copy and paste, mute and solo.
- **SONG**: your patterns on the left, the song on the right. The arrows on a part repeat it.
- **Q-LINKS**: two layers of 16 knobs. LAYOUT lets you choose what each one turns.
- **SOUNDS**: kits and samples from your drives. Press the SOUNDS button again for **RECORD**, **M GROUPS** and **NAME**.
- **LFO**: 8 LFOs, and the list of what they move.
- **SETUP**: MIDI out, count-in, pad sound, pad lights and the volume.

| SONG | Q-LINKS |
| --- | --- |
| ![The SONG page](docs/screenshots/song.png) | ![The Q-LINKS page](docs/screenshots/q-links.png) |

| SOUNDS | M GROUPS |
| --- | --- |
| ![The SOUNDS page](docs/screenshots/sounds.png) | ![The M GROUPS page](docs/screenshots/mute-groups.png) |

| NAME | RENAME a pattern |
| --- | --- |
| ![The NAME page](docs/screenshots/name.png) | ![Renaming a pattern](docs/screenshots/rename.png) |

| LFO | SETUP |
| --- | --- |
| ![The LFO page](docs/screenshots/lfo.png) | ![The SETUP page](docs/screenshots/setup.png) |

Every control is explained in the [manual](docs/MANUAL.md).

## If something does not work

| Problem | Check |
| --- | --- |
| Steg is not in the browser | The folders' place and both switches from [Install](#install), then restart the MPC |
| A keyboard sets steps | MIDI Input Port of the Steg track: choose the pads, not All Ports |
| The main encoder does not move through the drums | Tap anywhere on the TRACKS page once |
| A kit does not load | Copy-protected kits and instruments (keygroups) can't be loaded |
| The sends are silent | Steg Send sits in front of the reverb on the return, and SETUP shows `1: OK` |
| Another track plays the wrong drums on channel 10 | SETUP > CLASSIC PADS: off for Akai's factory kits, on for many older kits |
| The pad lights look wrong | SETUP > Pad Lights: MPCe, Standard or Off. Only the MPC XL has been tried |
| Steps are recorded into the MPC's sequence | Don't record on the Steg track while you set steps |

If it is something else, open an [issue](../../issues) with your MPC model, the MPC OS version and what you did.

## Building

You need Akai's [MPC Plugin SDK 1.2](https://github.com/inmusic-software/mpc-plugin-builder-sdk), Python with Pillow and a C++17 compiler.

```
bash build.sh <folder of the SDK>
bash tests/run.sh <folder of the SDK>
```

The first line builds both plugins and puts the zips in `dist/`. The second tests them on your computer.

Three things are not part of Akai's SDK, and a firmware update could break them: the pad lights (`Steg/src/PadLights.h`), the sends (`Steg/src/SendBus.h`) and MIDI out (`Steg/src/MidiOut.h`).

## Licence

MIT, see [LICENSE](LICENSE). The licences of the work of others in it are in [NOTICE.txt](NOTICE.txt).

Steg is free, and a hobby project without any profit. It is not made, tested or supported by Akai, inMusic or Elektron. All names of companies and products belong to their owners.

---

*P.S. Please do not peel the protective film off the display.* 😉
