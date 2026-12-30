#!/usr/bin/env python3
# Part of HamFilter. Copyright (C) 2026 Tristan Clark. GPL v3 or later (see LICENSE).
"""Decode a HamFilter RECORD dump (serial monitor text) into a WAV file and
print an analysis of the raw ADC samples.

usage: decode_hamrec.py serial_log.txt [out.wav]

The serial log may contain Arduino IDE timestamps ("12:34:56.789 -> ") and any
other lines; only the text between "=== HAMREC START" and "=== HAMREC END" is
used. Each 12-bit ADC sample is two base64 characters (high 6 bits first).
"""
import re
import sys
import wave

import numpy as np

B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
VAL = {c: i for i, c in enumerate(B64)}
TS = re.compile(r"^\s*\d\d:\d\d:\d\d\.\d+\s*->\s?")
ANSI = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")


def decode(text):
    rate, n_expected, chk, chars, inside = 8000, None, None, [], False
    for line in text.splitlines():
        line = TS.sub("", ANSI.sub("", line))
        if "HAMREC START" in line:
            inside, chars = True, []
            m = re.search(r"rate=(\d+)", line)
            rate = int(m.group(1)) if m else rate
            m = re.search(r"samples=(\d+)", line)
            n_expected = int(m.group(1)) if m else None
            continue
        if "HAMREC END" in line:
            m = re.search(r"sum=(\d+)", line)
            chk = int(m.group(1)) if m else None
            break
        if inside:
            chars.extend(c for c in line if c in VAL)
    if len(chars) % 2:
        chars = chars[:-1]
    v = np.array([VAL[chars[i]] << 6 | VAL[chars[i + 1]] for i in range(0, len(chars), 2)], dtype=np.int32)
    return v, rate, n_expected, chk


def analyse(v, rate):
    print(f"samples {len(v)} ({len(v) / rate:.2f} s at {rate} Hz)")
    print(f"ADC min {v.min()} max {v.max()} mean {v.mean():.1f} (mid-scale 2048)")
    print(f"peak-to-peak {100 * (v.max() - v.min()) / 4095:.1f}% of full scale, "
          f"RMS {np.std(v):.1f} counts")
    clip = np.sum((v <= 8) | (v >= 4087))
    print(f"samples at the rails (clipped): {clip} ({100 * clip / len(v):.2f}%)")
    band = (v.max() - v.min()) // 50 + 2
    near_max, near_min = np.sum(v + band >= v.max()), np.sum(v <= v.min() + band)
    print(f"samples within 2% of the top/bottom: {near_max}/{near_min}"
          + ("  <-- FLAT-TOPPED: clipped before the ADC (input gain too high / source too hot)"
             if max(near_max, near_min) > 120 * len(v) / 24000 else ""))
    # Bit health: every bit of a live audio signal toggles ~50% of the time
    # (low bits) or follows the waveform (high bits). A bit that never changes
    # or is always equal to a neighbour indicates a wiring/ADC fault.
    print("bit  ones%  toggles%")
    for b in range(11, -1, -1):
        bits = (v >> b) & 1
        print(f"{b:3d}  {100 * bits.mean():5.1f}  {100 * np.mean(bits[1:] != bits[:-1]):7.1f}")
    x = (v - v.mean()).astype(float)
    jumps = np.abs(np.diff(x))
    big = np.sum(jumps > 1500)
    print(f"sample-to-sample jumps > 1500 counts (glitches): {big}")
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    f = np.fft.rfftfreq(len(x), 1 / rate)
    tot = spec[f > 60].sum() + 1e-12
    print("energy by band:")
    for lo, hi in [(0, 60), (60, 300), (300, 1000), (1000, 2000), (2000, 3000), (3000, rate / 2)]:
        e = spec[(f >= lo) & (f < hi)].sum()
        print(f"  {lo:5.0f}-{hi:5.0f} Hz  {10 * np.log10(e / tot + 1e-12):6.1f} dB")
    top = np.argsort(spec * (f > 40))[-5:][::-1]
    print("strongest tones (Hz):", ", ".join(f"{f[i]:.0f}" for i in top))


def main():
    text = open(sys.argv[1], encoding="utf-8", errors="replace").read()
    v, rate, n_expected, chk = decode(text)
    if len(v) == 0:
        sys.exit("no HAMREC data found")
    if n_expected and len(v) != n_expected:
        print(f"WARNING: expected {n_expected} samples, got {len(v)} (copy incomplete?)")
    if chk is not None:
        ok = (int(v.sum()) & 0xFFFF) == chk
        print(f"checksum {'OK' if ok else 'MISMATCH - text was damaged in copying'}")
    analyse(v, rate)
    out = sys.argv[2] if len(sys.argv) > 2 else "hamrec.wav"
    pcm = ((v - 2048) * 16).clip(-32768, 32767).astype("<i2")
    with wave.open(out, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())
    print("wrote", out)


if __name__ == "__main__":
    main()
