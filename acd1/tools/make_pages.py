#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make the ACD-1 site: HYP-1's site has it under acd/ (the HYP-1 workflow runs this, then
tools/site/switcher.py adds the firmware dropdown to every page):

  index.html                  what ACD-1 is, and the ways in: try, install, manual, download, source
  img/                        screenshots (docs/img)
  emu/                        ACD-1 in the browser (build/emu, from web/emu/build_clang.sh)
  install/index.html          the web installer (web/amb_installer.html, with fm1pkg.js, fm1ota.js and
                              the package's metadata inlined; Chrome or Edge, Web MIDI)
  manual/index.html, img/     the manual (tools/manual_html.py, from docs/MANUAL.md)
  firmware/acd1-VERSION.fwsc   the package the installer writes; also the download

  tools/make_pages.py build/amb-1.0.1.fwsc 1.0.1 OUT_DIR

The package must be a release build (./build.sh --release X.Y): its identity, FM-1_7XXYYZZ, is what
the installer checks the download against and what the FM-1 reports after the install."""
import html
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SRC / "web"))
from make_site import product_of, strip_module  # noqa: E402  (Felucca's: the package format)

REPO = os.environ.get("REPO_URL", "https://github.com/RustyPawz/fm1-HYP1/tree/main/acd1")

LANDING = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ACD-1</title>
<meta name="description" content="ACD-1: a live acid box for the M-VAVE FM-1. An acid bass, a lead and a pad, each with a 16-step sequencer and ten banks, chained, linked and shaped live. By RedtailWorks.">
<meta name="theme-color" content="#0a0904">
<link rel="icon" type="image/png" href="img/favicon.png">
<meta property="og:title" content="ACD-1: a live acid box for the M-VAVE FM-1">
<meta property="og:image" content="img/acd-hero.png">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Barlow+Semi+Condensed:wght@400;500;600;700&display=swap">
<style>
/* the Yellow theme turned over for reading: black ground, acid yellow, the accent's red; and the red panda's rust
 * and cream for RedtailWorks (the same on every page: landing, installer, manual) */
:root { --ground: #0a0904; --card: #17150c; --card-2: #211e10; --ink: #fbf7e4; --muted: #b4ad8c; --rule: #3a3520;
        --purple: #d62418; --purple-2: #fade1e; --orange: #ff8a2a; --rust: #c85420; --cream: #f6ecde; --ice: #3caaff; color-scheme: dark; }
* { box-sizing: border-box; }
body { background: var(--ground); color: var(--ink); margin: 0; padding-inline: 16px; padding-block: 28px 64px;
       font: 400 18px/1.6 "Barlow Semi Condensed", "Helvetica Neue", Arial, sans-serif; }
main { max-width: 1040px; margin: 0 auto; }
h1, h2, h3, .ways strong, .tag { font-family: "Barlow Semi Condensed", "Helvetica Neue", Arial, sans-serif; }
header.site { display: flex; flex-wrap: wrap; align-items: baseline; gap: .4rem 1.4rem; margin: 0 0 1.2rem; }
header.site { align-items: center; }
header.site .home { font: 700 1.4rem "Barlow Semi Condensed", sans-serif; letter-spacing: .06em; color: var(--ink); text-decoration: none;
                    display: inline-flex; align-items: center; gap: .6rem; }
img.panda { image-rendering: pixelated; display: block; height: auto; }
header.site nav a.yt, footer a.yt { color: var(--orange); }
header.site nav { margin-left: auto; display: flex; flex-wrap: wrap; gap: .3rem 1.1rem; font-size: 1rem; }
img.hero { width: 100%; height: auto; display: block; border-radius: 14px; margin: 0 0 1.6rem; }
.lede { font-size: 1.3rem; line-height: 1.5; max-width: 44rem; margin: 0 0 1.8rem; }
.lede b { color: var(--purple-2); font-weight: 600; }
h2 { font-size: 1.5rem; font-weight: 700; letter-spacing: .04em; text-transform: uppercase; margin: 3rem 0 1rem;
     display: flex; align-items: center; gap: .7rem; }
h2::before { content: ""; width: 34px; height: 5px; background: linear-gradient(90deg, var(--purple-2) 0 62%, var(--purple) 62%); }
h3 { font-size: 1.1rem; font-weight: 600; letter-spacing: .03em; margin: 0 0 .3rem; color: var(--purple-2); }
.ways { display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); gap: 12px; margin: 0 0 1rem; }
.ways a { display: block; text-decoration: none; color: var(--ink); background: var(--card); border: 1px solid var(--rule);
          border-radius: 10px; padding: 14px 16px; transition: border-color .15s, background .15s; }
.ways a:first-child { background: linear-gradient(135deg, #4a3d06, #17150c); border-color: var(--purple-2); }
.ways a:nth-child(2) { border-color: var(--orange); }
.ways a:nth-child(5) { border-color: var(--rust); }
.ways a:hover, .ways a:focus-visible { border-color: var(--purple-2); background: var(--card-2); outline: none; }
.ways strong { font-weight: 700; font-size: 1.1rem; letter-spacing: .05em; text-transform: uppercase; display: block; }
.ways span { color: var(--muted); font-size: .98rem; }
.ways em.v { font-style: normal; text-transform: none; letter-spacing: 0; color: var(--orange); }
.grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(290px, 1fr)); gap: 14px; }
.card { background: var(--card); border: 1px solid var(--rule); border-radius: 10px; padding: 16px 18px; }
.card p { margin: 0; color: var(--muted); }
.card p b { color: var(--ink); font-weight: 600; }
.pair { display: grid; grid-template-columns: repeat(auto-fit, minmax(320px, 1fr)); gap: 14px; margin: 0 0 1rem; }
figure { margin: 0; }
figure img { width: 100%; height: auto; display: block; border-radius: 10px; border: 1px solid var(--rule); }
figcaption { color: var(--muted); font-size: .95rem; margin-top: .4rem; }
.shots { display: grid; grid-template-columns: repeat(auto-fill, minmax(200px, 1fr)); gap: 12px; }
.shots img { image-rendering: pixelated; }
table { border-collapse: collapse; width: 100%; font-size: 1rem; }
th, td { text-align: left; vertical-align: top; padding: .5rem .8rem .5rem 0; border-bottom: 1px solid var(--rule); }
th { font: 600 .85rem "Barlow Semi Condensed", sans-serif; letter-spacing: .08em; text-transform: uppercase; color: var(--muted); }
td:first-child { font-family: "Barlow Semi Condensed", sans-serif; font-weight: 600; white-space: nowrap; color: var(--purple-2); }
kbd { font: 600 .85em "Barlow Semi Condensed", sans-serif; background: var(--card-2); border: 1px solid var(--rule); border-radius: 4px; padding: 0 .35em; color: var(--orange); }
p.small, .credits { color: var(--muted); font-size: .95rem; }
a { color: var(--ink); text-decoration-color: var(--purple); text-decoration-thickness: 2px; text-underline-offset: 3px; }
a:hover { color: var(--purple-2); }
code { font-size: .9em; background: var(--card-2); padding: .05em .35em; border-radius: 4px; }
footer { margin-top: 3.5rem; padding-top: 1.2rem; border-top: 1px solid var(--rule); display: flex; flex-wrap: wrap; gap: .6rem 1.6rem; align-items: center; }
footer .rw { font: 700 1.05rem "Barlow Semi Condensed", sans-serif; letter-spacing: .08em; text-decoration: none; display: inline-flex; align-items: center; gap: .55rem; }
footer .rw span:nth-child(2) { color: var(--purple-2); } footer .rw span:last-child { color: var(--orange); }
.video { margin: 0 0 1.8rem; }
.video .frame { position: relative; aspect-ratio: 16 / 9; border-radius: 12px; overflow: hidden; border: 1px solid var(--rule); background: #000; }
.video iframe { position: absolute; inset: 0; width: 100%; height: 100%; border: 0; }
.video figcaption { display: flex; flex-wrap: wrap; gap: .3rem 1rem; justify-content: space-between; }
.video figcaption a { color: var(--orange); }
footer .ver { font-family: "Barlow Semi Condensed", sans-serif; color: var(--muted); font-size: .9rem; }
a.kofi { display: inline-flex; align-items: center; gap: .4em; background: var(--rust, #c85420); color: #fff8f0 !important; text-decoration: none; border-radius: 999px; padding: .15em .8em; font-weight: 600; } a.kofi:hover { background: var(--orange, #e8873a); color: #120d03 !important; }
.support { display: flex; flex-wrap: wrap; align-items: center; gap: .8rem 1.4rem; background: var(--card); border: 1px solid var(--rust);
           border-radius: 10px; padding: 16px 18px; margin: 2.4rem 0 0; }
.support p { margin: 0; color: var(--muted); flex: 1 1 22rem; }
.support p b { color: var(--ink); font-weight: 600; }
.support a.kofi { font-size: 1.05rem; padding: .5em 1.2em; }
.exp { font: 700 .72rem "Barlow Semi Condensed", sans-serif; letter-spacing: .12em; text-transform: uppercase; color: #1a0f05;
       background: #e8873a; border-radius: 999px; padding: .15em .7em; margin-left: .2rem; }
.expnote { background: #2a1d10; border: 1px solid #e8873a; border-radius: 10px; padding: 12px 16px; margin: 0 0 1.4rem; color: #f3dcc4; }
.expnote b { color: #ffb070; }
@media (max-width: 560px) { .lede { font-size: 1.15rem; } h2 { font-size: 1.25rem; } }
</style>
</head>
<body>
<main>
<header class="site"><a class="home" href="./"><img class="panda" src="img/panda.png" width="64" height="50" alt="">ACD-1<span class="exp">Experimental</span></a>
  <nav><a href="emu/">Emulator</a><a href="install/">Install</a><a href="manual/">Manual</a><a href="__REPO__">Source</a><a class="yt" href="https://www.youtube.com/@RedtailWorks">YouTube</a><a href="https://www.redtail.works">RedtailWorks</a></nav></header>
<img class="hero" src="img/acd-hero.png" width="1600" height="1161" alt="An M-VAVE FM-1 running ACD-1: three lanes of sixteen steps on an acid-yellow screen, bass, lead and pad, the step playing marked, the bass's filter on the knobs below.">
<p class="lede"><b>ACD-1</b> turns the M-VAVE FM-1 into a <b>live acid box</b>. An acid bass, a lead and a pad, each
with its own <b>16-step sequencer</b> and <b>ten banks</b> of sequences. Switch banks on the fly (the change lands at the end
of the bank, so it never trips), chain them into a song, link voices so one change moves them together, shift a
line an octave while it runs, and twist the filter while it squelches. Take any voice off its sequence and play it
from the keys over the others.</p>
<nav class="ways" aria-label="Get ACD-1">
  <a href="emu/"><strong>Try it in the browser</strong><span>The same code the FM-1 runs, with sound. Mouse, touch or keyboard; MIDI to your DAW; the FM-1 itself as a remote.</span></a>
  <a href="install/"><strong>Install <em class="v">v__VERSION__</em></strong><span>From Chrome or Edge, with the FM-1 connected by USB. Experimental: at your own risk.</span></a>
  <a href="manual/"><strong>Manual</strong><span>Every control, every page, every sound, on one page.</span></a>
  <a href="firmware/__PKG__"><strong>Download <em class="v">__PKG__</em></strong><span>For the command-line installer: <code>python3 tools/fm1_install.py __PKG__</code></span></a>
</nav>
<h2>The box</h2>
<div class="grid">
  <div class="card"><h3>Three voices</h3><p>The <b>bass</b>: a saw or square through a resonant four-pole filter swept by its envelope, with <b>accent</b>, <b>slide</b> and drive. The <b>lead</b>: two oscillators with sync and PWM, a filter, glide and vibrato. The <b>pad</b>: up to four notes of detuned oscillators, a slow filter and a chorus, chords from one key.</p></div>
  <div class="card"><h3>Ten banks a voice</h3><p>Each voice has ten banks of sixteen steps: a note, a gate (note, tie, rest), <b>accent</b>, <b>slide</b> and an octave a step; the pad a chord. Each bank has its own length (odd lengths drift against the others) and time (1/16, triplets, 1/8, 1/32).</p></div>
  <div class="card"><h3>Banks live</h3><p><b>PRESETS</b>, or <b>SEL</b> and a white key, picks the voice's next bank; it lands at the end of the bank playing (SEL + PRESETS: on the next step). <b>OCT-</b> / <b>OCT+</b> shift the line while it runs. A key transposes it.</p></div>
  <div class="card"><h3>Chains and links</h3><p>A chain plays banks in order, each up to eight times. <b>Link</b> voices into a group and a bank change on one moves them all, each to its own bank if you map it; a chain on a linked voice runs the whole group, a song in sections.</p></div>
  <div class="card"><h3>Write it, or roll it</h3><p><b>REC</b> on the Bank page: the keys write the steps, as it plays or stopped; the knobs set the gate, accent, slide and octave. <b>SEL + REC</b> rolls a fresh acid line in the set's key and scale, accents and slides where acid lines have them.</p></div>
  <div class="card"><h3>Space</h3><p>A ping-pong delay in time with the tempo, a plate reverb, a master drive and a DJ filter on one knob (low cut one way, high cut the other) for the drops. Swing, and the set's key and scale.</p></div>
  <div class="card"><h3>Duo, and SQUELCH</h3><p>Made to play with <b>RTM-8</b>: set Duo to Lead on one and Follow on the other, and they keep time, start and stop together, share the key and change banks on the same bar (over MIDI: a computer between them, a USB-MIDI host box, or two emulator tabs). <b>SEL + HOME</b> opens <b>SQUELCH</b>, a rhythm game over the groove playing: the line playing falls to a line, you hit the keys on time, and every hit opens the bass's filter further.</p></div>
</div>
<h2>Five sets</h2>
<figure><img src="img/acd-sets.png" width="2544" height="700" alt="Five ACD-1 Live screens: Sunburst, Phosphor, Ultraviolet, Cobalt and Ember, each in its own theme."></figure>
<p>A set is a whole jam: the three voices' banks, chains, links and sounds, the tempo, the swing and the space.
Five come with it, each its own key and feel: <b>Sunburst</b> (A minor, 126), <b>Phosphor</b> (E phrygian, 132),
<b>Ultraviolet</b> (D dorian, 120), <b>Cobalt</b> (G minor pentatonic, 124) and <b>Ember</b> (C minor, 138), the three
voices linked and a chain on the bass running each one. Change anything and SAVE keeps it; hold SAVE on the Setup
page to have the set back as it came.</p>
<div class="pair">
  <figure><img src="img/acd-device-voice.png" width="1600" height="1161" alt="The FM-1 on the bass's Filter page: cutoff, resonance, env mod and decay, the filter's curve drawn."><figcaption><b>The squelch:</b> each voice's pages on ENV, the four knobs live while it plays.</figcaption></figure>
  <figure><img src="img/acd-device-rec.png" width="1600" height="1161" alt="The FM-1 writing: SEQ and REC lit, notes going into the bass's bank."><figcaption><b>Writing:</b> REC on, the keys write the steps and the cursor moves on.</figcaption></figure>
</div>
<div class="pair">
  <figure><img src="img/acd-device-chain.png" width="1600" height="1161" alt="The FM-1 on the Chain page: the bass's chain of banks and repeats, the link and its map."><figcaption><b>Chains:</b> banks in order, repeats, the link group and its map.</figcaption></figure>
  <figure><img src="img/acd-device-keys.png" width="1600" height="1161" alt="The FM-1 with the lead off its sequence, keys held, playing over the bass and pad."><figcaption><b>Play over it:</b> FX takes the cursor voice off its sequence; the keys play it.</figcaption></figure>
</div>
<div class="pair">
  <figure><img src="img/acd-device-mutes.png" width="1600" height="1161" alt="The FM-1 with FX held: the three voices' mutes, the lead muted."><figcaption><b>Mutes:</b> hold FX; black keys 1&ndash;3 mute, white keys 1&ndash;3 solo.</figcaption></figure>
  <figure><img src="img/acd-device-clock.png" width="1600" height="1161" alt="The FM-1 on MIDI clock: the Device page with Sync on Clock."><figcaption><b>To your DAW:</b> it follows MIDI clock (START, STOP), sends its own, and sends each voice's notes on its own channel.</figcaption></figure>
</div>
<h2>Themes</h2>
<figure><img src="img/acd-themes.png" width="2544" height="700" alt="Five ACD-1 screens in its themes: Yellow, Green, Purple, Blue, Red."></figure>
<p>Five screen themes on the Setup page: Yellow (black on acid yellow), Green (phosphor on black), Purple, Blue and Red, each with its own voice colours.</p>
<h2>Screens</h2>
<div class="shots">
  <figure><img src="img/acd-screen-splash.png" width="480" height="480" alt="The boot screen: a pixel red panda on the RedtailWorks name"><figcaption>Switching on</figcaption></figure>
  <figure><img src="img/acd-screen-splash-acd.png" width="480" height="480" alt="The second boot screen: ACD-1 in big yellow letters, and A LIVE ACID BOX under it"><figcaption>&hellip;then ACD-1</figcaption></figure>
  <figure><img src="img/acd-screen-live.png" width="480" height="480" alt="The Live page"><figcaption>Live</figcaption></figure>
  <figure><img src="img/acd-screen-bank.png" width="480" height="480" alt="The Bank page"><figcaption>Bank</figcaption></figure>
  <figure><img src="img/acd-screen-voice-lead.png" width="480" height="480" alt="The lead's Osc page"><figcaption>Lead</figcaption></figure>
  <figure><img src="img/acd-screen-voice-pad.png" width="480" height="480" alt="The pad's Osc page"><figcaption>Pad</figcaption></figure>
  <figure><img src="img/acd-screen-space.png" width="480" height="480" alt="The Space page: the delay"><figcaption>Space</figcaption></figure>
  <figure><img src="img/acd-screen-help.png" width="480" height="480" alt="SEQ's help card"><figcaption>Help cards</figcaption></figure>
</div>
<h2>Credits</h2>
<p class="credits">ACD-1 is a fork of <a href="https://github.com/charlesvestal/fm1-amb">AMB-1</a> by Charles Vestal, by way of HYP-1 and BIT-1. Its sounds are synthesised.
It is inspired by the classic acid bass workflow; it is not affiliated with, or endorsed by, the makers of any instrument.
The platform (USB, update loader, storage, installer) is <a href="https://github.com/hugelton/Felucca">Felucca</a> by Leo Kuroshita (@kurogedelic), Hügelton Instruments.
Screen font: Barlow Semi Condensed (SIL OFL). GPL-3.0.
M-VAVE and FM-1 are trademarks of their owners; ACD-1 is not affiliated with M-VAVE.</p>
<p class="small">To go back to the official firmware, use the installer's "Back to the stock firmware", or
M-VAVE's updater, M-UPGRADE. Installing firmware is at your own risk.</p>
<footer><a class="rw" href="https://www.redtail.works"><img class="panda" src="img/panda.png" width="48" height="38" alt=""><span>REDTAIL</span><span>WORKS</span></a>
  <span class="small">ACD-1 is a RedtailWorks project &middot; <a href="https://www.redtail.works">www.redtail.works</a> &middot; <a class="yt" href="https://www.youtube.com/@RedtailWorks">YouTube</a> &middot; <a href="__REPO__">source</a></span><span class="ver">version __VERSION__</span></footer>
</main>
</body>
</html>
"""


def main(pkg, version, out):
    pkg, out = Path(pkg), Path(out)
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_7\d{6}", product):
        raise SystemExit(f"{pkg}: identity {product!r}: make a release build (./build.sh --release X.Y)")
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: no update loader in it")
    name = f"acd1-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"
    if out.exists():
        shutil.rmtree(out)
    for d in ("install", "manual", "firmware"):
        (out / d).mkdir(parents=True)
    shutil.copy(pkg, out / "firmware" / name)
    # the installer
    page = (SRC / "web" / "amb_installer.html").read_text(encoding="utf-8")
    lib = strip_module((SRC / "web" / "fm1pkg.js").read_text(encoding="utf-8")) + "\n" + \
        strip_module((SRC / "web" / "fm1ota.js").read_text(encoding="utf-8"))
    meta = json.dumps({"version": version, "product": product, "pkg": "../firmware/" + name})
    for mark in ("/*LIB*/", "/*META*/"):
        if page.count(mark) != 1:
            raise SystemExit(f"amb_installer.html must contain {mark} once")
    page = page.replace("https://github.com/charlesvestal/fm1-amb", REPO).replace("github.com/charlesvestal/fm1-amb", REPO[8:])
    (out / "install" / "index.html").write_text(page.replace("/*LIB*/", lib).replace("/*META*/", meta), encoding="utf-8")
    # the manual (a complete page; its images beside it)
    subprocess.run([sys.executable, str(SRC / "tools" / "manual_html.py"), str(SRC / "docs" / "MANUAL.md"),
                    str(out / "manual" / "index.html")], check=True, capture_output=True)
    man = out / "manual" / "index.html"                 # the build's own version, wherever the manual names one
    man.write_text(re.sub(r"ACD-1 version \d+\.\d+\.\d+", "ACD-1 version " + html.escape(version), man.read_text(encoding="utf-8")),
                   encoding="utf-8")
    shutil.copytree(SRC / "docs" / "img", out / "manual" / "img")
    # the landing page and its screenshots
    shutil.copytree(SRC / "docs" / "img", out / "img")
    (out / "index.html").write_text(LANDING.replace("__VERSION__", html.escape(version)).replace("__PKG__", name)
                                    .replace("__REPO__", REPO), encoding="utf-8")
    emu = SRC / "build" / "emu"
    if not (emu / "amb.wasm").exists():
        raise SystemExit("no build/emu/amb.wasm: run web/emu/build_clang.sh")
    shutil.copytree(emu, out / "emu")
    (out / ".nojekyll").write_text("")
    print(f"site: {out}: index.html, install/ ({product}), manual/, emu/, firmware/{name} ({len(raw)} B)")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
