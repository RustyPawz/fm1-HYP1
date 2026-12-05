# ACD-1 for the M-VAVE FM-1 (in development)

ACD-1 (working name) will turn the M-VAVE FM-1 into a live acid box: an acid bass, a lead and a pad, each with
its own 16-step sequencer and ten banks of sequences, chained or switched on the fly, voices linked so one bank
change moves several, octave shifts while it plays, any voice played from the keys, and every sound shaped live.
The plan is in [docs/PLAN.md](docs/PLAN.md).

**Not ready to install.** It has run in the simulator only, not yet on an FM-1. What's in it:

- `firmware/src/dsp/acd.c`: the engine (sequencer, voices, keys, MIDI, clock, delay, reverb, master, sets), on
  `acdseq.c` (the sequencer), `acid.c` (the acid bass), `lead.c` and `pad.c` (shared pieces in `vox.h`).
- `firmware/src/app/ui.c`: the screens (Live, Bank, Voice, Space, Chain, Setup) and the five themes;
  `project.c`: the device's settings and the five sets.
- Tests: `tests/host/*_test.c` (renders to listen to in `build/acid/`) and the whole app in the simulator,
  `tests/scenarios/*.amb` (screenshots in `build/scenarios/`).
- `web/emu`: the browser emulator (`sh web/emu/build_clang.sh`, then serve `build/emu/`), with
  `tests/host/emu_test.mjs`.
- The site: `tools/make_pages.py` (landing, installer, manual from `docs/MANUAL.md`, emulator) under `acd/`, with
  renders from `tools/site/shots.amb` and `tools/site/mockups.py` (cairo; the workflow makes them).

Tests: `CC=zcc sh tests/run_tests.sh` on this machine (see BUILDING.md).

ACD-1 is inspired by the classic 303-style workflow; it uses no Roland or Behringer names, code or panel art.
It is a fork of [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal, by way of HYP-1 and BIT-1,
under the GPL-3.0 (see LICENSE and LICENSING.md). M-VAVE and FM-1 are trademarks of their owners; ACD-1 is not
affiliated with M-VAVE.
