#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The unbricker's page: for an FM-1 that won't start, or a newer FM-1 stuck on a build that ignores updates.
M-VAVE's stock firmware goes back through the chip's own update mode, over USB, with nothing else needed.

  unbrick/index.html             what it's for, and how: Windows, macOS, Linux
  unbrick/FM-1-Unbricker.exe     Windows (tools/unbricker/fm1_rescue.py, built by PyInstaller in the workflow)
  unbrick/fm1_rescue.py          every system (the .exe's source; fm1-base's, with Windows added)
  unbrick/fm1_rescue.sh          macOS and Linux: one command that sets it up and runs it

  python3 tools/site/unbrick.py build/pages [FM-1-Unbricker.exe]
"""
import html
import os
import shutil
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[2]
TOOL = SRC / "tools" / "unbricker"

PAGE = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>FM-1 Unbricker</title>
<meta name="description" content="Put M-VAVE's stock firmware back on an FM-1 that won't start or won't take updates, over USB, from Windows, macOS or Linux. By RedtailWorks.">
<meta name="theme-color" content="#141318">
<link rel="icon" type="image/png" href="../img/favicon.png">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Chakra+Petch:wght@500;600;700&family=Barlow+Semi+Condensed:wght@400;500;600&display=swap">
<style>
:root { --ground: #141318; --card: #1e1c24; --card-2: #26232e; --ink: #f2f0f6; --muted: #aaa6b6; --rule: #36323f;
        --orange: #e8873a; --rust: #c85420; --ok: #7dd87d; color-scheme: dark; }
* { box-sizing: border-box; }
body { background: var(--ground); color: var(--ink); margin: 0; padding: 24px 16px 64px;
       font: 400 18px/1.6 "Barlow Semi Condensed", "Helvetica Neue", Arial, sans-serif; }
main { max-width: 900px; margin: 0 auto; }
header.site { display: flex; flex-wrap: wrap; align-items: center; gap: .4rem 1.2rem; margin: 0 0 1.6rem; }
header.site a.back { color: var(--orange); text-decoration: none; font-weight: 600; }
header.site nav { margin-left: auto; display: flex; gap: 1rem; font-size: 1rem; }
a { color: var(--ink); text-decoration-color: var(--orange); text-decoration-thickness: 2px; text-underline-offset: 3px; }
h1 { font: 700 2.4rem/1.1 "Chakra Petch", sans-serif; letter-spacing: .03em; margin: 0 0 .6rem; }
h1 em { font-style: normal; color: var(--orange); }
h2 { font: 700 1.35rem "Chakra Petch", sans-serif; letter-spacing: .04em; text-transform: uppercase; margin: 2.6rem 0 .8rem; }
.lede { font-size: 1.25rem; color: var(--ink); max-width: 44rem; }
.card { background: var(--card); border: 1px solid var(--rule); border-radius: 10px; padding: 16px 20px; margin: 0 0 14px; }
.card h3 { font: 600 1.15rem "Chakra Petch", sans-serif; margin: 0 0 .4rem; color: var(--orange); }
.card p, .card li { color: var(--muted); }
.card b, .card strong { color: var(--ink); font-weight: 600; }
ol { padding-left: 1.3rem; } li { margin: .3rem 0; }
a.dl { display: inline-flex; align-items: center; gap: .5em; background: var(--orange); color: #1a0f05; text-decoration: none;
       font-weight: 700; border-radius: 8px; padding: .5em 1.1em; margin: .3rem .6rem .3rem 0; }
a.dl:hover { background: #ffa25a; }
a.dl.alt { background: var(--card-2); color: var(--ink); border: 1px solid var(--rule); }
code, pre { font: 500 .92em ui-monospace, Consolas, monospace; background: #0d0c11; border: 1px solid var(--rule); border-radius: 6px; }
code { padding: .05em .35em; }
pre { padding: .7em .9em; overflow-x: auto; white-space: pre-wrap; word-break: break-all; color: #e6e2ee; }
.when { display: grid; grid-template-columns: repeat(auto-fit, minmax(260px, 1fr)); gap: 14px; }
.safe li::marker { color: var(--ok); }
p.small, .small { color: var(--muted); font-size: .95rem; }
.warn { border-color: var(--orange); }
footer { margin-top: 3rem; padding-top: 1rem; border-top: 1px solid var(--rule); color: var(--muted); font-size: .95rem; }
</style>
</head>
<body>
<main>
<header class="site"><a class="back" href="../">&larr; All firmwares</a>
  <nav><a href="__REPO__/tree/main/tools/unbricker">Source</a><a href="https://www.youtube.com/@RedtailWorks">YouTube</a><a href="https://www.redtail.works">RedtailWorks</a></nav></header>
<h1>FM-1 <em>Unbricker</em></h1>
<p class="lede">Puts M-VAVE's stock firmware back on an FM-1 over USB, through the chip's own update mode. No extra
hardware, no soldering, and nothing to install on Windows.</p>

<div class="when">
  <div class="card"><h3>An FM-1 that won't start</h3><p>A firmware that crashes at start-up, a blank screen, or an install
  that was cut off.</p></div>
  <div class="card"><h3>A newer FM-1 that won't update</h3><p>Recently sold FM-1s have a different flash chip. Builds from
  before 13 November 2026 (HYP-1 1.5.62 and earlier, the others before 0.0.96) run on them but ignore every update,
  stock firmware included. Run this once, then install anything normally.</p></div>
</div>

<h2>First: the update mode</h2>
<div class="card">
<p>Plug the FM-1 into the computer, switch it on and <b>hold OCT&minus; and OCT+ together for 5 seconds</b>. It's
now in the chip's update mode, waiting on USB. (If it crashes as it starts, it often gets there by itself after a couple of
tries: just plug it in and switch it on.) Each tool below waits for it, so you can start the tool first.</p>
</div>

<h2>Windows</h2>
<div class="card">
__WINDOWS__
</div>

<h2>macOS and Linux</h2>
<div class="card">
<ol>
  <li>Open <b>Terminal</b> and paste this, then press Return:
<pre>bash -c "$(curl -fsSL __SITE__unbrick/fm1_rescue.sh)"</pre></li>
  <li>On a Mac, the first time, it may ask to install Apple's command line tools: click Install, then run the command again.</li>
  <li>It asks for your computer's password (nothing shows while you type): the system has to hand it the FM-1.</li>
  <li>Put the FM-1 in update mode. It checks the FM-1, saves a backup, and asks you to type <b>yes</b> before it writes.</li>
</ol>
<p><a class="dl alt" href="fm1_rescue.sh" download>fm1_rescue.sh</a><a class="dl alt" href="fm1_rescue.py" download>fm1_rescue.py</a></p>
</div>

<h2>What it does</h2>
<div class="card safe">
<ol>
  <li>Gets M-VAVE's own firmware: FM-1 V16 from M-VAVE, V15 from the Internet Archive (M-VAVE no longer offers it).
  A copy already in your Downloads or on your Desktop is used instead. Each is checked against its known checksum.</li>
  <li>Loads JieLi's flash loader into the FM-1's memory (downloaded from
  <a href="https://github.com/kagaimiq/jl-uboot-tool">jl-uboot-tool</a> and checked too) and reads the chip and flash.
  Anything but the FM-1's chip and its two flash parts: it stops, having written nothing.</li>
  <li>Reads the whole flash and <b>saves a backup</b> (<code>fm1-backup-&hellip;.bin</code>, in the <code>fm1-rescue</code>
  folder in your home folder) before anything else.</li>
  <li>Picks the stock version whose bootloader your FM-1 already has, and <b>never touches the bootloader</b> or the
  device data above the firmware.</li>
  <li>Asks you. Then writes only the parts that differ, reads each one back, reads the whole flash again to check, and
  restarts the FM-1 into stock. Cut short, it stays in update mode: run it again.</li>
</ol>
<p class="small">After that, M-VAVE's updater (M-UPGRADE) and every firmware's installer on this site work as usual.</p>
</div>

<h2>If it doesn't work</h2>
<div class="card">
<ul>
  <li><b>It never finds the FM-1:</b> use a USB cable that carries data (many charging cables don't) and plug it in directly,
  not through a hub. Hold OCT&minus; and OCT+ a little longer.</li>
  <li><b>Windows: &ldquo;run it as an administrator&rdquo;:</b> right-click FM-1-Unbricker.exe and choose Run as administrator.</li>
  <li><b>Anything else:</b> copy the whole window's text and post it on
  <a href="__REPO__/issues">GitHub</a>, with the backup if it made one.</li>
</ul>
</div>

<footer>
<p>The unbricker is Charles Vestal's FM-1 rescue (from <a href="https://github.com/charlesvestal/fm1-x0x">fm1-x0x</a> and
fm1-base, MPL-2.0), on the protocol of <a href="https://github.com/kurogedelic/FM-1-transporter">FM-1-transporter</a> by
Leo Kuroshita (@kurogedelic), with Windows support and the Windows program by RedtailWorks. JieLi's flash loader comes
from <a href="https://github.com/kagaimiq/jl-uboot-tool">jl-uboot-tool</a> (MIT). M-VAVE's firmware is downloaded from
M-VAVE and the Internet Archive, never stored here. M-VAVE and FM-1 are trademarks of their owners; this tool is not
affiliated with M-VAVE. Using it is at your own risk.</p>
<p>A <a href="https://www.redtail.works">RedtailWorks</a> project.</p>
</footer>
</main>
</body>
</html>
"""

WIN_EXE = """<ol>
  <li>Download <b>FM-1-Unbricker.exe</b> and double-click it.</li>
  <li>Windows asks whether to let it make changes: choose <b>Yes</b> (it needs an administrator to talk to the FM-1).
  If a blue &ldquo;Windows protected your PC&rdquo; box appears first, choose <b>More info</b>, then <b>Run anyway</b>:
  the program is new and not signed.</li>
  <li>It downloads M-VAVE's firmware, then waits. Put the FM-1 in update mode.</li>
  <li>It checks the FM-1, saves a backup, and asks you to type <b>yes</b> before it writes. About a minute later the FM-1
  restarts into the stock firmware.</li>
</ol>
<p><a class="dl" href="FM-1-Unbricker.exe" download>Download FM-1-Unbricker.exe</a><span class="small">__SIZE__ &middot; Windows 10 and 11</span></p>
<p class="small">Or with Python installed, in a terminal opened as administrator: <code>python fm1_rescue.py</code>.</p>"""

WIN_PY = """<ol>
  <li>Install <a href="https://www.python.org/downloads/">Python</a> from python.org (tick &ldquo;Add python.exe to PATH&rdquo;).</li>
  <li>Download <a href="fm1_rescue.py" download>fm1_rescue.py</a>.</li>
  <li>Open <b>Terminal</b> as administrator (right-click Start, Terminal (Admin)), go to your Downloads folder and run:
<pre>cd $HOME\\Downloads
python fm1_rescue.py</pre></li>
  <li>It downloads M-VAVE's firmware and waits. Put the FM-1 in update mode; it checks, saves a backup and asks you to
  type <b>yes</b> before it writes.</li>
</ol>"""


def main(root, exe=None):
    out = Path(root) / "unbrick"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    for f in ("fm1_rescue.py", "fm1_rescue.sh"):
        shutil.copy(TOOL / f, out / f)
    win = WIN_PY
    if exe and Path(exe).is_file():
        shutil.copy(exe, out / "FM-1-Unbricker.exe")
        win = WIN_EXE.replace("__SIZE__", f"{Path(exe).stat().st_size / 1e6:.1f} MB")
    repo = os.environ.get("REPO_URL", "https://github.com/RustyPawz/fm1-HYP1")
    site = os.environ.get("SITE_URL", "https://rustypawz.github.io/fm1-HYP1/")
    page = PAGE.replace("__WINDOWS__", win).replace("__REPO__", html.escape(repo)).replace("__SITE__", html.escape(site))
    (out / "index.html").write_text(page, encoding="utf-8")
    print(f"unbrick: {out} ({'with' if win is not WIN_PY else 'without'} the Windows program)")


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    main(*sys.argv[1:3])
