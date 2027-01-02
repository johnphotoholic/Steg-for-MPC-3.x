# Steg

**The Elektron-style sequencing workflow, now on your MPC.** Steg is a full step sequencer with 16 sample tracks, parameter locks, automation, pattern and song mode, 150 ready-made beats and 73 grooves. Your 16 pads are the steps. By yourmind music.

[![Watch the Steg tutorial on YouTube](docs/screenshots/tutorial.jpg)](https://youtu.be/hdB9zkR_fhs)

**▶ [Watch the tutorial on YouTube](https://youtu.be/hdB9zkR_fhs)** It shows an older version, and a new one for 1.3 will follow.

![Steg's first page: 16 drums, the bars of the pattern and the heart monitor](docs/screenshots/tracks.png)

> [!WARNING]
> **Coming from 1.2.5 or older?** Finish and save your old projects first, and start a new project for 1.3. [How to update](#update-from-an-older-version) Projects from 1.3 keep working.

**Contents:** [Install](#install) · [Update](#update-from-an-older-version) · [The first beat](#the-first-beat) · [What Steg can do](#the-heart-of-it-parameter-locks) · [New in 1.3](#new-in-13) · [Which MPCs](#which-mpcs) · [Sends](#sends) · [Record](#record) · [MIDI out](#midi-out) · [The pages](#the-pages) · [If something does not work](#if-something-does-not-work) · [Manual](docs/MANUAL.md)

## Install

You need a standalone MPC with MPC OS 3.10.1 or later. Save your open project before you begin.

1. **Allow plugins.** On the MPC, open **Preferences > Enhancements (Beta)**. Switch on **Enable Enhancements** and **External Plugin Support**.
2. **Download** `Steg-and-Steg-Send-1.3.2.zip` from the [releases](../../releases) and unpack it on your computer.
3. **Make the folder.** At the top of your MPC's drive, a USB drive or an SD card, you need a folder with exactly the name `VST2 Plugins`. Make it if it is not there.
4. **Copy both folders into it**, whole and without renaming them. It must look like this:

   ```
   VST2 Plugins/
       yourmind music - VST - Steg/
       yourmind music - VST - Steg Send/
   ```

5. **Restart the MPC.**
6. **Load Steg:** make a new plugin track and choose Steg in the browser under **External Plugins**.
7. **Set the MIDI input to the pads.** Open the settings of the Steg track and set **MIDI Input Port** to the pads, not to All Ports.
8. **Load sounds:** a new Steg is empty. Press the button SOUND/REC, tap an expansion, then a kit, and tap **LOAD**. The pictures of your expansions appear after one more restart.
9. **Only for the MPC's effects and for recording:** put **Steg Send** where the sound goes through. [Sends](#sends) and [Record](#record) show where. Without them, you don't need Steg Send.

> [!IMPORTANT]
> **Don't skip step 7.** To Steg, the notes of a keyboard look like pads. On All Ports, a connected keyboard or another device can set steps you didn't want. Do this on every new Steg track.

External plugins run inside the MPC's software. Save your work often.

## Update from an older version

**Coming from 1.3?** Your projects keep working. Save them, replace the two folders in `VST2 Plugins` and restart the MPC.

**Projects from 1.2.5 or older don't fit 1.3.** The MPC saves with each project what the Q-Links turn, by the place of the page. The pages have new places in 1.3, so in an old project the Q-Links turn the wrong things on several pages.

Coming from 1.2.5 or older, do this:

1. **Finish your old projects first, while the old version is still on the MPC.** Save them, and export the songs you want to keep as audio.
2. Keep the zip of your old version. If you need an old project again, put the old folders back and restart the MPC.
3. Delete the two old folders in `VST2 Plugins` and copy the new ones there.
4. **Restart the MPC.**
5. **Start a new project** and put a new Steg on a track. Set its MIDI Input Port to the pads, as in step 7 above.

If there is a folder `Steg` beside `VST2 Plugins`, leave it there. It holds your own recordings, beats and grooves.

From 1.3 on, we take care that your projects keep working after an update.

## The first beat

1. Page **SOUNDS**: tap an expansion, tap a kit to listen to it, then tap **LOAD**.
2. Page **TRACKS**: choose a drum in the list with the main encoder and set its steps with the pads. Press Play.
3. Hold a lit pad and turn a Q-Link: only this step changes.
4. Tap **CREATE PATTERN** to keep the beat, and build a song from your patterns on the page **SONG**.

**In a hurry?** Load a kit, press the button SONG/GRV twice for **BEATS**, choose a beat and tap **LOAD ON TRACKS**. Then choose a groove on the page **GROOVE**.

A new Steg is empty: no sounds, no steps. Everything you set is saved with the project.

## The heart of it: parameter locks

**Hold a step, turn a Q-Link, and only this step changes.** That is the Elektron way of working: a darker hi-hat here, a pitched snare there, three ratchets on the last kick. 26 parameters can be locked, on every step, on up to 128 bars.

![The Q-LINKS page: 16 knobs that can be locked to a step](docs/screenshots/q-links.png)

## Automation and parameter locks, together

**A lock changes one step. A curve moves a knob over the whole pattern or the whole song.** Steg does both at once, for the same knob too: the filter opens slowly over 8 bars, and one snare in between stays closed. Where both meet, the lock wins on its step, and violet marks below the curve show where.

Tap REC and turn: Steg counts in, plays the length once and stops by itself, so the end never runs over the beginning. Or draw the curve with the Q-Links or a finger. **New: one curve can move several tracks, or all 16.**

![The AUTO page: the curves on the left, the one that is being recorded on the right](docs/screenshots/auto.png)

## Play it in, and mix it

**LIVE:** switch it on, and any pad plays the chosen drum, or each pad its own one. Steg writes the steps while it runs, with a metronome, quantize or your own timing, and note repeat while you hold a pad. With LIVE off, the pads can still play the 16 tracks, without writing anything.

![The LIVE page: the drums, a pad for each track, the running bar, QUANTIZE and NOTE REPEAT](docs/screenshots/live.png)

**A mixer for your drums, right inside Steg:** 16 faders with mute and solo, also with the pads as mutes, then PUNCH, then a compressor, which can duck to the kick, and a limiter. And **undo** for nearly everything.

**PUNCH is Steg's own drum effect.** It shapes the attack and the sustain, puts a deep tone under the kick and noise on the snares, and adds shift, a small room, compression and saturation. Each track gets as much of it as you like, and **PUNCH ALL** moves all 16 levels together. That can be automated, too.

![The MIXER page, with the pads as track mutes](docs/screenshots/mixer.png)

## Record and shape your sounds

**Record straight onto a track**, from the MPC's inputs or from another track. **AUTO LEVEL** finds the right level by itself, and a limiter catches the peaks. Then **CROP**, **NORMALIZE**, **fade in and fade out**, or stretch a loop until it fits the bar. The file you had stays as it is.

![The RECORD page: the sound with its fades, and the knobs below](docs/screenshots/record.png)

## Beats and grooves

**150 ready-made beats** in 20 styles, from pop, rock and punk to metal, jazz and cinema. Tap one and hear it at once, with your own sounds. Put it on your tracks, change it, and make it yours. Your own beats can be saved too.

![The BEATS page: styles, beats and LOAD ON TRACKS](docs/screenshots/beats.png)

**73 grooves** make a beat feel played: they move the hits a little and make them louder or softer. Draw velocity and timing with your finger, and set the depth for each drum. The kick can stay straight while the hi-hats swing. Every pattern keeps its own groove, so it can change within a song. Your steps stay as they are.

![The GROOVE page: a depth for each drum, and an editor for velocity and timing](docs/screenshots/groove.png)

## New in 1.3

Everything that is new since 1.2.5, the latest version first.

### 1.3.2

- **The pads as track mutes:** on MIX/FX, the new key PADS switches the pads from STEPS to MUTE. Pad 1 mutes track 1 and so on, and the lights show what is muted
- **LIVE with 16 TRACKS:** each pad plays its own track on this page, also while LIVE is off. So you can try things out without writing steps
- **TRACK SOUND** on SETUP: switch it off, and you choose tracks silently, for example on stage
- **LAYOUT on MPCs with four Q-Links** is arranged anew, so that the MPC's orange frame no longer crosses its keys. This is not confirmed on such an MPC yet

### 1.3.1

- **Loop the bars you work on:** tap a bar on TRACKS twice, quickly, and only this bar plays. Add others, for example 2, 3 and 5. Your pattern and the song stay whole
- **LIVE, a track on each pad:** play all 16 tracks at once, like a drum kit, or only the chosen one as before. Steg writes both
- **Your colour:** what plays is pink now, and so is what asks SURE?. Or choose orange, blue or grey on SETUP, for all your projects
- **Steps with a lock are violet**, on the pads and on AUTO
- **A frame around the bar you see** while it plays
- **BEATS and GROOVE** have lists that look like a display, with the chosen row always in green
- **SETUP** is tidier: the three sends are below each other, and RESET asks SURE? like all other keys
- **The Q-Link for the bars** no longer jumps when you turn it back

### 1.3.0

- **Six buttons below the screen instead of eight:** all of them are always there, so the main page TRACKS is one press away from anywhere
- **Fewer pages to step through:** the keyboard for names and LAYOUT open over the page, and GROOVE is one page
- **GROOVE:** choose a style, then its grooves. NEW GROOVE begins an empty one of your own, and the grooves of Steg are never written over
- **Name your tracks:** tap a track on TRACKS twice, quickly
- **COUNT-IN for LIVE:** four beats before the beat plays and your hits are written
- **SONG:** one large key says what plays, the tracks or the song. Mute and solo are on the screen, so the pads can't be mixed up with steps any more
- **ALL / TRACK** only decides who gets your next change. Moving the switch alone changes no lengths any more
- **Smoother Q-Links:** you can page through the bars without the knob getting stuck, and values no longer jump back while you turn
- **MPCs with four Q-Links:** the lights under the Q-Link button fit the rows on the page Q-LINKS

## New in 1.2.5

- **Automation for several tracks at once**, and recording that begins at the value of the curve, without a jump
- **CROP, NORMALIZE, fades and AUTO LEVEL** on the page RECORD
- **PUNCH ALL**, and lights for the compressor and the limiter in the mixer
- **Corrections for other MPCs:** the pads light up on more models, confirmed on an MPC One+ and an MPC Live. On MPCs with four Q-Links, the frame on Q-LINKS lies around the row that your knobs turn

The rest is in the [list of changes](CHANGELOG.md).

## All features

**Steps, the Elektron way**

- **Parameter locks**: 26 parameters on every step, among them tune, filter, sends, sample start, ratchets and volume
- **Real pads as steps**, with velocity: hit a pad to set a step
- **Trig conditions, probability, ratchets and micro timing** for each step
- **16 sample tracks**, each with its own length, speed, swing, mute, solo and mute group
- **Up to 128 bars** in one pattern, with small pictures of the steps in the bar keys. Loop any of them while you work

**Movement**

- **AUTO, automation curves** for nearly every knob: record them in one pass, or draw them. Up to 16 for each pattern and 16 for the song. LEARN takes the knob you turn
- **One curve for several tracks**, or for all 16
- **Automation together with parameter locks**, on the same knob: the lock wins on its step
- **8 LFOs** with up to 32 connections, in time with the MPC. They can move each other too

**Patterns and songs**

- **32 patterns**, with names. Each one keeps its own groove and its own curves
- **Songs of 64 parts**, with loops, and mute, solo and swing for each part. Lights show which drums play

**Play and record**

- **LIVE**: play the beat in while it runs, with any pad for the chosen track or with a pad for each track, with a metronome and quantize from 1/4 to 1/32 and triplets, or with your own timing
- **NOTE REPEAT** while you hold a pad
- **Sample recording straight onto a drum**: from the MPC's inputs or from another track, with AUTO LEVEL and a limiter for the peaks
- **CROP, NORMALIZE, fade in and fade out** (up to 5 s) for every sample on a drum

**Beats and grooves**

- **150 ready-made beats** in 20 styles, and your own
- **73 grooves** with an editor for velocity and timing, and a depth for each drum

**Sounds**

- **All your expansions in one list**, from every drive, with their pictures
- **Your kits and samples**: listen to a drum kit inside your running beat before you load it
- **Stretch**: a loop of up to 16 bars fits, whatever its tempo, for a whole drum or a single step, without changing its pitch
- **For each drum**: tune, filter with envelope, attack and decay, sample start and end, reverse, drive, bits and sample rate, three sends

**Mix**

- **16 faders** with MUTE and SOLO. The pads can mute the tracks, too
- **PUNCH**, Steg's own drum effect, with a level for each drum: attack, sustain, boom, noise, shift, room, compression, saturation. **PUNCH ALL** moves all 16 levels together
- **A compressor** that can listen to one drum (sidechain) or one frequency, and **a limiter**. Lights show if they are on

**Working with it**

- **Undo and redo** for nearly everything, up to 64 steps
- **Two layers of 16 Q-Links**, and you choose what each one turns
- **Silent when you want it:** hear the pads and the tracks you choose, or not
- **Pads that light up** with your steps. Steg finds out by itself which MPC it runs on
- **MIDI out**, so that the steps play other tracks or your gear
- **Steg Send**, a small effect that brings Steg's three sends to the MPC's reverbs and delays, and the MPC's inputs to Steg
- **Everything is saved with the project**

There are other step sequencers for the MPC. As far as we know, Steg is the first plugin that brings this whole workflow together in one place: steps on the pads, your own samples, parameter locks, conditions, patterns and songs. In some points it goes further than the machines that inspired it. A pattern can have 128 bars, for example.

## Which MPCs

Steg is for standalone MPCs with MPC OS 3.10.1 or later. It was made and tested on an MPC XL with MPC OS 3.11. Users run it on an MPC One+ and an MPC Live, too. The pad lights are confirmed on the MPC XL and the MPC One+. Live, Live II, Live III, X, Key 61, Key 37 and the older One are built in, but nobody has confirmed them on the device yet. If you have one of these, please tell us in the [issues](../../issues) how it goes.

## The name

"Steg" is Swedish for "step". The name is a play on words and a tribute to Elektron, the Swedish company whose sequencers have given so much to electronic music. Thank you!

Steg is a free project by a music hobbyist, made for fun and not for profit. It is not affiliated with, endorsed by or supported by Elektron. Elektron is a name of Elektron Music Machines, used here only to describe the way of working.

## Sends

The MPC plays only the first stereo output of a plugin. The sends reach the MPC's effects through Steg Send:

1. In the mixer, open Return 1 and put **Steg Send** in an insert slot before the reverb. Set it to Send 1.
2. On Steg's SETUP page, Send 1 should show STEG SEND IS THERE. Turn up Send 1 of a drum: you hear it through the reverb.
3. For Send 2 and Send 3, put more Steg Sends on the other returns.

![Steg Send](docs/screenshots/send.png)

## Record

1. Make an audio track, choose its input, and set its **Monitor** to **In**.
2. Put **Steg Send** on this track and set its Mode to **RECORD**.
3. In Steg, tap RECORD on the page SOUNDS. Choose a drum and tap **REC**.

You only hear the input while MONITOR is on. Everything else is in the [manual](docs/MANUAL.md#record-a-sample-onto-a-drum-record-page).

## MIDI out

Steg can play other tracks of the MPC, or gear, with its steps: every drum on a channel of its own, or all 16 drums on channel 10 for the pads of another drum track. The [manual](docs/MANUAL.md#midi-out-play-other-tracks-with-the-steps) shows how to connect it.

## The pages

There are six buttons below the screen. TRACKS is the main page and always one press away. Press a button again for its next page.

- **TRACKS**: the 16 drums, bars, length, speed, swing, copy and paste, undo, mute and solo. The LIVE key opens **LIVE**: play the steps in while Steg runs.
- **SONG/GRV**: **SONG** has your patterns on the left and the song on the right. The arrows on a part repeat it. **BEATS** has ready-made drum beats, and your own. On **GROOVE** you choose a groove, change it, and set how much each drum gets.
- **SOUND/REC**: **SOUNDS** shows all your expansions with their pictures, and kits and samples from your drives. Then come **RECORD** and **M GROUPS**.
- **LFO/AUTO**: 8 **LFOs** and the list of what they move, and **AUTO**: curves that move knobs over the pattern or the song.
- **MIX/FX**: the final volume of each drum, the drum effect **PUNCH**, the compressor and the limiter. With its key PADS, the pads mute the tracks.
- **QL/SETUP**: **Q-LINKS**, two layers of 16 knobs, and the key **LAYOUT** to choose what each one turns. **SETUP** has MIDI out, count-in, pad and track sound, pad lights, the volume, the three sends and the colour of Steg. Its key **RESET** puts all of Steg back to new (tap it, then tap SURE?).

What belongs to a pattern, and what to the whole project? The [manual](docs/MANUAL.md#what-is-saved-where-pattern-song-project) has a table.

| SOUNDS | M GROUPS |
| --- | --- |
| ![The SOUNDS page](docs/screenshots/sounds.png) | ![The M GROUPS page](docs/screenshots/mute-groups.png) |

| NAME | RENAME a pattern |
| --- | --- |
| ![The keyboard of NAME](docs/screenshots/name.png) | ![Renaming a pattern](docs/screenshots/rename.png) |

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
| The Q-Links turn the wrong things | The project is from 1.2.5 or older: start a new one, see [Update](#update-from-an-older-version). In a new project, restart the MPC once |
| A keyboard sets steps | MIDI Input Port of the Steg track: choose the pads, not All Ports |
| The main encoder does not move through the drums | Tap a drum in the list on TRACKS once |
| A kit does not load | Copy-protected kits and instruments (keygroups) can't be loaded, even if their preview plays. If it says KIT PROTECTED?, please report what stands behind it and the name of the expansion |
| The sends are silent | Steg Send sits in front of the reverb on the return, and SETUP shows STEG SEND IS THERE beside Send 1 |
| Another track plays the wrong drums on channel 10 | SETUP > CLASSIC PADS: off for Akai's factory kits, on for many older kits |
| The pad lights look wrong | SETUP > Pad Lights is not on Off. The text beside it says which MPC Steg has found: please report it, with a photo. Confirmed on the MPC XL and the MPC One+ |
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
