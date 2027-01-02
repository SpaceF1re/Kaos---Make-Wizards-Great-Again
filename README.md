# KAOS LOOPS

A pattern groovebox for the M-VAVE FM-1, built the way the classic PC loop makers work: a channel rack of sixteen steps,
a piano roll, a graph of every step, patterns, a playlist, a mixer and a sample editor that finds the hits and cuts them.

![KAOS LOOPS: the title, the channel rack, the 303, the sample editor, the playlist, the mixer and the step graph](docs/banner.png)

**Status: beta, not yet run on an FM-1.** What has been checked, and on what:

| Checked | On |
|---|---|
| The FM-1's machine code gives the same sound, screens, lights and MIDI as this source built for a computer | a virtual FM-1 processor, `./unit.sh` |
| A sample sent by the loader page arrives, is saved, and is there after switching off and on | the same |
| SAVE with the power cut at each of its flash operations: every part comes back whole | the same, on a simulated flash chip |
| SAVE while a pattern plays leaves the sound as it was | the same |
| Installing over M-VAVE's V15 and four other firmwares, and each of them over this one | fm1-base's update loader on a simulated flash chip |

The virtual processor counts instructions and cache misses; it does not know the FM-1's exact timing. By its estimate the fullest
factory pattern takes a little over half of the processor. The USB and audio hardware and the other firmwares' own update loaders are not simulated.

**Play it now:** open [docs/play/index.html](docs/play/index.html) in a browser. It is one file and runs the firmware's own code.
The controls on one page: [docs/cheatsheet.html](docs/cheatsheet.html).

## Install

1. Save what you need from the firmware you have. [M-Flasher](https://github.com/jvitkauskas/m-flasher) can keep a copy of the whole flash.
2. Install `kaosloops-X.Y.fwsc` from the releases with M-Flasher or The Firmware Hub.
3. To leave, install any other firmware the same way, M-VAVE's V15 included. If it does not start, hold OCT- while switching on.

This firmware does not read other firmwares' projects. Its own songs and samples stay in the flash when you leave, in places of their
own, until another firmware writes there.

## The nine channels

| | Channel | What it is |
|---|---|---|
| 1-4 | KICK SNARE CLAP HAT | Synthesised drums, 7 controls each. A HAT step two or more long is the open hat |
| 5 | BREAK | Eight breaks and four places for your own samples, 16 slices each, with tempo sync, pitch, roll, tape stop, crush and filter |
| 6 | TB303 | Diode-ladder filter at twice the sample rate, accent build-up, slide, and the hardware mods |
| 7 | MC202 | The SH-101 voice: saw, pulse, sub, noise, four-pole filter, glide |
| 8 | JUNO | After the Alpha Juno 2: pulse-width-modulated saw, sub, stereo chorus, up to 4 voices. HOOVER is its first preset |
| 9 | OB-X | Two oscillators a voice, cross modulation, two-pole filter from low-pass to high-pass, up to 4 voices spread in stereo |

The eight breaks are Amen, Funky Drummer, Think, Apache, Impeach the President, Hot Pants, Synthetic Substitution and Hihache,
cut from recordings the author supplied: see [`breaks/`](breaks/README.md) for how to change them, and for the rights.

## The panel

| Press | Screen | Knobs: SELECT, ALGORITHM, PRESET, 1, 2, 3, 4 |
|---|---|---|
| SEQ | Channel rack | channel, pattern, sound, volume, pan, swing, tempo |
| EDIT | Piano roll | step, note, chord, length, velocity, slide, repeats (LFO held: chance) |
| EDIT again | Graph | step, lane, value, ramp, all, random, what MOD moves |
| EDIT again, on TB303 | The 303's programmer | place, pitch or time, set, accent, slide, pattern, tempo |
| ENV | The channel's sound | seven controls at once. LFO held: second row. SEL held: third row. ENV again: next row |
| ENV again, on BREAK | Sample editor | slice, start, end, loop point, loop mode, pitch, level. LFO held: sample, reverse, fade in, fade out, zoom, beats, link |
| GLO | Mixer | channel, pump, limiter, volume, pan, delay, room |
| GLO again | Channel settings | arpeggio, rate, range, gate, loop length, transpose, what MOD moves |
| FX | Effects | delay, room, pump, crush. LFO held or FX again: beat, filter, drive, limiter, width |
| ARP | Playlist | bar, track, pattern, insert or remove a bar, loop start, loop end, tempo. ARP again: song or pattern mode |

- **Rack:** the white keys are the 16 steps, black keys 1-9 choose the channel, 10 mutes it, 11 shows steps 17-32.
- **HOME:** the keys play notes instead. OCT- and OCT+ move them. On BREAK the white keys play the slices and the first black key the whole loop.
- **REC:** records what you play. Stopped, each note goes into the next step. While the pattern plays, a sound knob you turn is
  recorded into the steps as automation, one control a channel.
- **SEL + REC:** undo; again, redo.
- **Graph:** hold several white keys to change those steps together. Lanes: velocity, pan, shift, modulation, chance, repeats,
  length, note.
- **Playlist:** 4 tracks of 64 bars. White keys put a pattern in, black keys 1-4 mute the tracks, 5 and 6 set the loop, 7 clears it.
- **Mixer:** white keys 1-9 mute, black keys 1-9 solo.
- **FX:** hold white keys 2-9 for 1/4, 1/8, 1/16 and 1/32 repeats, half speed, reverse and two gates.
- **SEL + white key:** fill 2, fill 4, fill 8, shift left, shift right, random, clear, copy, paste, clone the pattern,
  length 16, length 32, transpose down, transpose up, new song, factory song. The last two ask for a second press.
- **SAVE:** the song, the sounds and all 16 patterns. The light is on when something is unsaved.

A velocity of 110 or more is an accent.

## Samples

The editor shows the wave with its slices. START, END and LOOP move the points of a slice, or of the whole loop: turn SLICE past
the last one. A slice plays once, loops, goes back and forth, or runs through to the end.

Hold SEL for the tools: find the hits (big, mid, all), an even grid of 4, 8 or 16, cut, join, slices to steps in order,
backwards or shuffled, even out the levels, reverse, crop the loop, reset, delete.

**Your own:** open `docs/play/index.html`, choose an audio file, drag over the part you want and send it to the simulator or, in a
browser with MIDI, to the FM-1 over USB. The four places share 5.5 seconds. The hits are found when it arrives. SAVE keeps it.
The finder listens for sudden rises in level. It is made for drums; sounds with soft starts need the grid or a cut by hand.

## The 303, all of it at once

All 21 controls are on one screen. Seven move together from the panel, and all 21 from a MIDI controller.

| Row | Controls |
|---|---|
| Knobs | TUNE, ACCNT, DRIVE, CUT, RESO, ENV, DECAY |
| LFO held | SLIDE time, ACDEC accent decay, SWEEP accent sweep, SOFT attack, VCFFM filter FM, TRACK, SUB oscillator |
| SEL held | WAVE saw to square, MUFFL, RANGE into self-oscillation, SUB-2 two octaves down, AMPDC, THIN, DRIFT |

**Its own programmer** works as on the original: the pitches are one list, the times another. In PITCH, the thirteen keys
from the fifth white one on are C to C; the four white keys at the left are DOWN, UP, ACCENT and SLIDE for the note just
entered. In TIME, the first three white keys say NOTE, TIE or REST for each step, and the pitches fall on the notes in
order. The last white key goes back a place; the one before it changes list.

## MIDI

Channels 1-9 are the nine channels; any other plays the one on the screen. CC 20-40 are a channel's sound controls in
screen order, CC 7 volume, 10 pan, 91 room, 93 delay. It sends clock, and follows clock and start/stop over USB or TRS.

## Build and release

`./test.sh` runs the tests, `./web.sh` builds the browser version, `./build.sh` the FM-1 package,
`./unit.sh` the tests again on that package's machine code, `tools/pictures.py` the pictures in `docs/`.

A tag makes a release: `git tag v0.1 && git push origin v0.1`. GitHub builds, signs and publishes it, and The Firmware Hub picks it up.
**Actions > release > Run workflow** makes the same package without a release.

## Licence and credits

[MPL-2.0](LICENSE). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and
[felucca-bsp](https://github.com/hugelton/felucca-bsp) by Leo Kuroshita (Hügelton Instruments), both MPL-2.0. FL Studio, TB-303,
SH-101, MC-202, Alpha Juno, OB-X and FM-1 are their owners' names, used to say what inspired what. Not affiliated with any of them.
