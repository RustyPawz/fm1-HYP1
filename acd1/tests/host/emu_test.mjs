// SPDX-License-Identifier: GPL-3.0-only
// The browser emulator's WebAssembly (web/emu/build_clang.sh) under Node: ACD-1 boots through its cards,
// plays its set on its own clock, follows MIDI clock in, sends notes and clock out, draws, takes a note in, and
// keeps a saved set across a switch-off (the page's localStorage, here the store's bytes).
//   node tests/host/emu_test.mjs build/emu/amb.wasm
import fs from "fs";
const buf = fs.readFileSync(process.argv[2] || "build/emu/amb.wasm");
const stub = new Proxy({}, { get: () => () => 0 });
let fails = 0;
const check = (ok, what) => { if (!ok) { console.log("FAIL " + what); fails++; } else console.log("  ok " + what); };

async function device(store) {
  const { instance } = await WebAssembly.instantiate(buf, { wasi_snapshot_preview1: stub, env: stub });
  const ex = instance.exports;
  if (ex._initialize) ex._initialize();
  for (const [obj, bytes] of Object.entries(store || {})) {
    new Uint8Array(ex.memory.buffer, ex.web_store(+obj), bytes.length).set(bytes);
    ex.web_store_set_len(+obj, bytes.length);
  }
  ex.web_master(2800);
  ex.web_boot();
  return ex;
}

// seconds of audio, with a clock in at bpm if given: the mix's level (dB), and NaNs
function run(ex, seconds, bpm) {
  let ms = 0, n = 0, nan = 0, frames = 0, tick = 0;
  for (let b = 0; b < 44100 * seconds / 128; b++) {
    ex.web_render(128);
    frames += 128;
    if (bpm) while (frames >= tick * 44100 * 60 / (bpm * 24)) { ex.web_midi_in(0xF8, 0, 0); tick++; }
    for (const c of [0, 1])
      for (const x of new Float32Array(ex.memory.buffer, ex.web_out(c), 128)) { if (Number.isNaN(x)) nan++; ms += x * x; }
    n += 256;
  }
  return { db: 10 * Math.log10(ms / n + 1e-20), nan };
}
function midiOut(ex) {
  const w = ex.web_midi_written(), ring = new Uint32Array(ex.memory.buffer, ex.web_midi_ring(), 1024), out = [];
  for (let i = Math.max(0, w - 1024); i < w; i++) out.push(ring[i % 1024]);
  return out;
}
const playing = (ex) => new Float32Array(ex.memory.buffer, ex.web_bg(), 12)[9] === 1;
const tap = (ex, b) => { ex.web_buttons(1 << b); run(ex, 0.06); ex.web_buttons(0); run(ex, 0.06); };

const ex = await device();
let r = run(ex, 6);                                           // the cards (3.2 s), then the set playing
check(r.nan === 0, "no NaN in the output");
check(r.db > -40, `the mix is heard (${r.db.toFixed(1)} dB)`);
check(ex.web_blits() > 20, `the screen is drawn (${ex.web_blits()} blits)`);
const distinct = new Set(new Uint16Array(ex.memory.buffer, ex.web_fb(), 240 * 240)).size;
check(distinct > 20, `the screen has ${distinct} colours`);
const out = midiOut(ex);
check(out.filter((p) => ((p >>> 8) & 0xF0) === 0x90).length > 5, "MIDI out: notes");
check(out.some((p) => ((p >>> 8) & 0xFF) === 0xF8), "MIDI out: clock");
check(ex.web_lit_buttons() !== 0, "the lights are lit");
check(playing(ex), "web_bg: playing");

// MIDI clock in: START, then 140 BPM; it follows (Sync is on by default); STOP stops
ex.web_midi_in(0xFA, 0, 0);
r = run(ex, 4, 140);
check(r.db > -40 && r.nan === 0 && playing(ex), "plays on MIDI clock");
ex.web_midi_in(0xFC, 0, 0);
run(ex, 0.5);
check(!playing(ex), "MIDI STOP stops it");

// a note in on the bass's channel (1): heard while stopped
ex.web_midi_in(0x90, 45, 100);
r = run(ex, 0.4);
ex.web_midi_in(0x80, 45, 0);
check(r.db > -50, `a note in plays the bass (${r.db.toFixed(1)} dB)`);

// SAVE, then a switch-off and on with the store's bytes, as the page keeps them
const B_SAVE = 7;
const w0 = ex.web_store_writes();
tap(ex, B_SAVE);
check(ex.web_store_writes() > w0, "SAVE writes the store");
const store = {};
for (let o = 0; o < ex.web_nobj(); o++) {
  const n = ex.web_store_len(o);
  if (n >= 0) store[o] = new Uint8Array(ex.memory.buffer, ex.web_store(o), n).slice();
}
check(Object.keys(store).length >= 2, `saved objects: ${Object.keys(store).join(", ")}`);
const ex2 = await device(store);
r = run(ex2, 5);
check(r.db > -40 && r.nan === 0 && playing(ex2), "boots again from the saved set and plays");

console.log(fails ? `emu: ${fails} FAILED` : "emu: all ok");
process.exit(fails ? 1 : 0);
