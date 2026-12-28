"""Writes a synthetic electric guitar, to level the factory sounds. For measurements only.

    python lab/guitar.py di.wav 0.2
    build/windows/lab/Release/silverland_lab.exe presets in=di.wav

The second argument is the peak of a hard strum, in volts. Plucked strings (Karplus-Strong), then a
single coil: three strums from soft to hard, a riff and a short solo, 11 seconds in all.
"""

import math
import random
import struct
import sys

RATE = 48000
FULL_SCALE_VOLTS = 4.36  # docs/adr/0004-calibration-et-tests.md


def pluck(samples, start, hertz, seconds, strength):
    period = int(RATE / hertz)
    line = [random.uniform(-1, 1) for _ in range(period)]
    for _ in range(int(1 + (1 - strength) * 4)):  # a softer pick is duller
        line = [(line[i] + line[i - 1]) / 2 for i in range(period)]
    mean = sum(line) / period
    line = [value - mean for value in line]

    length = int(seconds * RATE)
    decay = 0.5 ** (1 / (hertz * (1.6 if hertz < 200 else 1.12)))
    string = []
    for i in range(length):
        k = i % period
        string.append(line[k])
        line[k] = (0.75 * line[k] + 0.25 * line[(k + 1) % period]) * decay

    tone = 1 - math.exp(-2 * math.pi * max(3 * hertz, 450) / RATE)
    pick = max(1, int(period * 0.15))
    level = 0.0
    for i in range(length):
        level += tone * (string[i] - level)
        string[i] = level
    for i in range(length):
        comb = string[i - pick] if i >= pick else 0
        ends = min(1, i / 20) * min(1, (length - i) / 2400)
        samples[start + i] += strength * (string[i] - 0.8 * comb) * ends


def pickup(samples, hertz=4500, quality=1.8):
    angle = 2 * math.pi * hertz / RATE
    alpha, cosine = math.sin(angle) / (2 * quality), math.cos(angle)
    a0 = 1 + alpha
    b0, b1 = (1 - cosine) / 2 / a0, (1 - cosine) / a0
    s1 = s2 = high = former = 0.0
    output = []
    for value in samples:
        y = b0 * value + s1
        s1 = b1 * value + 2 * cosine / a0 * y + s2
        s2 = b0 * value - (1 - alpha) / a0 * y
        high = 0.995 * (high + y - former)
        former = y
        output.append(high)
    return output


def main():
    path, volts = sys.argv[1], float(sys.argv[2])
    random.seed(3)
    parts = []
    for strength in (0.25, 0.6, 1.0):
        part = [0.0] * (2 * RATE)
        for k, hertz in enumerate([82.41, 123.47, 164.81, 207.65, 246.94, 329.63]):
            pluck(part, int(k * 0.008 * RATE), hertz, 1.9, strength)
        parts.append(part)
    riff = [0.0] * int(2.1 * RATE)
    for k, (low, high) in enumerate(
        [(82.41, 123.47), (98, 146.83), (110, 164.81), (82.41, 123.47)] * 2
    ):
        pluck(riff, int(k * 0.25 * RATE), low, 0.24, 0.9)
        pluck(riff, int(k * 0.25 * RATE) + 60, high, 0.24, 0.9)
    solo = [0.0] * int(3.1 * RATE)
    for k, hertz in enumerate([329.63, 392, 440, 493.88, 587.33, 493.88]):
        pluck(solo, int(k * 0.5 * RATE), hertz, 0.5, 0.9)

    guitar = pickup([value for part in (*parts, riff, solo) for value in part])
    peak = max(abs(value) for value in guitar[4 * RATE : 6 * RATE])
    data = struct.pack(f"<{len(guitar)}f", *(v / peak * volts / FULL_SCALE_VOLTS for v in guitar))
    with open(path, "wb") as file:
        file.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt ")
        file.write(struct.pack("<IHHIIHH", 16, 3, 1, RATE, RATE * 4, 4, 32))
        file.write(b"data" + struct.pack("<I", len(data)) + data)


if __name__ == "__main__":
    main()
