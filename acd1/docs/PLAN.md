# ACD-1: the plan

ACD-1 (working name) turns the M-VAVE FM-1 into a live acid box: three voices (bass, lead, pad), each with its own 16-step
sequencer and ten banks of sequences, all shaped live while they run. The bass works the way the classic
silver acid box does (accent, slide, a resonant filter swept by its envelope, drive). It is built to make
simple acid music live: pick banks, chain them, shift octaves, twist the filter, play over the top.

It starts as a copy of BIT-1 (its board code, storage, MIDI, installer and emulator), with a new sound engine,
sequencer and screens.

> Naming: ACD-1 is *inspired by* the 303-style workflow. No Roland or Behringer names, logos or panel art go
> on the device, the site or a release ("acid bass", not "TD-3" / "TB-303").

---

## The three voices

| Voice | What it is | Sequence | Keys, sequence off |
| --- | --- | --- | --- |
| **Bass** | The acid voice: saw / square, a 4-pole resonant ladder, envelope mod, accent, slide, drive | Mono, 16 steps | Mono, with slide when notes overlap |
| **Lead** | A mono synth: two oscillators (saw, pulse, sync), filter, ADSR, glide, vibrato | Mono, 16 steps | Mono, legato glide |
| **Pad** | Detuned saws / pulses, slow filter, ADSR, chorus, long space; up to 4 notes | A root and a chord per step | Up to 4 notes |

Each voice can have its sequence **off**: then it's a plain keyboard voice and the keys play it, while the
other voices' sequences keep running. That is how you play a lead over a running bass and pad.

No drums: cut to save space and CPU. Bring a drum machine in on MIDI clock (ACD-1 can lead it or follow it).

---

## The sequencer

### A step
- **Bass / Lead**: a note (C1-B6), and per step: **Gate** (note, tie, rest), **Accent**, **Slide**,
  **Octave** (-1 / 0 / +1, the 303 "up/down" buttons). 2 bytes.
- **Pad**: a root note, a chord (none, min, maj, min7, maj7, sus2, sus4, 5th), gate (note, tie, rest). 2 bytes.

### A bank
- 16 steps, a **Length** (1-16; 7, 12 and 15 give polymeters against the other voices), a **Time**
  (1/16, 1/16 triplet, 1/8, 1/32), its own swing offset.
- **10 banks per voice.** 3 voices x 10 banks x ~36 bytes = about 1.1 KB: a whole set fits easily in BIT-1's
  song space (3840 bytes), so several sets can be saved.

### Live control of the banks
- **Pick a bank on the fly**: PRESETS turns the cursor voice's bank 1-10; or hold SEL and press white keys
  1-10. The change is **queued to the end of the running bank** (the bank number blinks until it lands);
  SEL + the change: now, on the next step.
- **Chain**: each voice has a chain of up to 16 entries (bank, x1-x8 repeats), on or off. Picking a bank by
  hand pauses the chain (the voice stays on the bank you picked); ARP + EDIT starts the chain again.
- **Link voices**: any voices can be linked, so a bank change on one changes them all. Link Pad, Bass and
  Lead, set the pad to bank 3, and the bass and lead go to bank 3 too, landing together. Hold ARP and
  press black keys 1-3 to link / unlink voices; the Live page draws a link mark on linked lanes. Two link
  groups (A and B), so e.g. bass + pad can move together while the lead moves on its own chain.
  - Each linked voice can be given its own bank for each step of the link (the link's **map**, on the Chain
    page: "pad 3 -> bass 3, lead 7"); by default the same number.
  - A chain on a linked voice drives the group: the others follow its chain, so one chain can run a whole
    song of sections. A voice taken out of the link (or with its sequence off) stays where it is.
  - SEL + a bank change moves only the cursor voice, leaving the link alone for that change.
- **Octave shift while it plays**: OCT- / OCT+ shift the cursor voice's sequence -2 to +2 octaves, landing on
  the next step (no hanging notes). With the sequence off they move the keys, as now.
- **Transpose by key**: with a voice's sequence on and REC off, a key transposes that voice's running bank
  (relative to C), as the acid boxes do. Setup chooses per voice: *Transpose* or *Play over* (the keys play
  the voice on top of its sequence).
- **Sequence off / on**: FX toggles the cursor voice between its sequence and the keys (it lands on the bar).
- **Mute**: hold FX, black keys 1-3 mute the voices, white keys 1-3 solo.
- **Copy / clear**: EDIT on the bank page copies the bank to the next empty one; SEL + EDIT clears it.
- **Roll**: SEL + REC on a bank writes a new random acid line in the voice's key and scale (notes, accents,
  slides weighted the way acid lines are), so a jam can start from nothing.

### Writing a bank (like the acid boxes, but on a screen)
- SEQ shows the cursor voice's bank as 16 steps in a row of 4 x 4, the playhead lit.
- REC on: a key writes the note into the step and moves on; KNOB 2 Gate, KNOB 3 Accent / Slide, KNOB 4
  Octave. SELECT moves along the steps. Works while it plays (writes into the step under the cursor).

---

## The pages (shaping a voice while it runs)

ENV opens the cursor voice's pages; ENV again moves to the next page. The four knobs are always the page's
four values; every one can be turned while the sequence runs. ALGORITHM changes voice.

| Voice | Page 1 | Page 2 | Page 3 | Page 4 |
| --- | --- | --- | --- | --- |
| **Bass** | **Filter**: Cutoff, Resonance, Env Mod, Decay | **Drive**: Accent, Distortion, Dist Tone, Level | **Osc**: Wave (saw/square), Tune, Sub, Slide time | **Feel**: Swing, Gate length, Delay send, Reverb send |
| **Lead** | **Osc**: Wave A, Wave B, Detune / Sync, PWM | **Filter**: Cutoff, Resonance, Env, Decay | **Amp**: Attack, Decay, Sustain, Release | **Mod**: Vibrato, Glide, Delay send, Reverb send |
| **Pad** | **Osc**: Wave, Detune (spread), Octave, Chord mode | **Filter**: Cutoff, Resonance, LFO depth, LFO rate | **Amp**: Attack, Decay, Sustain, Release | **Space**: Chorus, Reverb send, Delay send, Level |

LFO: the **Space** page: delay (time in steps, feedback, tone), reverb (size, tone), master drive, master
filter (a DJ-style low / high cut on one knob, for drops).
GLO: Setup (tempo, swing, sync, MIDI channels per voice, key mode per voice, theme, lights) and Device.

Sound settings are saved with the set, not per bank. (Later, maybe: a "motion" lane per bank recording one
knob, e.g. cutoff, over 16 steps.)

---

## The screens

- **Live** (HOME): three lanes, one per voice: its name, a ring or row of 16 steps with the playhead, bank
  number (and the queued one blinking), chain position, SEQ / KEYS, octave shift (-2...+2), mute. The cursor
  voice is boxed. This is the page you jam on.
- **Bank** (SEQ): the 16 steps of the cursor voice's bank, editable.
- **Chain** (ARP): the cursor voice's chain.
- **Voice** (ENV): the page's four knobs drawn big (a filter curve on Filter, the envelope on Amp).
- The knob strip at the bottom, as BIT-1.

### Themes
Five acid themes, in Setup: **Yellow** (black on acid yellow, the smiley), **Green** (phosphor on black),
**Purple**, **Blue**, **Red**. Each a background, an ink, a voice colour per lane and a playhead colour; the
key lights follow the theme where the hardware allows.

---

## Controls (as built, 2026-12-05)

| Control | What it does |
| --- | --- |
| PLAY | Start / stop all voices. SEL + PLAY: from the top |
| ALGORITHM | The cursor voice (Bass, Lead, Pad) |
| PRESETS | The cursor voice's bank, 1-10, queued to the end of the bank playing. SEL + PRESETS: on the next step |
| SEL + white keys 1-10 | The cursor voice's bank, 1-10 (queued, and its linked voices with it); the chain paused |
| OCT- / OCT+ | Sequence on and playing: the voice's sequence an octave down / up (on its next step). Else the keys. SEL + OCT on Bank: the step a semitone |
| Keys | Sequence off (or Keys at Play): play the voice. On, Keys at Transpose: transpose it. REC on Bank: write the step |
| FX | Cursor voice: sequence / keys. Held: mutes (black 1-3) and solos (white 1-3) |
| REC | Write steps (and to Bank). SEL + REC: Roll a new line into the bank |
| EDIT | Bank: copy to the next empty bank (SEL: clear). Chain: add the bank playing (SEL: the last off). Live: the chain on / off |
| HOME / SEQ / ENV / LFO / ARP / GLO | Live / Bank / Voice (again: next page) / Space (again: next) / Chain / Setup (again: device) |
| SELECT | Live: tempo. Bank: the step. Chain: the entry. Voice, Space, Setup: the page. HOME + SELECT: tempo |
| KNOB 1-4 | The page's four. Live: the voice's filter. Bank: note, gate, accent / slide (pad: chord), octave; SEL: length, time, the bank shown, swing. Chain: the entry's bank and repeats, chain on, link (Off / A / B); SEL: the link's map. Setup: set, theme, lights, MIDI out; again: channel, tune, sync |
| SAVE | Save the set and the device. Held 1.5 s on Setup: the set as it came |

The FM-1 has 27 keys (F3 to G5), sixteen of them white: enough for banks 1-10.

---

## Sets

A **set** is everything for a jam: the three voices' 10 banks, their chains, their sounds, the tempo, swing,
space. Five sets, saved like BIT-1's songs (clear of the FM-1's sample flash, 0xA0000-0xDBFFF); five factory
sets of simple acid jams (one per theme colour, say).

## MIDI
Clock in and out (follow a DAW or lead one). Each voice on its own MIDI channel: notes in play it (and
transpose its sequence when that's the key mode); the sequences out as notes, so ACD-1 can drive other synths.

---

## Phases

### Phase 0: scaffold (started 2026-12-05)
- Done: `acd1/` copied from `bit1/`; project magic "ACD1", set magic "ACDS"; the boot, crash and safe-mode
  screens say ACD-1. Still to do: take out the tracker and Follow, the site pages.
- `acd1/` copied from `bit1/`, renamed (ACD-1, `acd/` on the site, project and set magics of its own so a
  BIT-1 song is never read as an ACD-1 set). The tracker and Follow come out; storage, MIDI, OTA, the
  emulator and the installer stay.

### Phase 1: the acid bass (the voice done 2026-12-05, in the simulator; not yet in the firmware)
- Done: `firmware/src/dsp/acid.c`, with `tests/host/acid_test.c` (stable at every setting, accents louder,
  slides glide without a retrigger, the sweep builds, the gate lets go) and three renders in `build/acid/`.
  To do: tune it by ear, measure its CPU on the FM-1.
- The voice: saw / square (band-limited), a 4-pole ladder with resonance near self-oscillation, an envelope
  with a fixed attack and the Decay knob, Env Mod, the **accent**: louder, a short decay, and the
  accent "sweep" that builds when accents come close together, **slide** (a fixed-time glide between
  overlapping notes, the gate held), drive after the filter.
- Tested in the simulator: renders of acid lines (accent and slide cases) checked by ear and by spectrum;
  CPU measured against the FM-1's budget (the ladder may need 2x oversampling only at high resonance).

### Phase 2: the sequencer and the banks (the sequencer done 2026-12-05, in the simulator)
- Done: `firmware/src/dsp/acdseq.c`, pure (no floats) and driven by ticks (96 a beat): steps, banks, lengths and
  times, swing, queued and "now" picks, chains, link groups with maps (a chain on a linked voice drives its
  group), the octave shift, transpose by key, sequence off / on, mute, Roll for bass, lead and pad. Tested in
  `tests/host/seq_test.c`, with a rolled bass through the acid voice in `build/acid/acid_rolled.wav`.
- Done too (2026-12-05): the engine, `firmware/src/dsp/acd.c` (`acd.h`): the sequencer and the three voices on a
  sample-accurate clock (its own tempo, or MIDI clock in at four ticks to each of the clock's), the keys and MIDI in
  (last-note priority, legato, the pad's Chord), MIDI out (notes on a channel a voice, clock, START / STOP), the
  command queue, the ping-pong delay and plate (BIT-1's), the master drive and DJ filter, the parameters with
  their texts, the voice and Space pages, the set (2344 bytes, one flash object) and five factory sets
  (Sunburst, Phosphor, Ultraviolet, Cobalt, Ember). A hand pick on a linked voice pauses its group's chains.
  Tested in `tests/host/acd_test.c`, with `acd_jam.wav` and `acd_sets.wav`. Engine speed on this PC: about
  120 ns a frame, playing.
- Done too (2026-12-05): the app round it (see Phase 4).
- Steps, banks, lengths and times, queued bank changes, chains, links (groups, maps, a chain driving a group), the octave shift, transpose by key,
  sequence / keys per voice, Roll. Engine tests for each (queued changes land on the bar, no hanging notes
  when an octave shift lands mid-slide).

### Phase 3: lead and pad (the voices done 2026-12-05, in the simulator)
- Done: `lead.c` (two oscillators, sub, hard sync, PWM, a resonant SVF with its own envelope, ADSR, vibrato,
  glide, accent) and `pad.c` (four notes of two detuned oscillators, a filter each swept by an LFO, ADSR, a
  stereo chorus; a fifth note steals), on shared pieces in `vox.h` (the acid bass uses them too). Tested in
  `tests/host/synth_test.c`, with renders: `lead_rolled.wav`, `pad_rolled.wav`, and `acd_trio.wav` (all three
  from the sequencer). The pad's Chord knob (what one key plays) is the engine's to apply.
- Speed on this PC: bass 27, lead 11, pad (four notes) 48 ns a frame; the FM-1's budget still to measure.
- Lead and pad from BIT-1's SID-style voice and filter; pad polyphony 4 (CPU permitting).
- Space: the ping-pong delay and plate from BIT-1, the master drive and DJ filter.

### Phase 4: the screens and themes (done 2026-12-05, in the simulator; not yet on the FM-1)
- Done: `app/ui.c` (Live, Bank, Voice, Space, Chain, Setup, the mutes window, the hold-a-button cards, the boot
  cards with ACD-1 in big letters), the five themes (each its own voice colours), `app/project.c` (the device's
  settings, and each set raw in its own flash object), the engine in `main_fm1.c`, the simulator
  (`host/amb_host.c`, with ACD-1's checks) and five scenarios with screenshots (`tests/scenarios/`: live, bank,
  chain, pages, persist). BIT-1's tracker, BIT BEAT and the ROM voices are gone. The device build's
  C compiles (checked with zig for x86: only the JieLi assembly can't be read there); not built for the FM-1 yet.
- Done too (2026-12-05): the browser emulator (web/emu: ACD-1's glue, page and help; built with clang + wasm-ld or
  zig cc by web/emu/build_clang.sh; tests/host/emu_test.mjs under Node in the suite). The mix only: no voices apart.
- Done too (2026-12-05): the remote back from BIT-1 (SEL + GLO: the panel plays the emulator over USB MIDI,
  channel 16; the FM-1 silent), with `tests/scenarios/remote.amb`. To try on the FM-1 itself.
- Done too (2026-12-05): the site: ACD-1's landing, installer, manual (docs/MANUAL.md), renders (tools/site/shots.amb,
  mockups.py, gen_manual_figures.py), and the workflow's ACD-1 job (pages under acd/, the dropdown, the front page's
  card). A theme or other device setting no longer counts as an unsaved change to the set.

### Phase 5: release
- Its pages under `acd/`, the dropdown, manual, factory sets, the workflow: in place. A push to the `acd1` branch
  builds it with JieLi's toolchain (its first real build) and puts the .fwsc in the run's artifacts, publishing
  nothing; first on the user's FM-1 from there; nothing to `main` (which publishes) until it has run there.

## Open questions
- CPU: can the FM-1 run the ladder bass + mono lead + 4-voice pad + delay + reverb at once? If not,
  the pad drops to 3 notes or the reverb goes simpler.
- Bank changes: queue to the end of the running bank (as built) or to the bar? With odd lengths these
  differ.
- Link groups are set per voice on the Chain page (knob 4); the plan's ARP + black keys shortcut wasn't built.
