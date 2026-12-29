#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""convolver --pipewire-config (LV2-15): the PipeWire filter-chain
configuration it prints, the layout and speaker positions it chooses, and
the filters and options it refuses. Standard library only. The printed
configurations of the first-use examples were played through PipeWire
1.6.11 by hand (docs/develop/host-testing.md#lv2-hosts)."""

import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'plugins'))
from fixtures import write_float_wav

if not __debug__:
    sys.exit('This test needs Python assertions. Run without -O or -OO and unset PYTHONOPTIMIZE.')

EXE = str(Path(sys.argv[1]).resolve())
EXAMPLES = Path(__file__).resolve().parents[2] / 'examples' / 'first-use'
BASE = json.loads((Path(__file__).resolve().parents[2] / 'plugins' / 'identities.json').read_text(encoding='utf-8'))[
    'lv2'
]['base_uri']


def call(args, code, cwd=None):
    p = subprocess.run([EXE, *args], capture_output=True, cwd=cwd, check=False)
    assert p.returncode == code, (args, p.returncode, p.stdout, p.stderr)
    return p.stdout.decode('utf-8'), p.stderr.decode('utf-8')


def balanced(text):
    """Brackets and braces outside quoted strings and comments pair up."""
    stack, quoted, escaped = [], False, False
    for line in text.splitlines():
        if not quoted and line.lstrip().startswith('#'):
            continue
        for c in line:
            if quoted:
                quoted = not (c == '"' and not escaped)
                escaped = c == '\\' and not escaped
            elif c == '"':
                quoted = True
            elif c in '[{':
                stack.append(c)
            elif c in ']}':
                assert stack and stack.pop() == {']': '[', '}': '{'}[c], text
    assert not stack and not quoted, text


def value(text, key):
    m = re.search(re.escape(key) + r' = ("(?:[^"\\]|\\.)*"|[^\s]+)', text)
    assert m, (key, text)
    return m.group(1)


def positions(text, props):
    m = re.search(props + r' = \{[^}]*audio\.position = \[ ([A-Z0-9 ]+) \]', text)
    assert m, (props, text)
    return m.group(1).split()


def names(out, path):
    """Whether the configuration names `path` by an absolute path to the same file.

    The tool writes the path made absolute, not resolved, so compare the files:
    a temporary folder may be reached through a link (macOS) or a short name (Windows).
    """
    written = value(out, f'"{BASE}filter"')
    assert written.startswith('"') and written.endswith('"'), written
    written = Path(written[1:-1])
    return written.is_absolute() and written.resolve() == path.resolve()


def config(args, cwd=None):
    out, err = call(['--pipewire-config', *args], 0, cwd)
    balanced(out)
    assert 'note: the device runs' in err, err
    return out


def examples():
    stereo = EXAMPLES / 'stereo' / 'filter.cfg'
    out = config([str(stereo), '--name', 'Room correction'])
    assert value(out, 'plugin') == f'"{BASE}discrete-2-2"', out
    assert names(out, stereo), out
    assert value(out, 'node.description') == '"Room correction"', out
    assert value(out, 'node.name') == '"convolver_room_correction"', out
    assert positions(out, 'capture.props') == ['FL', 'FR'] == positions(out, 'playback.props'), out
    assert 'flags = [ nofail ]' in out and 'target.object' not in out, out

    # The crossover's six outputs take PipeWire's 5.1 positions, in order,
    # and --target sends them to one device.
    crossover = EXAMPLES / 'crossover' / 'filter.cfg'
    out = config([str(crossover), '--target', 'alsa_output.usb-dac'])
    assert value(out, 'plugin') == f'"{BASE}discrete-2-6"', out
    assert positions(out, 'playback.props') == ['FL', 'FR', 'FC', 'LFE', 'RL', 'RR'], out
    assert value(out, 'target.object') == '"alsa_output.usb-dac"', out
    assert '1=FL 2=FR 3=FC 4=LFE 5=RL 6=RR' in out, out
    assert value(out, 'node.description') == '"Convolver: filter.cfg"', out

    # A mono IR plays on each channel of the stereo layout.
    out = config([str(EXAMPLES / 'mono' / 'impulse.wav')])
    assert value(out, 'plugin') == f'"{BASE}discrete-2-2"', out
    assert value(out, 'node.name') == '"convolver_impulse"', out

    # A list is named itself, so PipeWire's rate chooses the entry.
    formats = EXAMPLES / 'formats' / 'formats.txt'
    for rate in ('48000', '96000'):
        out = config([str(formats), '--sample-rate', rate])
        assert names(out, formats), out


def made_here():
    with tempfile.TemporaryDirectory(prefix='convolver-pipewire-') as directory:
        d = Path(directory)
        write_float_wav(d / 'ir.wav', 48000, [[1.0, 0.0]])
        # A relative name is written as an absolute path: PipeWire starts elsewhere.
        (d / 'mono.cfg').write_text('48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\n', encoding='utf-8')
        out = config(['mono.cfg'], cwd=d)
        assert names(out, d / 'mono.cfg'), out
        # The speaker mask (hexadecimal in a .cfg) names the outputs: 33 is FL FR RL RR.
        quad = '48000 2 4 33\n0 0\n0 0 0 0\n' + ''.join(f'ir.wav\n0\n{i % 2}\n{i}\n' for i in range(4))
        (d / 'quad.cfg').write_text(quad, encoding='utf-8')
        out = config(['quad.cfg'], cwd=d)
        assert value(out, 'plugin') == f'"{BASE}discrete-2-4"', out
        assert positions(out, 'playback.props') == ['FL', 'FR', 'RL', 'RR'], out
        # Quotes and backslashes in names are escaped.
        out = config(['mono.cfg', '--name', 'My "room" \\ PC'], cwd=d)
        assert value(out, 'node.description') == '"My \\"room\\" \\\\ PC"', out
        # SPA uses short escapes for backspace and form feed and passes DEL through.
        out = config(['mono.cfg', '--target', 'A\b\f\x1f\x7fB'], cwd=d)
        assert value(out, 'target.object') == '"A\\b\\f\\u001f\x7fB"', out
        # A newline in a name cannot end a comment line and start configuration.
        out = config(['mono.cfg', '--name', 'Room\ncontext.modules = [ ]'], cwd=d)
        assert not any(line.lstrip().startswith('context.modules = [ ]') for line in out.splitlines()), out
        assert '# and choose Room?context.modules = [ ] as the output.' in out, out
        assert value(out, 'node.description') == '"Room\\ncontext.modules = [ ]"', out
        # Three outputs: no LV2 layout plays them.
        three = '48000 1 3 0\n0\n0 0 0\n' + ''.join(f'ir.wav\n0\n0\n{i}\n' for i in range(3))
        (d / 'three.cfg').write_text(three, encoding='utf-8')
        out, err = call(['--pipewire-config', 'three.cfg'], 1, cwd=d)
        assert not out and 'no Convolver LV2 plug-in plays' in err and '2->6' in err, err
        # A filter for another rate, and a missing one, write nothing.
        out, err = call(['--pipewire-config', 'mono.cfg', '--sample-rate', '44100'], 1, cwd=d)
        assert not out and 'cannot be played at 44100 Hz' in err, err
        out, err = call(['--pipewire-config', 'missing.cfg'], 1, cwd=d)
        assert not out and 'no configuration written' in err, err

        # A list is checked as the LV2 plug-in reads it: the plug-in for six
        # outputs (6->6) plays the entry with the most inputs below six, not
        # the first that fits, and its speakers label the outputs.
        def cfg(inputs, outputs, mask):
            text = f'48000 {inputs} {outputs} {mask:x}\n' + ' '.join('0' * inputs) + '\n'
            text += ' '.join('0' * outputs) + '\n'
            return text + ''.join(f'ir.wav\n0\n{i % inputs}\n{i}\n' for i in range(outputs))

        (d / 'three.cfg').write_text(cfg(3, 6, 0), encoding='utf-8')
        (d / 'four.cfg').write_text(cfg(4, 6, 0x60F), encoding='utf-8')
        (d / 'six.txt').write_text('three.cfg\nfour.cfg\n', encoding='utf-8')
        out, err = call(['--pipewire-config', 'six.txt'], 0, cwd=d)
        assert value(out, 'plugin') == f'"{BASE}discrete-6-6"', out
        assert positions(out, 'playback.props') == ['FL', 'FR', 'FC', 'LFE', 'SL', 'SR'], out
        assert 'four.cfg (4->6)' in err, err
        out, err = call(['--pipewire-config', 'six.txt', '--input-channels', '3'], 1, cwd=d)
        assert not out and 'four.cfg (4->6)' in err and 'three.cfg (3->6)' in err, err
        # A 17-output entry, wider than every plug-in (the command line plays
        # it): LV2 never opens its IR.
        (d / 'wide.cfg').write_text(cfg(2, 17, 0).replace('ir.wav', 'absent.wav'), encoding='utf-8')
        (d / 'mixed.txt').write_text('four.cfg\nwide.cfg\n', encoding='utf-8')
        out, _ = call(['--pipewire-config', 'mixed.txt'], 0, cwd=d)
        assert value(out, 'plugin') == f'"{BASE}discrete-6-6"', out
        # LV2-16: a discrete layout comes before an Ambisonic one with the
        # same counts, and a filter with fewer inputs plays on the layout with
        # its outputs.
        for inputs, outputs, layout in (
            (16, 16, 'discrete-16-16'),
            (4, 4, 'discrete-4-4'),
            (2, 9, 'discrete-9-9'),
            (12, 16, 'discrete-16-16'),
            (12, 12, 'discrete-12-12'),
        ):
            name = f'wide-{inputs}-{outputs}.cfg'
            (d / name).write_text(cfg(inputs, outputs, 0), encoding='utf-8')
            out, _ = call(['--pipewire-config', name], 0, cwd=d)
            assert value(out, 'plugin') == f'"{BASE}{layout}"', (name, out)
        # A missing entry file still refuses the whole list.
        (d / 'gone.txt').write_text('mono.cfg\nabsent.cfg\n', encoding='utf-8')
        out, err = call(['--pipewire-config', 'gone.txt'], 1, cwd=d)
        assert not out and 'absent.cfg' in err, err


def usage():
    cfg = str(EXAMPLES / 'stereo' / 'filter.cfg')
    mode = '--pipewire-config'
    for args, problem in (
        (['--inspect', cfg, '--name', 'x'], '--name cannot be used with --inspect'),
        (['--validate', cfg, '--target', 'x'], '--target cannot be used with --validate'),
        ([mode, cfg, '--json'], f'--json cannot be used with {mode}'),
        ([mode, cfg, '--block-size', '256'], f'--block-size cannot be used with {mode}'),
        ([mode, cfg, '--syntax-only', '--warnings-as-errors'], f'--syntax-only cannot be used with {mode}'),
        ([mode, cfg, '--profile', 'portable-paths'], f'--profile cannot be used with {mode}'),
        ([mode, cfg, '--inspect', cfg], f'{mode} and --inspect cannot be used together'),
        ([mode, cfg, '--name', ''], '--name needs a name for the device'),
        ([mode, '-'], f"{mode} cannot read the filter from standard input ('-')"),
        # The plug-in reads a headerless filter as f32le whatever is given.
        ([mode, cfg, '--raw-filter-format', 's16le'], f'--raw-filter-format cannot be used with {mode}'),
        ([mode, cfg, '--warnings-as-errors'], f'--warnings-as-errors cannot be used with {mode}'),
    ):
        out, err = call(args, 2)
        # DIAG-56: the problem and a fix, without the usage text.
        err = err.replace('\r\n', '\n')
        assert not out and err.startswith(f'convolver: error: {problem}\n'), (args, err)
        assert '\n  Fix: ' in err and 'Usage:' not in err, (args, err)
    if os.name != 'nt':  # A pipe has no path to name on Windows.
        p = subprocess.run([EXE, mode, '/dev/stdin'], stdin=subprocess.PIPE, capture_output=True, check=False)
        assert p.returncode == 2 and p.stderr.startswith(
            b'convolver: error: --pipewire-config needs a filter file, '
        ), p
    out, _ = call(['--pipewire-config', cfg, '--help'], 0)
    assert '--pipewire-config FILTER' in out, out


if __name__ == '__main__':
    examples()
    made_here()
    usage()
    print('PASS: PipeWire filter-chain configurations')
