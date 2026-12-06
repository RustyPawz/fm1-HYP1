# RTM-8 for the M-VAVE FM-1

RTM-8 turns the M-VAVE FM-1 into a drum and bass box in the classic analog drum machine style: six synthesised
drum tracks (kick, snare, closed and open hat, clap, perc) and an acid bass line, sixteen patterns of up to 32
steps, sub-steps, chance, accents, mutes, fills, a step loop, pattern shift and a song chain. White keys are the
steps, black keys pick the track, and the four knobs shape it (SEL: the next four). The plan is in
[docs/PLAN.md](docs/PLAN.md).

Try it, install it and read the manual at <https://rustypawz.github.io/fm1-HYP1/rtm/>. What's in it:

- `firmware/src/dsp/acd.c`: the engine (tracks, keys, MIDI, clock, delay, reverb, sidechain, master, sets), on
  `rtseq.c` (the sequencer), `drums.c` (the six drums) and `acid.c` (the acid bass, ACD-1's). The file keeps
  ACD-1's name.
- `firmware/src/app/ui.c`: the screens (Pattern, Step, Sound, FX, Song, Setup) and the five themes;
  `project.c`: the device's settings and the five sets.
- Tests: `tests/host/*_test.c` (renders to listen to in `build/drums/` and `build/acid/`) and the whole app in the
  simulator, `tests/scenarios/*.amb` (screenshots in `build/scenarios/`).
- `web/emu`: the browser emulator (`sh web/emu/build_clang.sh`, then serve `build/emu/`), with
  `tests/host/emu_test.mjs`.
- The site: `tools/make_pages.py` (landing, installer, manual from `docs/MANUAL.md`, emulator) under `rtm/`, with
  renders from `tools/site/shots.amb` and `tools/site/mockups.py` (cairo; the workflow makes them).

Tests: `CC=zcc sh tests/run_tests.sh` on this machine (see BUILDING.md).

RTM-8 is inspired by the classic analog drum machine workflow; it uses no drum machine maker's names, code or
panel art. It is a fork of [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal, by way of HYP-1,
BIT-1 and ACD-1, under the GPL-3.0 (see LICENSE and LICENSING.md). M-VAVE and FM-1 are trademarks of their owners;
RTM-8 is not affiliated with M-VAVE.
