#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

"""Make the sounds of NewGUI's cues (ADR-163): mono, 48 kHz, 16 bit.

Synthesized with the standard library only and the same bytes on every run.
Writes one WAV file per cue of ngui::sound::Cue into a directory.

Usage: python3 libngui/data/sounds/make_sounds.py libngui/data/sounds
"""
import argparse
import math
import random
import struct
import wave
from pathlib import Path

RATE = 48000
PEAK = 0.5  # -6 dBFS, the loudest sample of the loudest sounds


def tone(freq, length, decay, partials=((1, 1.0),), attack=0.004, glide=1.0):
    """A struck tone; higher partials fade sooner; glide: end / start pitch."""
    n = int(length * RATE)
    out = [0.0] * n
    for ratio, level in partials:
        phase = 0.0
        for i in range(n):
            t = i / RATE
            phase += 2 * math.pi * freq * ratio * glide ** (t / length) / RATE
            out[i] += level * math.sin(phase) * math.exp(-t * ratio**0.7 / decay)
    a = int(attack * RATE)
    for i in range(min(a, n)):
        out[i] *= 0.5 - 0.5 * math.cos(math.pi * i / a)
    return out


def noise(length, decay, start, end, seed):
    """Noise through a low-pass whose corner moves from start to end (Hz)."""
    rng = random.Random(seed)
    n = int(length * RATE)
    out, y1, y2 = [], 0.0, 0.0
    for i in range(n):
        t = i / RATE
        k = 1 - math.exp(-2 * math.pi * start * (end / start) ** (t / length) / RATE)
        y1 += k * (rng.uniform(-1, 1) - y1)
        y2 += k * (y1 - y2)
        out.append(y2 * math.exp(-t / decay) * min(1.0, t / 0.006))
    return out


def mix(*parts):
    """Parts as (start in seconds, level, samples)."""
    out = [0.0] * max(int(s * RATE) + len(p) for s, _, p in parts)
    for s, level, p in parts:
        o = int(s * RATE)
        for i, v in enumerate(p):
            out[o + i] += level * v
    return out


def finish(samples, level):
    fade = int(0.015 * RATE)
    for i in range(fade):
        samples[-1 - i] *= i / fade
    top = max(abs(v) for v in samples)
    return [v / top * PEAK * level for v in samples]


BELL = ((1, 1.0), (2, 0.35), (3, 0.12), (4.2, 0.05))
WOOD = ((1, 1.0), (2.76, 0.25), (5.4, 0.08))
SOFT = ((1, 1.0), (2, 0.2), (3, 0.08))

SOUNDS = {
    # one bright bell: something to read
    "notice": lambda: finish(tone(880, 0.55, 0.13, BELL), 0.8),
    # a fourth up, repeated: look here before going on
    "warning": lambda: finish(mix((0, 0.9, tone(587, 0.30, 0.09, SOFT)),
                                  (0.13, 1.0, tone(784, 0.45, 0.12, SOFT))), 0.9),
    # low, a minor third down: it did not work
    "error": lambda: finish(mix((0, 1.0, tone(311, 0.28, 0.09, SOFT)),
                                (0.14, 1.0, tone(233, 0.50, 0.14, SOFT))), 1.0),
    # a major third and a fifth, rising: it worked
    "done": lambda: finish(mix((0, 0.7, tone(659, 0.25, 0.07, BELL)),
                               (0.08, 0.8, tone(831, 0.25, 0.07, BELL)),
                               (0.16, 1.0, tone(988, 0.50, 0.13, BELL))), 0.8),
    # a falling swish with a soft knock: something is gone
    "removed": lambda: finish(mix((0, 3.0, noise(0.30, 0.11, 5000, 500, 7)),
                                  (0.17, 0.5, tone(180, 0.18, 0.04, WOOD, glide=0.7))), 0.8),
    # a short wooden tick: no further here
    "limit": lambda: finish(tone(420, 0.09, 0.018, WOOD, attack=0.0015), 0.6),
}


def main():
    parser = argparse.ArgumentParser(
        description="Makes the sounds of NewGUI's cues as WAV files."
    )
    parser.add_argument("folder", type=Path, help="where the files go")
    folder = parser.parse_args().folder
    folder.mkdir(parents=True, exist_ok=True)
    for name, make in SOUNDS.items():
        data = b"".join(struct.pack("<h", round(v * 32767)) for v in make())
        with wave.open(str(folder / f"{name}.wav"), "wb") as f:
            f.setnchannels(1)
            f.setsampwidth(2)
            f.setframerate(RATE)
            f.writeframes(data)


if __name__ == "__main__":
    main()
