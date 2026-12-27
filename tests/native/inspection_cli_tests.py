#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""--inspect / --validate command-line contracts: modes, exit codes, JSON schema 1,
escaping and determinism. Standard library only."""

import cmath
import json
import math
import os
import random
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'plugins'))
from fixtures import TOLERANCE, read_float_wav, worst_error, write_float_wav

EXE = str(Path(sys.argv[1]).resolve())


def call(args, code, cwd=None):
    p = subprocess.run([EXE, *args], capture_output=True, cwd=cwd, check=False)
    assert p.returncode == code, (args, p.returncode, p.stdout, p.stderr)
    return p


def usage_error(args, problem):
    """DIAG-56: a mistake on the command line is reported as rendering
    reports one: the problem and a fix, exit status 2, no usage text and no
    report."""
    p = call(args, 2)
    text = p.stderr.decode().replace('\r\n', '\n')  # Windows writes text-mode newlines as CRLF.
    assert text.startswith(f'convolver: error: {problem}\n'), (args, text)
    assert '\n  Fix: ' in text and 'Usage:' not in text and not p.stdout, (args, text, p.stdout)
    return text


def report(args, code=0, cwd=None):
    p = call([*args, '--json'], code, cwd)
    text = p.stdout.decode('utf-8')
    assert text.count('\n') == 1 and text.endswith('\n'), 'one JSON document per line'
    data = json.loads(text)
    assert data['schema_version'] == 1
    assert data['valid'] is (code == 0), data
    return data


def zero_latency():
    """PERF-2 (jrp's review of c2edf84): inspection and validation accept the
    zero latency rendering accepts, report it, and the render at that latency
    matches the fixture's direct double-precision reference."""
    stereo = Path(__file__).resolve().parents[2] / 'examples' / 'first-use' / 'stereo'
    cfg = str(stereo / 'filter.cfg')
    call(['--validate', cfg, '--block-size', '0'], 0)
    inspected = report(['--inspect', cfg, '--block-size', '0'])['configurations'][0]
    assert inspected['timing']['latency_frames'] == 0, inspected['timing']
    with tempfile.TemporaryDirectory() as directory:
        out = Path(directory) / 'out.wav'
        call(['--filter', cfg, '--input', str(stereo / 'input.wav'), '--output', str(out), '--block-size', '0'], 0)
        rendered, expected = read_float_wav(out), read_float_wav(stereo / 'expected.wav')
        worst = worst_error(rendered, expected)
        assert worst < TOLERANCE, f'render at zero latency: worst error {worst}'


def damaged_audio_reports():
    # A failed direct sound-file leaf must not abort JSON or its valid sibling.
    with tempfile.TemporaryDirectory(prefix='convolver-damaged-') as t:
        d = Path(t)
        write_float_wav(d / 'bad.wav', 48000, [[float('nan')]])
        write_float_wav(d / 'good.wav', 48000, [[1]])
        (d / 'inner.txt').write_text('bad.wav\ngood.wav\n', encoding='utf-8')
        (d / 'outer.txt').write_text('inner.txt\n', encoding='utf-8')
        r = report(['--inspect', 'bad.wav'], 1, d)
        # A sound file has no source coordinates, but channel zero is known.
        ir = r['configurations'][0]['paths'][0]['ir']
        assert ir['line'] is None and ir['column'] is None and ir['channel'] == 0
        assert r['diagnostics'][0]['code'] == 'damaged-asset'
        assert r['diagnostics'][0]['file'] == 'bad.wav'
        r = report(['--validate', 'outer.txt', '--all-configurations'], 1, d)
        assert [c['valid'] for c in r['configurations']] == [False, True]
        diag = r['diagnostics'][0]
        assert diag['code'] == 'damaged-asset' and diag['file'] == 'bad.wav'
        assert diag['include_chain'] == [
            {'file': 'outer.txt', 'line': 1, 'column': 1},
            {'file': 'inner.txt', 'line': 1, 'column': 1},
        ], diag


def filesystem_error_reports():
    # POSIX symlink loops exercise real canonicalization failures. Windows
    # symlink creation needs privileges; the resolver unit test covers it there.
    if os.name == 'nt':
        return
    with tempfile.TemporaryDirectory(prefix='convolver-symlink-') as t:
        d = Path(t)
        (d / 'loop.cfg').symlink_to('loop.cfg')
        write_float_wav(d / 'good.wav', 48000, [[1]])
        (d / 'inner.txt').write_text('loop.cfg\ngood.wav\n', encoding='utf-8')
        (d / 'outer.txt').write_text('inner.txt\n', encoding='utf-8')
        r = report(['--inspect', 'loop.cfg'], 1, d)
        assert r['diagnostics'][0]['code'] == 'unreadable'
        r = report(['--validate', 'outer.txt', '--all-configurations'], 1, d)
        assert [c['file'] for c in r['configurations']] == ['good.wav']
        assert r['configurations'][0]['valid']
        diag = r['diagnostics'][0]
        assert diag['file'] == 'loop.cfg'
        assert diag['include_chain'] == [
            {'file': 'outer.txt', 'line': 1, 'column': 1},
            {'file': 'inner.txt', 'line': 1, 'column': 1},
        ], diag
        # A referenced IR needs its configuration location, too.
        (d / 'ir.cfg').write_text('48000 1 1 0\n0\n0\nloop.cfg\n0\n0\n0\n', encoding='utf-8')
        r = report(['--inspect', 'ir.cfg'], 1, d)
        diag = r['diagnostics'][0]
        assert diag['code'] == 'unreadable' and diag['file'] == 'ir.cfg'
        assert diag['line'] == 4 and diag['column'] == 1, diag
        assert len(r['diagnostics']) == 1, r['diagnostics']
        # PERF-46 (jrp, 1 December 2026): passed over, it stops nothing, as
        # a missing IR would not.
        write_float_wav(d / 'ok48.wav', 48000, [[1]])
        (d / 'ir44.cfg').write_text('44100 1 1 0\n0\n0\nloop.cfg\n0\n0\n0\n', encoding='utf-8')
        (d / 'rates.txt').write_text('ir44.cfg\nok48.wav\n', encoding='utf-8')
        r = report(['--inspect', 'rates.txt', '--sample-rate', '48000'], 0, d)
        assert r['selection']['selected'] == 'ok48.wav' and not r['diagnostics'], r


def invalid_utf8_warnings():
    if os.name == 'nt':
        return  # Windows paths cannot contain arbitrary non-UTF-8 bytes.
    with tempfile.TemporaryDirectory(prefix='convolver-encoding-') as t:
        d = Path(t)
        (d / 'bytes.cfg').write_bytes(b'48000 1 1 0\n0\n0\nbad\xff.wav\n0\n0\n0\n')
        args = ['--inspect', 'bytes.cfg', '--syntax-only']
        r = report(args, cwd=d)
        assert [x['code'] for x in r['diagnostics']] == ['invalid-utf8']
        r = report([*args, '--warnings-as-errors'], 1, d)
        assert [x['code'] for x in r['diagnostics']] == ['invalid-utf8']
        p = call([*args, '--warnings-as-errors'], 1, d)
        assert b'[invalid-utf8]' in p.stderr and b'Invalid' in p.stdout
        assert r['configurations'][0]['paths'][0]['ir']['reference'] == 'bad\ufffd.wav'
        # Invalid bytes only in an error message must also be noticed.
        (d / 'error.cfg').write_bytes(b'48000 1 1 0\n0\n0\nir.wav\n0\nwrong\xff\n0\n')
        r = report(['--inspect', 'error.cfg', '--syntax-only'], 1, d)
        assert any(x['code'] == 'invalid-utf8' for x in r['diagnostics']), r


def raw_filter_reports():
    # A headerless .pcm filter: its assumed sample type is shown, and can be chosen.
    with tempfile.TemporaryDirectory(prefix='convolver-rawfilter-') as t:
        d = Path(t)
        (d / 'drc.pcm').write_bytes(struct.pack('<2f', 0.5, 0.25))
        (d / 'raw.cfg').write_text('48000 1 1 0\n0\n0\ndrc.pcm\n0\n0\n0\n', encoding='utf-8')
        write_float_wav(d / 'ir.wav', 48000, [[1]])
        (d / 'wav.cfg').write_text('48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\n', encoding='utf-8')
        path = report(['--inspect', 'raw.cfg'], 0, d)['configurations'][0]['paths'][0]['ir']
        assert path['raw_format'] == 'f32le' and path['frames'] == 2, path
        assert b'raw mono f32le' in call(['--inspect', 'raw.cfg'], 0, d).stdout
        path = report(['--inspect', 'raw.cfg', '--raw-filter-format', 's16be'], 0, d)['configurations'][0]['paths'][0][
            'ir'
        ]
        assert path['raw_format'] == 's16be' and path['frames'] == 4, path
        assert report(['--inspect', 'wav.cfg'], 0, d)['configurations'][0]['paths'][0]['ir']['raw_format'] is None
        call(['--inspect', 'raw.cfg', '--raw-filter-format', 'u8'], 2, d)


def cell_magnitudes(taps, rate):
    """EDGE-2's independent check: each 1/48-octave cell's power average of
    H(f) = sum h[n] e^(-j w n), at the padded transform's bins inside the cell
    when there are at least four, otherwise at four evenly spaced frequencies."""
    wanted = max(len(taps), min(8 * len(taps), rate / 0.145))
    size = 1
    while size < wanted:
        size *= 2
    edges = []
    k = 0
    while 10 * 2 ** (k / 48) < rate / 2:
        edges.append(10 * 2 ** (k / 48))
        k += 1
    edges.append(rate / 2)
    levels = []
    for c in range(len(edges) - 1):
        lo, hi, top = edges[c], edges[c + 1], c + 2 == len(edges)
        bins = [
            b * rate / size
            for b in range(size // 2 + 1)
            if lo <= b * rate / size and (b * rate / size < hi or (top and b * rate / size <= hi))
        ]
        freqs = bins if len(bins) >= 4 else [lo + (j + 0.5) * (hi - lo) / 4 for j in range(4)]
        power = sum(
            abs(sum(h * cmath.exp(-2j * math.pi * f * n / rate) for n, h in enumerate(taps))) ** 2 for f in freqs
        )
        power /= len(freqs)
        levels.append(10 * math.log10(power) if power > 0 else None)
    return edges, levels


def response_reports():
    """EDGE-2: --inspect --response reports each input-to-output pair, checked
    against independent double-precision calculations; plain --inspect is
    unchanged; the option's misuse is refused."""
    with tempfile.TemporaryDirectory(prefix='convolver-response-') as t:
        d = Path(t)
        taps = [0.0, 0.0, 1.0, -0.5, 0.25]
        write_float_wav(d / 'ir.wav', 48000, [taps])
        # Input 1 reaches output 1 inverted ("-0") and input 2 at 0.25; input 2 is delayed 0.5 ms.
        (d / 'room.cfg').write_text('48000 2 2 0\n0 0.5\n0 0\nir.wav\n0\n-0 1.25\n1\n', encoding='utf-8')
        plain = report(['--inspect', str(d / 'room.cfg')])
        assert 'response' not in plain['configurations'][0], 'plain --inspect has no response'
        r = report(['--inspect', str(d / 'room.cfg'), '--response'])
        leaf = r['configurations'][0]
        assert {k: v for k, v in leaf.items() if k != 'response'} == plain['configurations'][0]
        response = leaf['response']
        assert response['sample_rate'] == 48000 and response['pairs_left_out'] == 0
        pairs = response['pairs']
        assert [(p['input'], p['output']) for p in pairs] == [(0, 1), (1, 1)], pairs
        assert pairs[0]['paths'] == [{'path': 0, 'gain': -1, 'magnitude_db': None}]
        assert pairs[1]['paths'] == [{'path': 0, 'gain': 0.25, 'magnitude_db': None}]
        assert pairs[0]['delay_frames'] == 0 and pairs[1]['delay_frames'] == 24
        assert pairs[0]['impulse']['first_arrival_frame'] == 2 and pairs[0]['impulse']['peak_polarity'] == 'negative'
        assert pairs[1]['impulse']['first_arrival_frame'] == 26
        start = pairs[1]['impulse']['start']
        assert start[26 - pairs[1]['impulse']['start_frame'] :][:3] == [0.25, -0.125, 0.0625], start
        edges, levels = cell_magnitudes(taps, 48000)
        assert len(response['cells']['edges_hz']) == len(edges)
        assert all(abs(a - b) < 1e-9 * b for a, b in zip(response['cells']['edges_hz'], edges))
        for pair, gain in ((pairs[0], 1.0), (pairs[1], 0.25)):
            assert len(pair['magnitude_db']) == len(pair['group_delay_ms']) == len(levels)
            for got, level in zip(pair['magnitude_db'], levels):
                expected = level + 20 * math.log10(gain)
                assert abs(got - expected) <= 0.01, (got, expected)
        # All cells are within 40 dB of the peak here. Input 2 adds 0.5 ms to each delay.
        for a, b in zip(pairs[0]['group_delay_ms'], pairs[1]['group_delay_ms']):
            assert a is not None and b is not None and abs(b - a - 0.5) < 1e-9, (a, b)
        # EDGE-27: five taps have no decay to time, so each time is refused with its check and its reason.
        broadband = pairs[0]['decay'][0]
        assert broadband['centre_hz'] is None and len(broadband['decay_db']) == 400, broadband
        keys = {'centre_hz', 'span_s', 'decay_db', 'range_db', 'noise_floor', 'noise_floor_s', 'edt', 't20', 't30'}
        assert set(broadband) == keys, broadband
        for name in ('edt', 't20', 't30'):
            time = broadband[name]
            assert set(time) == {'seconds', 'not_given', 'fit'} and time['seconds'] is None, (name, time)
            assert time['not_given']['check'] == 'range' and 'the decay range is' in time['not_given']['reason'], time
        assert response['routing'][1] == 'In 1 to Out 2: path 1 (ir.wav channel 0), inverted', response['routing']
        assert pairs[1]['summary']['impulse'].startswith('In 2 to Out 2: first arrival at 0.542 ms, positive')
        text = call(['--inspect', str(d / 'room.cfg'), '--response'], 0).stdout.decode('utf-8')
        assert '  response (the filter as designed' in text and '    Impulse: In 1 to Out 2: first arrival' in text, (
            text
        )
        # Silence, and a mono filter played on each of two channels.
        write_float_wav(d / 'silent.wav', 48000, [[0.0] * 64])
        silent = report(['--inspect', str(d / 'silent.wav'), '--response'])['configurations'][0]['response']['pairs'][0]
        assert silent['silent'] and all(v is None for v in silent['magnitude_db'])
        assert 'silent' in silent['summary']['frequency']
        each = report(['--inspect', str(d / 'ir.wav'), '--input-channels', '2', '--response'])['configurations'][0]
        assert each['layout'] == 'each-channel'
        assert [(p['input'], p['output'], p['paths'][0]['path']) for p in each['response']['pairs']] == [
            (0, 0, 0),
            (1, 1, 0),
        ]
        # Unverified coefficients: the response is null.
        (d / 'absent.cfg').write_text('48000 1 1 0\n0\n0\nmissing.wav\n0\n0\n0\n', encoding='utf-8')
        assert report(['--inspect', str(d / 'absent.cfg'), '--response'], 1)['configurations'][0]['response'] is None
        # One missing file under --all-configurations drops every decoded filter (PERF-45): the
        # verified entries say why their response is null instead of claiming they were not verified.
        (d / 'list.txt').write_text('room.cfg\nabsent.cfg\n', encoding='utf-8')
        every = report(['--inspect', str(d / 'list.txt'), '--all-configurations', '--response'], 1)
        assert [(c['coefficients_verified'], c['response']) for c in every['configurations']] == [
            (True, None),
            (False, None),
        ], every['configurations']
        text = call(['--inspect', str(d / 'list.txt'), '--all-configurations', '--response'], 1).stdout.decode()
        assert 'response not analysed: the report has an error, so no filter is kept for analysis' in text, text
        assert 'response not analysed: the coefficients were not verified' in text, text
        for args, problem in (
            (['--validate', str(d / 'room.cfg'), '--response'], '--response cannot be used with --validate'),
            (
                ['--inspect', str(d / 'room.cfg'), '--syntax-only', '--response'],
                '--response and --syntax-only cannot be used together',
            ),
            (
                ['--pipewire-config', str(d / 'room.cfg'), '--response'],
                '--response cannot be used with --pipewire-config',
            ),
        ):
            usage_error(args, problem)


def decay_ends():
    """EDGE-2, jrp's review of 45e53d9: the decay summary claims a noise floor
    and a range only where the response supports them, and gives the first
    arrival's sign apart from the peak's. Values are checked, not only keys."""
    rate = 48000

    def analyse(d, name, taps):
        write_float_wav(d / name, rate, [taps])
        pair = report(['--inspect', str(d / name), '--response'])['configurations'][0]['response']['pairs'][0]
        assert [band['centre_hz'] for band in pair['decay']] == [None, 125, 250, 500, 1000, 2000, 4000, 8000]
        for band in pair['decay']:
            assert band['range_db'] is None or band['range_db'] >= 0, (name, band['centre_hz'], band['range_db'])
            assert band['noise_floor'] in ('found', 'none', 'indeterminate'), band['noise_floor']
            assert (band['noise_floor_s'] is not None) == (band['noise_floor'] == 'found'), band
            if band['noise_floor'] == 'indeterminate':
                assert band['range_db'] is None, (name, band)
        return pair, pair['decay'][0]

    with tempfile.TemporaryDirectory(prefix='convolver-decay-') as t:
        d = Path(t)
        # Two taps, 1 and 0.5, 100 ms apart: the tail rises, so no floor and no range is claimed.
        two = [0.0] * 4801
        two[0], two[4800] = 1.0, 0.5
        pair, broadband = analyse(d, 'two.wav', two)
        assert broadband['noise_floor'] == 'indeterminate' and broadband['range_db'] is None, broadband
        assert abs(broadband['span_s'] - 4801 / rate) < 1e-12, broadband
        assert 'indeterminate, so no decay range is given' in pair['summary']['decay'], pair['summary']
        # The same taps then 100 ms of zeros: padding says nothing about the floor, so the same answer.
        pair, broadband = analyse(d, 'two_then_silence.wav', two + [0.0] * 4800)
        assert broadband['noise_floor'] == 'indeterminate' and broadband['range_db'] is None, broadband
        # A noise-free exponential (RT60 0.25 s) that ends 0.5 s in, the halves of its last tenth 6 dB
        # apart, then zeros: no floor, and the range from its first 10 ms to its last 10 ms with sound.
        falling = [10 ** (-3 * n / rate / 0.25) * (1 if n % 2 == 0 else -1) for n in range(rate // 2)]
        pair, broadband = analyse(d, 'falling.wav', falling + [0.0] * 4800)

        def level(part):
            return 10 * math.log10(sum(v * v for v in part) / len(part))

        expected = level(falling[:480]) - level(falling[-480:])
        assert broadband['noise_floor'] == 'none' and broadband['noise_floor_s'] is None, broadband
        assert abs(broadband['range_db'] - expected) < 1e-3, (broadband['range_db'], expected)
        assert f'decays {expected:.0f} dB before the response ends at 500.00 ms' in pair['summary']['decay'], pair[
            'summary'
        ]
        # A noise-free exponential, 30 dB down after 1 s and cut off there: no noise to measure, so no floor.
        cut = [10 ** (-1.5 * n / rate) * (1 if n % 2 == 0 else -1) for n in range(rate)]
        pair, broadband = analyse(d, 'cut.wav', cut)
        assert all(band['noise_floor'] != 'found' for band in pair['decay']), pair['decay']
        assert broadband['noise_floor'] == 'indeterminate' and broadband['range_db'] is None, broadband
        # A negative first arrival before a larger positive peak; the response ends just after it.
        pair, broadband = analyse(d, 'lead.wav', [-0.5, 0.0, 0.0, 0.0, 1.0])
        impulse = pair['impulse']
        assert impulse['first_arrival_frame'] == 0 and impulse['first_arrival_polarity'] == 'negative', impulse
        assert impulse['peak_s'] == 4 / rate and impulse['peak_polarity'] == 'positive', impulse
        assert ', negative; peak at 0.083 ms, positive;' in pair['summary']['impulse'], pair['summary']
        assert broadband['noise_floor'] == 'none' and broadband['range_db'] == 0, broadband
        assert pair['summary']['decay'] == (
            'In 1 to Out 1: the response ends 0.021 ms after its peak. '
            'No decay times: the decay range is 0 dB and EDT needs 20 dB, T20 35 dB and T30 45 dB.'
        ), pair['summary']
        # Noise decaying 60 dB in 0.5 s over a floor 60 dB down, padded with 0.5 s of zeros, which say
        # nothing about the floor. At 1 s the floor is found and the curve stops where the decay meets
        # it. At 0.6 s the decay meets it at about 0.51 s, and the noise is not measured 10 dB below it
        # within the last tenth, as Lundeby's method needs: the end is indeterminate.
        for seconds, found in ((1.0, True), (0.6, False)):
            noise = random.Random(7)
            floored = [
                noise.gauss(0, 1) * 10 ** (-3 * n / rate / 0.5) + noise.gauss(0, 1) * 1e-3
                for n in range(int(seconds * rate))
            ]
            pair, broadband = analyse(d, f'floored_{seconds}.wav', floored + [0.0] * (rate // 2))
            if found:
                assert broadband['noise_floor'] == 'found' and 55 < broadband['range_db'] < 65, broadband
                assert broadband['noise_floor_s'] == broadband['span_s'] and 0.45 < broadband['span_s'] < 0.6, broadband
                assert 'to the noise floor, which it meets at' in pair['summary']['decay'], pair['summary']
                # The octave bands from 500 Hz are judged up to the last sound too, not through the zeros.
                assert all(band['noise_floor'] == 'found' for band in pair['decay'][3:]), pair['decay']
            else:
                assert broadband['noise_floor'] == 'indeterminate' and broadband['range_db'] is None, broadband
        decay_times(d, rate)


def decay_times(d, rate):
    """EDGE-27: a decay time is given only when the curve supports it, and a
    refused one names the check it failed and says why. The acceptance suite is
    tests/native/decay_time_tests.cpp; this checks what the command prints."""
    fit_keys = {
        'seconds',
        'samples',
        'first_db',
        'last_db',
        'largest_step_db',
        'nonlinearity_per_mille',
        'end_margin_db',
    }
    checks = {'silent', 'range', 'incomplete', 'coverage', 'end', 'linearity', 'band'}

    def consistent(pair):
        for band in pair['decay']:
            for name in ('edt', 't20', 't30'):
                time = band[name]
                assert (time['seconds'] is None) != (time['not_given'] is None), (name, time)
                if time['not_given'] is not None:
                    assert time['not_given']['check'] in checks and time['not_given']['reason'], (name, time)
                if time['seconds'] is not None:
                    assert set(time['fit']) == fit_keys and time['seconds'] == time['fit']['seconds'], (name, time)
                    assert time['fit']['nonlinearity_per_mille'] <= 10, (name, time)

    def analyse(name, taps):
        write_float_wav(d / name, rate, [taps])
        pair = report(['--inspect', str(d / name), '--response'])['configurations'][0]['response']['pairs'][0]
        consistent(pair)
        return pair, pair['decay'][0]

    # Noise decaying 60 dB in 0.3 s over a floor 60 dB down: all three times, each within 10%.
    noise = random.Random(7)
    floored = [noise.gauss(0, 1) * 10 ** (-3 * n / rate / 0.3) + noise.gauss(0, 1) * 1e-3 for n in range(rate * 3 // 2)]
    pair, broadband = analyse('floored.wav', floored)
    for name in ('edt', 't20', 't30'):
        assert abs(broadband[name]['seconds'] - 0.3) < 0.03 and broadband[name]['not_given'] is None, broadband[name]
    assert '. T30 0.3' in pair['summary']['decay'] and '; EDT 0.' in pair['summary']['decay'], pair['summary']

    # Four arrivals with a fall of 16.6 dB between two of them (after jrp's study of isolated steps):
    # no line through that is a decay time.
    step = [0.0] * 6000
    step[0], step[1200], step[2400], step[3360] = 1.0, 0.5, 0.075, 0.0003125
    pair, broadband = analyse('one_step.wav', step)
    assert all(broadband[name]['seconds'] is None for name in ('edt', 't20', 't30')), broadband
    assert broadband['t20']['not_given']['check'] == 'coverage', broadband['t20']
    assert 'falls 16.6 dB from one sample to the next, and T20 allows 2.0 dB' in pair['summary']['decay'], pair
    # A file of 0.2 s whose level has fallen 0.0002 dB (review of 862cc58): 45 dB of range is not there.
    tiny = [10 ** (-0.0001 * n / rate) * (1 if n % 2 == 0 else -1) for n in range(rate // 5)]
    pair, broadband = analyse('tiny.wav', tiny)
    assert all(broadband[name]['seconds'] is None for name in ('edt', 't20', 't30')), broadband
    # The same noise cut off 30 dB down: T20's line would end 5 dB above the cut, so it is refused as too near the end.
    noise = random.Random(7)
    cut = [noise.gauss(0, 1) * 10 ** (-3 * n / rate / 0.3) for n in range(rate * 15 // 100)]
    pair, broadband = analyse('cut_noise.wav', cut)
    assert broadband['t20']['seconds'] is None and broadband['t30']['seconds'] is None, broadband
    assert broadband['t20']['not_given']['check'] == 'end', broadband['t20']


def main():
    raw_filter_reports()
    assert b'--inspect' in call(['--help'], 0).stdout
    assert b'--syntax-only' in call(['--inspect', '--help'], 0).stdout
    inspect_help = call(['--inspect', '--help'], 0).stdout
    assert b'energy decay curves, decay times' in inspect_help, inspect_help
    assert b'--syntax-only' in call(['--inspect', '-h'], 0).stdout  # IO-18
    with tempfile.TemporaryDirectory(prefix='convolver-inspect-') as t:
        d = Path(t)
        write_float_wav(d / 'ir.wav', 48000, [[1, -0.5, 0.25]])
        write_float_wav(d / 'ir44.wav', 44100, [[1]])
        (d / 'room.cfg').write_text('48000 2 2 0\n0 0.5\n0 0\nir.wav\n0\n-0 1.25\n1\n', encoding='utf-8')
        (d / 'absent.cfg').write_text('// header\n48000 1 1 0\n0\n0\nmissing.wav\n0\n0\n0\n', encoding='utf-8')
        (d / 'list.txt').write_text('ir44.wav\nabsent.cfg\nroom.cfg\n', encoding='utf-8')
        write_float_wav(d / 'silent.wav', 48000, [[-0.0] * 16384])
        silent = report(['--inspect', str(d / 'silent.wav'), '--block-size', '128'])['configurations'][0]
        assert silent['resources']['fft_frames'] == 0 and silent['paths'][0]['partitions'] == 0
        assert silent['timing'] == {'latency_frames': 128, 'tail_frames': 16383}
        write_float_wav(d / 'padded.wav', 48000, [[0.0] * 64 + [0.5] + [-0.0] * (16384 - 65)])
        padded = report(['--inspect', str(d / 'padded.wav'), '--block-size', '0'])['configurations'][0]
        assert padded['resources']['fft_frames'] == 128 and padded['paths'][0]['partitions'] == 1
        assert padded['paths'][0]['ir']['frames'] == 16384
        # Declared length still counts against the storage limit.
        write_float_wav(d / 'dense.wav', 48000, [[0.5] * 16384])
        dense = report(['--inspect', str(d / 'dense.wav'), '--block-size', '128'])['configurations'][0]
        assert dense['resources']['accounted_buffer_bytes'] == silent['resources']['accounted_buffer_bytes']
        before = sorted(d.rglob('*'))

        r = report(['--inspect', str(d / 'room.cfg')])
        leaf = r['configurations'][0]
        assert r['mode'] == 'inspect' and r['validation'] == 'selected'
        assert (
            r['convolver']['fft_backend']
            and r['convolver']['sndfile_version']
            and r['convolver']['cpu_kernels'] in ('AVX2+FMA', 'baseline')
        )
        assert leaf['paths'][0]['inputs'] == [
            {'token': '-0', 'channel': 0, 'gain': -1},
            {'token': '1.25', 'channel': 1, 'gain': 0.25},
        ]
        assert leaf['input_delays'][1] == {'token': '0.5', 'milliseconds': 0.5, 'frames': 24}
        assert leaf['timing'] == {'latency_frames': 0, 'tail_frames': 26}
        assert leaf['resources']['accounted_buffer_bytes'] > 0
        assert 'FFT plan internals' in leaf['resources']['excludes']
        assert (
            report(['--inspect', str(d / 'room.cfg'), '--block-size', '3'])['configurations'][0]['timing'][
                'latency_frames'
            ]
            == 3
        )
        zero_latency()

        # Determinism: the same inputs give byte-identical reports.
        first = call(['--inspect', 'list.txt', '--json', '--sample-rate', '48000'], 1, d).stdout
        assert first == call(['--inspect', 'list.txt', '--json', '--sample-rate', '48000'], 1, d).stdout

        # Selection: the missing IR of an entry before the match fails selected mode
        # only when that entry is selected.
        r = report(['--inspect', 'list.txt', '--sample-rate', '48000', '--input-channels', '2'], cwd=d)
        assert r['selection']['selected'] == 'room.cfg'
        assert [s['outcome'] for s in r['selection']['traversal']] == [
            'list',
            'rate-and-input-mismatch',
            'input-mismatch',
            'selected',
        ]
        assert r['selection']['expected_output_channels'] is None
        r = report(['--inspect', 'list.txt', '--output-channels', '2'], cwd=d)
        assert r['selection']['selected'] == 'room.cfg'
        assert r['selection']['expected_output_channels'] == 2
        assert [(s['outcome'], s['output_channels']) for s in r['selection']['traversal']] == [
            ('list', None),
            ('output-mismatch', 1),
            ('output-mismatch', 1),
            ('selected', 2),
        ]
        call(['--inspect', 'list.txt', '--all-configurations', '--output-channels', '2'], 2, d)
        r = report(['--validate', 'list.txt', '--sample-rate', '48000'], 1, d)
        diag = r['diagnostics'][0]
        assert (
            diag['code'] == 'missing-asset'
            and diag['file'] == 'absent.cfg'
            and diag['line'] == 5
            and diag['column'] == 1
        ), diag
        assert diag['include_chain'] == [{'file': 'list.txt', 'line': 2, 'column': 1}], diag
        assert all(c['timing']['tail_frames'] is None for c in r['configurations'])
        r = report(['--validate', 'list.txt', '--all-configurations'], 1, d)
        assert [c['valid'] for c in r['configurations']] == [True, False, True]

        # Syntax-only never opens IR files and reports unverified values as null.
        r = report(['--inspect', str(d / 'absent.cfg'), '--syntax-only'])
        leaf = r['configurations'][0]
        assert r['validation'] == 'syntax-only' and not leaf['coefficients_verified']
        assert leaf['timing'] == {'latency_frames': None, 'tail_frames': None}
        assert leaf['resources']['accounted_buffer_bytes'] is None
        assert leaf['paths'][0]['ir']['frames'] is None and leaf['paths'][0]['partitions'] is None
        r = report(['--inspect', str(d / 'list.txt'), '--syntax-only'], 1)
        assert r['diagnostics'][0]['code'] == 'syntax-only-scope'

        # Validate prints a one-line summary; diagnostics go to stderr.
        p = call(['--validate', str(d / 'room.cfg')], 0)
        assert p.stdout.startswith(b'valid: ') and not p.stderr
        p = call(['--validate', str(d / 'absent.cfg')], 1)
        assert b'absent.cfg:5:1:' in p.stderr and b'[missing-asset]' in p.stderr
        assert p.stdout.startswith(b'invalid: ')
        p = call(['--inspect', str(d / 'room.cfg')], 0)
        assert b'latency 0 frames, tail 26 frames' in p.stdout

        # Profiles add warnings; only --warnings-as-errors makes them fail.
        (d / 'abs.cfg').write_text(
            '48000 1 1 0\n0\n0\n{}\n0\n0\n0\n'.format((d / 'ir.wav').resolve().as_posix()), encoding='utf-8'
        )
        p = call(['--validate', str(d / 'abs.cfg'), '--profile', 'portable-paths'], 0)
        assert b'[absolute-reference]' in p.stderr and p.stdout.startswith(b'valid: ')
        assert not call(['--validate', str(d / 'abs.cfg')], 0).stderr
        r = report(['--validate', str(d / 'abs.cfg'), '--profile', 'portable-paths', '--warnings-as-errors'], 1)
        assert r['warnings_as_errors'] and r['profile'] == 'portable-paths'
        assert [x['severity'] for x in r['diagnostics']] == ['warning']
        call(['--validate', str(d / 'abs.cfg'), '--warnings-as-errors'], 0)
        (d / 'abs.cfg').unlink()

        # Usage errors exit 2 without a report, each naming what is wrong.
        cfg = str(d / 'room.cfg')
        other = '--inspect, --validate or --pipewire-config'
        for args, problem in (
            (['--inspect', cfg, '--validate', cfg], '--inspect and --validate cannot be used together'),
            (['--validate', cfg, '--validate', cfg], '--validate is given twice'),
            (['--inspect'], '--inspect needs a filter'),
            (['--json', '--validate'], '--validate needs a filter'),
            (['--inspect', ''], '--inspect needs a filter'),
            (['--inspect', cfg, '--output', str(d / 'x.wav')], f'--output is not an option of {other}'),
            (['--validate', cfg, '--input', cfg], f'--input is not an option of {other}'),
            (['--inspect', cfg, '--keep-latency'], f'--keep-latency is not an option of {other}'),
            (['--inspect', cfg, '--fft-wisdom', cfg], f'--fft-wisdom is not an option of {other}'),
            (
                ['--inspect', cfg, '--all-configurations', '--sample-rate', '48000'],
                '--all-configurations cannot be used with --sample-rate, --input-channels or --output-channels',
            ),
            (
                ['--inspect', cfg, '--all-configurations', '--syntax-only'],
                '--all-configurations and --syntax-only cannot be used together',
            ),
            (['--inspect', cfg, '--profile', 'roon'], '--profile roon is not a profile'),
            (['--inspect', cfg, '--profile'], '--profile needs a value'),
            (
                ['--inspect', cfg, '--block-size', '1048577'],
                '--block-size 1048577 is not a whole number from 0 to 1048576',
            ),
            (['--inspect', cfg, '--sample-rate', '48k'], '--sample-rate 48k is not a whole number from 1 to 768000'),
            (['--inspect', cfg, '--input-channels', '0'], '--input-channels 0 is not a whole number from 1 to 256'),
            (['--inspect', cfg, '--raw-filter-format', 'float'], 'unsupported raw filter format: float'),
            (['--inspect', '-'], "--inspect cannot read the filter from standard input ('-')"),
            # An option that takes the mode's own option as its value says so.
            (['--name', '--inspect'], '--name took --inspect as its value'),
            (['--target', '--validate', '--json'], '--target took --validate as its value'),
            (['--inspect', cfg, 'extra.cfg'], 'unexpected argument: extra.cfg'),
        ):
            usage_error(args, problem)
        # The fix gives an example with the option's own name.
        assert 'such as --block-size 512.' in usage_error(
            ['--inspect', cfg, '--block-size', 'x'], '--block-size x is not a whole number from 0 to 1048576'
        )
        # An option given twice keeps its last value, as in rendering.
        twice = report(['--inspect', cfg, '--block-size', '64', '--block-size', '128'])
        assert twice['configurations'][0]['timing']['latency_frames'] == 128, twice
        # Unreadable configuration: a report with a diagnostic, exit 1.
        r = report(['--inspect', str(d / 'none.cfg')], 1)
        assert r['diagnostics'][0]['code'] == 'unreadable'

        # Names needing JSON escapes stay valid JSON and round-trip.
        odd = 'we"ird\\ ü' if os.name != 'nt' else "we'ird ü"
        if os.name != 'nt':
            odd += '\t'
        (d / (odd + '.cfg')).write_text('48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\n', encoding='utf-8')
        r = report(['--inspect', odd + '.cfg'], cwd=d)
        assert r['selection']['selected'] == odd + '.cfg', r['selection']
        if sys.platform.startswith('linux'):
            # Linux filenames are bytes; invalid UTF-8 must not produce malformed JSON.
            bad = os.fsencode(d) + b'/bad\xff.cfg'
            with Path(os.fsdecode(bad)).open('w', encoding='utf-8') as f:
                f.write('48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\n')
            data = report(['--inspect', bad])
            assert '�' in data['selection']['path']
            assert any(x['code'] == 'invalid-utf8' for x in data['diagnostics'])
            Path(os.fsdecode(bad)).unlink()
        (d / (odd + '.cfg')).unlink()

        # No output, wisdom or other files were created.
        assert sorted(d.rglob('*')) == before, set(d.rglob('*')) ^ set(before)
    # Bundled pre-portable samples are diagnosed (exit 1), never crash or pass.
    samples = Path(__file__).resolve().parents[2] / 'historical' / 'configs'
    configs = sorted(samples.rglob('*.txt'))
    assert configs, samples
    for sample in configs:
        assert report(['--validate', str(sample), '--all-configurations'], 1)['diagnostics'], sample
    print('PASS: inspection CLI modes, exit codes, JSON escaping and determinism')


if __name__ == '__main__':
    response_reports()
    decay_ends()
    damaged_audio_reports()
    filesystem_error_reports()
    invalid_utf8_warnings()
    main()
