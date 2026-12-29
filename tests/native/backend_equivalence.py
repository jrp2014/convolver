#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare actual CLI output from two backend builds, without third-party Python."""

import json
import math
import random
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path


def compare(first, second):
    rng = random.Random(0xC0FFEE)
    maximum = squares = 0.0
    samples = cases = 0
    with tempfile.TemporaryDirectory(prefix='convolver-backends-') as temp:
        root = Path(temp)
        for block in (1, 3, 17, 64, 128, 192, 256, 1024):
            length = 2 * block + 3 if block < 64 else 4097
            ir = [rng.randrange(-2000, 2001) for _ in range(length * 2)]
            with wave.open(str(root / 'ir.wav'), 'wb') as f:
                f.setparams((2, 2, 48000, 0, 'NONE', 'not compressed'))
                f.writeframes(struct.pack(f'<{len(ir)}h', *ir))
            config = root / 'matrix.cfg'
            config.write_text(
                '48000 3 4 0\n0 .1 .3\n.2 0 .4 .1\nir.wav\n0\n-0 1.5\n0 2.5\nir.wav\n1\n1 2.25\n-1 3\n',
                encoding='utf-8',
            )
            frames = 3 * block + 7
            raw = struct.pack(f'<{frames * 3}f', *[rng.uniform(-0.5, 0.5) for _ in range(frames * 3)])
            for keep in (False, True):
                args = [
                    '--filter',
                    str(config),
                    '--input',
                    '-',
                    '--raw-input',
                    '48000',
                    '3',
                    '--output',
                    '-',
                    '--output-format',
                    'raw-float',
                    '--block-size',
                    str(block),
                ]
                if keep:
                    args.append('--keep-latency')
                outputs = [
                    subprocess.run([str(exe), *args], input=raw, capture_output=True, check=True).stdout
                    for exe in (first, second)
                ]
                if len(outputs[0]) != len(outputs[1]) or not outputs[0] or len(outputs[0]) % 16:
                    raise RuntimeError(f'block {block}: {len(outputs[0])} and {len(outputs[1])} bytes of output')
                values = [struct.unpack(f'<{len(data) // 4}f', data) for data in outputs]
                for a, b in zip(*values):
                    error = abs(a - b)
                    # False for NaN as well.
                    if not error <= 2e-5 * (1 + max(abs(a), abs(b))) < math.inf:
                        raise RuntimeError(f'block {block}: {a} and {b} differ by more than the tolerance')
                    maximum = max(maximum, error)
                    squares += error * error
                    samples += 1
                cases += 1
    return {
        'cases': cases,
        'samples': samples,
        'max_absolute_error': maximum,
        'rms_error': math.sqrt(squares / samples),
        'tolerance': '2e-5*(1+max(abs(a),abs(b)))',
    }


if __name__ == '__main__':
    result = compare(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
    print(json.dumps(result, indent=2))
