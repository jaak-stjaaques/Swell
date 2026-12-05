#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""SWELL's sound check: every voice, the effects and the levels, at their worst, on the computer.

  python3 tests/sound_check.py            the levels, clicks and the inner overflows of every scenario
  python3 tests/sound_check.py --cpu      also the instructions a frame (valgrind), the heaviest scenarios

Each scenario drives the FM-1's panel (keys, buttons, encoders) through the host build and listens to what comes out:
  PEAK   the highest sample (the FM-1's ceiling is 32767; the soft limiter starts at LIMIT_KNEE)
  RMS    the loudest quarter second (PLUMB, for comparison, sits near 3700)
  KNEE   how many samples reached the soft limiter (they are bent: a little distortion)
  CLICK  the sharpest jump against the loudness around it (a click, a glitch: over ~12 is suspect)
  SAT    the times a value hit a hard limit inside the voices or the effects (that is distortion): must be 0
A scenario FAILS when SAT > 0, PEAK > 24000 or CLICK is suspect. The host build and its WAV: build/host/check/."""
import array
import os
import re
import subprocess
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/host/check"
BIN = OUT / "dinghy"
LIMIT_KNEE = 14000

# FM-1 panel numbers (platform.c)
OCT_DN, OCT_UP, FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC = range(14)
E_ALG, K1, K2, K3, K4, E_PRE = 1, 2, 3, 4, 5, 6


class Script:
    def __init__(self):
        self.t, self.lines = 100, []

    def at(self, dt, line):
        self.t += dt
        self.lines.append(f"{self.t} {line}")
        return self

    def btn(self, b): return self.at(30, f"btn {b}")
    def enc(self, e, d): return self.at(10, f"enc {e} {d}")
    def keys(self, mask): return self.at(10, f"keys {mask:#x}")
    def down(self, b): return self.at(10, f"btndown {b}")
    def up(self, b): return self.at(10, f"btnup {b}")
    def wait(self, ms): self.t += ms; return self
    def page(self, b): return self.btn(HOME if b != HOME else EDIT).btn(b)   # (arrive fresh: no second press)

    def setup(self, engine, tone=100, chr=50, shape=None, steel=False, fx=None, fast=True, floor=100, pick=False, drift=50):
        s = self
        s.enc(E_ALG, -5).enc(E_ALG, engine)
        s.page(EDIT).enc(K1, -60).enc(K1, tone // 2).enc(K2, -60).enc(K2, chr // 2).enc(K3, -60).enc(K3, drift // 2).enc(K4, -60)
        s.page(ENV)
        if fast: s.enc(K1, -60).enc(K3, -60)
        s.enc(K4, -30).enc(K4, floor // 5)
        s.page(LFO).enc(K3, -60)                      # (no LFO: the plain sound)
        if shape is not None: s.page(HOME).enc(K1, -20).enc(K1, shape).enc(K2, -60)
        s.page(GLO).enc(K3, 1 if steel else -1)
        fx = fx or {}
        s.page(FX)
        for k, name in ((K1, "echo"), (K3, "hall"), (K4, "shimmer")): s.enc(k, -60).enc(k, fx.get(name, 0) // 2)
        s.btn(FX)                                     # FX 2
        s.enc(K1, -60).enc(K1, fx.get("feedback", 50) // 2).enc(K2, -60).enc(K2, fx.get("size", 80) // 2)
        s.enc(K3, -60).enc(K3, fx.get("dry", 100) // 2)
        s.btn(FX)
        if pick:
            s.page(ARP).enc(K2, 10).enc(K3, 20).btn(ARP)
        s.page(HOME)
        return s

    def text(self):
        return "\n".join(self.lines + [f"{self.t + 200} end"]) + "\n"


def chords(s, masks, hold):
    for m in masks:
        s.keys(m).wait(hold)
    return s


HI, LO, MID = 1 << 26, 1 << 0, 1 << 12


def scenarios():
    out = {}
    for e, name in enumerate(("GLASS", "CLOUD", "CHOIR")):
        # the dry voice, everything at its loudest: OCTAVES (the strings in unison: the highest peaks), STEEL BAR, the
        # pedal down, high and low
        s = Script().setup(e, shape=10, steel=True)
        s.down(OCT_DN)
        chords(s, [HI, LO, MID, HI | LO], 1500).down(OCT_UP).wait(800).up(OCT_UP).keys(0).wait(600)
        out[f"{name} dry, octaves, max"] = s
        # every shape, the bend, the glide
        s = Script().setup(e, tone=60, chr=30)
        s.page(HOME).enc(K2, 25)
        s.down(OCT_DN)
        for sh in range(12):
            s.page(HOME).enc(K1, -20).enc(K1, sh)
            s.keys(1 << (sh * 2 + 2)).wait(500).down(OCT_UP).wait(400).up(OCT_UP).wait(200)
        out[f"{name} shapes, glide, bends"] = s
        # the character swept (CHOIR: the vowels, GLASS: the ratios), a chord held
        s = Script().setup(e, chr=0)
        s.down(OCT_DN).keys(MID).wait(400)
        s.page(EDIT)
        for _ in range(25): s.enc(K2, 2).wait(120)
        out[f"{name} {('SHINE', 'WIDTH', 'VOWEL')[e]} swept"] = s
        # the LFO on VOWEL (the CHOIR's; the others: TONE), fast and deep, slow and deep
        s = Script().setup(e, chr=50)
        s.page(LFO).enc(K1, 10).enc(K2, -60).enc(K2, 45).enc(K3, 60).enc(K4, 50)
        s.page(HOME).down(OCT_DN)
        chords(s, [MID, HI | LO], 2500)
        s.page(LFO).enc(K2, -20)
        chords(s, [MID], 3000)
        out[f"{name} LFO on {('TONE', 'TONE', 'VOWEL')[e]}"] = s
        # every effect at its most, a long chord, then its tail
        s = Script().setup(e, fx={"echo": 100, "hall": 100, "shimmer": 100, "feedback": 90, "size": 100, "dry": 100})
        s.down(OCT_DN)
        chords(s, [HI | LO, MID], 3000).keys(0).up(OCT_DN).wait(4000)
        out[f"{name} all FX max"] = s
        # picked fast, with the effects
        s = Script().setup(e, fx={"echo": 60, "hall": 70, "shimmer": 40}, pick=True)
        s.down(OCT_DN)
        chords(s, [MID, HI, LO], 1500).keys(0).wait(1000)
        out[f"{name} picking"] = s
        # picking in time: chords changed off the beat, early and late; the picks must stay on the grid
        s = Script().setup(e, fx={"hall": 40}, pick=True)
        s.page(ARP).enc(K4, -60).enc(K4, 25).page(HOME).down(OCT_DN)
        for m, hold in ((MID, 733), (HI, 517), (LO, 1291), (MID | HI, 389), (HI, 977), (0, 300), (LO, 811), (MID, 1103)):
            s.keys(m).wait(hold)
        out[f"{name} picking in time"] = s
        # the heaviest load, for --cpu: six strings, every effect, the LFO, held 20 s (the setup is a small part of it)
        s = Script().setup(e, fx={"echo": 100, "hall": 100, "shimmer": 100, "feedback": 60, "size": 80, "dry": 100})
        s.page(LFO).enc(K3, 30).page(HOME).down(OCT_DN)
        chords(s, [HI | LO | MID], 20000)
        out[f"{name} cpu load"] = s
    # the 8 sounds as they come, the pedal swelling in and out, a progression of chords
    for p in range(8):
        s = Script()
        s.enc(E_PRE, -20).enc(E_PRE, p)
        s.keys(1 << 7).wait(300).down(OCT_DN).wait(3500)
        s.keys(1 << 12).wait(2500).down(OCT_UP).wait(1500).up(OCT_UP).keys(1 << 14).wait(3000)
        s.up(OCT_DN).wait(800).keys(0).wait(2500)
        out[f"preset {p + 1}"] = s
    return out


def build(cpu):
    OUT.mkdir(parents=True, exist_ok=True)
    subprocess.run(["cc", "-O2", "-g", "-fno-inline-functions-called-once", "-Wall", "-Wno-unused-function", "-DDINGHY_HOST"] + ([] if cpu else ["-DSOUND_CHECK"]) + ['-DAPP_VER="check"',
                    "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "-o", str(BIN), "firmware/src/dinghy.c"],
                   cwd=ROOT, check=True)


def analyse(wav):
    w = wave.open(str(wav))
    d = array.array("h", w.readframes(w.getnframes()))
    peak = max((abs(x) for x in d), default=0)
    win = 44100 // 4 * 2
    rms = 0
    for i in range(0, len(d), win):
        seg = d[i:i + win]
        if seg: rms = max(rms, (sum(x * x for x in seg) / len(seg)) ** 0.5)
    knee = sum(1 for x in d if abs(x) > LIMIT_KNEE)
    # clicks: the second difference of each channel against the local loudness (50 ms around)
    click = 0.0
    for ch in (0, 1):
        x = d[ch::2]
        loc = 1102
        for i in range(loc, len(x) - loc, 7):
            dd = abs(x[i] - 2 * x[i - 1] + x[i - 2])
            if dd < 600: continue
            seg = x[i - loc:i + loc:9]
            level = (sum(v * v for v in seg) / len(seg)) ** 0.5 + 200
            # the voice's own steepest slope there (the sound may simply be bright)
            slope = max(abs(seg[j] - 2 * seg[j - 1] + seg[j - 2]) for j in range(2, len(seg))) / 9 + 1
            click = max(click, dd / (level * 0.15 + slope * 3))
    return peak, rms, knee, click


def run(name, script, cpu):
    sf = OUT / (re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-") + ".txt")
    sf.write_text(script.text())
    tag = sf.stem
    cmd = [str(BIN), str(OUT / tag), str(sf)]
    r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    sat = {}
    for m in re.finditer(r"^SAT (\S+) (\d+)", r.stderr, re.M):
        if int(m[2]): sat[m[1]] = int(m[2])
    peak, rms, knee, click = analyse(OUT / f"{tag}.wav")
    # the picking hand's grid: the ticks evenly spaced, every pick on a tick (or forgiven, just after one)
    ticks = [int(m[1]) for m in re.finditer(r"^TICK (\d+)", r.stderr, re.M)]
    picks = [(int(m[1]), int(m[2])) for m in re.finditer(r"^PICK (\d+) late (\d+)", r.stderr, re.M)]
    grid = ""
    if picks:
        ticks = [t for t in ticks if t >= picks[0][0] - 20000]   # (from the playing on: the setup turns RATE)
        gaps = sorted(set(b - a for a, b in zip(ticks, ticks[1:])))
        tickset, off = set(ticks), 0
        for f, late in picks:
            if late == 0 and f not in tickset: off += 1
            if late > 2000: off += 1
        grid = f"  GRID {len(picks)} picks, ticks every {gaps[0]}..{gaps[-1]} frames, {off} off"
        if off or gaps[-1] - gaps[0] > 16: sat["grid"] = off or 1
    ipf = None
    if cpu:
        cg = OUT / f"{tag}.cg"
        subprocess.run(["valgrind", "--tool=callgrind", f"--callgrind-out-file={cg}", "--toggle-collect=app_audio*"] + cmd,
                       cwd=ROOT, capture_output=True)
        txt = cg.read_text(errors="ignore")
        m = re.search(r"^(?:summary|totals): (\d+)", txt, re.M)
        frames = (script.t + 200) * 441 // 10
        ipf = int(m[1]) // frames if m else None
    bad = sat or peak > 24000 or click > 12
    return dict(name=name, peak=peak, rms=int(rms), knee=knee, click=click, sat=sat, ipf=ipf, bad=bad, grid=grid)


def main():
    cpu = "--cpu" in sys.argv
    build(cpu)                                 # (--cpu: without the counters, as the FM-1 runs it)
    rows = []
    for name, s in scenarios().items():
        if cpu != ("cpu load" in name): continue
        r = run(name, s, cpu)
        rows.append(r)
        sat = ",".join(f"{k}:{v}" for k, v in r["sat"].items()) or "0"
        print(f"{'FAIL' if r['bad'] else 'ok  '} {r['name']:<28} PEAK {r['peak']:>5}  RMS {r['rms']:>5}  KNEE {r['knee']:>6}  "
              f"CLICK {r['click']:5.1f}  SAT {sat}" + (f"  CPU {r['ipf']} instr/frame" if r["ipf"] else "") + r["grid"], flush=True)
    bad = sum(1 for r in rows if r["bad"])
    print(f"{len(rows) - bad} of {len(rows)} scenarios clean")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
