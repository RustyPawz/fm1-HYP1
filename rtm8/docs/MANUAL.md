# RTM-8

RTM-8 turns the M-VAVE FM-1 into a drum and bass box in the classic analog drum machine style. Six drum tracks
(kick, snare, closed hat, open hat, clap and perc) and an acid bass line, in sixteen patterns of up to 32 steps.
The white keys turn the track's steps on and off, the black keys pick the track, and the four knobs shape its
sound (hold SEL for the next four). Sub-steps, chance, accents, mutes, fills, a step loop and a song chain, all
while it plays.

This manual covers RTM-8 version 0.1.0.

![RTM-8 on the FM-1: Warehouse playing](img/rtm-hero.png)

---

## Contents

1. Install
2. Getting started
3. Controls
4. The Pattern page
5. Steps
6. Playing it in
7. Live: patterns, mutes, fills, loops
8. The song chain
9. The sounds
10. FX
11. Setup
12. MIDI clock and your DAW
13. Duo: with ACD-1
14. SQUELCH: the rhythm game
15. Saving and the sets
16. Troubleshooting
17. Credits

---

## 1. Install

**Try it first:** the emulator runs the same code in the browser, with sound, played with the mouse, a
touch screen or the keyboard.

**Install:** open the installer in Chrome or Edge, connect the FM-1 with a USB data cable and press
Install. Don't unplug it while it's writing; when it finishes, the FM-1 restarts into RTM-8.

From the command line instead (needs `pip3 install mido python-rtmidi`):
`python3 tools/fm1_install.py rtm8-VERSION.fwsc`, with the file from the site's download.

**Go back:** "Back to the stock firmware", at the bottom of the installer, puts M-VAVE's firmware back.
M-VAVE's own updater, M-UPGRADE, works too. RTM-8 keeps its sets clear of the flash M-VAVE's firmware uses
for samples.

> Installing other firmware is at your own risk. If the FM-1 won't start, hold OCT− and OCT+ together for
> five seconds for the update mode, then install again.

---

## 2. Getting started

RTM-8 plays from the moment it's on: the first set, Warehouse, pattern 1. Then:

1. You're on the **Pattern** page (HOME): a row for each track, its steps and the step playing. The kick is
   boxed: it's the track you're on.
2. Press a **white key**: that step of the kick turns on (or off). The sixteen white keys are the sixteen steps.
3. Press **black key 2**: now you're on the snare, and the white keys are its steps. Black keys 1–8 are the
   kick, snare, closed hat, open hat, clap, perc, bass and accent.
4. Turn the four **knobs**: the track's Tune, Decay, Tone and Level. Hold **SEL** and turn them: its Model,
   Delay, Reverb and Pan.
5. Hold **SEL** and press **white key 2**: pattern 2 comes in at the end of the bar.
6. Hold **FX**: black keys mute tracks. Hold **black key 10**: a fill.
7. Press **SAVE** to keep the set.

Hold any button for a second and a card says what it does.

---

## 3. Controls

![Every control, labelled](img/fm1-panel.svg)

| Control | What it does |
| --- | --- |
| White keys | The track's steps on / off (1–16, or 17–32 after black key 9). On the bass: a note on / off |
| Black keys 1–8 | The track: kick, snare, closed hat, open hat, clap, perc, bass, accent |
| Black key 9 | Steps 1–16 or 17–32 (for a pattern longer than 16) |
| Black key 10 | Held: a fill |
| Black key 11 | Tap tempo |
| KNOB 1–4 | The track's four knobs; with SEL held, its next four. On the Step page, the step's |
| SEL + white keys | Pattern 1–16, landing at the end of the bar |
| PRESETS | The pattern, landing at the end of the bar. SEL + PRESETS: on the next step |
| ALGORITHM | The track (as black keys 1–8) |
| SELECT | Pattern: the tempo. Step: the step. Song: the entry. Sound, FX, Setup: the page |
| PLAY | Play / stop. SEL + PLAY: from the top |
| REC | Playing: the white keys write the track on the step playing. SEL + REC: roll a new bass line |
| FX | The song chain on / off. Held: black keys 1–8 mute, white keys 1–8 solo |
| EDIT | Held + two white keys: loop those steps. Tap: copy the pattern into the next empty one (SEL: clear the track). Song: add the pattern playing (SEL: take the last off) |
| OCT− / OCT+ | The track a step earlier / later. SEL + OCT: the keys' octave (for the bass) |
| HOME · SEQ · ENV · LFO · ARP · GLO | Pattern · Step · Sound (again: the next bank) · FX (again: the next) · Song · Setup (again: Device) |
| SAVE | Save the set (and the device's settings). Held 1.5 s on Setup: the set as it came |
| SEL + GLO | Remote: the FM-1's panel plays RTM-8 in the browser emulator |
| SEL + HOME | SQUELCH, the rhythm game |

The FM-1 has 27 keys, F3 to G5: sixteen white keys, one a step, and eleven black keys.

---

## 4. The Pattern page

![The Pattern page](img/rtm-screen-pattern.png)

HOME. Eight rows: **BD** kick, **SD** snare, **CH** closed hat, **OH** open hat, **CP** clap, **PC** perc,
**BS** bass, **AC** accent. Each shows its steps (1–16, or 17–32), the step playing lit across them, and the
track you're on is boxed. A muted track is dim. The header shows the pattern (P1–P16; the next one blinks
until it lands), PLAY, the tempo, and a dot when something isn't saved.

The white keys turn the boxed track's steps on and off; the knobs are its first four sounds (SEL: the next
four). SELECT sets the tempo.

The **accent** track is a row of its own: a step on there accents every drum on that step (the master's Accent
knob sets how much).

---

## 5. Steps

![The kick's steps](img/rtm-screen-step.png)

SEQ. The track's steps in two rows, the cursor boxed; **SELECT** moves it. For a drum, the knobs set the step's:

- **Sub-steps:** 1 to 4 hits inside the one step: rolls, flams, ratchets. Shown as x1 to x4.
- **Chance:** 100, 75, 50 or 25%: how often the step plays.
- **Accent:** the step accented.
- **Length:** the pattern's length, 1 to 32 steps.

With **SEL** held: **Time** (1/16, 1/16 triplet, 1/8, 1/32), **Shuffle** (the even steps late, the odd early),
and the **Pattern** shown.

![The bass's steps](img/rtm-screen-step-bass.png)

For the **bass**: **Note**, **Gate** (Rest, Note or Tie: holding the note before into this one), **Acc/Slide**
(an accent, a slide into the next note, or both) and **Length**. Turning Note on a rest makes it a note.

**OCT− / OCT+** shift the track a step earlier or later, its last step coming round to the front. **EDIT**
copies the pattern into the next empty one; **SEL + EDIT** clears the track.

---

## 6. Playing it in

![Recording the clap](img/rtm-screen-rec.png)

**REC** on, playing: a white key writes the track on the step playing, so you can tap a part in as it goes
round.

On the **bass** track every key is a note (27 of them; SEL + OCT shifts the octave). Playing, the note goes in at
the step playing; stopped, at the cursor's step on the Step page, which then moves on, so you can write a line one
note at a time and hear each one.

**SEL + REC** rolls a fresh bass line in the set's root: notes, rests, ties, accents and slides where acid lines
have them.

---

## 7. Live: patterns, mutes, fills, loops

**Patterns:** sixteen a set. **SEL + a white key**, or **PRESETS**, picks the next: it lands at the end of the
bar, so the groove never trips. SEL + PRESETS: on the next step.

![Mutes](img/rtm-screen-mutes.png)

**Mutes:** hold **FX**. A card shows the eight tracks; black keys 1–8 mute and unmute them, white keys 1–8 solo
one (again: no solo).

**Fill:** hold **black key 10**. The snare and hats roll for as long as you hold it; let go and the pattern
comes back.

![A step loop](img/rtm-screen-loop.png)

**Step loop:** hold **EDIT** and press two white keys: the pattern plays just those steps, round and round, until
EDIT lets go and it carries on where it would have been.

**Tap tempo:** tap **black key 11** in time, four times or more.

---

## 8. The song chain

![The Song page](img/rtm-screen-song.png)

ARP. A chain of up to sixteen patterns played in turn, each to its end. **SELECT** picks the entry; **EDIT** adds
the pattern playing at the end, **SEL + EDIT** takes the last off. KNOB 1 the entry's pattern, KNOB 2 the chain
on or off. **FX**, on any page, turns the chain on and off too. Picking a pattern by hand pauses the chain.

Each factory set comes with a chain through its four patterns (1 1 2 2 3 4), off until you turn it on.

---

## 9. The sounds

![The kick's sound](img/rtm-screen-sound.png)

ENV, again for the next bank. The black keys pick the track here too.

**The drums**, each with three models:

| Track | Models |
| --- | --- |
| Kick | Boom, Punch, Tight |
| Snare | Snap, Crack, Tick |
| Closed hat, open hat | Metal, Sizzle, Thin (the closed hat cuts the open one off) |
| Clap | Room, Slap, Dry |
| Perc | Tom, Rim, Cowbell |

Each has **Tune**, **Decay**, **Tone** and **Level** (the first bank, and the knobs on the Pattern page), then
**Model**, the **Delay** and **Reverb** sends and **Pan** (the second bank, and SEL + the knobs).

**The bass:** **Filter** (Cutoff, Resonance, Env Mod, Decay), **Accent / Drive** (Accent, Drive, Tune, Slide
time), **Osc / Sends** (Saw or Square, Level, Delay, Reverb).

**The accent track** holds the master: **Master** (Accent, Sidechain, Drive, DJ filter), **Delay / Reverb**
(Time, Feedback, Tone, Reverb), **Tempo / Key** (Tempo, Root, the bass's Pan and Tone).

---

## 10. FX

![FX](img/rtm-screen-fx.png)

LFO, again for the next page. The master's three banks, wherever you are:

- **Master:** **Accent** (how much an accented step stands out), **Sidechain** (the kick ducking the bass and the
  delay and reverb), **Drive**, and the **DJ filter** (low-pass to the left, high-pass to the right, off in the
  middle).
- **Delay / Reverb:** a ping-pong delay in sixteenths of the tempo: **Time**, **Feedback**, **Tone**; and the
  **Reverb**. Each track sends to them on its own knobs.
- **Tempo / Key:** the **Tempo** and the **Root** the bass rolls in.

---

## 11. Setup

![Setup](img/rtm-screen-setup.png)

GLO. **Setup**: KNOB 1 the **set** (five), KNOB 2 the **theme**, KNOB 3 the key **lights**, KNOB 4 **MIDI out**
(Off, Notes, Clock, Both). GLO again, **Device**: KNOB 1 the bass's MIDI **channel**, KNOB 2 **tune** (±50
cents), KNOB 3 **sync** (Free, or Clock: follow MIDI clock in), KNOB 4 **Duo** (Off, Lead, Follow: playing with ACD-1).

![The five themes](img/rtm-themes.png)

Five themes: **Yellow**, **Green** (phosphor on black), **Purple**, **Blue** and **Red**, each with its own track
colours. The theme, lights, MIDI and tune belong to the FM-1, not to a set.

---

## 12. MIDI clock and your DAW

![On MIDI clock](img/rtm-device-clock.png)

**Clock in** (USB or the TRS jack): with Sync on Clock (Device), START plays from the top, STOP stops, and the
steps follow the clock. EXT shows in the header while the clock comes; without it, RTM-8 keeps its own tempo.

**Notes in** on channel 10 play the drums (36 kick, 38 snare, 42 closed hat, 46 open hat, 39 clap, and the perc
on 45, 37 or 56 by its model); notes on the bass's channel play the bass.

**MIDI out**: the drums on channel 10 with those notes, the bass on its own channel (1 at first), so RTM-8 can
play other drum machines and synths. **Clock** (or Both) also sends the clock, 24 a beat, with START and STOP.

---

## 13. Duo: with ACD-1

RTM-8 and ACD-1 are made to play together. One leads, the other follows: Setup, GLO again for the
Device page, **KNOB 4 Duo**: **Lead** on one, **Follow** on the other (Off when you play alone).

The **lead** sends its MIDI clock, START and STOP, and on MIDI channel 15: that it's leading, its key's root,
and each pattern it picks (as it's picked, so both land at the end of the same bar). As the lead, it sends
no notes (they would play the other's voices) and keeps its own time.

The **follow** keeps time with the lead's clock (whatever Sync says), starts and stops with it, takes its root
(so SEL + REC rolls lines in the same key), and picks the same number when the lead picks. The header says
DUO and who it's following when the lead is first heard. A fill held on the lead fills here too.

**Connecting them.** The FM-1's TRS jack is MIDI in only, and its MIDI out is USB only, so two FM-1s need
something between them:

- **A computer:** both on USB; in a DAW, or any MIDI router, send the lead's MIDI out to the follower's in.
- **A USB-MIDI host box** (CME, Kenton and the like): the lead's USB into the box, the box's TRS MIDI out into
  the follower's TRS jack. No computer.
- **Two emulators:** open the RTM-8 and ACD-1 emulators in two tabs of one browser and tick "Link with
  ACD-1 in another tab" on both.

---

## 14. SQUELCH: the rhythm game

**SEL + HOME** from any page. The groove keeps playing as it was; the playing pattern's drums (the kick, the snare, the hats, the clap and perc) falls down four lanes toward a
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

## 15. Saving and the sets

A **set** is a whole jam: sixteen patterns, the chain, every track's sound, the tempo and the space.

![The five sets](img/rtm-sets.png)

| Set | |
| --- | --- |
| Warehouse | 124 BPM, in A: four on the floor, a rolling bass |
| Phosphor | 132, in E: driving sixteenth hats |
| Electro | 118, in D: broken kicks, a square bass |
| Breaks | 128, in G, shuffled: a broken beat |
| Acid Night | 136, in C: busy hats, a squelchy line |

Each has four patterns: the groove, the groove with more, a breakdown without the kick, and the groove with a new
bass line; and a chain through them, off until FX.

**SAVE** keeps the set you're in (and the device's settings), each set in its own place in the FM-1's flash. A
dot in the header shows something isn't saved. Turning to another set on Setup with changes unsaved, the first
turn warns and a second turn drops them. Hold **SAVE** for 1.5 s on the Setup page to have the set back as it
came (SAVE again to keep that).

---

## 16. Troubleshooting

- **No sound:** turn MASTER up; check PLAY is lit; check the track's Level and that it isn't muted (hold FX).
- **A pattern change doesn't happen:** it waits for the end of the bar (the number blinks). Hold SEL for the next
  step. With the chain on, the chain picks the patterns: FX turns it off.
- **A step plays only sometimes:** its Chance is under 100% (Step page, KNOB 2).
- **The keys don't write:** REC must be on and it must be playing (the bass also writes stopped, on the Step
  page).
- **The clock does nothing:** Sync must be Clock (Device). EXT shows while the clock comes.
- **No MIDI out:** MIDI out (Setup) must not be Off, and your DAW must listen on channel 10 and the bass's channel.
- **The FM-1 won't start:** hold OCT− and OCT+ together for five seconds for the update mode, then install
  again.

---

## 17. Credits

RTM-8 is a RedtailWorks project. It's a fork of [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles
Vestal, by way of HYP-1, BIT-1 and ACD-1. It is inspired by the classic analog drum machine workflow and is not
affiliated with, or endorsed by, the makers of any instrument. Its sounds are synthesised. The platform (USB,
update loader, storage, installer) is [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita
(@kurogedelic), Hügelton Instruments. The reverb is Jon Dattorro's plate. Screen font: Barlow Semi Condensed (SIL
OFL). GPL-3.0.

M-VAVE and FM-1 are trademarks of their owners; RTM-8 is not affiliated with M-VAVE.
