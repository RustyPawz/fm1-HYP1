# RTM-8: the plan

RTM-8 turns the M-VAVE FM-1 into a drum and bass box modelled on the workflow of a small modern analog-style
drum machine with a bass line: six drum tracks and a bass, patterns of up to 32 steps, sub-steps, chance,
accents, mutes, fills, a step loop and a song chain. Such a box costs around $200; the FM-1 is about the same
size and power, so a close approximation runs on it instead.

It starts as a copy of ACD-1 (its board code, storage, MIDI, installer, emulator, the acid bass and the FX), with
a new drum engine, sequencer and screens.

> Naming: RTM-8 is *inspired by* the classic analog drum machine workflow. No drum machine maker's names, model
> names, logos or panel art go on the device, the site or a release.

---

## The controls (the user's design)

- **White keys:** the track's steps on / off (sixteen; black key 9 shows 17–32).
- **Black keys 1–8:** the track: kick, snare, closed hat, open hat, clap, perc, bass, accent.
- **The knobs:** the original has sixteen; the FM-1 has four. KNOB 1–4 the track's first four, **SEL** + KNOB 1–4
  its second four (the bass and the master have a third bank on the Sound page).
- Black key 10 held: fill. Black key 11: tap tempo.

## The tracks

| Track | Models | Knobs |
| --- | --- | --- |
| Kick | Boom, Punch, Tight | Tune, Decay, Tone, Level / Model, Delay, Reverb, Pan |
| Snare | Snap, Crack, Tick | the same |
| Closed hat | Metal, Sizzle, Thin | the same; it chokes the open hat |
| Open hat | Metal, Sizzle, Thin | the same |
| Clap | Room, Slap, Dry | the same |
| Perc | Tom, Rim, Cowbell | the same |
| Bass | ACD-1's acid voice | Cutoff, Res, Env, Decay / Accent, Drive, Tune, Slide / Wave, Level, Delay, Reverb |
| Accent | the master | Accent, Sidechain, Drive, DJ / Delay time, Feedback, Tone, Reverb / Tempo, Root, Pan, Tone |

All synthesised (`drums.c`): sines with pitch and amplitude envelopes for the kick and toms, noise through a
state-variable filter for snares, claps and hats, six square oscillators for the metal hats and cowbell.

## The sequencer (`rtseq.c`)

- 16 patterns a set, each up to 32 steps, a length (1–32), a time (1/16, 1/16 T, 1/8, 1/32) and a shuffle.
- A drum step: on / off, sub-steps (1–4), chance (100 / 75 / 50 / 25%). The accent track's steps accent every
  drum on that step.
- A bass step: a note, a gate (rest, note, tie), accent and slide.
- Live: pattern changes at the end of the bar (or the next step), mutes and solos, a fill (snare and hats roll),
  a step loop, pattern shift a step either way, a song chain of 16, tap tempo.
- 96 PPQN inside; MIDI clock in and out.

## Memory

A set is 3260 bytes (the store holds 3840 a set object, five sets). The engine adds about 104 ns a frame on a PC
for five busy lanes; the FM-1's own budget is measured on the device.

## Still to do

- Measure the CPU on the FM-1 and the sound through its output; retune the drums by ear on the device.
- Velocity a step beyond the accent; pattern copy across sets.
