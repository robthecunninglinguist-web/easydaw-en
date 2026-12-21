# EasyDAW

> This is an English build of [komak1983/easydaw](https://github.com/komak1983/easydaw) (CC0), translated from v1.7.1.

> **SmplTrek / Enaga app developers, read this first:** [docs/DEVELOPERS.md](docs/DEVELOPERS.md). On this unit the processor's cache (256 KB for code and data) is the limit, not the arithmetic: what we learned removing EasyDAW's clicks, and how to measure it in the emulator. And the trick that halved the processor load: build your audio loops with TI's free compiler (cl6x), which GitHub Actions can download on its own ([how](docs/DEVELOPERS.md#loops-give-the-hot-ones-to-tis-compiler)).

<p align="center"><img src="docs/img/ecran-ouverture.png" width="256" alt="EasyDAW's opening screen: a drawn groovebox and the name EASYDAW"></p>

A groovebox that is **simple to start, deep to explore**, for the **Sonicware SmplTrek** running the [Enaga](https://github.com/seawaffle/enaga) firmware (v1.0.0 or later).

- **Simple to start**: pads, steps, **PLAY**. A beat is running within seconds, with no menus to dig through.
- **Deep to explore**: every sound is live synthesis (analog drums, basses, pianos, pads, voices recorded with the mic), and every setting can be modulated all the way and recorded step by step. Enough to write real songs.

- **7 tracks**: drums (6 kits), three interchangeable instrument tracks with adjustable presets (basses, pianos, pads), plus 3 mic tracks (**SPLIT**, **KEY**, **LOOPER**).
- **Sequencer**: up to 4 blocks of 1 to 4 bars, 1 to 64 steps per bar, step-by-step automation, 64 songs on the SD card (4 banks of 16), undo / redo (12 levels). Real-time .wav export (`FUNC + REC`, then `PLAY` to start, `STOP` to finish).
- **Sounds**: 80s-style analog drums with resonators (toms, claves, triangle, bowl...), basses, pianos (including **GUITAR** as a plucked string, kalimba and marimba as resonators), pads and winds, plus an 8-bit group.
- **Light**: since 1.7.0, the heaviest sound code goes through the compiler from Texas Instruments, the processor's maker. On the unit, the same kind of song (4 tracks and lots of effects turned up) takes **half the processor**: the first 4 tracks run at 10 to 15 %.
- **Master & effects**: filter, mangle, dub, **pump** (dance effect on every beat), **comb** tuned to the song's note, **repeat** (replays a slice of the sound at 1/2, 1/4… down to glitch), scales.

| Sequencer: drums | Sequencer: piano | GLOBAL (F7) |
|---|---|---|
| ![The drum grid playing: velocity in light or dark, rolls as teeth](docs/img/ecran-batterie.png) | ![The piano: each long note draws a line to its end](docs/img/ecran-piano.png) | ![GLOBAL: the 7 tracks and their steps, the playhead](docs/img/ecran-home.png) |
| **The TRACK menu, group C (the same on every track)** | **GLOBAL, group D: the pump** | **Picking sounds, by family** |
| ![TRACK menu C: COMPRESS, PUMP, CHOP, AUTOPAN on knobs A-D](docs/img/ecran-piste.png) | ![GLOBAL A: SCALE, NOTE, COMB, COMB NOTE](docs/img/ecran-global-couleur.png) | ![A drum pad held: the snares of every kit](docs/img/ecran-sons.png) |

![Who does what: the top row picks the track, the bottom row plays, and the main keys](docs/img/commandes.svg)

---

## Install

1. On the [Releases](https://github.com/komak1983/easydaw/releases) page, download **easydaw-carte-sd.zip** (under "Assets"), then unzip it.
2. Copy the `ENAGA` folder to the root of the SmplTrek's SD card (if it already exists, accept the merge).
3. On the unit (with Enaga 1.0 or later), pick **EASYDAW** in the menu.

(The `EASYDAW.ENA` file on its own is for Enaga's Apps page; by hand, it must be named `APP.ENA` in `ENAGA/APPS/EASYDAW/`.)

---

## Quick start

1. **Pick a track**: the 7 top pads (`TRK 1` to `TRK 7`). TRK 1 = drums, TRK 2 to 4 = instruments, TRK 5 to 7 = mic.
2. **Play**: the 8 bottom pads play the sounds (drums) or the notes (instruments, always in the scale).
3. **Place notes**: `▲ / ▼` picks the row (the sound or the note), then `STEP 1-16` places or removes the note on that step.
4. **Listen**: `PLAY` starts, `STOP` stops.
5. **Change sound**: `F8` (pencil) opens the track's sound list; `▲ / ▼` to pick, `OK` to keep. A new instrument comes with its own settings (`SYNTH` menu); the track's notes and effects stay. Tapping a `TRK` shows that track's sequence; tapping it again opens its menus and steps through them: `TRACK`, `SYNTH`, `MIDI`. Holding `TRK` closes the menus and goes back to the sequence.
6. **Record what you play**: `REC` then `PLAY`; pads and turned knobs are kept in the song.
7. **The whole song**: `F7` opens `GLOBAL` (the 7 tracks, muting a track, song effects). `F3` shows the help for the current screen.

---

## The 7 tracks
**Tracks 2, 3 and 4 are interchangeable**: each can play any bass, piano or pad sound. At first they are loaded with bass, piano and pad; to change, pick the track then `F8`: the list holds every sound of the three instruments.

| Track | Colour | Role | Details |
|---|---|---|---|
| **TRK 1 — DRUMS** | Red | 8 sounds, 6 kits (`F8`) | each pad can take a sound from the mic (hold `REC`, then tap the pad) |
| **TRK 2 — BASSES** | Orange | Bass synth (at first) | 6 sounds (`BASS`, `ACID`, `SOFT`, `PLUCK`, `UPRIGHT`, `TUBA`) and 3 8-bit sounds at the end of the list (`8B SQUARE`, `8B WAVE`, `8B STAIRS`), glide available; `UPRIGHT`: `SLAP` above 60 % = bow |
| **TRK 3 — PIANOS** | Yellow | Percussive / chords (at first) | 7 sounds (`PIANO`, `RHODES`, `CLAVINET`, `BELLS`, `MARIMBA`, `KALIMBA`, `GUITAR`), 8 notes at once |
| **TRK 4 — PADS** | Green | Held sounds / chords (at first) | 8 sounds (`PAD`, `STRINGS`, `ORGAN`, `CHOIR`, `FLUTE`, `CLARINET`, `OBOE`, `SAX`), 6 notes at once |
| **TRK 5 — VOICE SPLIT** | Sky blue | Sliced voice | Mic (pad held + `REC`, max 6 s), 8 automatic cuts at the attacks |
| **TRK 6 — VOICE KEY** | Blue | Voice on the keyboard | Mic (pad held + `REC`, max 6 s), 8 notes, granular (`GRAINS`, `CLOUD`) |
| **TRK 7 — VOICE LOOPER** | Purple | 7 mic loops (16 s) + pad 8 = **SONG** (up to 3 min, played in full) | Mic (pad held + `REC`); a recording from F4 can also be loaded onto a pad; colour states: red (REC), yellow (playing), white (ready), off (empty) |

At the top of the screen, next to the tempo, an icon shows the active track.

---

## Rules that apply everywhere

- **Scope of a setting**: a knob alone acts on the active track or context. **Hold a `STEP`** + turn a knob = set that step only. On the drums, **hold a pad** + turn = set that sound only.
- **Automation**: active in `REC` during playback (an `auto` mark on animated parameters). Without `REC`, turning a knob clears its motion (`AUTO CLEARED`).
- **Clearing (`CLR`)**: 1 press = the active row (on `GLOBAL`: the 4 knobs' automation); 2 presses = the track's automation (the song's); long press = all the notes of the bar shown (every row), after a question (`OK` = yes, any other key = no). Settings are reset group by group: hold `A`-`D`. In the lists (songs, sounds, recordings), long press = delete, with the same question. `FUNC + CLR` undoes, `FUNC + OK` redoes.
- **Mute / Solo**: in `GLOBAL` (`F7`), tapping `TRK` mutes/unmutes, holding `TRK` = SOLO: you only hear that one, even if it was muted (holding it again, or tapping a `TRK`, ends the solo and brings back the earlier mutes). Mute and solo are played live: they are not recorded. They stop the track's sequencer: the pads still play. A muted track is white (the tracks have rainbow colours). A dotted line under the name shows that another track is muted or soloed.
- **Stop a single note**: pad held + `STOP` pauses it; pad held + `PLAY` restarts it; `PLAY` alone restarts everything.

---

## Essential controls

| Key / gesture | Action |
|---|---|
| **8 bottom pads** | Play the chosen track's sounds/notes (in the chosen scale, no wrong notes). A pad lights up brightly at the start of the note and stays lit while it sounds. A pad that hits twice (a graze then the real hit, less than 30 ms apart) plays only one note: it rises in 3 ms to the stronger velocity, without a click. A tiny echo of the same pad right after a hit is ignored. "ARP" at the bottom of the screen: the arpeggiator is on, a held note repeats |
| **▲ / ▼** | Pick the row (the sound or the note) without playing |
| **STEP 1–16** | Place or remove the sound/note on the step |
| **STEP held: step editing** | The sequence stays on screen: the held step is framed, the title says `EDIT`, and the 4 choices are at the bottom. Right away: **▲ / ▼ = `VELO`** of the note (by 10; held, it scrolls) and **◀ / ▶ = `GATE`** (one step per press); you see the note get lighter or longer. Then **press a letter** to open its page (a white letter = one press opens its page; the title says which): **A `NOTE`**: A `PITCH`, B `NUDGE` (the note moves up to half a step before or after its step; it moves in the grid), voices: C `START` and D `END` (where it reads in its sound). **B `REPEAT`**: A `ROLL` (number of hits), B `GATE` (over how many steps, 1 to 16), C `SLOPE` (the hits fall or rise); drums, bass, piano, pad. **C `ROW`** (the chosen row, in the bar shown): A `STEP` (how many steps; a shorter row loops: polyrhythm), B `STRETCH` (the row fitted to the bar, up to 32 steps, 64 on the drums; 12 = triplets), C `SHIFT` (one step per notch, what falls off comes back on the other side), D `MIRROR` (the last step becomes the first). **D `BAR`** (every row of the bar shown, with their settings): A `SHIFT`, B `TRANSPOSE` (every note moves up or down one note of the scale; the top one wraps to the bottom an octave higher; drums and voices: the sounds change row), C `MIRROR` (in time), D `UP/DOWN` (the highest note becomes the lowest). Let go of the STEP: done. In a chord, only the note of the chosen row (▲▼ before holding the STEP, or tap its pad) changes. `CLR` clears the step's settings |
| **Track PITCH / GATE / VELO** (`MIDI` menu, A) | Act on every note without clearing them: each note keeps its pitch, length and velocity (recorded with it). `PITCH` transposes, `GATE` multiplies the lengths (0 = as they are, -8 = half, +8 = double), `VELO` sets the level. These three knobs are not recorded as automation |
| **◀ / ▶** | Alone: free. STEP held: the note's `GATE` (a row's number of steps and stretch are on the `ROW` page) |
| **FUNC + ▲ / FUNC + ▼** | Copy / paste: `FUNC + ▲` copies the bar shown, `FUNC + ▼` pastes it onto another bar of the track. On `GLOBAL`, the same with blocks |
| **2 keys under the screen** | Change bar (1 to 4); on `GLOBAL`, pick one of the 4 blocks |
| **Bottom line** | The song's 4 blocks: lit = the block being edited (also the one playing), grey = active block, dotted = muted block. A block requested during playback blinks until it starts |
| **OK** | On the empty page after the last bar: adds a bar; on the last one: removes it |
| **TRK** | Picks the track and shows its sequence; tapping it again opens its menus, then steps through them: `TRACK` → `SYNTH` → `MIDI`; held: closes the menus |
| **2 black keys (OCTAVE)** | Change the pads' octave; drums: steps 17 to 64 of a stretched row |
| **VALUE** | The track's mix: turned, the volume (the overall volume = the unit's VOLUME knob; on `GLOBAL`, VALUE does nothing); pushed: VOLUME, PAN, LOW, HIGH on A-D |
| **A–D outside a menu** | Free: turn a setting in a menu, then `FUNC + A` (B, C, D) puts it on that knob |
| **F3 / F4 / F7 / F8** | `F3`: screen help; `F4`: songs; `F7`: `GLOBAL`; `F8`: the track's sound (`F8` held: recorded sounds) |
| **FUNC (F1)** | Held: hidden shortcuts; tapped alone: their help on screen |
| **REC** | Records pads and knobs; held: mic (drums: then tap the pad; voices: pad held + `REC`) |
| **FUNC + REC** | Ready to record the output to WAV: `PLAY` starts, `STOP` finishes |

---
## The 4 knobs A, B, C, D and the 3 menus

**Outside a menu**, on a track, the 4 knobs are **free**: give them the settings you play most. Turn a setting in a menu, then press **FUNC + A** (or B, C, D): that knob now controls that setting, for this track. Any setting from the 3 menus can be assigned. Turning a free knob reminds you how. To free it: **FUNC + that knob held**. On the drums, a setting taken from a single sound stays with that sound. (On `GLOBAL`, the 4 knobs set COMPRESS, SATURATION, LOW, HIGH.)

**VALUE** = the track's mix, everywhere: turned, the volume; pushed, `VOLUME`, `PAN`, `LOW`, `HIGH` on A-D (on the drums, with a pad held: those of that sound).

Each track has **3 menus**, sorted by what they act on. Tapping the `TRK` of the current track opens them, then steps through them: **TRACK** (the track's sound, after the instrument) → **SYNTH** (the instrument itself) → **MIDI** (the notes, before any sound). Changing track keeps the open menu and group. Holding a `TRK` closes the menus and shows that track's sequence.

**Pushing** A, B, C or D opens that menu's group of 4 settings (the title says which, for example `TRACK C: DYNAMICS`); pushing again closes it. Holding the knob resets the group to its default. Same setting = same place everywhere.

### TRACK

The same menu on all 7 tracks:

| Group | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| **A FILTER** | FILTER | ENVELOPE | TYPE | RESO |
| **B SPACE** | > REVERB (voices: BLUR) | > DELAY | FLANGER | WIDTH |
| **C DYNAMICS** | COMPRESS | PUMP (drums: PUNCH) | CHOP | AUTOPAN |
| **D DIRT** | DIST | CRUSH | LOFI | CRUNCH |

- **FILTER**: a real analog filter, after the instrument. `FILTER` = where it cuts; `ENVELOPE` = centred knob: to the right each note opens the filter then it closes again, to the left the opposite; `TYPE` = LP24 (cuts the highs), BP12 (keeps the middle) or HP24 (cuts the lows); `RESO` = the singing peak (above 100 it saturates and sings on its own, without getting louder).
- **SPACE**: `> REVERB` and `> DELAY` are **sends**: how much sound goes to the song's reverb and delay, which are set in `GLOBAL` (group B: `DELAY TIME`, `REV SIZE`, `REV TONE`). `BLUR` is the voices' own effect. `FLANGER`: a single knob, turning it does the sweep. `WIDTH`: from mono to wide.
- **DYNAMICS**: `PUMP` = the track ducks on every kick drum hit then comes back up (the "pumping"); it listens to the drums' low end, so it also works when playing the kick by hand. `CHOP` = the sound restarts in rhythm: on every 1/2, 1/4, 1/8, 1/16 or 1/32 (one choice per notch), it rises in 5 ms then falls to silence before the next hit; `PUMP` also falls in 5 ms and comes back up in time with the tempo. `AUTOPAN` = the sound moves back and forth from left to right, once per bar. On the drums, `PUMP` becomes `PUNCH`: in the middle nothing changes; to the right, the body of each hit is lowered and the attacks snap (all the way right: very dry); to the left, the attacks are softened, as if played with brushes. Never louder.
- **DIRT**: `LOFI` = up to the middle, a cassette (the sound wobbles, dulls, a little hiss); beyond, it narrows down to a small radio. `CRUNCH` = fewer samples, fewer levels, a bit worn.

Drums, no pad held: `> REVERB` and `> DELAY` set **the whole kit on top of** each sound's sends (shown as `+3`, `-5`); nothing is cleared. Pad held: that sound only.

### SYNTH

| Group | Drums (one sound) | Bass | Piano | Pad | SPLIT | KEY | LOOPER |
|---|---|---|---|---|---|---|---|
| **A TIMBRE** | SND TIMBRE, NOISE MIX, VARIATION, FILTER | BRIGHT, DETUNE, SUB, SYNC | BRIGHT, DETUNE, SUB, TONE | BRIGHT, DETUNE, SUB, PARTIALS | ROBOT, ROBOT VOX, START, END | CLOUD, CLOUD TUNE, START, END | ROBOT, START, END |
| **B MOTION** | FLANGER, FLANGE TIME | VIBRATO, OCTAVE, WAH, SWEEP | VIBRATO, OCTAVE, TREMOLO, TREM RATE | VIBRATO, OCTAVE, WAVE, WAVE RATE | STUTTER | GRAINS, GRAIN SIZE | STUTTER, SLOWDOWN, STUTTER ENV |
| **C ENVELOPE** | CLICK ATTACK, PITCH DROP, ENVELOPE | ATTACK, RELEASE, SLAP, GLIDE | ATTACK, RELEASE, DECAY, HARDNESS | ATTACK, RELEASE, VIB DELAY, HARDNESS | ATTACK, RELEASE | ATTACK, RELEASE | ATTACK, RELEASE |
| **D WAVE** | SND DIST, SND CRUNCH, WRECK | SHAPE, OSC DIST, PULSE WIDTH, RESONANCE | HAMMER, BODY, DAMPING, INHARMONIC | BREATH, VOWEL, EVOLVE, RESONANCE | — | — | — |

Drums: the chosen sound (the last one tapped). `SUB` (A3) adds the same note an octave lower; `OCTAVE` (B2) goes up an octave with some grit. `VIB DELAY`: the vibrato only comes in on held notes. Changing instrument (`F8`) resets its SYNTH settings to how it was made.

Piano, group D: `HAMMER` = the strike, harder (on the `GUITAR`: the finger, then a pick, then above 76 a **bow** that keeps the string sounding as long as the note is held, like a violin); `BODY` = a wooden box resonating under the sound; `DAMPING` = the highs die faster than the lows. Pad, group D: `BREATH` = air in the sound; `VOWEL` = the sound "talks" (a, o, oo); `EVOLVE` = the sound changes slowly by itself (colour and vowel).

### MIDI

| Group | Drums (one sound) | Bass | Piano | Pad | SPLIT | KEY | LOOPER |
|---|---|---|---|---|---|---|---|
| **A NOTES** | PITCH, GATE, VELO | PITCH, GATE, VELO | PITCH, GATE, VELO | PITCH, GATE, VELO | PITCH, GATE, VELO | PITCH, GATE, VELO | PITCH, GATE, VELO |
| **B ARPEGGIO** | — | — | ARPEGGIO, ARP OCTAVE, ARP RATE | ARPEGGIO, ARP OCTAVE, ARP RATE | RANDOM | — | — |
| **C MIDI ECHO** | — | ECHO REPT, ECHO TIME, ECHO FADE | ECHO REPT, ECHO TIME, ECHO FADE | ECHO REPT, ECHO TIME, ECHO FADE | — | — | — |
| **D -** | — | — | — | — | — | — | — |

`PITCH`, `GATE`, `VELO` act on every note without clearing them: each note keeps its own (recorded with it). `PITCH` transposes, `GATE` multiplies the lengths (0 = as they are, -8 = half, +8 = double), `VELO` sets the level. These three are not recorded as automation. To set a single note (its pitch, length, velocity, roll), hold its `STEP`: see above.

ARPEGGIO: OFF, UP, DOWN, UP-DOWN, DOWN-UP or RANDOM, over every note held. `ARP OCTAVE`: 1 to 3 octaves. `ARP RATE` at 0 = the chord all at once; the higher, the faster. `ECHO REPT` and `ECHO TIME` replay the notes themselves: how many times and every how many steps; `ECHO FADE`: each repeat softer. Settings with only a few choices move one choice per notch.

### GLOBAL (`F7`) — Master groups

On `GLOBAL`, knobs A-D outside a menu are free, as on the tracks: nothing hidden (a gentle low cut below 60 Hz is always on).

| Group | Settings |
|---|---|
| **A COLOR** | SCALE, NOTE, COMB (a comb filter that makes the song sing on one note; full at about 80, beyond that the song's lows come back, all of them at 127), COMB NOTE (the comb's note: the 8 notes of the SCALE, one notch each) |
| **B SPACE** | DUB (a cassette echo over the whole song, separate: the higher, the longer it is and the more it repeats; the basses stay out of it, so as not to swell the low end), DELAY TIME (the time of the tracks' DELAY, from 1 to 12 steps), REV SIZE, REV TONE (the tracks' reverb) |
| **C NOTE** | PITCH, GATE, TEMPO, SWING |
| **D DIRT** | FILTER (a DJ filter over the whole song: to the left the highs go, to the right the lows), MANGLE, COMPRESS (loud and soft brought closer, louder), SATURATION (pushed into the limiter, louder still) |

---
## Detailed key map

To go further: every key, short press, long press and with FUNC. Knobs A-D screen by screen are on [the encoder map](docs/carte-encodeurs.html).

![Every key: short press, long press, with FUNC](docs/img/commandes-detail.png)
