# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate a quiet stereo listening clip for manual host checks, using only Python's standard library."""

import argparse
import math
import struct
import wave
from pathlib import Path

SECONDS = 20
PEAK = 4096  # -18.06 dBFS in signed PCM16.


def generate(rate=48000, folder=Path(__file__).parent):
    """The clip at rate, as transients-RATE-stereo.wav in folder. The build
    makes the 44100 Hz copy the packages carry (REL-41)."""
    destination = folder / f'transients-{rate}-stereo.wav'
    channels = [[0.0] * (rate * SECONDS) for _ in range(2)]
    # L, R, both, twice; then three centred clicks after the sustained section.
    events = [(1, (0,)), (2, (1,)), (3, (0, 1)), (4, (0,)), (5, (1,)), (6, (0, 1))]
    events += [(second, (0, 1)) for second in (16, 17, 18)]
    length = rate // 25  # 40 ms; leaves ample room for the 250 ms repeat.
    for second, active in events:
        for i in range(length):
            t = i / rate
            envelope = min(1.0, t / 0.0002) * math.exp(-t / 0.004) * (1 - i / length) ** 2
            click = envelope * sum(math.cos(2 * math.pi * frequency * t) for frequency in (700, 1700, 3700)) / 3
            for channel in active:
                channels[channel][second * rate + i] = click
    # Different harmonic tones per side: a continuous source for gain, mix
    # and bypass, with 200 ms fades so the source itself introduces no clicks.
    length = 7 * rate
    for channel, fundamental in enumerate((220, 330)):
        for i in range(length):
            t = i / rate
            envelope = min(1.0, i / (rate / 5), (length - 1 - i) / (rate / 5))
            tone = sum(
                weight * math.sin(2 * math.pi * fundamental * harmonic * t)
                for harmonic, weight in ((1, 0.55), (3, 0.3), (5, 0.15))
            )
            channels[channel][8 * rate + i] = 0.45 * envelope * tone
    scale = PEAK / max(abs(sample) for channel in channels for sample in channel)
    pcm = bytearray()
    for left, right in zip(*channels):
        pcm.extend(struct.pack('<hh', round(left * scale), round(right * scale)))
    with wave.open(str(destination), 'wb') as output:
        output.setparams((2, 2, rate, rate * SECONDS, 'NONE', 'not compressed'))
        output.writeframes(pcm)
    print(f'{destination}: {SECONDS} s, {rate} Hz, stereo PCM16, peak {20 * math.log10(PEAK / 32768):.2f} dBFS')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rate', type=int, default=48000, choices=(44100, 48000))
    parser.add_argument('--output', type=Path, default=Path(__file__).parent, help='the folder to write to')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    generate(args.rate, args.output)
