# ACD-1

ACD-1 turns the M-VAVE FM-1 into a live acid box. Three voices, an acid bass, a lead and a pad, each with its
own 16-step sequencer and ten banks of sequences. You switch banks on the fly, chain them into a song, link
voices so one change moves them together, shift a line an octave while it runs and turn the filter while it
squelches. Take a voice off its sequence and the keys play it over the others.

This manual covers ACD-1 version 0.1.0.

![ACD-1 on the FM-1: Sunburst playing](img/acd-hero.png)

---

## Contents

1. Install
2. Getting started
3. Controls
4. The Live page
5. Banks
6. Writing a bank
7. Chains and links
8. The voices
9. Space
10. Setup
11. MIDI clock and your DAW
12. Duo: with RTM-8
13. SQUELCH: the rhythm game
14. Saving and the sets
15. Troubleshooting
16. Credits

---

## 1. Install

**Try it first:** the emulator runs the same code in the browser, with sound, played with the mouse, a
touch screen or the keyboard.

**Install:** open the installer in Chrome or Edge, connect the FM-1 with a USB data cable and press
Install. Don't unplug it while it's writing; when it finishes, the FM-1 restarts into ACD-1.

From the command line instead (needs `pip3 install mido python-rtmidi`):
`python3 tools/fm1_install.py acd1-VERSION.fwsc`, with the file from the site's download.

**Go back:** "Back to the stock firmware", at the bottom of the installer, puts M-VAVE's firmware back.
M-VAVE's own updater, M-UPGRADE, works too. ACD-1 keeps its sets clear of the flash M-VAVE's firmware uses
for samples.

> Installing other firmware is at your own risk. If the FM-1 won't start, hold OCT− and OCT+ together for
> five seconds for the update mode, then install again.

---

## 2. Getting started

ACD-1 plays from the moment it's on: the first set, Sunburst, the bass, lead and pad running. Then:

1. You're on the **Live** page (HOME): a lane for each voice, its sixteen steps and the step playing.
2. Turn **ALGORITHM** to pick a voice (it's boxed). The four knobs are now its filter: turn **KNOB 1**, the
   cutoff, and **KNOB 2**, the resonance, while it plays.
3. Turn **PRESETS**: the voice's next bank. Its number blinks until the bank playing ends, then it lands.
4. Press **OCT+**: the voice's line an octave up, from its next step. **OCT−** brings it back.
5. Pick the lead and press **FX**: it comes off its sequence (the lane says KEYS) and the keys play it. FX
   again puts it back.
6. Press **SEQ** for the Bank page, then **REC**: the keys write steps. **SEL + REC** rolls a fresh line.
7. Press **SAVE** to keep the set.

Hold any button for a second and a card says what it does.

---

## 3. Controls

![Every control, labelled](img/fm1-panel.svg)

| Control | What it does |
| --- | --- |
| PLAY | Start / stop all three voices. SEL + PLAY: from the top |
| ALGORITHM | The cursor voice: Bass, Lead or Pad (on every page) |
| PRESETS | The cursor voice's bank, 1–10, landing at the end of the bank playing. SEL + PRESETS: on the next step |
| SEL + white keys 1–10 | The cursor voice's bank, 1–10 (queued, and its linked voices with it) |
| OCT− / OCT+ | Sequence on: the voice's line an octave down / up (−2 to +2, from its next step). Sequence off: the keys. SEL + OCT on Bank: the step a semitone |
| Keys | Sequence off: play the voice. Sequence on: transpose it, or play over it (Keys, on the voice's pages). REC on Bank: write the step |
| FX | The cursor voice: sequence or keys. Held: the mutes, black keys 1–3 mute, white keys 1–3 solo |
| REC | The keys write steps (and to the Bank page). SEL + REC: roll a new line into the bank |
| EDIT | Bank: copy it to the next empty bank (SEL: clear it). Chain: add the bank playing (SEL: take the last off). Live: the chain on / off |
| HOME · SEQ · ENV · LFO · ARP · GLO | Live · Bank · the voice's pages (again: the next) · Space (again: the next) · Chain · Setup (again: Device) |
| SELECT | Live: the tempo. Bank: the step. Chain: the entry. The voice's pages, Space, Setup: the page. HOME + SELECT: the tempo anywhere |
| KNOB 1–4 | The page's four values. On Live: the cursor voice's filter |
| SAVE | Save the set (and the device's settings). Held 1.5 s on Setup: the set as it came |
| SEL + GLO | Remote: the FM-1's panel plays ACD-1 in the browser emulator |
| SEL + HOME | SQUELCH, the rhythm game |

The FM-1 has 27 keys, F3 to G5; sixteen of them are white, enough for banks 1–10.

---

## 4. The Live page

![The Live page](img/acd-screen-live.png)

HOME. The page you jam on. The header: the set, PLAY or STOP, the tempo (EXT when it follows MIDI clock) and a
dot while something isn't saved. Then a lane for each voice: its name, the bank playing (and the next one,
blinking, until it lands), the chain's place, the octave shift, the link group (A or B), and SEQ or KEYS. Under
it, the voice's sixteen steps: accents and slides marked, the step playing lit. The cursor voice is boxed.

The knob strip at the bottom is the cursor voice's filter: Cutoff, Reso, Env Mod and Decay for the bass; Cutoff,
Reso, Env and Decay for the lead; Cutoff, Reso, LFO Depth and LFO Rate for the pad.

---

## 5. Banks

Each voice has **ten banks**. A bank is sixteen steps, a **length** (1–16) and a **time** (1/16, 1/16 triplet,
1/8, 1/32). Give one voice a length of 7, 12 or 15 against the others' 16 and they drift apart and meet again.

**Picking a bank** (PRESETS, or SEL and a white key 1–10): the change waits for the end of the bank playing, so
the line never trips; the number blinks until it lands. Hold SEL as you turn PRESETS and it lands on the next
step instead. Picking a bank by hand pauses the voice's chain; EDIT on Live starts it again.

**The octave** (OCT− / OCT+): the voice's line −2 to +2 octaves, landing on its next step, no notes left
hanging.

**Transpose:** with the voice's sequence on and its Keys setting on **Transpose** (the bass's, at first), a key
moves its whole line, relative to C, as the acid boxes do. Set to **Play** (the lead's and the pad's), the keys
play the voice over its sequence instead.

**Sequence off:** FX takes the cursor voice off its sequence and onto the keys; the others keep running. The
bass is mono and slides between overlapping notes; the lead is mono with legato glide; the pad plays up to four
notes.

**Mutes:** hold FX. Black keys 1–3 mute the bass, lead and pad; white keys 1–3 solo them.

![The mutes](img/acd-screen-mutes.png)

---

## 6. Writing a bank

![The Bank page](img/acd-screen-bank.png)

SEQ shows the cursor voice's bank: sixteen steps in four rows of four, each with its note, the step playing lit,
the cursor boxed. **SELECT** moves the cursor.

**REC** on: each key writes its note into the step under the cursor and the cursor moves on. It works stopped
(each note heard as it goes in) or playing.

The knobs, for the step under the cursor:

| Knob | Bass and lead | Pad |
| --- | --- | --- |
| KNOB 1 | Note | Note (the chord's root) |
| KNOB 2 | Gate: Note, Tie (held from the step before) or Rest | Gate |
| KNOB 3 | Accent and Slide: –, Acc, Slide, Acc + Slide | Chord: –, min, maj, m7, M7, sus2, sus4, 5th |
| KNOB 4 | Octave: −1, 0, +1 | Octave |

Held SEL, the knobs are the bank's: **Length**, **Time**, **the bank shown** (to write one that isn't playing)
and the set's **Swing**. SEL + OCT− / OCT+ moves the step's note a semitone.

An **accent** plays the step louder and brighter, with a shorter decay; accents close together build the
sweep. A **slide** glides into the next step without a new attack.

**EDIT** copies the bank to the next empty one (to vary it); **SEL + EDIT** clears it.
**SEL + REC** rolls a new line into the bank, in the set's key and scale, accents and slides where acid lines
have them: start a jam from nothing.

---

## 7. Chains and links

![The Chain page](img/acd-screen-chain.png)

ARP. A **chain** is up to sixteen entries, each a bank and its repeats (×1 to ×8). **EDIT** adds the bank
playing; **SEL + EDIT** takes the last entry off. **SELECT** moves along the entries; **KNOB 1** sets the
entry's bank, **KNOB 2** its repeats, **KNOB 3** the chain on or off.

**KNOB 4** puts the voice in a **link** group, A or B, or Off. A bank change on any voice in a group moves the
whole group, landing together. A chain on a linked voice runs the group: one chain, a song in sections. Each
linked voice can go to its own bank for each bank of the group (its **map**): hold SEL, **KNOB 1** picks the
group's bank, **KNOB 2** the voice's bank for it. By default it's the same number.

The five sets come with all three voices on link A and a chain on the bass running the set.

---

## 8. The voices

ENV opens the cursor voice's pages; ENV again (or SELECT) moves to the next. Every knob can be turned while it
plays.

![The bass's Filter page](img/acd-screen-voice-bass.png)

**Bass**: a saw or square through a four-pole resonant filter swept by its envelope, accent, slide and drive.

| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- |
| Filter | Cutoff | Reso | Env Mod | Decay |
| Drive | Accent | Drive | Tone | Level |
| Osc | Wave (Saw, Square) | Tune (±12 st) | Slide (20–200 ms) | Keys (Transpose, Play) |
| Sends | Delay | Reverb | Pan | |

**Lead**: two oscillators (Wave B can be off, or a sub), detune or hard sync, PWM, a resonant filter with its
own envelope, ADSR, vibrato and glide.

| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- |
| Osc | Wave A (Saw, Pulse, Tri) | Wave B (Off, Saw, Pulse, Tri, Sub) | Detune (past halfway: Sync) | PWM |
| Filter | Cutoff | Reso | Env | Decay |
| Amp | Attack | Decay | Sustain | Release |
| Mod | Vibrato | Glide | Tune | Level |
| Sends | Delay | Reverb | Pan | Keys |

**Pad**: up to four notes of two detuned oscillators, each through a filter swept by an LFO, ADSR, a stereo
chorus. A fifth note takes the oldest one's place.

| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- |
| Osc | Wave | Detune | Octave (−1, 0, +1) | Chord (what one key plays: As played, or a chord) |
| Filter | Cutoff | Reso | LFO Depth | LFO Rate |
| Amp | Attack | Decay | Sustain | Release |
| Space | Chorus | Level | Tune | Keys |
| Sends | Delay | Reverb | Pan | |

The sounds are saved with the set, not with each bank.

---

## 9. Space

![The Space page](img/acd-screen-space.png)

LFO, and LFO again for the next page:

| Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
| --- | --- | --- | --- | --- |
| Delay | Time (1/16 to 1/2) | Feedback | Tone | Reverb size |
| Master | Drive | DJ filter (left: low-pass, right: high-pass) | Swing | Tempo |
| Key | Root | Scale (Minor, Phrygian, Dorian, Pent, Major, Chromatic) | | |

The delay is a ping-pong in time with the tempo; the reverb a plate. The DJ filter is one knob for the drops: off
in the middle. The key and scale are what Roll writes in.

---

## 10. Setup

![Setup](img/acd-screen-setup.png)

GLO. **Setup**: KNOB 1 the **set** (five), KNOB 2 the **theme**, KNOB 3 the key **lights**, KNOB 4 **MIDI out**
(Off, Notes, Clock, Both). GLO again, **Device**: KNOB 1 the MIDI **channel**, KNOB 2 **tune** (±50 cents),
KNOB 3 **sync** (Free, or Clock: follow MIDI clock in), KNOB 4 **Duo** (Off, Lead, Follow: playing with RTM-8).

![The five themes](img/acd-themes.png)

Five themes: **Yellow** (black on acid yellow), **Green** (phosphor on black), **Purple**, **Blue** and **Red**,
each with its own voice colours. The theme, lights, MIDI and tune belong to the FM-1, not to a set.

---

## 11. MIDI clock and your DAW

![On MIDI clock](img/acd-device-clock.png)

**Clock in** (USB or the TRS jack): with Sync on Clock (Device), START plays from the top, STOP stops, and the
steps follow the clock. EXT shows in the header while the clock comes; without it, ACD-1 keeps its own tempo.

**Notes in** on Channel, Channel + 1 and Channel + 2 play the bass, lead and pad (transposing a voice whose Keys
is Transpose); notes on any other channel play the cursor voice.

**MIDI out**: each voice's notes on its own channel (Channel to Channel + 2, 1–3 at first), so ACD-1 can play
other synths. **Clock** (or Both) also sends the clock, 24 a beat, with START and STOP: a drum machine can follow
it.

---

## 12. Duo: with RTM-8

ACD-1 and RTM-8 are made to play together. One leads, the other follows: Setup, GLO again for the
Device page, **KNOB 4 Duo**: **Lead** on one, **Follow** on the other (Off when you play alone).

The **lead** sends its MIDI clock, START and STOP, and on MIDI channel 15: that it's leading, its key's root,
and each bank (the bass's; its linked voices go with it) it picks (as it's picked, so both land at the end of the same bar). As the lead, it sends
no notes (they would play the other's voices) and keeps its own time.

The **follow** keeps time with the lead's clock (whatever Sync says), starts and stops with it, takes its root
(so SEL + REC rolls lines in the same key), and picks the same number when the lead picks. The header says
DUO and who it's following when the lead is first heard. A fill held on an RTM-8 lead leaves ACD-1 as it is.

**Connecting them.** The FM-1's TRS jack is MIDI in only, and its MIDI out is USB only, so two FM-1s need
something between them:

- **A computer:** both on USB; in a DAW, or any MIDI router, send the lead's MIDI out to the follower's in.
- **A USB-MIDI host box** (CME, Kenton and the like): the lead's USB into the box, the box's TRS MIDI out into
  the follower's TRS jack. No computer.
- **Two emulators:** open the ACD-1 and RTM-8 emulators in two tabs of one browser and tick "Link with
  RTM-8 in another tab" on both.

---

## 13. SQUELCH: the rhythm game

**SEL + HOME** from any page. The groove keeps playing as it was; the line the cursor voice plays (ALGORITHM picks it first), each note in a lane by its pitch, the lowest on the left, falls down four lanes toward a
line, in time with the music. Press the lane's key as each note reaches the line: **white keys 1–4**, or
**9–12** for the other hand. The lane keys light as their notes arrive.

- **PERFECT** within 50 ms, **GOOD** within 110; a combo multiplies the score, up to ×4.
- Every hit opens the bass's filter a little further, every miss closes it: play well and it squelches. The
  SQUELCH bar and the smiley show how hot it is. (The filter goes back to how it was when you leave.)
- On the title: **KNOB 1** the level (Easy: the beats; Medium: the eighths; Hard: every note), **KNOB 2** the
  length (4, 8 or 16 bars). A lane key starts.
- At the end, the score, the hits and misses and the top combo: ACID!, SQUELCHY, WARM, LUKEWARM or COLD. The
  best score of each level is kept until the power goes off. **HOME** leaves.

---

## 14. Saving and the sets

A **set** is a whole jam: the three voices' ten banks, their chains and links, their sounds, the tempo, the
swing, the space and the key.

![The five sets](img/acd-sets.png)

| Set | |
| --- | --- |
| Sunburst | A minor, 126 BPM, a little swing: a saw bass, squelchy |
| Phosphor | E phrygian, 132, straight: dark, a deep filter sweep |
| Ultraviolet | D dorian, 120, swung: a square bass |
| Cobalt | G minor pentatonic, 124: bright and bubbling, a little drive |
| Ember | C minor, 138: a driven square bass, fast |

Each has its banks written from the plainest (bank 1) to the busiest, the voices linked, and a chain on the bass
running the set.

**SAVE** keeps the set you're in (and the device's settings), each set in its own place in the FM-1's flash. A
dot in the header shows something isn't saved. Turning to another set on Setup with changes unsaved, the first
turn warns and a second turn drops them. Hold **SAVE** for 1.5 s on the Setup page to have the set back as it
came (SAVE again to keep that).

---

## 15. Troubleshooting

- **No sound:** turn MASTER up; check PLAY is lit; check the voice's Level and that it isn't muted (hold FX).
- **A bank change doesn't happen:** it waits for the end of the bank playing (the number blinks). Hold SEL for
  the next step. A voice that's linked follows its group's chain: take it off the link (Chain, KNOB 4).
- **The keys transpose instead of playing:** the voice's Keys is Transpose; set it to Play on its pages, or take
  it off its sequence (FX).
- **The keys don't write:** REC must be on and you must be on the Bank page.
- **The clock does nothing:** Sync must be Clock (Device). EXT shows while the clock comes.
- **No MIDI out:** MIDI out (Setup) must not be Off, and your DAW must listen on the voices' channels.
- **The FM-1 won't start:** hold OCT− and OCT+ together for five seconds for the update mode, then install
  again.

---

## 16. Credits

ACD-1 is a RedtailWorks project. It's a fork of [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles
Vestal, by way of HYP-1 and BIT-1. It is inspired by the classic acid bass workflow and is not affiliated with,
or endorsed by, the makers of any instrument. Its sounds are synthesised. The platform (USB, update loader,
storage, installer) is [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (@kurogedelic), Hügelton
Instruments. The reverb is Jon Dattorro's plate. Screen font: Barlow Semi Condensed (SIL OFL). GPL-3.0.

M-VAVE and FM-1 are trademarks of their owners; ACD-1 is not affiliated with M-VAVE.
