# Steg: the manual

For Steg and Steg Send 1.0.6. How to install both is in the [README](../README.md).

**Contents:** [The drum list (TRACKS page)](#the-drum-list-tracks-page) · [Length](#length) · [Speed and swing](#speed-and-swing) · [Mute, solo and mute groups](#mute-solo-and-mute-groups) · [Patterns and song](#patterns-and-song) · [Load sounds (SOUNDS page)](#load-sounds-sounds-page) · [Steps and Q-Links](#steps-and-q-links) · [LFO page](#lfo-page) · [Sends to the MPC](#sends-to-the-mpc) · [MIDI out: play other tracks with the steps](#midi-out-play-other-tracks-with-the-steps) · [Known limits](#known-limits)

## The drum list (TRACKS page)

- A new Steg is empty: no sounds, no steps, no mute groups. Everything you set belongs to the project. A kit brings its own mute groups when you load it.
- The 16 drums are one list. Tap anywhere on the page once, then turn the MPC's **main encoder** to move through it. It stays with the list when you tap other keys of the page. A tap on a drum works too. If the MPC is stopped, you hear its sound.
- A green light means the drum has steps, a red light that it is muted, a yellow light that it is soloed. The number at the right is its length in steps. In front of it stands the drum's speed, if it is not 1 x.
- The heart monitor under the logo beats with every hit of drum 1, usually the kick. While the song plays, a small green SONG blinks in it, one beat bright and one beat dim.
- The bar keys belong to the chosen drum: dark green = inside its length, with a light = has steps, orange = playing, bright green = shown on the pads.
- The arrows under the heart monitor switch the bar keys to the next 16 bars: 1 - 16, 17 - 32, up to 128.
- Tap a bar, or turn Q-Link 1 (about 12 clicks for one bar; for a long way, the arrows and bar keys are faster). If the length is whole bars, a step in a later bar makes the pattern longer.

## Length

- **ALL / TRACK:** with ALL, all drums have the same length. With TRACK, every drum has its own. Going back to ALL keeps the own lengths in memory.
- **LENGTH:** tap it, choose a bar if needed, then hit a pad. That pad is the last step.
- Pads behind the last step are dark red and do nothing, so the length can't change by accident. To make the pattern longer, use LENGTH or DOUBLE.
- **DOUBLE:** makes the pattern twice as long and copies the steps with everything in them into the new half, up to 128 bars. With TRACK, only for the chosen drum.
- **SETUP > Restart:** with own lengths, all drums start again together after 1 to 32 bars. OFF lets them drift.
- COPY, PASTE and CLEAR work on the shown bar: all 16 drums with ALL, the chosen one with TRACK. A bar copied with TRACK can be pasted onto another drum. CLEAR LOCKS removes all locks in the shown bar and keeps the steps. CLEAR ALL removes all steps of all 16 drums and sets the length back to one bar. It turns red and asks first: tap it again within 4 seconds. Sounds and knob values stay. There is no undo yet. FOLLOW shows the bar that is playing.
- **FULL VEL:** while it is lit, every new step gets the full velocity of 127, however softly you hit the pad. Steps that are already there keep theirs.
- **STEP COPY:** tap the key, then the step to copy, then every pad it should go to, also in another bar or drum. Tap the key again to end it. A plugin can't see the SHIFT button, so this key stands in for it.
- **Single steps:** hold a pad and tap COPY, then hold another pad and tap PASTE. Velocity and locks come along, also to another bar or drum. Hold several pads to paste the step onto all of them. If you copy several steps at once, they keep their distances and start at the first pad you hold. Hold a pad and tap CLEAR to clear the step with its locks, or CLEAR LOCKS to remove only the locks. The step and its velocity stay then.

## Speed and swing

Both belong to the chosen drum. The keys - and + are on TRACKS, below the arrows for the bars. They are also on Q-Links 29 and 30.

- **SPEED:** 1/8, 1/4, 1/2, 3/4, 1, 3/2, 2 or 4 times as fast as the MPC. At 1/2 x, 16 steps take two bars, at 2 x half a bar. Length, Ratchets and Micro Timing go by the drum's own steps.
- **SWING:** 50 % is straight. Up to 75 %, every second step comes later, as in the MPC's own swing. Micro Timing adds to it.
- CREATE PATTERN stores both with the pattern, and EDIT brings them back. A change after that is only in the pattern once you tap UPDATE on SONG. The list of patterns shows a speed other than 1 x, or MIXED if the drums have different ones. CLEAR ALL sets them back to 1 x and 50 %.
- The tempo itself comes from the MPC. A plugin can't change it.

## Mute, solo and mute groups

- **Mute:** press the main encoder in the drum list, or tap MUTE. Press again to turn it back on. A muted drum stops at once and sends no MIDI notes. Its light is red.
- **Solo:** press the main encoder twice quickly, or tap SOLO. Only soloed drums play, and there can be several. Their lights are yellow. Another press turns it off.
- **M GROUPS page:** press the SOUNDS button below the screen twice. Choose one of the 8 groups, then tap its drums. A drum that starts cuts off the others in its group, for example a closed hi-hat the open one. Tap a drum again to take it out. A kit from the MPC brings its own mute groups. A muted drum cuts nothing off.

## Patterns and song

1. **CREATE PATTERN** on TRACKS (the green key) stores the sequence that is there now: the steps of all 16 drums with velocities and locks, the lengths, speeds and swing. Up to 32 patterns. The sounds and the knobs of the drums are the same in all patterns.
2. On the **SONG** page, the patterns are on the left. Choose one and tap ADD TO SONG, or press the main encoder in the list. It goes behind the chosen part of the song, up to 64 parts.
3. On the right, choose a part of the song. **LENGTH - / +** or Q-Link 1 set how many bars it plays. If that is longer than the pattern, the pattern repeats. **SWING - / +** or Q-Link 2 give this part its own swing for all 16 drums. The stored pattern stays as it is. At PATTERN, each drum keeps the swing it has there. UP and DOWN move the part, REMOVE takes it out.
4. **Mutes:** the 16 keys, and the 16 pads while this page is open, mute drums in this part only. A muted drum has a red light. It plays no more steps, so nothing new goes to the sends. What already sounds, also in a reverb or delay of a Return, rings out.
5. Tap **SONG** and press Play. The song follows the bars of the MPC's sequence: start at bar 5 and the song starts at its bar 5. After the last part it begins again. With SONG off, the steps on TRACKS play.
6. **Loops:** the key with the arrows at the right of a part repeats it. With no loop on, the song plays from start to end. With one on, only that part plays, again and again. With several on, those parts play one after the other in the order of the song, and the others are left out. You can switch loops while the song plays: the part that is playing ends first.

While the song plays, TRACKS shows no running light, because what you change there is not in the song. **EDIT** brings a pattern to TRACKS, in place of the steps there. **UPDATE** stores TRACKS in the chosen pattern. **DELETE** also takes the pattern out of the song. These three ask first: tap again within 4 seconds. Conditions like 1ST TIME count from the start of each part.

## Load sounds (SOUNDS page)

- The picture in front of a line shows what it is: a drum kit in green, an instrument (piano keys), a folder or a sample. Kits come first, then the instruments. Steg can't load instruments. In a very big folder, some instruments may show the drum kit for a moment, until Steg has looked into the file.
- Tap a folder to open it. Drives with an `Expansions` folder show it at the top.
- Tap a kit or a sample to **listen** to it. After that, the main encoder moves through the list and plays each one. Nothing is loaded yet.
- MPC stopped: a kit plays its preview file, or its sounds one after another. MPC playing: you hear your own pattern with the new sounds.
- **LOAD** (or pressing the main encoder) keeps it. A kit (.xpm, or .xtd as in the factory kits) fills all 16 tracks from pads A01 to A16, a sample goes to the shown track. Your steps stay. Without LOAD, your old sounds come back when you leave the page.
- Copy-protected kits can't be loaded. The page says so.

## Steps and Q-Links

Hit a dark pad to set a step, tap a lit pad to clear it. Hold a pad and turn a Q-Link to lock the value to that step. With no pad held, the Q-Link changes the whole track.

The Q-Links have two layers. Switch with the key Q-LINKS on TRACKS or the keys on the page Q-LINKS, or press the page's own button below the screen again. This is the layout at the start, from left to right on the MPC XL:

- **1 - 16:** Bar, Tune, Attack, Decay, Velocity, Send 1, Send 2, Send 3, Length, Ratchets, Ramp, Start, Micro Timing, free, Volume, Pan.
- **17 - 32:** Cutoff, Reso, Probability, Condition, Filter Type, Filter Env, Env Decay, Drive, Bits, Sample Rate, End, Reverse, Drum Speed, Swing, Volume, Pan.

**Your own layout:** tap LAYOUT on the page Q-LINKS. Turn a Q-Link or tap its place, then tap the parameter it should turn. The next place is chosen by itself. A parameter can be in several places, and FREE leaves one empty. The layout is saved with the project. A new Steg always starts with the factory layout. SAVE AS MY STANDARD keeps yours in a folder `Steg` beside `VST2 Plugins`, and LOAD MY STANDARD brings it into any project, FACTORY LAYOUT is the list above. The last two ask first. Your choice works at once. When you leave LAYOUT, Steg asks the MPC to read the names of the knobs again. If a knob still shows its old name, its value says which parameter it turns. The MPC records automation for the Q-Link, not for the parameter: if you change the layout, recorded automation moves the new parameter.

All of them except Bar, Drum Speed and Swing can be locked to a step.

- **Micro Timing:** plays a step up to half a step early or late. With no pad held it moves the whole drum. MIDI notes move along. Right after Play, an early first step can only start on time.
- **Volume:** of the drum. Velocity is how hard a step is hit. The volume of the whole plugin is Master on the SETUP page.
- **Start, End, Reverse:** which part of the sample plays, and in which direction.
- **Cutoff** at OPEN means no filter, for all three types. **Filter Env** opens (+) or closes (-) the filter at the beginning of a hit, by up to 6 octaves, and Env Decay is how long that takes.
- **Bits, Sample Rate, Drive:** a rough, old-sampler sound and distortion. They come before the filter.
- **Attack:** OFF up to 2 seconds of fade-in. **Decay:** how fast the sound fades out after that, FULL = it plays to its end.

- **Length:** 1/8 of a step up to 16 steps, or RING OUT. Dark pads inside a long step glow faintly.
- **Ratchets:** spread evenly over the length. With RING OUT they share one step. **Ramp:** UP gets louder, DOWN gets softer.
- **Condition:** 2:4 means the 2nd of every 4 times the drum's own pattern plays. 1ST TIME and NOT 1ST count from Play.
- If the MPC's sequence is shorter than the pattern and loops, the pattern goes on.

Pad colours: amber = step, magenta = step with a lock, green = held, white = playing now, dark red = behind the last step. While LENGTH waits: blue = inside, white = last step.

## LFO page

8 LFOs for all drums, and a list of up to 32 connections that says what they move.

1. Tap an LFO at the top. The four knobs at the left, Q-Links 1 to 4, set it: **Shape**, **Speed** (1/32 to 16 bars, in time with the MPC), **Begins** and **Phase** (where in its shape it starts).
2. Tap **ADD CONNECTION**. It connects this LFO to the cutoff of the drum that is chosen on TRACKS.
3. The four knobs below, Q-Links 5 to 8, set the connection: **LFO**, **Drum** (one or ALL DRUMS), **Parameter** and **Depth**.

- **Begins:** WITH PLAY runs on freely, EACH BAR starts again with every bar, EACH HIT with every hit of the drum it moves. HIT, ONCE goes through its shape once and stays at the end.
- **Depth:** at 100 % the LFO goes through the whole range of the parameter, half of it on each side of your value. EXP FALL and EXP RISE only go up from your value (down with a negative depth). EXP FALL with HIT, ONCE is an envelope.
- Cutoff, Reso, Volume, Pan, Tune, the sends, Drive, Bits and Sample Rate move while the drum sounds. All others, also Micro Timing, Probability and Velocity, take the LFO's value at the moment the step starts.
- Several connections can move the same parameter. They add up. A locked step is moved around its locked value.

## Sends to the MPC

The MPC plays only the main output of a plugin instrument, so the sends need the helper effect Steg Send.

1. In the mixer, open Return 1 and put **Steg Send** in an insert slot before the reverb. Set it to Send 1.
2. On Steg's SETUP page, the field SENDS should show `1: OK`. Turn on Send Test: you should hear the low beep through the reverb.
3. If the return stays silent, put Steg Send on an empty audio track instead. That track then plays the send.
4. For Send 2 and Send 3, add more Steg Sends on the other returns.
5. A Steg Send plays the sends of **all** Stegs in the project. That includes one whose track is muted in the MPC, because the sends don't go through the track. If more than one Steg runs, the field SENDS shows it, for example `2 STEGS`.

## MIDI out: play other tracks with the steps

SETUP > MIDI Out:

- **OFF**
- **16 CH:** drum 1 plays on MIDI channel 1, drum 2 on channel 2, up to drum 16 on channel 16. The note is C3 (60) plus the drum's Tune, so Tune locks make a melody.
- **CH 10:** all drums on channel 10, for a drum track or a drum machine: drum 1 plays pad 1, up to drum 16 on pad 16. Which notes the pads have depends on the track that gets them:
  - **CLASSIC PADS off**, as in a new Steg: notes 36 to 51 in a row, as in Akai's factory drum kits. In the MPC's Edit Pad Note Map this is called Chromatic C1.
  - **CLASSIC PADS on**, for older kits: the order of the old MPCs, called Classic MPC: 37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53.
  - If drum 1 plays pad 2 or another wrong one, switch it. If neither fits, the track has a map of its own: open the track's Edit Pad Note Map and choose one of the two presets.

Velocity, Length, Ratchets, Ramp, Probability and Condition work for the notes too. With RING OUT, a note is one step long. The drum's own sound keeps playing. **MIDI ONLY**, beside MIDI Out, turns Steg's own sounds and its sends off while MIDI Out is on. The first page then shows MIDI ONLY next to the bar. To silence just one drum, turn its Volume down. Kits you listen to on the SOUNDS page are still heard.

1. Set MIDI Out to 16 CH. The field MIDI OUT shows the name of the port, `Steg MIDI Out`.
2. In Preferences > MIDI / Sync, find `Steg MIDI Out` among the input ports. Turn **Track on** and **Global off**.
3. On the other track, choose `Steg MIDI Out` as MIDI input port and the drum's channel as input channel. Set its monitor so that it plays without being selected.
4. For gear outside the MPC, do this on a MIDI track, and choose the output port and channel there.

If "NOTES COME BACK" appears, the MPC sends the notes to Steg's own track as well. Steg ignores them, but turn Global off, and don't use All Ports as MIDI input on Steg's track. The menu names can differ between MPC versions.

## Known limits

- When a pad is hit, the MPC itself lights all pads with the same note name for a moment. The plugin paints over it within a few milliseconds.
- SETUP > Pad Lights: MPCe for the pads of the MPC XL and MPC Live III, Standard for MPCs with one light per pad, Off to leave the pads alone. Only the MPC XL has been tried.
- Do not record on this track while setting steps: the MPC would record the pad hits.
- The pads light up only while one of the plugin's pages is on the screen.
- If a project is saved while a pad is held, the unlocked values are saved, not the ones shown.
- Sample files stay where they are. If the drive is missing, the track name starts with "?".
- Stereo WAV files up to 60 MB. A sound's own envelopes, filter and effects from a kit are not copied, and only one layer per pad is used.

