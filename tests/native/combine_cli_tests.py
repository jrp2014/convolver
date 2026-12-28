#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""convolver --combine: the .cfg and WAV it writes against an independent
double-precision cascade of the filters it was given, the renders through
both, what it chooses from its inputs, and every refusal, which must leave no
file behind. Standard library only. native.combine checks the arithmetic on
longer filters."""

import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'plugins'))
from fixtures import noise, read_float_wav, render, to_float32, wav_header, worst_error, write_float_wav

EXE = str(Path(sys.argv[1]).resolve())
EXAMPLES = Path(__file__).resolve().parents[2] / 'examples/first-use'
RATE = 48000


def run(folder, *arguments):
    p = subprocess.run([EXE, *map(str, arguments)], cwd=folder, capture_output=True, check=False)
    # Windows writes text-mode newlines as CRLF.
    return p.returncode, *(s.decode('utf-8').replace('\r\n', '\n') for s in (p.stdout, p.stderr))


def cfg(path, header, input_delays, output_delays, *paths):
    lines = [header, input_delays, output_delays, *(line for one in paths for line in one)]
    path.write_text('\n'.join(map(str, lines)) + '\n', encoding='utf-8')
    return path


def route(token):
    """'-1.25' is channel 1 at gain -0.25; a whole number has gain 1 or -1."""
    value = to_float32(abs(float(token)))
    gain = value - int(value) or 1.0
    return int(value), -gain if token.startswith('-') else gain


def read(path):
    """A .cfg as this test reads one: channels, delays in frames and paths."""
    lines = [line.split('//')[0].strip() for line in path.read_text(encoding='utf-8').splitlines()]
    lines = [line for line in lines if line]
    rate, inputs, outputs = map(int, lines[0].split()[:3])
    delays = [[int(to_float32(rate * to_float32(float(ms))) / 1000) for ms in line.split()] for line in lines[1:3]]
    files, paths = {}, []
    for name, channel, ins, outs in zip(*(iter(lines[3:]),) * 4):
        if name not in files:
            files[name], file_rate = read_float_wav(path.parent / name, with_rate=True)
            assert file_rate == rate, path
        paths.append(
            {
                'ir': files[name][int(channel)],
                'inputs': [route(t) for t in ins.split()],
                'outputs': [route(t) for t in outs.split()],
            }
        )
    assert len(delays[0]) == inputs and len(delays[1]) == outputs, path
    return {'rate': rate, 'inputs': inputs, 'outputs': outputs, 'delays': delays, 'paths': paths}


def b_format(samples):
    """A four-channel float WAV whose header marks it as Ambisonic B-format."""
    data = struct.pack(f'<{len(samples)}f', *samples)
    subformat = struct.pack('<IHH', 3, 0x0721, 0x11D3) + bytes.fromhex('8644c8c1ca000000')
    fmt = struct.pack('<HHIIHHHHI', 0xFFFE, 4, RATE, RATE * 16, 16, 32, 22, 32, 0) + subformat
    chunks = b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(data)) + data
    return b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks


def play(filters, signal):
    for f in filters:
        signal = render(signal, f['paths'], f['outputs'], *f['delays'])
    return signal


def padded(planar, frames):
    assert all(not any(channel[frames:]) for channel in planar), 'sound after the expected end'
    return [(channel + [0.0] * frames)[:frames] for channel in planar]


def check(output, stages, inputs):
    """The files at `output` against `stages` in series, tap by tap from each input."""
    combined = read(output)
    assert combined['rate'] == RATE and combined['inputs'] == inputs, combined
    assert combined['outputs'] == stages[-1]['outputs'], combined
    worst = 0.0
    for channel in range(inputs):
        impulse = [[float(c == channel)] for c in range(inputs)]
        expected = play(stages, impulse)
        actual = play([combined], impulse)
        frames = max(len(expected[0]), len(actual[0]))
        expected, actual = padded(expected, frames), padded(actual, frames)
        peak = max(abs(x) for c in expected for x in c)
        assert peak > 0, output
        worst = max(worst, worst_error(actual, expected) / peak)
    assert worst <= 6.1e-8, f'{output.name}: {worst} of the peak'  # A float's rounding, 2^-24.
    return worst


def main():
    with tempfile.TemporaryDirectory(prefix='convolver-combine-') as temporary:
        d = Path(temporary)
        # A room correction with a delay, a cross-feed, an inverted route and
        # a fractional gain, then the first-use crossover, whose tweeters are late.
        write_float_wav(d / 'room.wav', RATE, [noise(40, 1), noise(40, 2)])
        write_float_wav(d / 'band.wav', RATE, [noise(25, 3), noise(25, 4), noise(25, 5)])
        room = cfg(
            d / 'room.cfg',
            f'{RATE} 2 2 3',
            '0 0.25',
            '0.5 0',
            ('room.wav', 0, '0', '0'),
            ('room.wav', 1, '1', '-1'),
            ('room.wav', 1, '0.5', '1.25'),
        )
        split = cfg(
            d / 'crossover.cfg',
            f'{RATE} 2 3 7',
            '0 0.125',
            '0 0 0.51',
            ('band.wav', 0, '0', '0.5'),
            ('band.wav', 1, '0 1', '1'),
            ('band.wav', 2, '1', '2'),
        )
        inputs = {p: p.read_bytes() for p in d.iterdir()}
        status, out, error = run(d, '--combine', room.name, split.name, '--output', 'both.cfg')
        assert (status, error) == (0, ''), (status, error)
        assert 'Created both.cfg and both.wav: 2 inputs, 3 outputs, 5 paths of ' in out, out
        assert {p: p.read_bytes() for p in inputs} == inputs, 'an input changed'
        assert {p.name for p in d.iterdir()} == {p.name for p in inputs} | {'both.cfg', 'both.wav'}
        worst = check(d / 'both.cfg', [read(room), read(split)], 2)
        # The form other players read: no comments, input delays or gains, and
        # a delay whose milliseconds read back as the same 24 frames.
        lines = (d / 'both.cfg').read_text(encoding='utf-8').splitlines()
        assert lines[:3] == [f'{RATE} 2 3 7', '0 0', '0 0 0.5'], lines
        assert all(len(t) == 1 for line in lines[3:] if line != 'both.wav' for t in line.split()), lines
        assert lines[3:7] == ['both.wav', '0', '0', '0'], lines
        # What is heard: one render through the result, and one through each in turn.
        write_float_wav(d / 'in.wav', RATE, [noise(500, 6), noise(500, 7)])
        for name, chain in (('one.wav', ['both.cfg']), ('two.wav', ['room.cfg', 'crossover.cfg'])):
            source = 'in.wav'
            for step, f in enumerate(chain):
                target = name if f == chain[-1] else f'step{step}.wav'
                assert run(d, '--filter', f, '--input', source, '--output', target)[0] == 0
                source = target
        once, twice = (read_float_wav(d / name) for name in ('one.wav', 'two.wav'))
        frames = max(len(once[0]), len(twice[0]))
        peak = max(abs(x) for c in twice for x in c)
        heard = worst_error(padded(once, frames), padded(twice, frames)) / peak
        assert heard <= 1e-6, heard
        # A combined filter is a filter like any other: the first-use examples,
        # one of them already combined, and three at once give the same taps.
        stereo, crossover = (EXAMPLES / name / 'filter.cfg' for name in ('stereo', 'crossover'))
        assert run(d, '--combine', room, stereo, '--output', 'pair.cfg')[0] == 0
        assert run(d, '--combine', 'pair.cfg', split, '--output', 'nested.cfg')[0] == 0
        assert run(d, '--combine', room, stereo, split, '--output', 'three.cfg')[0] == 0
        nested, three = read(d / 'nested.cfg'), read(d / 'three.cfg')
        for a, b in zip(nested['paths'], three['paths']):
            assert (a['inputs'], a['outputs']) == (b['inputs'], b['outputs'])
            assert worst_error([a['ir']], [b['ir']]) <= 1e-7 * max(map(abs, b['ir'])), 'nested'
        status, out, _ = run(d, '--combine', stereo, crossover, '--output', 'example.CFG')
        assert status == 0 and (d / 'example.wav').exists(), out
        assert run(d, '--validate', 'example.CFG')[0] == 0

        # The default routings, as a render uses them.
        write_float_wav(d / 'mono.wav', RATE, [noise(20, 8)])
        write_float_wav(d / 'hall.wav', RATE, [noise(20, s) for s in (9, 10, 11, 12)])
        path = {'ir': read_float_wav(d / 'mono.wav')[0]}
        each = [dict(path, inputs=[(c, 1.0)], outputs=[(c, 1.0)]) for c in range(2)]
        each = {'outputs': 2, 'delays': [[0, 0], [0, 0]], 'paths': each}
        hall = [
            {'ir': ir, 'inputs': [(k // 2, 1.0)], 'outputs': [(k % 2, 1.0)]}
            for k, ir in enumerate(read_float_wav(d / 'hall.wav'))
        ]
        hall = {'outputs': 2, 'delays': [[0, 0], [0, 0]], 'paths': hall}
        status, out, _ = run(d, '--combine', split.name, 'mono.wav', '--output', 'after.cfg')
        assert status == 0 and '3 inputs, 3 outputs (its one response on each channel)' in out, out
        status, out, error = run(d, '--combine', 'mono.wav', split, '--output', 'x.cfg')
        assert status == 1 and 'add --input-channels 2.' in error, error
        status, out, error = run(d, '--combine', 'hall.wav', split, '--output', 'x.cfg')
        assert status == 1 and 'true-stereo IR file, add --input-channels 2;' in error, error
        # B-format is never true stereo, so the way out is another filter.
        (d / 'field.wav').write_bytes(b_format(noise(80, 15)))
        status, out, error = run(d, '--combine', 'field.wav', split, '--output', 'x.cfg')
        assert status == 1 and 'cannot follow' in error and '--input-channels' not in error, error
        for name, stages in (('mono.wav', [each]), ('hall.wav', [hall])):
            target = d / f'{name}.cfg'
            status, out, error = run(d, '--combine', name, split, '--output', target, '--input-channels', 2)
            assert status == 0, error
            worst = max(worst, check(target, [*stages, read(split)], 2))
            assert ('true stereo' in out) == (name == 'hall.wav'), out
        # Paths with the same samples share one channel of the new file.
        same = cfg(d / 'same.cfg', f'{RATE} 2 2 3', '0 0', '0 0', *(('mono.wav', 0, c, c) for c in (0, 1)))
        assert run(d, '--combine', same, 'mono.wav', '--output', 'shared.cfg')[0] == 0
        assert len(read_float_wav(d / 'shared.wav')) == 1 and len(read(d / 'shared.cfg')['paths']) == 2

        # A list gives its first entry, or the one for --sample-rate; the
        # filters after it follow its rate.
        write_float_wav(d / 'low.wav', 44100, [noise(20, 13), noise(20, 14)])
        (d / 'rates.txt').write_text('low.wav\nroom.cfg\n', encoding='utf-8')
        status, _, error = run(d, '--combine', 'rates.txt', split, '--output', 'x.cfg')
        assert status == 1 and 'cannot follow rates.txt' in error and '--sample-rate' in error, error
        assert run(d, '--combine', 'rates.txt', split, '--sample-rate', RATE, '--output', 'list.cfg')[0] == 0
        # The samples: a WAV also holds the second it was written.
        assert read_float_wav(d / 'list.wav', with_rate=True) == read_float_wav(d / 'both.wav', with_rate=True)
        assert run(d, '--combine', 'low.wav', 'rates.txt', '--output', 'low-pair.cfg')[0] == 0
        assert (d / 'low-pair.cfg').read_text(encoding='utf-8').startswith('44100 2 2 ')

        # Headerless filters, in the type given; the note names it.
        taps = [0.5, -0.25, 0.125]
        (d / 'raw.pcm').write_bytes(struct.pack('<3d', *taps))
        raw = cfg(d / 'raw.cfg', f'{RATE} 1 1 0', '0', '0', ('raw.pcm', 0, 0, 0))
        command = ['--combine', raw, 'mono.wav', '--output', 'typed.cfg', '--raw-filter-format', 'f64le']
        status, _, error = run(d, *command)
        assert status == 0 and "raw filter 'raw.pcm' read as mono f64le" in error, error
        mono = [
            {
                'outputs': 1,
                'delays': [[0], [0]],
                'paths': [{'ir': ir, 'inputs': [(0, 1.0)], 'outputs': [(0, 1.0)]}],
            }
            for ir in (taps, path['ir'])
        ]
        worst = max(worst, check(d / 'typed.cfg', mono, 1))
        command[1], command[4] = 'mono.wav', 'typed-2.cfg'
        assert '--raw-filter-format has no effect' in run(d, *command)[2]

        # Every refusal says what is wrong, exits 1 for a file or filter and 2
        # for the command line, and leaves the folder as it was.
        silent = cfg(d / 'silent.cfg', f'{RATE} 2 1 0', '0 0', '0', ('room.wav', 0, 1, 0))
        left = cfg(d / 'left.cfg', f'{RATE} 2 2 0', '0 0', '0 0', ('room.wav', 0, 0, 0))
        (d / 'damaged.wav').write_bytes(wav_header(RATE, 2, tag=3, bits=32, data_size=800) + bytes(8))
        (d / 'only.cfg').write_text('kept\n', encoding='utf-8')
        (d / 'only-ir.wav').write_bytes(b'kept')
        before = {p: p.read_bytes() for p in d.iterdir()}
        pair = [room, split]
        for code, part, arguments in (
            (1, 'both.cfg already exists', [*pair, '--output', 'both.cfg']),
            (1, 'only.cfg already exists', [*pair, '--output', 'only.cfg']),
            (1, 'only-ir.wav already exists', [*pair, '--output', 'only-ir.cfg']),
            (1, 'room.cfg already exists', [*pair, '--output', room]),
            (1, 'cannot follow', [split, room, '--output', 'x.cfg']),
            (1, 'low.wav is for 44100 Hz with 2 inputs', [room, 'low.wav', '--output', 'x.cfg']),
            (1, 'would be silent', [left, silent, '--output', 'x.cfg']),
            (1, 'damaged.wav', [room, 'damaged.wav', '--output', 'x.cfg']),
            (1, 'missing.cfg', [room, 'missing.cfg', '--output', 'x.cfg']),
            (1, 'Its folder does not exist', [*pair, '--output', Path('nowhere') / 'x.cfg']),
            (1, 'cannot name the file', [*pair, '--output', ' x.cfg']),
            (2, 'needs two filters or more', []),
            (2, 'and one is given', [room, '--output', 'x.cfg']),
            (2, '--output is missing', pair),
            (2, 'is not a .cfg name', [*pair, '--output', 'x.wav']),
            (2, '--output needs a value', [*pair, '--output']),
            (2, 'does not take --gain-db', [*pair, '--output', 'x.cfg', '--gain-db', '-6']),
            (2, '--sample-rate 0 is not', [*pair, '--output', 'x.cfg', '--sample-rate', '0']),
            (2, 'raw filter format', [*pair, '--output', 'x.cfg', '--raw-filter-format', 'wav']),
        ):
            status, out, error = run(d, '--combine', *arguments)
            assert status == code and part in error and not out, (part, status, out, error)
            assert {p: p.read_bytes() for p in d.iterdir()} == before, part
        status, _, error = run(d, '--output', 'x.cfg', '--combine', *pair)
        assert status == 2 and '--combine must be the first argument' in error, error
        status, out, _ = run(d, '--combine', '--help')
        assert status == 0 and out.startswith('Usage: convolver --combine'), out
        # Writing the IR file fails part-way: neither file is kept.
        if hasattr(os, 'geteuid'):
            limited = [sys.executable, '-c', LIMITED, EXE, '--combine', room, split, '--output', 'x.cfg']
            p = subprocess.run(list(map(str, limited)), cwd=d, capture_output=True, check=False)
            assert p.returncode == 1 and b'Nothing was kept.' in p.stderr, p
            assert {q: q.read_bytes() for q in d.iterdir()} == before
            # Names a file can have here and a .cfg cannot give.
            for name in ('C:x.cfg', 'two\nlines.cfg', 'back\\slash.cfg'):
                status, out, error = run(d, '--combine', *pair, '--output', name)
                assert status == 1 and 'Give --output a plain name' in error and not out, (name, error)
                assert {q: q.read_bytes() for q in d.iterdir()} == before, name
    print(f'combined filters match the cascade; worst error {worst:.3g} of its peak, heard {heard:.3g}')


# Runs the rest of the command line with files limited to 200 bytes, so that
# writing the IR file fails part-way.
LIMITED = """
import os, resource, signal, sys
signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
resource.setrlimit(resource.RLIMIT_FSIZE, (200, 200))
os.execv(sys.argv[1], sys.argv[1:])
"""

if __name__ == '__main__':
    main()
