#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""PERF-59 experiment only (never merged): the load-timing test's long filters as stereo float WAVs.

Writes DIR/ltN/filter.wav for 10 s and 30 s, and DIR/lt30z/filter.wav, the
30 s filter with its subnormal taps set to zero.
"""

import math
import struct
import sys
from array import array
from pathlib import Path

RATE, TINY = 48000, 1.1754943508222875e-38


def taps(seconds, seed=1):
    out = []
    n = seconds * RATE
    for k in range(2):
        state = (seed * 2654435761 + k + 1) & 0xFFFFFFFF
        path = []
        for t in range(n):
            state = (state * 1664525 + 1013904223) & 0xFFFFFFFF
            noise = (state >> 8) / (1 << 24) * 2 - 1
            path.append(0.5 * noise * math.exp(-t / (0.25 * RATE)))
        out.append(array('f', path))
    return out


def write(folder, paths):
    folder.mkdir(parents=True, exist_ok=True)
    frames = len(paths[0])
    data = array('f', [0.0]) * (frames * 2)
    data[0::2], data[1::2] = paths[0], paths[1]
    sub = sum(1 for v in data if v != 0 and abs(v) < TINY)
    with (folder / 'filter.wav').open('wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data) * 4) + b'WAVEfmt ')
        f.write(struct.pack('<IHHIIHH', 16, 3, 2, RATE, RATE * 8, 8, 32))
        f.write(b'data' + struct.pack('<I', len(data) * 4) + data.tobytes())
    print(f'{folder.name}: {frames} frames, {sub} subnormal samples')


root = Path(sys.argv[1])
write(root / 'lt10', taps(10))
thirty = taps(30)
write(root / 'lt30', thirty)
write(root / 'lt30z', [array('f', (0.0 if abs(v) < TINY else v for v in p)) for p in thirty])
