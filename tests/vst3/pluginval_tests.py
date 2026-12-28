# SPDX-License-Identifier: GPL-2.0-or-later
"""Run Tracktion's pluginval against the built VST3 bundle.

pluginval is an independent JUCE-based host, so these tests load the plug-in
through code other than the Steinberg SDK that the adapter tests and validator
share.

  validate   <pluginval> <bundle> [extra pluginval options...]
             Host conformance: lifecycle, state, buses, parameter fuzzing and
             allocations during processing, at strictness level 10. On
             macOS and Windows, where the plug-in has a window, pluginval's
             editor tests open and close it too; on Linux they are skipped.
  window     <pluginval> <bundle> <qt6|gtk4> [extra pluginval options...]
             TEST-32: the same on Linux with the editor tests, for a bundle
             built with the Linux window. The plug-in may start only the
             window program named, and the test also requires what pluginval
             does not look at: that program's window on the screen while
             pluginval changes parameters and while it restores a state, no
             trouble with the window in the Convolver log, and no window
             program left when pluginval has ended. Needs Xvfb and xdotool.
  acceptance <pluginval> <bundle> <preset-tool>
             Loads real filters through the host's state call, renders audio
             at awkward block sizes, and compares the result with a direct
             double-precision convolution. Needs pluginval 2's `test`
             command; with pluginval 1 it is skipped (exit code 77).

pluginval 1 and 2 take different command lines; tests/plugins/pluginval.py,
which the other formats use too, reads the version from `pluginval --version`.
"""

import contextlib
import json
import math
import os
import pathlib
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'plugins'))
# The shared PLUG-2 helpers: WAV files, deterministic noise and the direct oracle.
from fixtures import (  # noqa: E402
    LATENCY,
    TOLERANCE,
    direct_convolution,
    noise,
    read_float_wav,
    sparse_ir,
    write_float_wav,
)
from pluginval import major_version, run_pluginval, validate, validate_command  # noqa: E402

SKIPPED = 77  # CTest's SKIP_RETURN_CODE for this test.


def component_state(preset):
    """The 'Comp' chunk of a .vstpreset: the plug-in's own component state."""
    data = preset.read_bytes()
    assert data[:4] == b'VST3', preset
    offset = struct.unpack('<q', data[40:48])[0]
    assert data[offset : offset + 4] == b'List', preset
    for index in range(struct.unpack('<i', data[offset + 4 : offset + 8])[0]):
        entry = data[offset + 8 + 20 * index : offset + 28 + 20 * index]
        start, size = struct.unpack('<qq', entry[4:])
        if entry[:4] == b'Comp':
            return data[start : start + size]
    raise AssertionError(f'{preset}: no component state')


def juce_state(component):
    """Wrap component state the way JUCE's VST3 host expects from setStateInformation.

    JUCE reads an XML document (magic 0x21324356, length, NUL-terminated text) whose
    IComponent element holds the bytes in JUCE's own base64 variant. Raw component
    state is silently ignored, leaving the plug-in empty.
    """
    alphabet = '.ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+'
    bits = int.from_bytes(component, 'little')
    count = (len(component) * 8 + 5) // 6
    encoded = f'{len(component)}.' + ''.join(alphabet[(bits >> (6 * i)) & 63] for i in range(count))
    text = (
        f'<?xml version="1.0" encoding="UTF-8"?> <VST3PluginState><IComponent>{encoded}</IComponent></VST3PluginState>'
    ).encode() + b'\0'
    return struct.pack('<II', 0x21324356, len(text) - 1) + text


CASES = [
    {
        # Stereo impulse file: each channel filters its own input.
        'name': 'stereo-wav',
        'rate': 48000,
        'block_size': 300,  # Not a multiple of the 256-sample partition.
        'ir': [
            [(0, 0.5), (1, -0.25), (100, 0.25), (700, 0.0625), (2000, -0.125)],
            [(0, 0.375), (37, 0.125), (255, -0.25), (256, 0.1875), (3000, 0.03125)],
        ],
        'filter': 'ir.wav',
        'routes': [(0, 0, 0), (1, 1, 1)],
    },
    {
        # Configuration file with cross-feed: every output mixes both inputs.
        'name': 'crossfeed-cfg',
        'rate': 44100,
        'block_size': 61,  # Smaller than a partition; partitions straddle callbacks.
        'ir': [[(0, 0.75), (5, -0.125), (300, 0.0625)], [(20, 0.25), (513, -0.0625), (1500, 0.03125)]],
        'filter': 'crossfeed.cfg',
        'config': '44100 2 2 0\n0 0\n0 0\nir.wav\n0\n0\n0\nir.wav\n0\n1\n1\nir.wav\n1\n0\n1\nir.wav\n1\n1\n0\n',
        'routes': [(0, 0, 0), (1, 1, 0), (0, 1, 1), (1, 0, 1)],
    },
]


def acceptance(pluginval, bundle, preset_tool):
    seconds = 1.0
    worst_overall = 0.0
    with tempfile.TemporaryDirectory() as directory:
        for case in CASES:
            root = pathlib.Path(directory) / case['name']
            root.mkdir()
            rate = case['rate']
            length = max(p for taps in case['ir'] for p, _ in taps) + 1
            write_float_wav(root / 'ir.wav', rate, [sparse_ir(length, taps) for taps in case['ir']])
            if 'config' in case:
                (root / case['filter']).write_text(case['config'], encoding='utf-8')
            frames = int(rate * seconds)
            inputs = [noise(frames, 1), noise(frames, 2)]
            write_float_wav(root / 'input.wav', rate, inputs)
            preset = root / 'filter.vstpreset'
            subprocess.run([preset_tool, str(root / case['filter']), str(preset)], check=True)
            (root / 'state.bin').write_bytes(juce_state(component_state(preset)))
            render_frames = frames + length + LATENCY
            config = {
                'name': case['name'],
                'input': {'audio': 'input.wav'},
                'reference': 'rendered.wav',
                'state': {'file': 'state.bin'},
                'sample_rate': rate,
                'block_size': case['block_size'],
                'render_duration': render_frames / rate,
                'comparison': {'sample': 0},
            }
            (root / 'case.json').write_text(json.dumps(config, indent=2), encoding='utf-8')

            # The first run records what the host rendered; check that against the oracle.
            run_pluginval(
                pluginval, ['test', '--plugin', str(bundle), '--record-missing', str(root / 'case.json')], check=True
            )
            rendered = read_float_wav(root / 'rendered.wav')
            routes = [(source, target, case['ir'][channel]) for source, target, channel in case['routes']]
            expected = direct_convolution(inputs, routes, len(rendered[0]))
            assert len(rendered) == len(expected), (len(rendered), len(expected))
            assert len(rendered[0]) >= frames + length + LATENCY - 1, len(rendered[0])
            worst = max(abs(a - b) for out, ref in zip(rendered, expected) for a, b in zip(out, ref))
            assert all(math.isfinite(v) for out in rendered for v in out)
            print(
                f'{case["name"]}: {len(rendered)} channels x {len(rendered[0])} frames at '
                f'block size {case["block_size"]}, worst error {worst:.3g}'
            )
            assert worst < TOLERANCE, f'{case["name"]}: error {worst} exceeds {TOLERANCE}'
            worst_overall = max(worst_overall, worst)

            # A second render must reproduce the first exactly (fresh instance, same state).
            run_pluginval(pluginval, ['test', '--plugin', str(bundle), str(root / 'case.json')], check=True)
    print(f'pluginval acceptance: worst error against direct convolution {worst_overall:.3g}')


# pluginval's tests that keep the window open while its message loop runs: the
# parameters change for 10 s in the first, and a state is restored in the
# second. pluginval's other editor tests run on the message thread, where on
# Linux it does not let the loop run (createAndShowEditorOnMessageThread() in
# its TestUtilities.h), so they open the view and close it again within
# about 0.1 s, before a window program has a window to show.
SHOWN_DURING = ('Editor Automation', 'Background thread state')


def programs_running(program, display):
    """The processes on `display` that run `program`, a window program in the
    bundle: another run of this test, or a host on the desktop, may have its own."""
    found = set()
    here = f'DISPLAY={display}'.encode()
    for process in pathlib.Path('/proc').glob('[0-9]*'):
        with contextlib.suppress(OSError):  # Ended meanwhile, or another user's.
            if os.readlink(process / 'exe') == str(program) and here in (process / 'environ').read_bytes().split(b'\0'):
                found.add(int(process.name))
    return found


def window_on_screen(program, display):
    """Whether a window that `program` made is on the screen (viewable)."""

    def xdotool(*arguments):
        # A window that closes during the search fails it; the next look counts.
        return subprocess.run(
            ['xdotool', *arguments], env={**os.environ, 'DISPLAY': display}, capture_output=True, text=True, check=False
        ).stdout.split()

    processes = programs_running(program, display)
    return bool(processes) and any(
        {int(process) for process in xdotool('getwindowpid', window)} & processes
        for window in xdotool('search', '--onlyvisible', '--name', '^Convolver$')
    )


@contextlib.contextmanager
def virtual_display():
    """An X server of the test's own, on a display number that the server picks."""
    read, write = os.pipe()
    with subprocess.Popen(
        ['Xvfb', '-displayfd', str(write), '-screen', '0', '1280x1024x24', '-nolisten', 'tcp', '-noreset'],
        pass_fds=(write,),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    ) as xvfb:
        os.close(write)
        try:
            with os.fdopen(read) as number:
                display = number.readline().strip()  # Empty when the server ended instead.
            if not display:
                sys.exit('Xvfb did not start')
            yield f':{display}'
        finally:
            xvfb.terminate()


def validate_window(pluginval, bundle, face, extra):
    """TEST-32: validation with the editor tests, and that they had a window to test.

    pluginval passes a plug-in whose view opens and stays empty, so its own
    result does not show that a window program ran.
    """
    for tool in ('Xvfb', 'xdotool'):
        if not shutil.which(tool):
            sys.exit(f'the window test needs {tool}')
    programs = list(pathlib.Path(bundle).resolve().glob(f'Contents/*/convolver-window-{face}'))
    if len(programs) != 1:
        sys.exit(f'{bundle} holds {len(programs)} window programs for {face}, not one')
    program = programs[0]
    problems = []
    now, seen = [''], set()
    command = [pluginval, *validate_command(major_version(pluginval), str(bundle), extra, window=True)]
    with tempfile.TemporaryDirectory() as directory, virtual_display() as display:
        # Beside the log CTest gives this test (CI-76), and new for each run:
        # the plug-in starts another at 1 MiB and keeps the last as .old.
        folder = pathlib.Path(os.environ.get('CONVOLVER_LOG', f'{directory}/log')).parent
        folder.mkdir(parents=True, exist_ok=True)
        log = folder / 'convolver-window-tests.log'
        logs = [folder / f'{log.name}.old', log]
        for old in logs:
            old.unlink(missing_ok=True)
        # The face named is started alone, with no other in its place.
        env = {**os.environ, 'DISPLAY': display, 'CONVOLVER_LOG': str(log), 'CONVOLVER_WINDOW_FACE': face}
        print('+', ' '.join(command), flush=True)
        with subprocess.Popen(
            command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace'
        ) as run:

            def follow():
                for line in run.stdout:
                    print(line, end='', flush=True)
                    if started := re.match(r'Starting tests in: pluginval / (.+?)\.\.\.', line):
                        now[0] = started[1]

            follower = threading.Thread(target=follow)
            follower.start()
            while run.poll() is None:
                during = now[0]
                if (
                    during in SHOWN_DURING
                    and during not in seen
                    and window_on_screen(program, display)
                    and now[0] == during
                ):
                    seen.add(during)
                time.sleep(0.1)
            # A window program holds the output open too, so one that was left
            # is looked for, and ended, before the rest of the output is awaited.
            deadline = time.monotonic() + 5
            while (left := programs_running(program, display)) and time.monotonic() < deadline:
                time.sleep(0.1)
            for process in left:
                with contextlib.suppress(ProcessLookupError):
                    os.kill(process, signal.SIGKILL)
            follower.join()
        if run.returncode:
            problems.append(f'pluginval ended with status {run.returncode}')
        problems += [
            f'no {program.name} window on the screen during "{test}"' for test in SHOWN_DURING if test not in seen
        ]
        if left:
            problems.append(f'{program.name} still ran 5 s after pluginval ended: processes {sorted(left)}')
        # The plug-in's log names its window only when something went wrong with it.
        said = ''.join(part.read_text(encoding='utf-8', errors='replace') for part in logs if part.exists())
        if not said:
            problems.append(f'the plug-in wrote nothing to its log, {log}')
        problems += [line for line in said.splitlines() if "Convolver's window" in line]
    if problems:
        sys.exit('\n'.join(['The window did not pass in pluginval:', *problems]))
    print(f'{program.name} had its window on the screen during {" and ".join(SHOWN_DURING)}.')


def main():
    mode = sys.argv[1]
    if mode == 'window':
        pluginval, bundle, face, *extra = sys.argv[2:]
        validate_window(pluginval, bundle, face, extra)
        return
    if mode == 'validate':
        pluginval, bundle, *extra = sys.argv[2:]
        sys.exit(validate(pluginval, bundle, extra))
    if mode == 'acceptance':
        pluginval, bundle, preset_tool = sys.argv[2:]
        major = major_version(pluginval)
        if major < 2:
            print(
                f'Skipped: pluginval {major} has no `test` command, which renders audio from a preset; '
                'this test needs pluginval 2 (docs/develop/plugin-testing.md#pluginval).'
            )
            sys.exit(SKIPPED)
        acceptance(pluginval, pathlib.Path(bundle), preset_tool)
        return
    sys.exit(f'unknown mode {mode}')


if __name__ == '__main__':
    main()
