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
header.site h1 { margin: 0; }
header.site nav { margin-left: auto; display: flex; gap: 1rem; font-size: 1rem; }
.card.get h3 { margin-top: 1.1rem; } .card.get h3:first-child { margin-top: 0; }
ol.steps { padding-left: 1.4rem; } ol.steps li { margin: .5rem 0; color: var(--muted); } ol.steps b { color: var(--ink); }
details { background: var(--card); border: 1px solid var(--rule); border-radius: 10px; padding: 10px 18px; margin: 0 0 10px; }
details summary { cursor: pointer; font: 600 1.05rem "Chakra Petch", sans-serif; color: var(--ink); }
details p, details li { color: var(--muted); }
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
<header class="site"><h1>FM-1 <em>Unbricker</em></h1>
  <nav><a href="__REPO__/tree/main/tools/unbricker">Source</a><a href="https://www.redtail.works">RedtailWorks</a></nav></header>
<p class="lede">Puts M-VAVE's stock firmware back on an FM-1 that won't start, or a newer FM-1 that won't take updates.
Over USB, nothing else needed.</p>

<div class="card get">
__WINDOWS__
<h3>macOS and Linux</h3>
<p>Paste this into Terminal and press Return (it asks for your computer's password):</p>
<pre>bash -c "$(curl -fsSL __SITE__unbrick/fm1_rescue.sh)"</pre>
</div>

<h2>How</h2>
<ol class="steps">
  <li><b>Start the unbricker.</b> It gets M-VAVE's firmware and waits for the FM-1.</li>
  <li><b>Plug in the FM-1, switch it on, and hold OCT&minus; and OCT+ together for 5 seconds.</b> That's the chip's update mode.</li>
  <li><b>Type yes when it asks.</b> It has checked the FM-1 and saved a backup first. About a minute later the FM-1 restarts
  into the stock firmware; then any installer on this site works again.</li>
</ol>

<details><summary>When you need it</summary>
<p>An FM-1 that won't start: a firmware that crashes at start-up, a blank screen, an install that was cut off (it often
reaches update mode by itself: just plug it in and switch it on). Or a recently sold FM-1, with the newer flash chip, still
on a build from before 13 November 2026 (HYP-1 1.5.62 and earlier, the others before 0.0.96): those run but ignore every
update. Run this once, then install anything normally.</p></details>

<details><summary>What it does</summary>
<ol>
  <li>Gets M-VAVE's own firmware, V16 from M-VAVE and V15 from the Internet Archive (or a copy already in your Downloads
  or on your Desktop), each checked against its known checksum.</li>
  <li>Loads JieLi's flash loader into the FM-1's memory (from <a href="https://github.com/kagaimiq/jl-uboot-tool">jl-uboot-tool</a>,
  checked too) and checks the chip and flash; anything that isn't an FM-1, it stops, having written nothing.</li>
  <li>Reads the whole flash and saves a backup (<code>fm1-backup-&hellip;.bin</code>, in the <code>fm1-rescue</code> folder
  in your home folder).</li>
  <li>Picks the stock version whose bootloader the FM-1 already has, and never touches the bootloader or the device data.</li>
  <li>After your yes, writes only what differs, reads each part back, checks the whole flash and restarts the FM-1. Cut
  short, it stays in update mode: run it again.</li>
</ol></details>

<details><summary>If it doesn't work</summary>
<ul>
  <li><b>It never finds the FM-1:</b> use a USB cable that carries data, plugged in directly (not through a hub), and hold
  OCT&minus; and OCT+ a little longer.</li>
  <li><b>Windows says to run it as an administrator:</b> right-click FM-1-Unbricker.exe and choose Run as administrator.</li>
  <li><b>Anything else:</b> copy the window's text and post it on <a href="__REPO__/issues">GitHub</a>.</li>
</ul></details>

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

WIN_EXE = """<h3>Windows</h3>
<p><a class="dl" href="FM-1-Unbricker.exe" download>Download FM-1-Unbricker.exe</a><span class="small">__SIZE__ &middot; Windows 10 and 11</span></p>
<p class="small">Double-click it and choose Yes when Windows asks (it needs an administrator to reach the FM-1). If
&ldquo;Windows protected your PC&rdquo; appears first: More info, then Run anyway (the program is new and not signed).</p>"""

WIN_PY = """<h3>Windows</h3>
<p>Install <a href="https://www.python.org/downloads/">Python</a>, download <a class="dl alt" href="fm1_rescue.py" download>fm1_rescue.py</a>,
then in a terminal opened as administrator: <code>python fm1_rescue.py</code> (from the folder it's in).</p>"""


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
