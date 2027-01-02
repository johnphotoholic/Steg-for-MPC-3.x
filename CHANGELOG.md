# Changes

## 1.3.2 (January 2027)

Projects from 1.3 keep working. All pages and Q-Links are where they were.

- **LIVE with 16 TRACKS:** each pad now plays its own track on this page with LIVE off, too (#8). It only plays then and writes nothing. Before, the pads set steps in the chosen track. ONE TRACK and all other pages are as before.
- **MIX/FX:** the new key PADS chooses what the pads do on these four pages: STEPS, as before, or MUTE, each pad mutes its own track (#10). The pads show it: red = muted, yellow = solo, green = plays.
- **SETUP:** the new key TRACK SOUND. Switch it off to choose tracks silently (#9). It is on, as before.
- **MPCs with four Q-Links:** LAYOUT is arranged anew, so that the MPC's orange frame no longer crosses its keys (#4). Each row has four Q-Links at the left and eight parameters at the right, and the frame shows which four the knobs turn. This is not confirmed on such an MPC yet. The change of 1.3.1 did not help. On MPCs with 16 Q-Links, LAYOUT stays as it was.

## 1.3.1 (January 2027)

Projects from 1.3 keep working. All pages and Q-Links are where they were.

- **Loop bars on TRACKS:** two quick taps on a bar key, and only this bar plays. Add more bars the same way, for example 2, 3 and 5. Two arrows around the number show it. A tap on the display BARS ends all loops. Patterns, the song and the project stay whole.
- **TRACKS:** a frame around the shown bar while it plays.
- **LIVE:** the new key PADS chooses what the pads play: ONE TRACK, as before, or 16 TRACKS, each pad its own drum. Both are recorded.
- **BEATS and GROOVE:** the lists look like a display, and the chosen row is always green.
- **New colours:** what plays, what asks SURE?, LIVE, PLAY SONG and ALL are pink now. Steps with a lock are violet, on the pads and on AUTO. Recordings, MUTE and SOLO keep their colours.
- **Your colour:** choose PINK, ORANGE, BLUE or GREY on SETUP. It counts for all projects.
- **SETUP** is arranged anew, with the three sends below each other. RESET asks SURE? like all other keys.
- The Q-Link for the bars no longer jumps by 3 or 4 bars when you turn it back just as its knob returns to the middle (#4). While it rests, it no longer reports itself to the MPC all the time.
- **MPCs with four Q-Links:** the MPC's orange frame should no longer stay visible while LAYOUT or the keyboard for names is open. This is not confirmed on such an MPC yet.

## 1.3 (January 2027)

1.2.6 to 1.2.9 were test builds. They were not published.

**Start a new project for 1.3.** The MPC saves with each project what the Q-Links turn, by the place of the page. The pages have new places in 1.3, so in a project from 1.2.5 or older, the Q-Links turn the wrong things on several pages. Finish such a project with 1.2.5. From this version on, we take care that your projects keep working after an update.

- **Six buttons below the screen instead of eight:** TRACKS, SONG/GRV, SOUND/REC, LFO/AUTO, MIX/FX, QL/SETUP. All of them fit on the screen, so the main page TRACKS is always one press away. GROOVE is now with SONG and BEATS, and SETUP with Q-LINKS, at the last place. All pages and functions are still there.
- **Keys that lead straight to a page:** RECORD and M GROUPS on SOUNDS, and SETUP on Q-LINKS.
- **Fewer pages to step through:** GROOVE is one page now. Its keys DEPTH, VELOCITY and TIMING choose what the 16 Q-Links turn, and the knobs follow. RENAME and NAME open their keyboard over the page, like the number pad of LENGTH. So does LAYOUT on Q-LINKS, which begins with the 16 Q-Links you were looking at. RESET has no page any more: it is a key on SETUP that changes to YES, and a second tap resets.
- **SONG:** the key SONG is now a large key that says what plays: PLAY TRACKS (green letters) or PLAY SONG (red). There are no keys between SONG, BEATS and GROOVE, the button SONG/GRV below the screen leads through them.
- **SONG:** mute and solo are only on the 16 keys of the screen now. The pads stay dark on this page and do nothing, so they can no longer be mixed up with the steps on TRACKS.
- **Name of a track:** two quick taps on a drum in the list on TRACKS open the keyboard for its name, with words like Kick and Snare. CLEAR brings the name of the sample back.
- **GROOVE:** two lists now, the styles at the left and their grooves at the right. NO GROOVE is at the very top, MY GROOVES below it. NEW GROOVE begins an empty one, and SAVE AS NEW never writes over a groove of Steg.
- **COUNT-IN on LIVE:** a new key on the page LIVE. Steg counts four beats before the beat plays and your hits are written. If the MPC is already playing, LIVE begins with the next bar. It is on, and the key switches it off.
- On the page GROOVE, the Q-Links are called Groove 1 to 16. To record a groove with the automation of the MPC, use the parameters Groove Depth, Groove Vel and Groove Time.
- Green letters are only on keys that show a state. FOLDER UP, PAGE and TRACK on the page SOUNDS and PLAY on RECORD and BEATS are white now, like all others.
- **Manual:** a new overview of what belongs to a pattern, to the song and to the whole project.
- **ALL / TRACK:** moving the switch changes nothing any more. Before, all drums got the length of the longest one as soon as you switched to ALL. Now every drum keeps its length until you change LENGTH with ALL.
- With ALL, DOUBLE makes each drum twice its own length. A step set behind the end makes only its drum longer. PASTE BAR leaves a drum alone that did not have the copied bar.
- Restart on the page SETUP works with both positions of the switch.
- Projects and patterns that were saved on ALL sound as before: all drums have the same length, and Restart is OFF.
- **The Q-Link for the bars no longer gets stuck.** When you turned it fast through bars with many steps, it could stand still for a moment and skip bars. The screen also shows the new bar sooner, and a short pause while you turn slowly no longer loses the clicks before it.
- **Values no longer jump back while you turn a Q-Link** (#4). This concerned parameters with few choices, such as Bits, Length, Ratchets and Swing, when a knob was turned on and then faster.
- **MPCs with four Q-Links:** on the page Q-LINKS, the top row now belongs to the first light under the Q-Link button, the bottom row to the fourth (#4).
- If LEARN PADS was switched on while a pad was held, the step stayed held. Now it is let go.

## 1.2.5 (December 2026)

1.2.3 and 1.2.4 were not published. The change of 1.2.3 is listed below.

- **CROP** on the page RECORD: the part between Start and End becomes the sound.
- **NORMALIZE** makes a sound as loud as it can be without distortion.
- **FADE IN and FADE OUT** for each drum on the page RECORD, against clicks or as an effect: from 0.1 ms to 5 s, with most of the turn for the first 500 ms. The picture shows them.
- **AUTO LEVEL** sets the level of a recording by itself, for example with a microphone.
- **A limiter** holds down peaks that would be cut off in a recording. Before, they were distorted.
- Steg needs less computing time than 1.2.2, about a tenth less with all drums playing.
- The knobs on RECORD are in a new order: Start, End, Fade In, Fade Out, Stretch, Gain. The Q-Links on this page follow it.
- **LFO and AUTO** no longer have a key to each other, because it looked like a function. The button below the screen is called LFO/AUTO now: each press changes between the two.
- **AUTO, one curve for several tracks:** ADD has the keys ALL and SEVERAL. All chosen tracks follow the same curve; a track's own curve wins over it.
- **AUTO, recording without a jump:** the knob goes on from the value that the curve has at that moment, also after a pause with ROUND AND ROUND.
- **PUNCH ALL** in the MIXER moves all 16 PUNCH levels together and brings them back exactly. It can have a curve.
- **The pink marks for locks on AUTO** also show for curves of several tracks and of the song. A lock still wins on its step.
- **Two lights in the MIXER** show if the compressor and the limiter are on.
- **Q-LINKS on MPCs with four Q-Links:** the frame lies around the row that the knobs turn. Before, rows 1 to 4 were mirrored (#4). The frames on LFO and RECORD fit their knobs, too.
- **TRACK instead of DRUM** on AUTO, LFO, Q-LINKS and in messages, because a track is not always a drum. Saved projects stay as they are.

## 1.2.3 (December 2026)

- **Pad lights on more MPCs:** Steg finds out which MPC it runs on and lights the pads with the number of that model: MPC One, One+, Live, Live II, X, Key 61 and Key 37. Before, only the MPC XL, Live III and One (Gen 2) got the right one. Confirmed on an MPC One+ (#3), not tried on the others yet.

## 1.2.2 (December 2026)

1.2.1 was not published, its changes are listed below.

- **AUTO: automation.** A new page under LFO. Choose a knob, tap REC, and Steg counts in, plays the whole length once and writes down how you turn it. Then it stops by itself, so the beginning is not overwritten. Or draw the curve with the Q-Links or a finger.
- Up to 16 curves for a pattern and 16 for the song: every setting of a drum that can be locked, its swing and groove depth, its fader and PUNCH level, PUNCH, the compressor, the limiter, the LFOs and the master volume.
- Curves of a pattern are saved with it. Curves of the song belong to a place in the song, and win there. A lock wins on its step.
- **LEARN:** turn a knob anywhere in Steg, and it gets a curve.

## 1.2.1 (December 2026)

- **LENGTH takes a number:** double tap LENGTH, and the bar keys become a number pad. Type up to four digits (1 to 2048 steps) and tap OK. Before, only one digit was possible.
- **LIVE switches FOLLOW on**, so the bars and the pads show where Steg is. When LIVE ends, FOLLOW is as it was before.
- **NOTE REPEAT with swing or a groove** sounds the same while you hold the pad as when it plays again.
- **STOP on the MPC ends LIVE**, also when only Steg was running.
- The lights LIVE and SONG are inside the heart monitor again.
- Messages that were cut off are shorter now, for example on RENAME.

## 1.2.0 (December 2026)

1.1.3 to 1.1.9 were not published. Everything here is new since 1.1.2.

New:

- **LIVE: play the steps in.** The LIVE key on TRACKS opens a page of its own. Switch LIVE on, and Steg runs, even without PLAY. Any pad plays the chosen drum and sets a step where Steg is, with the velocity of the hit. With a metronome, QUANTIZE from 1/4 to 1/32 and triplets, or OFF for your own timing. UNDO takes back a whole take.
- **NOTE REPEAT on the LIVE page:** hold a pad, and the hits go on at the rate you choose. What is faster than the steps becomes ratchets.
- **MIXER:** a page with 16 faders, SOLO and MUTE, and three effects on the way out. **PUNCH** is a drum effect with a send for each drum: attack, sustain, boom, shack, shift, space, compress, saturate and more. The **compressor** can listen to one drum (sidechain) or to one frequency, and each drum can be left out. The **limiter** is last.
- **UNDO and REDO** on TRACKS, up to 64 steps, for nearly everything in Steg.
- **The bar keys on TRACKS show their steps:** a small picture of all 16 drums and 16 steps, so you find the bar with the fill at a glance.
- **Every pattern has its own groove.** CREATE PATTERN and UPDATE store the groove with the steps: velocity, timing, Amount and the depth of each drum. EDIT brings it back to the page GROOVE, and the song plays each pattern with its own.
- **An LFO can move another LFO:** its speed, depth, phase, shape or offset. The LFOs come after the drums in Drum / LFO on the page LFO.
- **SONG shows which drums play:** while the song plays, the light in the key of each drum softly lights up with its hits, so you know what to mute or solo.
- **TRACKS and LIVE show the active groove** at the top right.
- **Stretch up to 8 and 16 bars.** On a Q-Link, each value has the same share of the turn.
- **More kits load:** the kits of expansions that come with the MPC, such as Lo-Fi Breeze, and kits whose pads play pieces of one long sample. If a kit is copy-protected or unknown, the message says so.
- **RESET** on the second page of SETUP makes Steg as new.
- Every key looks pushed in for a moment when you tap it.

Changed:

- **8 buttons below the screen:** TRACKS, SONG, SOUNDS, Q-LINKS, LFO, GROOVE, MIXER, SETUP. SETUP has a button of its own again. The MPC scrolls with < and >.
- **TRACKS** is tidier. It shows 8 bars at once, with the arrows for the next 8 right below them. The heart monitor and the logo line up with the bars. LIVE, UNDO and REDO stand beside CREATE PATTERN, and the key Q-LINKS beside STEP COPY.
- **ALL / TRACK** is a key now instead of a lever, and a new Steg starts with TRACK: what you do is for the chosen drum. Everything that follows the key lies in one tray with a glowing edge, green for TRACK, orange for ALL. Projects keep their setting. When you switch to ALL, the longest drum sets the length for all.
- **LENGTH** shows the number of steps: tap it and turn the main encoder. Hitting a pad as the last step still works.
- **CLEAR TRACK / CLEAR ALL** is a new key in the tray: all bars of the chosen drum, or of all 16, with length, speed and swing. It asks first. With ALL, so do CLEAR BAR and CLEAR LOCKS.
- **CLEAR BAR** only clears the bar. Speed and swing stay.
- **PAD SOUND is on in a new Steg** and after RESET: you hear a drum when you set its steps. Projects keep the setting they were saved with. Only projects from 1.0.6 and older, which had no PAD SOUND yet, open with it on.
- **Q-Links:** Probability and Condition are now in the first layer, on 3 and 4. Attack and Decay moved to 19 and 20. Your own layout and saved projects stay as they are. In an existing project, FACTORY LAYOUT brings the new one.
- **SOUNDS:** FOLDER UP goes back to the folder you came from, no longer to the top of the list.

Fixed:

- What you do with ALL is still there when you go back to TRACK, for example a bar pasted behind the end of a drum.
- **Pictures of expansions stay after an update:** Steg keeps a copy in the folder "Steg" beside "VST2 Plugins" and puts it back. The update to this version itself may still need a second restart of the MPC, because there is no copy yet.
- A picture no longer disappears because its file was changed, can't be read for a moment, or its drive has another name.

Projects from 1.1.2 sound as before: their patterns get the groove of the project, and the mixer changes nothing until you use it. Before you go back to an older version, keep a copy of your project. 1.1.2 plays all patterns with one groove again and knows no mixer, a connection from LFO to LFO moves drum 16 there, and a project with a Stretch of 8 or 16 bars doesn't open in it.

## 1.1.2 (29 December 2026)

1.1.1 was not published. Everything here is new since 1.1.0.

New:

- **BEATS:** 150 ready-made drum beats of 1 to 8 bars in 20 styles, on the second page of the SONG button. Listen, load, or store them as a pattern. Your own beats can be saved.
- **GROOVE:** a page of its own with 73 grooves, an editor for velocity and timing, Amount, and a depth for each drum. The steps stay as they are.
- **SOUNDS** begins with all expansions of all drives in one list, with their names and pictures. The pictures show after the next restart of the MPC.
- Steg has pictures in the MPC's list of instruments and in TRACK EDIT.

Changed:

- **TRACKS** has a new order: COPY BAR, PASTE BAR, CLEAR BAR and CLEAR LOCKS stand in one line with the switch ALL / TRACK that they follow, in a frame of their own. STEP COPY is below.
- **ALL / TRACK** is one switch now, and also counts for speed and swing.
- **CLEAR BAR** also sets speed and swing back. CLEAR ALL is gone.
- **Main encoder on TRACKS:** first press mute, second solo, third back to normal, however slowly or quickly you press.
- **SETUP** is the second page of the LFO button, GROOVE has its place.
- The keys on TRACKS have clearer names and bigger letters, and the foil is off the heart monitor.

Fixed:

- The expansions of the MPC XL's own drive are found.
- The MPC could crash when a Steg with Stretch was removed.

Projects from 1.1.0 open in 1.1.2.

## 1.1.0 (29 December 2026)

New:

- **RECORD:** sample straight onto a drum, from the MPC's inputs or from another track. With level meters, a picture of the wave, Gain, UNDO and MONITOR. It uses Steg Send in its new Mode RECORD.
- **Stretch:** the part of a sample between Start and End lasts exactly 1/2 beat up to 4 bars, at the MPC's tempo and without changing its pitch. For each drum, or for a single step.
- **Names:** a keyboard on the screen names your sounds and your patterns.
- **Solo in the song:** a drum of a song part can be muted or solo.
- **Count-In:** Steg waits for the MPC's count-in when you record.
- **PAD SOUND:** hear a drum when you set its steps, as hard as you hit the pad.
- Choose a drum or load a sample while Steg plays: you hear it once, and the rest gets quieter for a moment.
- **Offset** for each LFO connection.

Better:

- Start and End go to the next zero crossing, and every sound ends with a short fade, so nothing clicks.
- The bar knob no longer stops on the way.
- On the LFO page, a tap on an LFO also chooses its own connection.
- SETUP is tidier, COPY is beside PASTE, and Steg Send is green like Steg.

Projects from 1.0.6 open in 1.1.0. Before you go back to an older version, keep a copy of your project: older versions don't know Stretch, names and solo.

## 1.0.6 (28 December 2026)

First public release, with Steg Send 1.0.6.

## Before the first release

- 1.0.5: MIDI out on channel 10 plays pads 1 to 16 of Akai's factory drum kits. The switch CLASSIC PADS is for older kits.
- 1.0.3: a green frame round the whole song, and the list of patterns shows the speed.
- 1.0.2: speed and swing for each drum, swing for each part of the song.
- 1.0: the heart monitor, and a new Steg starts empty.
- 0.9: loops in the song.
- 0.8: patterns and song, LFOs, micro timing, your own Q-Link layout.
- 0.5: mute, solo and mute groups.
- 0.4: MIDI out and factory kits.
