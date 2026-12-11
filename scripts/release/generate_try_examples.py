# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate the "Try an example" filters (PLUG-45): eight synthetic impulse responses.

Each example is a configuration list (NAME.txt) naming one filter for every
sample rate in RATES, so it plays at the host's or the input's rate with no
choice to make. Stereo examples also carry a one-channel .cfg, which a plug-in
or the command line plays on each channel of mono or multichannel audio.
Everything is computed here from fixed seeds: no recorded or third-party audio,
and the same bytes on every run and platform. Pure Python, standard library.
"""

import argparse
import array
import json
import math
import random
import struct
import sys
from pathlib import Path

# PLUG-45: 44.1 to 96 kHz. A plug-in saves the whole list, every rate, in the
# host's project, and ships the files in each bundle: 176.4 and 192 kHz would
# more than double both.
RATES = (44100, 48000, 88200, 96000)

# (file stem, menu title, what it does), in menu order. The window's menu and
# the guide use the same titles (portable/window_model.cpp).
EXAMPLES = (
    ('identity', 'Identity', 'unchanged sound, a check that audio passes'),
    ('echo', 'Echo', 'three fading repeats, 0.3 s apart'),
    ('ping-pong', 'Ping-pong', 'repeats that bounce between left and right'),
    ('small-room', 'Small room', 'a short, close room'),
    ('concert-hall', 'Concert hall', 'a large hall with a 2.2 s decay'),
    ('cathedral', 'Cathedral', 'a vast stone space with a 5 s decay'),
    ('telephone', 'Telephone', 'the narrow band of an old phone line'),
    ('reverse-swell', 'Reverse swell', 'a reverb that rises after each sound, then stops'),
)


def wav_bytes(rate, channels):
    """A canonical 32-bit IEEE float WAV (tag 3, 16-byte fmt chunk) from planar lists."""
    count = len(channels)
    frames = len(channels[0])
    interleaved = array.array('f', bytes(4 * count * frames))
    for index, channel in enumerate(channels):
        interleaved[index::count] = array.array('f', channel)
    if sys.byteorder != 'little':
        interleaved.byteswap()
    data = interleaved.tobytes()
    block = 4 * count
    header = struct.pack(
        '<4sI4s4sIHHIIHH4sI',
        b'RIFF',
        36 + len(data),
        b'WAVE',
        b'fmt ',
        16,
        3,
        count,
        rate,
        rate * block,
        block,
        32,
        b'data',
        len(data),
    )
    return header + data


def config(rate, inputs, outputs, paths):
    """A .cfg: header, zero delays, then (IR file, IR channel, input route, output route) paths."""
    lines = [f'{rate} {inputs} {outputs} 0', ' '.join(['0'] * inputs), ' '.join(['0'] * outputs)]
    for file, channel, source, destination in paths:
        lines += [file, str(channel), str(source), str(destination)]
    return '\n'.join(lines) + '\n'


def taps(rate, length_s, points):
    """An impulse of `length_s` seconds holding `points` [(seconds, value)] at the nearest samples."""
    impulse = [0.0] * (round(length_s * rate) + 1)
    for seconds, value in points:
        impulse[round(seconds * rate)] += value
    return impulse


def biquad(kind, rate, frequency, q, gain_db=0.0):
    """RBJ cookbook coefficients (b0, b1, b2, a1, a2), normalised by a0."""
    w = 2 * math.pi * frequency / rate
    alpha = math.sin(w) / (2 * q)
    cos = math.cos(w)
    if kind == 'highpass':
        b = ((1 + cos) / 2, -(1 + cos), (1 + cos) / 2)
        a = (1 + alpha, -2 * cos, 1 - alpha)
    elif kind == 'lowpass':
        b = ((1 - cos) / 2, 1 - cos, (1 - cos) / 2)
        a = (1 + alpha, -2 * cos, 1 - alpha)
    else:  # peaking
        amplitude = 10 ** (gain_db / 40)
        b = (1 + alpha * amplitude, -2 * cos, 1 - alpha * amplitude)
        a = (1 + alpha / amplitude, -2 * cos, 1 - alpha / amplitude)
    return (b[0] / a[0], b[1] / a[0], b[2] / a[0], a[1] / a[0], a[2] / a[0])


def run_biquad(signal, coefficients):
    b0, b1, b2, a1, a2 = coefficients
    x1 = x2 = y1 = y2 = 0.0
    out = []
    for x in signal:
        y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, x, y1, y
        out.append(y)
    return out


def fade_out(signal, seconds, rate):
    """A raised-cosine fade over the last `seconds`, so a truncated response ends at zero."""
    count = min(len(signal), max(1, round(seconds * rate)))
    start = len(signal) - count
    for index in range(count):
        signal[start + index] *= 0.5 + 0.5 * math.cos(math.pi * (index + 1) / count)
    return signal


def energy(signal):
    return math.fsum(x * x for x in signal)


def diffuse_tail(rate, seed, *, decay, length, onset, bright, darken, floor):
    """Decaying noise: a reverb's diffuse tail, `decay` seconds to fall 60 dB.

    A one-pole low-pass whose corner falls from `bright` Hz towards `floor`
    Hz with time constant `darken` seconds makes high frequencies die first,
    as air and soft surfaces do; `onset` seconds of rise make it build up
    rather than start at full density. The noise is the same for every rate
    (seeded), and every time constant is in seconds, so each rate sounds alike.
    """
    generator = random.Random(seed)  # noqa: S311  Repeatable noise for audio, not secrets.
    frames = round(length * rate)
    per_sample = math.exp(-6.907755278982137 / (decay * rate))  # 60 dB over `decay`.
    envelope = 1.0
    low = 0.0
    high_state = 0.0
    previous = 0.0
    # A 40 Hz high-pass keeps the darkened noise free of rumble and offset.
    high_pass = math.exp(-2 * math.pi * 40 / rate)
    out = [0.0] * frames
    step = max(1, rate // 2000)
    pole = 0.0
    for index in range(frames):
        if index % step == 0:
            seconds = index / rate
            corner = floor + (bright - floor) * math.exp(-seconds / darken)
            pole = math.exp(-2 * math.pi * corner / rate)
        noise = generator.random() * 2 - 1
        low = (1 - pole) * noise + pole * low
        high_state = high_pass * (high_state + low - previous)
        previous = low
        rise = 1 - math.exp(-index / (onset * rate)) if onset > 0 else 1.0
        out[index] = high_state * envelope * rise
        envelope *= per_sample
    return fade_out(out, length / 8, rate)


def reflections(rate, seed, frames, count, first, last, loudest, quietest):
    """`count` early reflections between `first` and `last` seconds, quieter as they come later."""
    generator = random.Random(seed)  # noqa: S311  Repeatable noise for audio, not secrets.
    out = [0.0] * frames
    for _ in range(count):
        seconds = first + (last - first) * generator.random()
        level = loudest + (quietest - loudest) * (seconds - first) / (last - first)
        sign = 1 if generator.random() < 0.5 else -1
        position = round(seconds * rate)
        if position < frames:
            out[position] += sign * level
    return out


def space(rate, seed, *, predelay, decay, length, onset, bright, darken, floor, early, direct_share):
    """A stereo room: direct sound, early reflections, then a decorrelated diffuse tail.

    Each channel is scaled so that its total energy is 1 (0 dB for steady
    noise on that input), `direct_share` of it in the direct sound.
    """
    channels = []
    for side in range(2):
        frames = round((predelay + length) * rate)
        tail = diffuse_tail(
            rate, seed * 10 + side, decay=decay, length=length, onset=onset, bright=bright, darken=darken, floor=floor
        )
        delay = round(predelay * rate)
        reflected = reflections(rate, seed * 10 + 5 + side, frames, *early) if early else [0.0] * frames
        reflected_energy = energy(reflected)
        tail_energy = energy(tail)
        rest = 1 - direct_share
        # Early reflections take a fifth of the room's energy when present.
        early_gain = math.sqrt(rest * 0.2 / reflected_energy) if reflected_energy else 0.0
        tail_gain = math.sqrt(rest * (0.8 if reflected_energy else 1.0) / tail_energy)
        impulse = [early_gain * x for x in reflected]
        for index, value in enumerate(tail):
            impulse[delay + index] += tail_gain * value
        impulse[0] += math.sqrt(direct_share)
        channels.append(impulse)
    return channels


def identity(_rate):
    return {'mono': [[1.0]]}


def echo(rate):
    # Exactly representable, as the packaged echo example: half at once, then
    # three repeats 0.3 s apart, each 6 dB quieter (a sum of 0.9375).
    return {'mono': [taps(rate, 0.9, [(0, 0.5), (0.3, 0.25), (0.6, 0.125), (0.9, 0.0625)])]}


def ping_pong(rate):
    # The repeats of both inputs together (each at half) alternate left (0.3
    # and 0.9 s) and right (0.6 and 1.2 s), while each input's own sound stays
    # where it is: `echoes` holds the left and right repeats, `dry` one sample
    # for the direct sound, and the .cfg routes them.
    return {
        'echoes': [
            taps(rate, 1.2, [(0.3, 0.3), (0.9, 0.13)]),
            taps(rate, 1.2, [(0.6, 0.2), (1.2, 0.09)]),
        ],
        'dry': [[1.0]],
    }


def small_room(rate):
    return {
        'stereo': space(
            rate,
            1,
            predelay=0.004,
            decay=0.45,
            length=0.45,
            onset=0.004,
            bright=9000,
            darken=0.15,
            floor=2500,
            early=(10, 0.002, 0.022, 0.5, 0.15),
            direct_share=0.72,
        )
    }


def concert_hall(rate):
    return {
        'stereo': space(
            rate,
            2,
            predelay=0.022,
            decay=2.2,
            length=2.3,
            onset=0.03,
            bright=7000,
            darken=0.8,
            floor=1200,
            early=(14, 0.012, 0.09, 0.4, 0.1),
            direct_share=0.42,
        )
    }


def cathedral(rate):
    return {
        'stereo': space(
            rate,
            3,
            predelay=0.045,
            decay=5.0,
            length=4.5,
            onset=0.08,
            bright=5000,
            darken=1.6,
            floor=700,
            early=(12, 0.03, 0.16, 0.3, 0.08),
            direct_share=0.3,
        )
    }


def telephone(rate):
    # 300 Hz to 3.4 kHz, the band of an analogue phone line, with the
    # presence peak of a small earpiece; 4th-order edges. A minimum-phase
    # (recursive) design: no delay, and nothing before the sound.
    length = round(0.04 * rate)
    impulse = [1.0] + [0.0] * (length - 1)
    for stage in (
        biquad('highpass', rate, 300, 0.5412),
        biquad('highpass', rate, 300, 1.3066),
        biquad('lowpass', rate, 3400, 0.5412),
        biquad('lowpass', rate, 3400, 1.3066),
        biquad('peaking', rate, 1700, 1.2, 4.0),
    ):
        impulse = run_biquad(impulse, stage)
    return {'mono': [fade_out(impulse, 0.005, rate)]}


def reverse_swell(rate):
    # The diffuse tail of a hall played backwards: a wash that grows for 1.5 s
    # after each sound and then stops, which a reverb unit cannot do and a
    # convolution does as easily as any other response. The direct sound plays
    # at once.
    channels = []
    for side in range(2):
        tail = diffuse_tail(rate, 40 + side, decay=1.6, length=1.5, onset=0, bright=8000, darken=0.6, floor=1500)
        tail.reverse()
        fade_out(tail, 0.01, rate)  # The swell's end, now at the far end.
        tail_gain = math.sqrt(0.6 / energy(tail))
        impulse = [tail_gain * x for x in tail]
        impulse[0] += math.sqrt(0.4)
        channels.append(impulse)
    return {'stereo': channels}


GENERATORS = {
    'identity': identity,
    'echo': echo,
    'ping-pong': ping_pong,
    'small-room': small_room,
    'concert-hall': concert_hall,
    'cathedral': cathedral,
    'telephone': telephone,
    'reverse-swell': reverse_swell,
}


def generate(output, rates=RATES):
    output.mkdir(parents=True, exist_ok=True)
    summary = []
    for stem, title, description in EXAMPLES:
        folder = output / stem
        folder.mkdir(exist_ok=True)
        entries = []
        for rate in rates:
            parts = GENERATORS[stem](rate)
            for layout, channels in parts.items():
                (folder / f'{stem}-{rate}-{layout}.wav').write_bytes(wav_bytes(rate, channels))
            if 'mono' in parts:
                # A mono IR file filters each channel of any audio.
                entries.append(f'{stem}/{stem}-{rate}-mono.wav')
            elif 'stereo' in parts:
                wav = f'{stem}-{rate}-stereo.wav'
                entries.append(f'{stem}/{wav}')
                # Mono and multichannel audio: the left response on each channel.
                one = f'{stem}-{rate}-one-channel.cfg'
                (folder / one).write_text(config(rate, 1, 1, [(wav, 0, 0, 0)]), encoding='utf-8')
                entries.append(f'{stem}/{one}')
            else:  # ping-pong: stereo routes, and on one channel all the repeats there.
                dry, echoes = f'{stem}-{rate}-dry.wav', f'{stem}-{rate}-echoes.wav'
                stereo = [(dry, 0, '0.5', 0), (dry, 0, '1.5', 1), (echoes, 0, '0.5 1.5', 0), (echoes, 1, '0.5 1.5', 1)]
                one = [(dry, 0, '0.5', 0), (echoes, 0, 0, 0), (echoes, 1, 0, 0)]
                for name, inputs, paths in (('stereo', 2, stereo), ('one-channel', 1, one)):
                    cfg = f'{stem}-{rate}-{name}.cfg'
                    (folder / cfg).write_text(config(rate, inputs, inputs, paths), encoding='utf-8')
                    entries.append(f'{stem}/{cfg}')
        (output / f'{stem}.txt').write_text('\n'.join(entries) + '\n', encoding='utf-8')
        summary.append({'file': f'{stem}.txt', 'title': title, 'description': description})
    (output / 'examples.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--rate', type=int, action='append', help='only these rates (for tests); default: all')
    args = parser.parse_args()
    generate(args.output, tuple(args.rate) if args.rate else RATES)
