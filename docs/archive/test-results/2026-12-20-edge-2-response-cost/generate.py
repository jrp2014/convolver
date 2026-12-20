#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write PERF-3's workloads as filter files for timing --inspect (EDGE-2):
python3 generate.py FOLDER (needs numpy)."""

import struct
import sys
from pathlib import Path

import numpy as np

root = Path(sys.argv[1])
WORKLOADS = [
    ('stereo-correction', 'diagonal', 2, 2, None, 65536),
    ('crossover-2-6', 'crossover', 2, 6, None, 65536),
    ('correction-5.1', 'diagonal', 6, 6, None, 65536),
    ('correction-7.1', 'diagonal', 8, 8, None, 65536),
    ('matrix-7.1', 'matrix', 8, 8, None, 65536),
    ('stereo-reverb-10s', 'diagonal', 2, 2, 10, None),
    ('stereo-reverb-30s', 'diagonal', 2, 2, 30, None),
    ('stereo-reverb-60s', 'diagonal', 2, 2, 60, None),
    ('true-stereo-reverb-10s', 'matrix', 2, 2, 10, None),
    ('true-stereo-reverb-30s', 'matrix', 2, 2, 30, None),
    ('true-stereo-reverb-60s', 'matrix', 2, 2, 60, None),
    ('reverb-7.1-10s', 'diagonal', 8, 8, 10, None),
]

def wav(path, data, rate):
    data = np.ascontiguousarray(data.astype('<f4'))
    frames, channels = data.shape
    size = data.nbytes
    header = b'RIFF' + struct.pack('<I', 36 + size) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 3, channels, rate, rate * channels * 4, channels * 4, 32) + b'data' + struct.pack('<I', size)
    path.write_bytes(header + data.tobytes())

rng = np.random.default_rng(3)
def noise(frames, channels, rate, seconds):
    # Exponentially decaying noise, RT60 half the filter's length, over a -100 dB floor.
    t = np.arange(frames) / rate
    env = 10 ** (-3 * t / (seconds / 2))
    x = rng.standard_normal((frames, channels)) * env[:, None] + 1e-5 * rng.standard_normal((frames, channels))
    return x * 0.3

for rate in (48000, 96000):
    for name, layout, ins, outs, seconds, taps in WORKLOADS:
        frames = int(seconds * rate) if seconds else taps * rate // 48000
        length_s = frames / rate
        d = root / f'{name}-{rate // 1000}k'
        d.mkdir(parents=True, exist_ok=True)
        paths = []  # (file, channel, input, output)
        if layout == 'diagonal':
            wav(d / 'ir.wav', noise(frames, outs, rate, length_s), rate)
            paths = [('ir.wav', c, c, c) for c in range(outs)]
        elif layout == 'crossover':
            wav(d / 'ir.wav', noise(frames, outs, rate, length_s), rate)
            paths = [('ir.wav', o, o % ins, o) for o in range(outs)]
        else:
            for i in range(ins):
                wav(d / f'in{i}.wav', noise(frames, outs, rate, length_s), rate)
                paths += [(f'in{i}.wav', o, i, o) for o in range(outs)]
        lines = [f'{rate} {ins} {outs} 0', ' '.join(['0'] * ins), ' '.join(['0'] * outs)]
        for f, c, i, o in paths:
            lines += [f, str(c), str(i), str(o)]
        (d / 'filter.cfg').write_text('\n'.join(lines) + '\n')
        print(d, frames, len(paths))
