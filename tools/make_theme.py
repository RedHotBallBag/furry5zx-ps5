#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
Writes the home screen tune (assets/brand/theme.wav): an original 32 second loop, square waves
taking turns the way a one-voice Spectrum tune does, over a soft bass. Standard library only.
"""
import math
import os
import random
import struct
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SR = 48000
BEAT = 60.0 / 120
BARS = 16
N = int(SR * BEAT * 4 * BARS)
L = [0.0] * N
R = [0.0] * N


def hz(note):
    return 440.0 * 2 ** ((note - 69) / 12)


def add(start, length, f, amp, shape, pan=0.5, attack=0.004, release=0.08):
    first = int(start * SR)
    phase = 0.0
    for i in range(int((length + release) * SR)):
        t = i / SR
        env = min(1.0, t / attack) * (1.0 if t < length else max(0.0, 1 - (t - length) / release))
        phase = (phase + f / SR) % 1.0
        if shape == "square":
            s = 1.0 if phase < 0.5 else -1.0
        elif shape == "pulse":
            s = 1.0 if phase < 0.2 else -1.0
        else:  # triangle
            s = 4 * abs(phase - 0.5) - 1
        j = (first + i) % N  # wrap, so the loop has no seam
        L[j] += s * env * amp * (1 - pan)
        R[j] += s * env * amp * pan


# D minor, B flat, F, C: root note and the steps of its chord
CHORDS = [(50, (0, 3, 7)), (46, (0, 4, 7)), (53, (0, 4, 7)), (48, (0, 4, 7))]
# eight half-bar notes, in semitones above the chord's root
TUNE = [(12, 19), (16, 12), (19, 16), (14, 12), (24, 19), (16, 19), (12, 16), (19, 14)]

for bar in range(BARS):
    root, chord = CHORDS[bar % 4]
    t = bar * 4 * BEAT
    for beat in range(4):
        add(t + beat * BEAT, BEAT * 0.8, hz(root - 12 + (12 if beat % 2 else 0)), 0.22, "triangle")
    for step in range(16):
        note = root + 12 + chord[(0, 1, 2, 1)[step % 4]] + (12 if step % 8 >= 4 else 0)
        add(t + step * BEAT / 4, BEAT / 4 * 0.55, hz(note), 0.055, "pulse", 0.28 if step % 2 else 0.72)
    if bar >= 4:
        first, second = TUNE[bar % 8]
        if second > 12 and chord[1] == 3 and second == 16:
            second = 15
        if first == 16 and chord[1] == 3:
            first = 15
        add(t, BEAT * 1.7, hz(root + 12 + first), 0.07, "square")
        add(t + 2 * BEAT, BEAT * 1.4, hz(root + 12 + second), 0.06, "square")

noise = random.Random(5)
for bar in range(BARS):
    for beat in range(4):
        start = int((bar * 4 + beat + 0.5) * BEAT * SR)
        for i in range(int(0.03 * SR)):
            v = (noise.random() * 2 - 1) * math.exp(-i / SR * 110) * 0.045
            L[(start + i) % N] += v
            R[(start + i) % N] += v * 0.8

peak = max(max(map(abs, L)), max(map(abs, R)))
gain = 0.6 / peak
out = os.path.join(ROOT, "assets", "brand", "theme.wav")
os.makedirs(os.path.dirname(out), exist_ok=True)
with wave.open(out, "wb") as w:
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(SR)
    w.writeframes(b"".join(struct.pack("<hh", int(L[i] * gain * 32767), int(R[i] * gain * 32767)) for i in range(N)))
print("wrote", out, N // SR, "s")
