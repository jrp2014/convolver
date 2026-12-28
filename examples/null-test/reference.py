# SPDX-License-Identifier: GPL-2.0-or-later
"""The null test's reference: a convolution worked out without Convolver and without rounding.

A null test takes a render away from the output it should be and looks at what
is left. This script makes that output. It holds the 16-bit recording and the
24-bit impulse response as whole numbers and multiplies them as two very large
integers, which adds up every product of a convolution exactly. Each sample is
rounded once, to the nearest 32-bit float, when it is written. It uses no FFT
library, no code of Convolver's and nothing beyond Python's standard library.

  python3 reference.py                 work the output out again from input.wav
                                       and reverb.wav beside this script, and
                                       check that expected.wav holds it
  python3 reference.py --write FOLDER  write the three files, as the build does

The files are synthetic, authored by jrp and licensed GPL-2.0-or-later.
"""

import argparse
import struct
import sys
from pathlib import Path

RATE = 48000
INPUT_FRAMES = RATE  # 1 s: longer than Convolver's largest block, 16384 frames.
# 3 s: long enough that Convolver uses every size of block it has, from 64 to
# 16384 frames (tests/native/null_test_tests.py checks it).
IMPULSE_FRAMES = 3 * RATE
INPUT_PEAK = 8192  # -12 dBFS in 16 bits.
IMPULSE_PEAK = 60000  # In 24 bits: the output then peaks near -7 dBFS.
# The response fades by 30 dB from its first sample to its last, so a fault in
# any part of it stays far above --compare's limit. 2**32 times
# 10**(-1.5 / IMPULSE_FRAMES), as a whole number so that every computer writes the same files.
FADE = 4294864281
# How a four-channel response plays on stereo: each input's way to each output.
ROUTES = ((0, 0), (0, 1), (1, 0), (1, 1))
FULL_SCALE = 2**15 * 2**23


def noise(frames, peak, seed):
    """White noise as whole numbers from -peak to peak - 1."""
    state = seed
    values = []
    for _ in range(frames):
        state = (state * 6364136223846793005 + 1442695040888963407) % 2**64
        values.append((state >> 32) * 2 * peak // 2**32 - peak)
    return values


def signals():
    """The recording's two channels and the response's four."""
    recording = [noise(INPUT_FRAMES, INPUT_PEAK, seed) for seed in (1, 2)]
    response = []
    for seed in (3, 4, 5, 6):
        level = 2**32
        channel = []
        for value in noise(IMPULSE_FRAMES, IMPULSE_PEAK, seed):
            channel.append(value * level // 2**32)
            level = level * FADE // 2**32
        response.append(channel)
    return recording, response


def as_integer(values):
    """The samples as one integer, each 64 bits above the one before it."""
    above = struct.pack(f'<{len(values)}Q', *(max(value, 0) for value in values))
    below = struct.pack(f'<{len(values)}Q', *(max(-value, 0) for value in values))
    return int.from_bytes(above, 'little') - int.from_bytes(below, 'little')


def convolve(recording, response):
    """Each output's exact samples, times FULL_SCALE."""
    inputs = [as_integer(channel) for channel in recording]
    outputs = [0, 0]
    for channel, (source, target) in zip(response, ROUTES):
        outputs[target] += inputs[source] * as_integer(channel)
    # Multiplying two such integers adds up, in each 64 bits of the result,
    # the products a convolution adds up for that sample. An offset keeps
    # each sum positive while it is read back.
    frames = len(recording[0]) + len(response[0]) - 1
    offset = 2**62
    offsets = int.from_bytes(struct.pack('<Q', offset) * frames, 'little')
    return [
        [value - offset for value in struct.unpack(f'<{frames}Q', (total + offsets).to_bytes(8 * frames, 'little'))]
        for total in outputs
    ]


def interleave(channels):
    return [value for frame in zip(*channels) for value in frame]


def float_data(channels):
    # Every sum is a whole number under 2**53, so dividing it by a power of
    # two is exact; storing it in 32 bits is the one rounding.
    samples = interleave(channels)
    return struct.pack(f'<{len(samples)}f', *(sample / FULL_SCALE for sample in samples))


def integer_data(channels, size):
    return b''.join(value.to_bytes(size, 'little', signed=True) for value in interleave(channels))


def wav(kind, channels, size, data):
    """A WAV file: kind 1 holds whole numbers of size bytes, kind 3 floats."""
    frame = channels * size
    layout = struct.pack('<HHIIHH', kind, channels, RATE, RATE * frame, frame, 8 * size)
    body = b'WAVEfmt ' + struct.pack('<I', len(layout)) + layout + b'data' + struct.pack('<I', len(data)) + data
    return b'RIFF' + struct.pack('<I', len(body)) + body


def read_wav(path, kind, channels, size):
    """The sample data of a file wav() wrote with the same arguments."""
    contents = path.read_bytes()
    header = len(wav(kind, channels, size, b''))
    data = contents[header:]
    if contents != wav(kind, channels, size, data) or len(data) % (channels * size):
        raise SystemExit(f'{path} is not the file that came with this script')
    return data


def read_integers(path, channels, size):
    data = read_wav(path, 1, channels, size)
    samples = [int.from_bytes(data[at : at + size], 'little', signed=True) for at in range(0, len(data), size)]
    return [samples[channel::channels] for channel in range(channels)]


def write(folder):
    recording, response = signals()
    folder.mkdir(parents=True, exist_ok=True)
    (folder / 'input.wav').write_bytes(wav(1, 2, 2, integer_data(recording, 2)))
    (folder / 'reverb.wav').write_bytes(wav(1, 4, 3, integer_data(response, 3)))
    (folder / 'expected.wav').write_bytes(wav(3, 2, 4, float_data(convolve(recording, response))))


def check(folder):
    outputs = convolve(
        read_integers(folder / 'input.wav', 2, 2),
        read_integers(folder / 'reverb.wav', 4, 3),
    )
    if read_wav(folder / 'expected.wav', 3, 2, 4) != float_data(outputs):
        print('expected.wav is not the exact convolution of input.wav with reverb.wav')
        return 1
    print(
        f'expected.wav is the exact convolution of input.wav with reverb.wav, rounded once: '
        f'all {len(outputs[0])} frames of both channels are the same.'
    )
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--write', type=Path, metavar='FOLDER', help='write the three files to this folder')
    arguments = parser.parse_args()
    if arguments.write:
        write(arguments.write)
        return 0
    return check(Path(__file__).resolve().parent)


if __name__ == '__main__':
    sys.exit(main())
