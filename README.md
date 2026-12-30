# Steg

**The Elektron-style sequencing workflow, now on your MPC.** Steg is a full step sequencer with 16 sample tracks, parameter locks, automation, pattern and song mode, 150 ready-made beats and 73 grooves. Your 16 pads are the steps. By yourmind music.

[![Watch the Steg tutorial on YouTube](docs/screenshots/tutorial.jpg)](https://youtu.be/hdB9zkR_fhs)

**▶ [Watch the tutorial on YouTube](https://youtu.be/hdB9zkR_fhs)**

![Steg's first page: 16 drums, the bars of the pattern and the heart monitor](docs/screenshots/tracks.png)

## The heart of it: parameter locks

**Hold a step, turn a Q-Link, and only this step changes.** That is the Elektron way of working: a darker hi-hat here, a pitched snare there, three ratchets on the last kick. 26 parameters can be locked, on every step, on up to 128 bars.

![The Q-LINKS page: 16 knobs that can be locked to a step](docs/screenshots/q-links.png)

**New: AUTO, for the long movements.** A lock changes one step, a curve moves a knob over the whole pattern or the whole song. Tap REC and turn: Steg counts in, plays the length once and stops by itself, so the end never runs over the beginning. Or draw the curve with the Q-Links. Where both meet, the lock wins on its step.

![The AUTO page: the curves on the left, the one that is being recorded on the right](docs/screenshots/auto.png)

## Play it in, and mix it

**LIVE:** switch it on, and any pad plays the chosen drum. Steg writes the steps while it runs, with a metronome, quantize or your own timing, and note repeat while you hold a pad.

![The LIVE page: the drums, the running bar, QUANTIZE and NOTE REPEAT](docs/screenshots/live.png)

**A mixer** with 16 faders, the drum effect PUNCH, a compressor with sidechain and a limiter. And **undo** for nearly everything.

![The MIXER page](docs/screenshots/mixer.png)

## Beats and grooves

**150 ready-made beats** in 20 styles, from pop, rock and punk to metal, jazz and cinema. Tap one and hear it at once, with your own sounds. Put it on your tracks, change it, and make it yours. Your own beats can be saved too.

![The BEATS page: styles, beats and LOAD ON TRACKS](docs/screenshots/beats.png)

**73 grooves** make a beat feel played: they move the hits a little and make them louder or softer. Draw velocity and timing with your finger, and set the depth for each drum. The kick can stay straight while the hi-hats swing. Every pattern keeps its own groove, so it can change within a song. Your steps stay as they are.

![The GROOVE page: a depth for each drum, and an editor for velocity and timing](docs/screenshots/groove.png)

Everything that is new is in the [list of changes](CHANGELOG.md).

## All features

**Steps, the Elektron way**

- **Parameter locks**: 26 parameters on every step, among them tune, filter, sends, sample start, ratchets and volume
- **Real pads as steps**, with velocity: hit a pad to set a step
- **Trig conditions, probability, ratchets and micro timing** for each step
- **16 sample tracks**, each with its own length, speed, swing, mute, solo and mute group
- **Up to 128 bars** in one pattern, with small pictures of the steps in the bar keys

**Movement**

- **AUTO, automation curves** for nearly every knob: record them in one pass, or draw them. Up to 16 for each pattern and 16 for the song. LEARN takes the knob you turn
- **8 LFOs** with up to 32 connections, in time with the MPC. They can move each other too

**Patterns and songs**

- **32 patterns**, with names. Each one keeps its own groove and its own curves
- **Songs of 64 parts**, with loops, and mute, solo and swing for each part. Lights show which drums play

**Play and record**

- **LIVE**: play the beat in on any pad while it runs, with a metronome and quantize from 1/4 to 1/32 and triplets, or with your own timing
- **NOTE REPEAT** while you hold a pad
- **Sample recording straight onto a drum**: from the MPC's inputs or from another track

**Beats and grooves**

- **150 ready-made beats** in 20 styles, and your own
- **73 grooves** with an editor for velocity and timing, and a depth for each drum

**Sounds**

- **All your expansions in one list**, from every drive, with their pictures
- **Your kits and samples**: listen to a drum kit inside your running beat before you load it
- **Stretch**: a loop of up to 16 bars fits, whatever its tempo, for a whole drum or a single step, without changing its pitch
- **For each drum**: tune, filter with envelope, attack and decay, sample start and end, reverse, drive, bits and sample rate, three sends

**Mix**

- **16 faders** with MUTE and SOLO
- **PUNCH**, a drum effect with a send for each drum
- **A compressor** with sidechain, and **a limiter**

**Working with it**

- **Undo and redo** for nearly everything, up to 64 steps
- **Two layers of 16 Q-Links**, and you choose what each one turns
- **MIDI out**, so that the steps play other tracks or your gear
- **Steg Send**, a small effect that brings Steg's three sends to the MPC's reverbs and delays, and the MPC's inputs to Steg
- **Everything is saved with the project**

There are other step sequencers for the MPC. As far as we know, Steg is the first plugin that brings this whole workflow together in one place: steps on the pads, your own samples, parameter locks, conditions, patterns and songs. In some points it goes further than the machines that inspired it. A pattern can have 128 bars, for example.

Steg is for standalone MPCs with MPC OS 3.10.1 or later. It was made and tested on an MPC XL with MPC OS 3.11. Other models have not been tried yet.

## The name

"Steg" is Swedish for "step". The name is a play on words and a tribute to Elektron, the Swedish company whose sequencers have given so much to electronic music. Thank you!

Steg is a free project by a music hobbyist, made for fun and not for profit. It is not affiliated with, endorsed by or supported by Elektron. Elektron is a name of Elektron Music Machines, used here only to describe the way of working.

**Contents:** [Install](#install) · [The first beat](#the-first-beat) · [Sends](#sends) · [Record](#record) · [MIDI out](#midi-out) · [The pages](#the-pages) · [If something does not work](#if-something-does-not-work) · [Manual](docs/MANUAL.md)

## Install

1. On the MPC, open **Preferences > Enhancements (Beta)**. Switch on **Enable Enhancements** and **External Plugin Support**.
2. Download `Steg-and-Steg-Send-1.2.2.zip` from the [releases](../../releases) and unpack it.
3. Copy both folders, `yourmind music - VST - Steg` and `yourmind music - VST - Steg Send`, into a folder named `VST2 Plugins` at the top of your MPC's drive, a USB drive or an SD card. Make `VST2 Plugins` if it is not there. Copy the whole folders, not only what is inside them.
4. Restart the MPC and put Steg on a new plugin track. It is in the browser under **External Plugins**.
5. **Important:** open the settings of the Steg track and set **MIDI Input Port** to the pads. As long as it stands on All Ports, a connected keyboard can set steps too, because to Steg its notes look like pads.

**To update:** replace both folders with the new ones and restart the MPC.

External plugins run inside the MPC's software. Save your project before you try a new one.

## The first beat

1. Page **SOUNDS**: tap an expansion, tap a kit to listen to it, then tap **LOAD**.
2. Page **TRACKS**: choose a drum in the list with the main encoder and set its steps with the pads. Press Play.
3. Hold a lit pad and turn a Q-Link: only this step changes.
4. Tap **CREATE PATTERN** to keep the beat, and build a song from your patterns on the page **SONG**.

**In a hurry?** Load a kit, press the SONG button twice for **BEATS**, choose a beat and tap **LOAD ON TRACKS**. Then choose a groove on the page **GROOVE**.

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

- **TRACKS**: the 16 drums, bars, length, speed, swing, copy and paste, undo, mute and solo. The LIVE key opens **LIVE**: play the steps in while Steg runs.
- **SONG**: your patterns on the left, the song on the right. The arrows on a part repeat it. Press the SONG button again for **BEATS**: ready-made drum beats, and your own.
- **Q-LINKS**: two layers of 16 knobs. LAYOUT lets you choose what each one turns.
- **SOUNDS**: all your expansions with their pictures, and kits and samples from your drives. Press the SOUNDS button again for **RECORD**, **M GROUPS** and **NAME**.
- **GROOVE**: choose a groove, change it, and set how much each drum gets.
- **LFO**: 8 LFOs, and the list of what they move. The AUTO key, or another press on the LFO button, opens **AUTO**: curves that move knobs over the pattern or the song.
- **MIXER**: the final volume of each drum, the drum effect **PUNCH**, the compressor and the limiter.
- **SETUP**: MIDI out, count-in, pad sound, pad lights and the volume. Press the SETUP button again for **RESET**.

The MPC shows six buttons at once and scrolls to the others with < and >.

| SOUNDS | M GROUPS |
| --- | --- |
| ![The SOUNDS page](docs/screenshots/sounds.png) | ![The M GROUPS page](docs/screenshots/mute-groups.png) |

| NAME | RENAME a pattern |
| --- | --- |
| ![The NAME page](docs/screenshots/name.png) | ![Renaming a pattern](docs/screenshots/rename.png) |

| PUNCH | Compressor and limiter |
| --- | --- |
| ![The PUNCH page](docs/screenshots/punch.png) | ![The page with the compressor and the limiter](docs/screenshots/compressor.png) |

| LFO | SETUP |
| --- | --- |
| ![The LFO page](docs/screenshots/lfo.png) | ![The SETUP page](docs/screenshots/setup.png) |

| SONG | Choosing a parameter for AUTO |
| --- | --- |
| ![The SONG page](docs/screenshots/song.png) | ![Choosing a parameter](docs/screenshots/auto-add.png) |

Every control is explained in the [manual](docs/MANUAL.md).

## If something does not work

| Problem | Check |
| --- | --- |
| Steg is not in the browser | The folders' place and both switches from [Install](#install), then restart the MPC |
| A keyboard sets steps | MIDI Input Port of the Steg track: choose the pads, not All Ports |
| The main encoder does not move through the drums | Tap a drum in the list on TRACKS once |
| A kit does not load | Copy-protected kits and instruments (keygroups) can't be loaded, even if their preview plays. If it says KIT PROTECTED?, please report what stands behind it and the name of the expansion |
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
