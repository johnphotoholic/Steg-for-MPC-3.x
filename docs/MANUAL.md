# Steg: the manual

For Steg and Steg Send 1.3.2. How to install both is in the [README](../README.md).

**Contents:** [The buttons below the screen](#the-buttons-below-the-screen) · [What is saved where](#what-is-saved-where-pattern-song-project) · [The drum list (TRACKS page)](#the-drum-list-tracks-page) · [Length](#length) · [Speed and swing](#speed-and-swing) · [Mute, solo and mute groups](#mute-solo-and-mute-groups) · [Patterns and song](#patterns-and-song) · [Ready-made beats (BEATS page)](#ready-made-beats-beats-page) · [Groove (GROOVE page)](#groove-groove-page) · [Mixer (MIXER page)](#mixer-mixer-page) · [Undo and reset](#undo-and-reset) · [Load sounds (SOUNDS page)](#load-sounds-sounds-page) · [Record a sample onto a drum (RECORD page)](#record-a-sample-onto-a-drum-record-page) · [Steps and Q-Links](#steps-and-q-links) · [LFO page](#lfo-page) · [Automation (AUTO page)](#automation-auto-page) · [Recording with a count-in](#recording-with-a-count-in) · [Hear the drums while Steg plays](#hear-the-drums-while-steg-plays) · [Sends to the MPC](#sends-to-the-mpc) · [MIDI out: play other tracks with the steps](#midi-out-play-other-tracks-with-the-steps) · [Known limits](#known-limits)

Every key on the screen looks pushed in for a moment when you tap it.

## The buttons below the screen

There are six, so all of them are always there. **TRACKS is the main page: from any other button, one press brings you back to it.**

| Button | Its pages |
| --- | --- |
| **TRACKS** | TRACKS, LIVE |
| **SONG/GRV** | SONG, BEATS, GROOVE |
| **SOUND/REC** | SOUNDS, RECORD, M GROUPS |
| **LFO/AUTO** | LFO, AUTO |
| **MIX/FX** | VOLUME, PUNCH LEVEL, PUNCH CONFIG, COMP / LIMIT |
| **QL/SETUP** | Q-LINKS (1 to 16 and 17 to 32), SETUP |

Press a button again for its next page, or tap the key with the page's name, where there is one: RECORD and M GROUPS are on SOUNDS, and LAYOUT and SETUP on Q-LINKS. LAYOUT and the keyboard for names open over the page, DONE closes them. Coming from another button, you always begin with the first page.

## What is saved where: pattern, song, project

A pattern holds **what is played**. The sounds and how they are set belong to **the whole project** and are the same in every pattern.

| Belongs to | What |
| --- | --- |
| **Each pattern** | the steps of all 16 drums with their velocities and locks |
| | the length, speed and swing of each drum, Restart, and the position of ALL / TRACK |
| | the groove with its Amount and the depth for each drum |
| | the pattern's curves on AUTO |
| **Each part of the song** | which pattern it plays, for how many bars, and if it is looped |
| | its own swing, and which drums are muted or solo in it |
| **The song** | the order of its parts, and the song's own curves on AUTO |
| **The whole project** | the sounds of the 16 drums, with their names, Start, End and fades |
| | the knobs of the drums (Tune, Cutoff, Volume, Sends and so on), as long as no step has a lock |
| | the whole mixer: faders, PUNCH, compressor and limiter |
| | the LFOs, the mute groups, and mute and solo on TRACKS |
| | the layout of the Q-Links and the page SETUP |

- **If you change PUNCH in the mixer, it changes in all patterns**, also in those you have stored already. The same goes for the faders, the knobs of a drum, and its sound.
- **To have a different PUNCH, volume or filter in one pattern**, give that pattern a curve: on AUTO with the key PATTERN, tap ADD, choose the parameter and draw a straight line at the value you want. Do the same in each pattern that needs a value of its own: where nothing is drawn, the knob counts. For the knobs of a drum, locks on its steps work too.
- **What you change on TRACKS, GROOVE or AUTO is not in a stored pattern yet.** Tap UPDATE on SONG to store it there, or CREATE PATTERN for a new one. EDIT brings a stored pattern back, in place of what is on TRACKS.
- Everything in the table is saved when you save the project on the MPC. Beats, grooves and recordings of your own are files as well, so you can use them in other projects.

## The drum list (TRACKS page)

- A new Steg is empty: no sounds, no steps, no mute groups. Everything you set belongs to the project. A kit brings its own mute groups when you load it.
- The 16 drums are one list. Tap anywhere on the page once, then turn the MPC's **main encoder** to move through it. It stays with the list when you tap other keys of the page. A tap on a drum works too. If the MPC is stopped, you hear its sound.
- **Two quick taps on the same drum** open a keyboard for its name, over the page. The first letter begins a new name, DELETE changes the old one, and the green keys write a whole word such as Kick or Snare. CLEAR brings the name of the sample back. DONE closes it. The name is only for this project: the file of a sample keeps its own. Only the file of a recording made with Steg is renamed too, as with NAME on the page RECORD.
- A green light means the drum has steps, a red light that it is muted, a yellow light that it is soloed. The number at the right is its length in steps. In front of it stands the drum's speed, if it is not 1 x.
- The heart monitor under the logo beats with every hit of drum 1, usually the kick. While the song plays, a small green SONG blinks in it, one beat bright and one beat dim.
- The bar keys belong to the chosen drum: dark green = inside its length, with a light = has steps, pink = playing, bright green = shown on the pads. A pink frame around the bright green key: the shown bar is playing.
- **Loop bars:** tap a bar key twice, quickly. Two arrows around its number show that it loops, and only the looped bars play, in their order. Take any bars, for example 2, 3 and 5. The change comes at the end of the bar that is playing. Two quick taps on a looped bar take it out again. While bars loop, the display BARS shows the same sign, and a tap on it ends all loops. The loop is only for working on a pattern: CREATE PATTERN and UPDATE store all bars, and neither the song nor the project knows of it. Drums with another speed loop the same bar numbers in their own speed.
- **The small picture in each bar key** shows the steps of all 16 drums in that bar: one line for each drum, drum 1 at the top, step 1 at the left. So you find the bar with the fill at a glance.
- **The line at the top** says at the left which bar you see and what you just did. At the right it shows the active groove, or NO GROOVE. A + behind its name means that you changed it on the page GROOVE. While a song plays, each pattern uses its own groove, and the line keeps showing the one of TRACKS.
- The arrows below the bar keys switch them to the next 8 bars: 1 - 8, 9 - 16, up to 128.
- Tap a bar, or turn Q-Link 1 (about 12 clicks for one bar; for a long way, the arrows and bar keys are faster). If the length is whole bars, a step in a later bar makes the pattern longer: with TRACK the chosen drum, with ALL all of them. A shorter drum starts over at its own end.

## Length

- **ALL / TRACK:** this key says who gets what you do on this page: all 16 drums (pink ALL), or only the chosen one (green TRACK). Everything in the tray with the glowing edge follows it: LENGTH, DOUBLE, COPY BAR, PASTE BAR, CLEAR BAR, CLEAR LOCKS, CLEAR TRACK, SPEED and SWING. A new Steg starts with TRACK, and projects keep the setting they were saved with. The switch alone changes nothing: every drum keeps its own length, speed and swing until you change something. If you then change LENGTH with ALL, all drums get that length. DOUBLE with ALL makes each drum twice as long as it was. A step set behind the end of a drum makes only that drum longer, and a bar pasted there with ALL every drum that gets it.
- **LENGTH** shows the number of steps. Tap it, then turn the main encoder: one step for each click, whole bars if you turn fast. Or tap it and hit a pad while the word LENGTH is lit: that pad is the last step (choose a bar first, if needed). Once you turn, or tap LENGTH again, the pads set steps as usual. Or double tap it: the bar keys become a number pad, for up to four digits (1 to 2048 steps). OK sets the length, DEL takes back a digit, and another double tap leaves it as it was. To choose drums with the encoder again, tap a drum. The length of each drum stands in the list at the left.
- Pads behind the last step are dark red and do nothing, so the length can't change by accident. To make the pattern longer, use LENGTH or DOUBLE.
- **DOUBLE:** makes the pattern twice as long and copies the steps with everything in them into the new half, up to 128 bars. With TRACK, only for the chosen drum.
- **SETUP > Restart:** if the drums have different lengths, they all start again together after 1 to 32 bars. OFF lets them drift.
- COPY BAR, PASTE BAR and CLEAR BAR work on the shown bar: all 16 drums with ALL, the chosen one with TRACK. A bar copied with TRACK can be pasted onto another drum. A drum that is too short to have the copied bar is left alone when you paste with ALL. CLEAR LOCKS removes all locks in the shown bar and keeps the steps. CLEAR BAR clears the steps and locks of one bar. Length, speed, swing, sounds and knob values stay. With ALL, CLEAR BAR and CLEAR LOCKS ask first: SURE? in red, tap again within 4 seconds. With TRACK they work at once. FOLLOW shows the bar that is playing.
- **CLEAR TRACK / CLEAR ALL** is one key. With TRACK it clears every bar of the chosen drum, with ALL those of all 16 drums: steps and locks. The length goes back to 16 steps, speed and swing to 1 x and 50 %. Sounds and knob values stay. It always asks first.
- **FULL VEL:** while it is lit, every new step gets the full velocity of 127, however softly you hit the pad. Steps that are already there keep theirs.
- **STEP COPY:** tap the key, then the step to copy, then every pad it should go to, also in another bar or drum. Tap the key again to end it. A plugin can't see the SHIFT button, so this key stands in for it.
- **Single steps:** hold a pad and tap COPY BAR, then hold another pad and tap PASTE BAR. Velocity and locks come along, also to another bar or drum. Hold several pads to paste the step onto all of them. If you copy several steps at once, they keep their distances and start at the first pad you hold. Hold a pad and tap CLEAR BAR to clear the step with its locks, or CLEAR LOCKS to remove only the locks. The step and its velocity stay then.

## Play the steps in (LIVE page)

LIVE on TRACKS opens the page. You play the beat on the pads, and Steg writes the steps.

- Choose a drum on the left and switch **LIVE** on. Steg runs, even if the MPC stands still. If you press PLAY, it goes on together with the MPC from there. STOP on the MPC switches LIVE off. FOLLOW goes on by itself, so the bars and pads show where Steg is. When LIVE ends, FOLLOW is as it was before.
- **Any pad** plays the chosen drum and sets a step where Steg is at that moment, as hard as you hit it, or at full velocity with FULL VEL. All bars of the drum are filled, one round after the other. Drums that you muted stay silent in the beat, but you hear the pad.
- **COUNT-IN** (on in a new Steg): Steg counts four beats, the key LIVE shows 4, 3, 2, 1, and only then the beat plays and your hits are written. These clicks also come with METRONOME off. During the count you hear the pads, but nothing is written, except a hit just before the first step: it lands on it. If the MPC is already playing, LIVE begins with the next bar. STOP or another tap on LIVE ends the count. With COUNT-IN off, LIVE begins at once.
- **PADS:** with ONE TRACK, any pad plays the chosen drum. With 16 TRACKS, each pad plays its own: pad 1 plays drum 1, pad 2 drum 2, and so on. LIVE writes all of them, also several at once, and NOTE REPEAT works for each held pad. The pads then show the drums: white = plays, green = chosen, amber = has a sound or steps.
- **16 TRACKS with LIVE off:** as long as this page is open, each pad still plays its own drum, to try things out. Nothing is written, and NOTE REPEAT and QUANTIZE wait for LIVE. On all other pages the pads set steps again.
- **METRONOME** clicks on every beat, higher at the start of a bar. Q-Link 3 is its volume. It goes to Steg's output, so turn it off before you resample.
- **QUANTIZE** (also Q-Link 2) pulls each hit to the nearest place on the grid. OFF keeps it where you played it, up to 1 % of a step.
- **NOTE REPEAT** (also Q-Link 1): hold a pad, and the hits go on at this rate until you let go. A short tap gives one hit. The hits are always on their own grid, whatever QUANTIZE says. OFF: one hit for each press.
- The 16 fields show the bar and where Steg is. Tap one to set or clear its step.
- UNDO takes back the whole take: everything you played without a pause of more than a bar. CLEAR TRACK on this page clears only the steps of the chosen drum in all its bars. Its sound, length, speed and swing stay.

A step holds one hit. So Steg writes what lies between two steps as Micro Timing, and what is faster than the steps as Ratchets: 1/32 is 2 ratchets on a step, 1/16 T is 3 ratchets with a Length of 2 steps. Two hits played by hand in the same step also become 2 ratchets, half a step apart. If you need every hit for itself, set the drum's SPEED to 2 x, or to 3/2 x for 1/16 T.

While LIVE is on, LIVE blinks in the heart monitor on TRACKS, and the pads play on all pages except SONG. LIVE plays the steps on TRACKS, not the song. To set single steps with the pads again, switch it off and leave the page, or choose ONE TRACK. A project never opens with LIVE on.

## Speed and swing

Every drum has its own. With the key ALL / TRACK on ALL, a change goes to all 16 drums, on TRACK only to the chosen one. Only what you change is set: the speeds stay as they are when you turn the swing. The keys - and + are on TRACKS, below the heart monitor. They are also on Q-Links 29 and 30.

- **SPEED:** 1/8, 1/4, 1/2, 3/4, 1, 3/2, 2 or 4 times as fast as the MPC. At 1/2 x, 16 steps take two bars, at 2 x half a bar. Length, Ratchets and Micro Timing go by the drum's own steps.
- **SWING:** 50 % is straight. Up to 75 %, every second step comes later, as in the MPC's own swing. Micro Timing adds to it.
- CREATE PATTERN stores both with the pattern, and EDIT brings them back. A change after that is only in the pattern once you tap UPDATE on SONG. The list of patterns shows a speed other than 1 x, or MIXED if the drums have different ones. CLEAR TRACK and CLEAR ALL set them back to 1 x and 50 %.
- The tempo itself comes from the MPC. A plugin can't change it.

## Mute, solo and mute groups

- **Mute:** press the main encoder in the drum list, or tap MUTE. Tap MUTE again to turn it back on. A muted drum stops at once and sends no MIDI notes. Its light is red.
- **Solo:** press the main encoder a second time, or tap SOLO. A third press brings the drum back to normal. Only soloed drums play, and there can be several. Their lights are yellow.
- **M GROUPS page:** tap M GROUPS on the page SOUNDS, or press the button SOUND/REC below the screen until it shows. Choose one of the 8 groups, then tap its drums. A drum that starts cuts off the others in its group, for example a closed hi-hat the open one. Tap a drum again to take it out. A kit from the MPC brings its own mute groups. A muted drum cuts nothing off.

## Patterns and song

1. **CREATE PATTERN** on TRACKS (the green key) stores the sequence that is there now: the steps of all 16 drums with velocities and locks, the lengths, speeds, swing and the groove. Up to 32 patterns. The sounds and the knobs of the drums are the same in all patterns.
2. On the **SONG** page, the patterns are on the left. Choose one and tap ADD TO SONG, or press the main encoder in the list. It goes behind the chosen part of the song, up to 64 parts.
   - **RENAME** opens a keyboard over the page for the name of the chosen pattern, with keys for whole words like Verse and Chorus. The new name also shows in the song. Without a name, a pattern is called PATTERN 1, PATTERN 2 and so on: CLEAR and DONE bring that back.
3. On the right, choose a part of the song. **LENGTH - / +** or Q-Link 1 set how many bars it plays. If that is longer than the pattern, the pattern repeats. **SWING - / +** or Q-Link 2 give this part its own swing for all 16 drums. The stored pattern stays as it is. At PATTERN, each drum keeps the swing it has there. UP and DOWN move the part, REMOVE takes it out.
4. **Mute and solo:** the 16 keys on the screen are the drums in this part only. The pads do nothing on this page and stay dark. Tap once: muted, red light. Tap again: solo, yellow light, and only the solo drums play in this part. Tap a third time: back to normal. The drums a solo leaves out are dark, and their mutes come back when the solo ends. A silent drum plays no more steps, so nothing new goes to the sends. What already sounds, also in a reverb or delay of a Return, rings out.
   - While the song plays, the light in each key is dim and softly lights up with every hit of its drum. So you see which drums play and what to mute. The light stays red on a muted drum.
5. The key **PLAY TRACKS** says what you hear when the MPC plays: the steps on TRACKS. Tap it, it turns pink and says **PLAY SONG**: now the song plays. The key only chooses, it doesn't start the MPC, so press Play there. The song follows the bars of the MPC's sequence: start at bar 5 and the song starts at its bar 5. After the last part it begins again. A new Steg stands on PLAY TRACKS.
6. **Loops:** the key with the arrows at the right of a part repeats it. With no loop on, the song plays from start to end. With one on, only that part plays, again and again. With several on, those parts play one after the other in the order of the song, and the others are left out. You can switch loops while the song plays: the part that is playing ends first.

While the song plays, TRACKS shows no running light, because what you change there is not in the song. **EDIT** brings a pattern to TRACKS, in place of the steps there. **UPDATE** stores TRACKS in the chosen pattern. **DELETE** also takes the pattern out of the song. These three ask first: tap again within 4 seconds. Conditions like 1ST TIME count from the start of each part.

## Ready-made beats (BEATS page)

150 drum beats of 1 to 8 bars in 20 styles, from pop, rock and punk to metal, jazz and cinema. Press the button SONG/GRV below the screen until the page BEATS shows.

1. Choose a style at the left, then tap a beat or turn the main encoder in the list. You **listen** to it with your own sounds, also when the MPC is stopped. The MPC keeps its own tempo while it plays. The number beside the beat is the tempo it was made for.
2. **LOAD ON TRACKS** puts it in place of the steps on TRACKS. If there are steps already, it asks first: tap again. **CREATE PATTERN** stores it as a pattern for the song and leaves TRACKS alone.

- The beat finds its drums by the names of your sounds: Kick, Snare, Hat and so on. If a name says nothing, Steg takes the place the drum usually has in a kit. If a beat sounds wrong, load a kit with clear names, or name your sounds with the key NAME on the page RECORD.
- **SAVE TRACKS AS BEAT** keeps the steps on TRACKS as a beat of your own, up to 8 bars. It is in MY BEATS, in every project. RENAME and DELETE work for your own beats. The files are in the folder `Steg/Beats` beside `VST2 Plugins`.

## Groove (GROOVE page)

A groove makes a beat feel played: it moves the hits a little and makes them louder or softer. It has 16 places, one for each sixteenth of a bar. Your steps are not changed. Turn Amount to 0 % and the beat is as it was.

Press the button SONG/GRV below the screen until the page GROOVE shows.

1. Choose a style in the list at the left, then one of its grooves at the right. There are 73 grooves. **NO GROOVE** at the very top switches the groove off, **MY GROOVES** below it has your own. A tap on a style only shows its grooves; the beat changes when you tap a groove.
2. **Amount** sets how much of it you hear, for all drums.
3. The list at the left sets the **depth for each drum**. The kick can stay straight while the hi-hats swing. Press the main encoder to switch the chosen drum's groove off and on.
4. The picture shows the groove. **VELOCITY:** drag a bar up for louder, down for softer. **TIMING:** drag to the left for early, to the right for late.

- **The Q-Links turn:** DEPTH (drums 1 to 16), VELOCITY or TIMING (places 1 to 16). Choose it with the three keys. The knobs jump to the values of what you chose. Turning one shows Groove 1 to 16 and the value.
- **NEW GROOVE** begins with nothing set: all 16 places are at zero. Drag the bars, then tap SAVE AS NEW. It appears in MY GROOVES, and RENAME gives it a name.
- **SAVE AS NEW** makes a new groove of your own. The grooves of Steg are never written over. If one of your own is chosen, the key says **SAVE** and puts your changes into it. RENAME and DELETE work for your own ones.
- If you change a groove and then choose another one without saving, the changed one stays in MY GROOVES as **Last Edit** until you switch off or change another.
- The files are in the folder `Steg/Grooves` beside `VST2 Plugins`. A project keeps its groove, even without the file.
- **Every pattern has its own groove.** CREATE PATTERN stores the one you hear with the steps, UPDATE replaces it, and EDIT brings it back to this page. The song plays each pattern with its own. What you change here belongs to the steps on TRACKS, so while the song plays you don't hear it until you tap UPDATE. LOAD ON TRACKS brings a beat without a groove and leaves this page as it is.
- The groove also plays in the notes of MIDI out. It adds to Swing and Micro Timing. Right after Play, an early first step can only start on time.

## Mixer (MIXER page)

What the sound of the drums goes through before it leaves Steg: the volume of the drum, then PUNCH, then the compressor, then the limiter. At first nothing here changes the sound. The page has four parts. Switch with the keys at the bottom, or press the button MIX/FX again.

**PADS** (at the bottom of all four parts) chooses what the 16 pads do as long as MIX/FX is open. **STEPS:** they set steps, as on the other pages. **MUTE:** each pad mutes its own drum and lets it play again, like Pad Mute on the MPC, also while LIVE is on. Red = muted, yellow = solo, green = plays, white = it is heard right now, nearly dark grey = silent because another drum is solo. SOLO stays on the screen. On all other pages the pads work as always.

**VOLUME** and **PUNCH LEVEL** show the 16 drums with the same controls. The Q-Links turn the volumes on the first and the PUNCH levels on the second.

- **Fader:** the last volume of the drum, from OFF to +6 dB. It comes on top of the drum's own Volume, so steps and LFOs can still move that one. The Steg Sends get the sound after the fader. The lights show the level.
- **PUNCH:** how much of the drum goes through the effect PUNCH. 0 % = the drum as it is, 100 % = only the effect.
- **PUNCH ALL** (at the bottom of PUNCH LEVEL, pull it or tap it and turn the main encoder): moves all 16 PUNCH levels up or down by the same amount. A level that reaches 0 or 100 % waits there. Back at 0 %, all are where they were. On AUTO, you find it under ADD > PUNCH.
- **COMP:** lit = the compressor works on this drum. Off = the drum passes by it.
- **MUTE** and **SOLO:** the same as on TRACKS.

**PUNCH CONFIG:** PUNCH is one effect for all drums. Set it up once here, and choose with PUNCH LEVEL who gets how much.

- **ATTACK** and **SUSTAIN:** the first hit and what rings after it, more or less of each.
- **BOOM:** a deep tone under everything with low end, **BOOM TUNE** is its pitch.
- **SHACK:** noise on everything bright, for snares and hi-hats.
- **SHIFT:** moves all tones up or down by the same number of Hz. A little sounds odd, a lot sounds like metal.
- **SPACE:** a small room, **ROOM SIZE** is how large.
- **COMPRESS:** dense and even. **SATURATE:** warm to dirty. **MORE:** louder without peaks above full level.
- **OUTPUT:** how loud the effect is.

![The compressor and the limiter](screenshots/compressor.png)

**COMP / LIMIT:** both are off at first.

- **SIDECHAIN:** what the compressor listens to. MIX is the drums it works on. TRACK 1 to 16 is one drum, for example the kick, which then pushes the others down. Switch COMP off on the kick's channel, and the kick itself stays as loud as it is.
- **FREQUENCY:** the compressor listens only around this frequency, from 40 Hz to 14 kHz. At ALL it hears everything. The sound itself is not filtered.
- **THRESHOLD, RATIO, ATTACK, RELEASE, MAKE-UP** as usual. **MIX** below 100 % leaves some of the sound as it was.
- **LIMITER:** nothing gets louder than CEILING. GAIN pushes the sound into it.
- WORKS BY shows how much each of them turns down, in dB.

## Undo and reset

- **UNDO** and **REDO** on TRACKS take back the last changes and bring them again, up to 64 steps: steps, locks, lengths, patterns, the song, sounds, knobs, grooves, LFOs and the mixer. A turned knob or a played run of pads is one step, once you pause for half a second.
- They leave alone what you only look at or play with: the chosen drum and bar, mute and solo. Files are not touched either, so a deleted beat or groove of your own stays deleted.
- When you open a project, there is nothing to undo.
- The MPC's own UNDO key can't be used for this, because the MPC doesn't tell a plugin about it.
- **RESET** on the page SETUP puts all of Steg back to how it is when you add it new. Tap it, the key changes to SURE?, then tap it again. Without a second tap nothing happens, and after 4 seconds the question is gone. UNDO on TRACKS brings back the sounds, steps, patterns and settings. Your own beats, grooves and recordings stay.

## Load sounds (SOUNDS page)

- The picture in front of a line shows what it is: a drum kit in green, an instrument (piano keys), a folder or a sample. Kits come first, then the instruments. Steg can't load instruments. In a very big folder, some instruments may show the drum kit for a moment, until Steg has looked into the file.
- **EXPANSIONS**, where the page begins, lists all expansions from every drive with their names: the ones from the factory (on the MPC XL they are on the drive MPC Content), your own on the internal drive, and those on SD cards and USB drives. If the same one is on two drives, the drive stands behind its name.
- The pictures of the expansions show after the MPC has been restarted once, because the MPC reads a plugin's pictures only when it starts. The same goes for an expansion you add later. Restart from normal operation, not from controller mode. Steg keeps a copy of the pictures in the folder "Steg" beside "VST2 Plugins", so that they stay when you update it; if they are missing after an update, restart the MPC once more. Until then you see a folder. There is room for 127 pictures.
- **DRIVES** shows the drives instead: Internal, your cards and USB drives, and MPC Content. Tap a folder to open it, FOLDER UP goes back.
- Tap a kit or a sample to **listen** to it. After that, the main encoder moves through the list and plays each one. Nothing is loaded yet.
- MPC stopped: a kit plays its preview file, or its sounds one after another. MPC playing: you hear your own pattern with the new sounds.
- **LOAD** (or pressing the main encoder) keeps it. A kit (.xpm, or .xtd as in the factory kits) fills all 16 tracks from pads A01 to A16, a sample goes to the shown track. Your steps stay. Without LOAD, your old sounds come back when you leave the page.
- Copy-protected kits can't be loaded, even if their preview plays: only the MPC can open them. The page then says THIS KIT IS PROTECTED, or KIT PROTECTED? with the first characters of the content if Steg doesn't know it.

## Record a sample onto a drum (RECORD page)

Tap RECORD on the page SOUNDS, or press the button SOUND/REC below the screen again. The MPC gives a plugin like Steg no audio input, so the helper effect Steg Send brings the sound:

1. Make an audio track in the MPC. Choose its input there (for example Input 1/2 or USB) and set **Monitor to In**. With Monitor on Auto and the track not armed, no sound arrives.
2. Put **Steg Send** on this track and set its **Mode** to **RECORD**. The page RECORD now shows READY, and the level when something sounds.
3. Choose a drum in the list, then tap **REC** or press the main encoder. Tap it again to stop, up to 60 seconds. The recording is on the drum at once, and your steps play it.

- **Gain** (Q-Link 6) makes the recording quieter or louder, from -36 to +36 dB. The lights show the level after it: the red ones mean too loud. If the sound is already distorted at the input of the MPC, turn it down there: nothing in Steg can repair that.
- **AUTO LEVEL** sets the level for you, for example with a microphone. When the recording ends, Steg makes all of it as loud as it can be (-0.3 dB), at most 36 dB louder. It is the same amount from beginning to end, so nothing pumps, and a take that was too loud for Steg comes out clean. Gain then shows AUTO; it still counts for BY SOUND, so turn it up if a quiet voice doesn't start the recording.
- **Without AUTO LEVEL**, a limiter holds down only the peaks that are too loud (PEAKS LIMITED). A recording without such peaks stays as it is.
- **Fade In and Fade Out** (Q-Links 3 and 4) make a sound come and go softly, for example if it clicks because it begins at full level. They lie at Start and End and belong to the drum, not to single steps. The first 70 % of the turn go from 0 to 500 ms, the rest up to 5 s. The picture shows them, the file is not changed. If both are longer than the sound, they get shorter to fit. If the steps have a Length and end before End, Fade Out isn't heard. A new recording begins without fades.
- **CROP:** set Start and End, tap CROP, and this part becomes the sound. Start goes to 0 % and End to 100 %, so you can go on cutting from there. If steps lock Start or End, their values now count within the shorter sound.
- **NORMALIZE** makes the sound as loud as it can be. Start and End stay. If something loud lies outside of them, tap CROP first.
- CROP and NORMALIZE work with every sound on a drum, not only with recordings. They write a new file into `Steg/Recordings`; the old one is not changed.
- **MONITOR** lets you hear the input. It is off at first, so that a microphone is silent while Steg records it. The same switch is on Steg Send. Leave the track's own Monitor on In: that is what brings the sound to Steg. Set Steg Send back to SEND and the track is heard again as usual.
- **To sample another track** of the MPC, put a Steg Send with Mode RECORD on that track. Turn MONITOR on, or that track is silent.
- **Input:** STEREO, only LEFT, only RIGHT, or MONO (both together).
- **Starts:** AT ONCE. BY SOUND waits until something sounds, so there is no silence at the beginning. WITH BAR starts at the next bar line and also stops at one, for loops that fit. If the MPC is stopped, it waits for Play.
- **PLAY** lets you hear the drum from Start to End, once more to stop.
- **Start, End, Stretch** (Q-Links 1, 2 and 5) are the same as on the page Q-LINKS, so they can also be locked to steps. The part that plays is bright green in the picture. A new recording begins with Start at 0 %, End at 100 % and Reverse off. Stretch stays as you set it: set it to 1 BAR first, and every recording comes out one bar long.
- **UNDO** brings back the sound from before the last recording, CROP or NORMALIZE, REDO the new one. UNDO on TRACKS goes further back.
- **NAME** opens a keyboard over the page for the name of the drum's sound. The first letter begins a new name, DELETE changes the old one. The green keys write a whole word. DONE closes it. The file of a recording is renamed too. It keeps its number at the end, for example `Vox 0012.wav`, so that projects saved before then still find it. A sample from another folder keeps its file name and only has the new name in this project.
- The recordings are WAV files (24 bit) in the folder `Steg/Recordings` beside `VST2 Plugins`. Steg never deletes them. You find them on the page SOUNDS too.
- One Steg Send does one thing: SEND or RECORD. For both, use two of them. If several are set to RECORD, Steg listens to one of them until it stops.

## Steps and Q-Links

Hit a dark pad to set a step, tap a lit pad to clear it. Hold a pad and turn a Q-Link to lock the value to that step. With no pad held, the Q-Link changes the whole track.

The Q-Links have two layers. Switch with the key Q-LINKS on TRACKS or the keys on the page Q-LINKS, or press the button QL/SETUP below the screen again. This is the layout at the start, from left to right on the MPC XL:

- **1 - 16:** Bar, Tune, Probability, Condition, Velocity, Send 1, Send 2, Send 3, Length, Ratchets, Ramp, Start, Micro Timing, Stretch, Volume, Pan.
- **17 - 32:** Cutoff, Reso, Attack, Decay, Filter Type, Filter Env, Env Decay, Drive, Bits, Sample Rate, End, Reverse, Track Speed, Swing, Volume, Pan.

On MPCs with four Q-Links, the page shows Q-Links 1 to 4 in the top row, 13 to 16 in the bottom row, in the order of the four lights under the Q-Link button. On all others, 1 to 4 are at the bottom. LAYOUT looks different there, too: each row has four Q-Links at the left and eight parameters at the right, and the MPC's frame shows which four your knobs turn now.

**Your own layout:** tap LAYOUT on the page Q-LINKS, it opens over the page with the 16 Q-Links you were looking at. Turn a Q-Link or tap its place, then tap the parameter it should turn. The next place is chosen by itself. A parameter can be in several places, and FREE leaves one empty. The layout is saved with the project. A new Steg always starts with the factory layout. SAVE AS MY STANDARD keeps yours in a folder `Steg` beside `VST2 Plugins`, and LOAD MY STANDARD brings it into any project, FACTORY LAYOUT is the list above. The last two ask first. Your choice works at once. When you leave LAYOUT, Steg asks the MPC to read the names of the knobs again. If a knob still shows its old name, its value says which parameter it turns. The MPC records automation for the Q-Link, not for the parameter: if you change the layout, recorded automation moves the new parameter.

All of them except Bar, Track Speed and Swing can be locked to a step.

- **Micro Timing:** plays a step up to half a step early or late. With no pad held it moves the whole drum. MIDI notes move along. Right after Play, an early first step can only start on time.
- **Volume:** of the drum. Velocity is how hard a step is hit. The volume of the whole plugin is Master on the SETUP page.
- **Stretch:** makes the part of the sample between Start and End last 1/2, 1, 2 or 3 beats, or 1, 2, 4, 8 or 16 bars, at the tempo of the MPC and without changing its pitch. So a drum loop of any tempo fits. OFF plays it as it is. It can be locked to a step, and Tune still works: the length stays. After you turn it, change the tempo or load a sample, Steg needs a moment to work it out and plays the sample as before until then. Ringing sounds and voices stay cleanest with small changes.
- **Start, End, Reverse:** which part of the sample plays, and in which direction.
- **Cutoff** at OPEN means no filter, for all three types. **Filter Env** opens (+) or closes (-) the filter at the beginning of a hit, by up to 6 octaves, and Env Decay is how long that takes.
- **Bits, Sample Rate, Drive:** a rough, old-sampler sound and distortion. They come before the filter.
- **Stretch and slices:** set Start and End of the drum to the loop, and Stretch to its length. A step that locks only Start or End then plays its slice of the loop at the same speed. A step that locks another Stretch stretches its own part.
- **No clicks:** Start and End go to the next zero crossing of the wave by themselves. Every sound ends with a fade-out of 10 ms, very short ones with less. Where Start cuts into the sample, it also begins with a fade-in of 10 ms. With Start at 0 % the attack of the sample stays as it is. Turn Attack up from OFF to choose the fade-in yourself.
- **Attack:** OFF up to 2 seconds of fade-in. **Decay:** how fast the sound fades out after that, FULL = it plays to its end.

- **Length:** 1/8 of a step up to 16 steps, or RING OUT. Dark pads inside a long step glow faintly.
- **Ratchets:** spread evenly over the length. With RING OUT they share one step. **Ramp:** UP gets louder, DOWN gets softer.
- **Condition:** 2:4 means the 2nd of every 4 times the drum's own pattern plays. 1ST TIME and NOT 1ST count from Play.
- If the MPC's sequence is shorter than the pattern and loops, the pattern goes on.

Pad colours: amber = step, violet = step with a lock, green = held, white = playing now, dark red = behind the last step. While LENGTH waits: blue = inside, white = last step.

## LFO page

8 LFOs for all drums, and a list of up to 32 connections that says what they move.

1. Tap an LFO at the top. The four knobs at the left, Q-Links 1 to 4, set it: **Shape**, **Speed** (1/32 to 16 bars, in time with the MPC), **Begins** and **Phase** (where in its shape it starts).
2. Turn **Track / LFO**, **Parameter** or **Depth**. If this LFO moves nothing yet, that connects it, at first to the drum that is chosen on TRACKS. **ADD CONNECTION** lets the same LFO move one more thing.
3. The five knobs below, Q-Links 5 to 9, set the connection: **LFO**, **Track / LFO** (ALL TRACKS, one track or another LFO), **Parameter**, **Depth** and **Offset**. Tapping an LFO at the top always shows its own connection.

- **Begins:** WITH PLAY runs on freely, EACH BAR starts again with every bar, EACH HIT with every hit of the drum it moves. HIT, ONCE goes through its shape once and stays at the end.
- **Depth:** at 100 % the LFO goes through the whole range of the parameter, half of it on each side of your value. EXP FALL and EXP RISE only go up from your value (down with a negative depth). EXP FALL with HIT, ONCE is an envelope.
- **Offset:** moves the zero line of the curve up or down. At 0 %, a SINE on Pan swings from the middle to the left and to the right. With the offset as large as the depth, for example both at 50 %, it only swings from the middle to the right, with -50 % only to the left.
- Cutoff, Reso, Volume, Pan, Tune, the sends, Drive, Bits and Sample Rate move while the drum sounds. All others, also Micro Timing, Probability and Velocity, take the LFO's value at the moment the step starts.
- **An LFO can move another LFO:** turn Track / LFO past track 16 to LFO 1 to 8. Parameter then offers Speed (at 100 % between a quarter of the speed and 4 times), Depth (from nothing to twice as much), Phase, Shape and Offset. Depth and Offset change all that the other LFO moves. Two LFOs can also move each other.
- Several connections can move the same parameter. They add up. A locked step is moved around its locked value.

## Automation (AUTO page)

A curve moves a knob for you, over the whole pattern or the whole song. Press the button **LFO/AUTO** below the screen twice: first comes LFO, then AUTO. Each press changes between the two.

![The AUTO page while it records](screenshots/auto.png)

**Record a curve**

1. Tap **ADD**, choose a track and a parameter, then **BACK**. **ALL** or **SEVERAL** makes one curve for more than one track (see below). Or tap **LEARN** and turn the knob you mean, on any page.
2. Tap **REC**. If the MPC stands still, Steg counts four beats and plays by itself. If the MPC is playing, the recording waits for the next start of the pattern. With **COUNT-IN** off it begins at once and goes round exactly once.
3. Turn **Q-Link 1**, or the knob itself on its own page. Until you touch it, the old curve stays, and Q-Link 1 goes along with it: your turn begins at the value of the curve, without a jump.
4. After one pass over the whole length, the recording ends by itself, also with 130 steps or 128 bars. The last position of the knob never runs over the beginning. **UNDO** takes back the whole take.

With **ONE PASS** off (ROUND AND ROUND), the recording goes on until you tap STOP REC, and writes only while you move the knob. After a short pause the old curve counts again, and the next turn begins at its value there. So you can correct a single place.

**Draw a curve**

- **Q-Links 1 to 16** are the 16 steps of the bar with the green line. **<** and **>** choose the bar.
- **A finger** on the curve moves the part under it up and down. Tap the field between < and > to see only this bar: then each part is one step.
- **SMOOTH** rounds the curve off. **COPY BAR** and **PASTE BAR** take the shape of a bar to another one, also to another curve.

**The list**

- Tap a curve to choose it; the main encoder moves through the list. The light at its left switches it off and on.
- **CLEAR CURVE** empties the curve and keeps the parameter. **REMOVE** takes it out of the list.
- **PATTERN** shows the curves of the pattern. They are saved with it, like the groove, and are the same wherever the pattern plays. **SONG** shows the curves of the song: they belong to a place in the song and win there over the pattern's.

**Good to know**

- Up to 16 curves for each pattern, and 16 for the song (over its first 512 bars).
- A curve sets the value itself. Where nothing is drawn, your knob counts. The knobs on the pages don't move along.
- A lock wins on its step: violet marks below the curve show these steps. A curve for several tracks or for the song shows the locks of all tracks that follow it. LFOs move around the curve's value.
- A track's curve is as long as the track's own length and follows its own speed. All others are as long as the longest track.
- **One curve for several tracks:** on ADD, tap SEVERAL and the tracks you want, or ALL, then the parameter. All of them get the same value from it. If one of them has its own curve for the same parameter, its own one wins. It counts as one of the 16 curves.
- Values move four times per step, with a straight line between them. Large jumps stay jumps.
- **DOUBLE** on TRACKS copies the curves too. CLEAR TRACK removes the track's own curves (one that it shares stays), CLEAR ALL all of the pattern's. Loading a beat keeps them.
- LIVE and REC on AUTO don't run at the same time: starting one ends the other. STOP on the MPC ends the recording.

![Choosing a parameter](screenshots/auto-add.png)

## Recording with a count-in

The MPC tells plugins that it is playing while it is still counting in. Steg waits and starts with the recording. It can't see how your MPC is set, so set SETUP > **Count-In** to the same: **1 BAR** (as it comes), **2 BARS**, or **OFF** if you record without a count-in. **AUTO** tries to find out by itself. If Steg comes in one bar late, choose OFF.

## Hear the drums while Steg plays

- Choose a drum in the list, or load a sample: you hear it once, and the rest gets quieter for a moment, at most 1.5 seconds.
- SETUP > **PAD SOUND:** each pad you hit also plays the drum, as hard as you hit it and with the locks of the step. The song stays as loud as it is. On in a new Steg; projects keep the setting they were saved with.
- SETUP > **TRACK SOUND:** a drum that you choose plays once. Switch it off to choose drums silently, for example on stage. The pads and the steps sound as before. It is on in a new Steg and in older projects.

## Sends to the MPC

The MPC plays only the main output of a plugin instrument, so the sends need the helper effect Steg Send.

1. In the mixer, open Return 1 and put **Steg Send** in an insert slot before the reverb. Set it to Send 1.
2. On Steg's SETUP page, Send 1 should show STEG SEND IS THERE. Turn up Send 1 of a drum: you hear it through the reverb.
3. If the return stays silent, put Steg Send on an empty audio track instead. That track then plays the send.
4. For Send 2 and Send 3, add more Steg Sends on the other returns.
5. A Steg Send plays the sends of **all** Stegs in the project. That includes one whose track is muted in the MPC, because the sends don't go through the track. If more than one Steg runs, SETUP shows it beside SENDS, for example `2 STEGS`.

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
- SETUP > **COLOUR:** the colour of everything that plays or asks: PINK, ORANGE, BLUE or GREY. It is the same in all projects and changes at once. This manual says pink. A real recording stays red, and so do MUTE and SOLO with their red and yellow. The pads keep their own colours.
- SETUP > Pad Lights: Off leaves the pads alone. MPCe is for the pads of the MPC XL and MPC Live III, Standard for MPCs with one light per pad. If Steg knows your MPC, it lights pads with one light the right way in both settings, and the text beside it says which model it has found. Confirmed on the MPC XL, the MPC One+ and the first MPC Live.
- Do not record on this track while setting steps: the MPC would record the pad hits.
- The pads light up only while one of the plugin's pages is on the screen.
- If a project is saved while a pad is held, the unlocked values are saved, not the ones shown.
- Sample files stay where they are. If the drive is missing, the track name starts with "?".
- Stereo WAV files up to 60 MB. A sound's own envelopes, filter and effects from a kit are not copied, and only one layer per pad is used.
