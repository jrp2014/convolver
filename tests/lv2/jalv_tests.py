# SPDX-License-Identifier: GPL-2.0-or-later
"""Play every Convolver LV2 plug-in in Jalv, the LV2 reference host, headless (HOST-23).

  jalv_tests.py <convolver.lv2> <convolver-preset> [--jalv PATH]

Jalv's LV2 host is its own code on lilv, not Ardour's or JUCE's, and it is
what Linux users run when they want one plug-in on JACK or PipeWire without
a DAW. For each case below this test starts a private JACK server on its
dummy driver (48 kHz, 1024 frames, no sound card) and:

1. starts Jalv's console on the case's plug-in, with the case's Latency
   given as `-c latency_frames=N`;
2. gives it the filter the way a user does: by path, typing
   `set filter "PATH"` at Jalv's prompt (patch:Set, loaded by the plug-in's
   worker), or as a preset bundle made by convolver-preset, which Jalv
   restores before it starts the plug-in;
3. waits until the plug-in has taken the filter: given a path, until
   Jalv's `controls` command shows the file the plug-in names on its notify
   port, which it does only once the filter plays (Jalv restores a preset
   before the plug-in starts); for a Latency above 0, the plug-in's log
   line that the new Latency plays;
4. plays the input into Jalv's inputs from one JACK client and records its
   outputs in another, in the same JACK cycles, in freewheel mode so that a
   busy machine cannot drop a cycle;
5. compares the recording with the direct double-precision oracle: no
   offset other than the Latency (Jalv does not compensate it), within
   1e-5, and silence after the filter's tail.

The first-use examples play in the layouts they were made for; the other
layouts get a filter written here, every output its own response from its
own input plus another input at half gain, so a swapped or misrouted channel
changes the output. One case also sets Gain to -6 dB.

Known Jalv bugs are named and accepted only in the form they were seen
(docs/develop/host-testing.md#jalv-and-carla). Each run prints which it saw:

- Jalv's console shows `?` for the plug-in's Status and Reported latency
  (1.8.0 and 1.10.0); 1.10.0's JACK backend never reads control outputs at
  all, so it never learns the plug-in's latency either.
- Jalv looks up a control port's value by its port index in its list of
  controls, so it shows one control's value as another's, and in
  discrete-1-2 it stores Mix's default as the Filter path: `set filter`
  then crashes Jalv (1.8.0 and 1.10.0). That case runs Jalv under gdb, and
  only a crash in Jalv's own console thread, in realloc, is accepted, so a
  crash in the plug-in still fails; the layout also plays from a preset.
- Jalv's JACK latency callback sets the plug-in's latency on its inputs'
  capture range and its outputs' playback range, the reverse of what JACK
  expects (1.6.8 and 1.8.0; 1.10.0 has the same callback).

Upstream reports for them are drafted for jrp to file. Each one, fixed,
passes and says so, so that the documentation can be updated; anything else
fails.

Needs jackd and libjack (JACK 2), Jalv with its JACK backend, and gdb. CI runs it
twice: on Jalv's newest release, built from source, and on Ubuntu's package,
which is what Ubuntu users run. Only Python's standard library is used:
libjack is called through ctypes.
"""

import argparse
import contextlib
import json
import os
import pathlib
import queue
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

sys.dont_write_bytecode = True
REPOSITORY = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPOSITORY / 'tests' / 'plugins'))
from fixtures import (  # noqa: E402
    RATE,
    TOLERANCE,
    fixtures,
    float_wav_bytes,
    noise,
    read_float_wav,
    render,
    sparse_ir,
    tail,
    worst_error,
)
from jack_host import BLOCK, JackServer, play  # noqa: E402

EXAMPLES = REPOSITORY / 'examples' / 'first-use'
REGISTRY = json.loads((REPOSITORY / 'plugins' / 'identities.json').read_text(encoding='utf-8'))
BASE_URI = REGISTRY['lv2']['base_uri']
LAYOUTS = {layout['id']: layout for layout in REGISTRY['fixed_layouts']}
LEAD = 2 * BLOCK  # Silence played first.
MARGIN = 2 * BLOCK  # Frames recorded after the filter's tail, which must be silent.
GENERATED_FRAMES = 4096  # The input played for a generated filter.
WAIT = 30  # Seconds to wait for Jalv, its ports or the filter.

# (layout, filter, how the filter reaches the plug-in, Latency, Gain in dB[,
# the known Jalv bug that stops it]). A first-use example plays in its own
# layout; 'generated' writes one.
CASES = [
    ('discrete-1-1', 'mono', 'path', 0, 0),
    ('discrete-2-2', 'stereo', 'path', 0, 0),
    ('discrete-2-6', 'crossover', 'preset', 0, 0),
    ('discrete-2-2', 'stereo', 'preset', 256, 0),
    # Jalv 1.10.0 crashes here: see KNOWN['index'].
    ('discrete-1-2', 'generated', 'path', 0, 0, 'index'),
    ('discrete-1-2', 'generated', 'preset', 0, 0),
    ('discrete-2-4', 'generated', 'path', 0, 0),
    ('discrete-2-8', 'generated', 'preset', 0, 0),
    ('discrete-6-6', 'generated', 'path', 0, -6),
    ('discrete-8-8', 'generated', 'path', 0, 0),
    ('discrete-4-4', 'generated', 'preset', 0, 0),
    ('discrete-9-9', 'generated', 'path', 0, 0),
    ('discrete-12-12', 'generated', 'preset', 0, 0),
    ('discrete-16-16', 'generated', 'path', 0, 0),
    # convolver-preset chooses the discrete plug-in at equal counts, so the
    # Ambisonic plug-ins are given the filter by path, on their own URIs.
    ('ambisonic-4-4', 'generated', 'path', 0, 0),
    ('ambisonic-9-9', 'generated', 'path', 0, 0),
    ('ambisonic-16-16', 'generated', 'path', 0, 0),
]

# What `monitors` prints for each output control under Jalv 1.10.0's bug.
UNREAD = '?'
KNOWN = {
    'outputs': "Jalv's console shows ? for Status and Reported latency, the plug-in's control outputs (seen in "
    "1.8.0 and 1.10.0; 1.10.0's JACK backend never reads them, so it does not learn the Latency either)",
    'index': "Jalv looks up a control port's value by its port index in its list of controls, which holds only the "
    "control ports and then the properties: it shows one control's value as another's (Mix's default 100 as "
    "Samples over full scale in discrete-1-1), and in discrete-1-2 it stores Mix's 100 as the Filter path, so "
    '`set filter` crashes Jalv (seen in 1.8.0 and 1.10.0)',
    'reversed': "Jalv's JACK latency callback sets the plug-in's latency on its inputs' capture range and outputs' "
    'playback range, the reverse of what JACK expects, so a JACK graph does not compensate it (seen in 1.6.8 and '
    '1.8.0; 1.10.0 has the same callback)',
}


def generated(layout):
    """A filter for a layout no first-use example is made for: files and the oracle's description."""
    inputs, outputs = layout['inputs'], layout['outputs']
    irs, paths, routes = [], [], []
    # Long enough for the last output's taps (16 outputs reach tap 84).
    length = max(64, 10 + 5 * outputs)
    for output in range(outputs):
        # Taps at positions and gains unique to each output; dyadic gains are exact in float32.
        ir = sparse_ir(length, [(output, 0.5), (9 + 5 * output, -0.25), (40 + output, 0.125)])
        irs.append(ir)
        main = output % inputs
        paths.append({'ir': ir, 'inputs': [(main, 1.0)], 'outputs': [(output, 1.0)]})
        routes.append(f'filter.wav\n{output}\n{main}\n{output}\n')
        if inputs > 1:
            other = (output + 1) % inputs
            paths.append({'ir': ir, 'inputs': [(other, 0.5)], 'outputs': [(output, 1.0)]})
            routes.append(f'filter.wav\n{output}\n{other}.5\n{output}\n')
    # The last output 1 ms late, to check output delays.
    delays = [0] * (outputs - 1) + [48]
    cfg = (
        f'// Generated by tests/lv2/jalv_tests.py for {layout["id"]}\n'
        f'{RATE} {inputs} {outputs} 0\n'
        + ' '.join(['0'] * inputs)
        + '\n'
        + ' '.join(['0'] * (outputs - 1) + ['1'])
        + '\n'
        + ''.join(routes)
    )
    return {
        'filter': 'filter.cfg',
        'inputs': inputs,
        'outputs': outputs,
        'files': {'filter.wav': float_wav_bytes(RATE, irs), 'filter.cfg': cfg.encode('utf-8')},
        'paths': paths,
        'input_delays': [0] * inputs,
        'output_delays': delays,
    }


class Jalv:
    """Jalv's console on one plug-in: its prompt on stdin, its output read line by line."""

    def __init__(self, command, environment, transcript):
        print('+', ' '.join(str(part) for part in command), flush=True)
        self.lines = queue.Queue()
        self.transcript = transcript
        self.process = subprocess.Popen(
            command,
            env=environment,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            bufsize=1,
        )
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.process.stdout:
            self.transcript.append(line.rstrip('\n'))
            self.lines.put(line)
        self.lines.put(None)

    def send(self, command):
        self.process.stdin.write(command + '\n')
        self.process.stdin.flush()

    def expect(self, pattern, what, timeout=WAIT):
        """The first line matching pattern, read from now on; fails after timeout or when Jalv exits."""
        deadline = time.monotonic() + timeout
        while True:
            left = deadline - time.monotonic()
            if left <= 0:
                raise AssertionError(f'Jalv did not show {what} within {timeout} s')
            try:
                line = self.lines.get(timeout=left)
            except queue.Empty:
                continue
            if line is None:
                raise AssertionError(f'Jalv exited with code {self.process.wait()} before showing {what}')
            found = re.search(pattern, line)
            if found:
                return found

    def seen(self, pattern, what, timeout=WAIT):
        """Waits until any line Jalv has printed, earlier ones included, matches pattern."""
        deadline = time.monotonic() + timeout
        while not any(re.search(pattern, line) for line in list(self.transcript)):
            if self.process.poll() is not None:
                raise AssertionError(f'Jalv exited with code {self.process.returncode} before showing {what}')
            if time.monotonic() > deadline:
                raise AssertionError(f'Jalv did not show {what} within {timeout} s')
            time.sleep(0.1)

    def query(self, command, symbols, timeout=WAIT):
        """Sends a listing command and returns {symbol: text} for the symbols asked for."""
        self.send(command)
        values = {}
        for symbol in symbols:
            values[symbol] = self.expect(
                rf'(?:^|> )({re.escape(symbol)}) = (.*)$', f'{symbol} after {command}', timeout
            )[2].strip()
        return values

    def quit(self):
        if self.process.poll() is None:
            with contextlib.suppress(BrokenPipeError, OSError):
                self.send('quit')
        try:
            return self.process.wait(timeout=WAIT)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
            raise AssertionError(f'Jalv did not quit within {WAIT} s') from None


def crashed_in_console(transcript):
    """Whether gdb shows Jalv's main thread, its console, stopped by SIGSEGV in realloc."""
    signalled = any(re.match(r'Thread 1 "[^"]*" received signal SIGSEGV', line) for line in transcript)
    in_realloc = any(re.match(r'#0 .*\brealloc\b|#0 .*_realloc ', line) for line in transcript)
    return signalled and in_realloc


def classify_latency(ranges, sources, sinks, latency):
    """'correct', 'reversed' (the known callback bug), 'none' (Jalv never learnt it) or a description.
    ranges: port name -> ((capture min, max), (playback min, max))."""

    def every(ports, mode, value):
        return all(ranges[port][mode] == (value, value) for port in ports)

    capture, playback = 0, 1
    if every(sinks, capture, latency) and every(sources, playback, latency):
        return 'correct'
    if latency and every(sources, capture, latency) and every(sinks, playback, latency):
        return 'reversed'
    if latency and all(r == ((0, 0), (0, 0)) for r in ranges.values()):
        return 'none'
    return 'unexpected: ' + ', '.join(f'{port} capture {r[0]} playback {r[1]}' for port, r in sorted(ranges.items()))


def check(case, plugin_tool, server, environment, directory, seen):
    layout_id, source, delivery, latency, gain, *known = case
    layout = LAYOUTS[layout_id]
    inputs, outputs = layout['inputs'], layout['outputs']
    name = f'{layout_id} {source} by {delivery}' + (f', Latency {latency}' if latency else '')
    name += f', Gain {gain} dB' if gain else ''
    if source == 'generated':
        fixture = generated(layout)
        folder = directory / 'filters' / layout_id
        folder.mkdir(parents=True, exist_ok=True)
        for file_name, data in fixture['files'].items():
            (folder / file_name).write_bytes(data)
        played_input = [noise(GENERATED_FRAMES, seed=11 + n) for n in range(inputs)]
    else:
        fixture = fixtures()[source]
        folder = EXAMPLES / source
        played_input = read_float_wav(folder / 'input.wav')
    assert (fixture['inputs'], fixture['outputs']) == (inputs, outputs), name
    assert len(played_input) == inputs, f'{name}: {len(played_input)} input channels'
    filter_path = (folder / fixture['filter']).resolve()

    client = f'jalv-{layout_id}-{delivery}-{latency}'
    command = [environment['CONVOLVER_JALV'], '-n', client, '-x']
    if latency:
        command += ['-c', f'latency_frames={latency}']
    if gain:
        command += ['-c', f'gain={gain}']
    if delivery == 'preset':
        preset = directory / 'lv2' / f'{layout_id}-{source}.preset.lv2'
        if not preset.exists():
            subprocess.run(
                [plugin_tool, '--name', f'Convolver {source}', filter_path, preset], env=environment, check=True
            )
        # The preset must load the plug-in this case is for, not another with the same counts.
        manifest = (preset / 'manifest.ttl').read_text(encoding='utf-8')
        assert f'<{BASE_URI}{layout_id}>' in manifest, f'{name}: the preset is not for {layout_id}'
        command.append(str(preset))
    else:
        command.append(BASE_URI + layout_id)

    if known:
        # Under gdb, a crash names the thread and the function it was in.
        command = [
            'gdb',
            '-q',
            '-batch',
            '-iex',
            'set debuginfod enabled off',
            '-ex',
            'run',
            '-ex',
            'bt',
            # Jalv's own status: without a crash, bt fails and gdb would exit 1.
            '-ex',
            'quit $_exitcode',
            '--args',
            *command,
        ]
    transcript = []
    jalv = Jalv(command, environment, transcript)
    try:
        jalv.expect(r'^JACK name: ', 'its JACK name')
        if delivery == 'path':
            jalv.send(f'set filter "{filter_path}"')
        if known:
            # The known bug's signature: Jalv's own console thread (gdb's
            # thread 1), not the plug-in's audio or worker thread, crashes in
            # realloc as it takes the path, before sending it to the plug-in.
            try:
                jalv.query('controls', ['filter'])
            except AssertionError:
                with contextlib.suppress(subprocess.TimeoutExpired):
                    jalv.process.wait(timeout=WAIT)
                if crashed_in_console(transcript):
                    seen.add(known[0])
                    print(f'Jalv {name}: Jalv crashed as it took the path (known: {KNOWN[known[0]]})', flush=True)
                    return None
                raise
        # The plug-in names the file on its notify port only once the filter
        # plays; Jalv's `controls` shows that name.
        deadline = time.monotonic() + WAIT
        while True:
            shown = jalv.query('controls', ['filter'])['filter']
            if delivery == 'preset' or shown == f'"{filter_path}"':
                break
            assert time.monotonic() < deadline, f'{name}: the plug-in still names {shown}, not {filter_path}'
            time.sleep(0.2)
        if latency:
            jalv.seen(rf'Latency changed from 0 to {latency} frames', f'the plug-in playing at Latency {latency}')
        filter_tail = tail(fixture['paths'], fixture['input_delays'], fixture['output_delays'])
        frames = LEAD + latency + len(played_input[0]) + filter_tail + MARGIN
        played = [[0.0] * LEAD + channel for channel in played_input]
        sources = [f'{client}:in_{n + 1}' for n in range(inputs)]
        sinks = [f'{client}:out_{n + 1}' for n in range(outputs)]
        recorded, ranges = play(server, sources, sinks, played, frames)
        monitors = jalv.query('monitors', ['latency', 'status', 'output_peak', 'overs'])
    finally:
        code = jalv.quit()
        print('\n'.join(f'  jalv: {line}' for line in transcript if line.strip(' >')), flush=True)
    assert code == 0, f'{name}: Jalv exited with code {code}'
    problems = [line for line in transcript if 'error:' in line or 'Not loaded' in line]
    assert not problems, f'{name}: the plug-in reported a problem: {problems}'

    scale = 10 ** (gain / 20)
    expected = render(
        played_input, fixture['paths'], outputs, fixture['input_delays'], fixture['output_delays'], latency=latency
    )
    expected = [[0.0] * LEAD + [v * scale for v in channel] for channel in expected]
    expected = [channel + [0.0] * (frames - len(channel)) for channel in expected]
    worst = worst_error(recorded, expected)
    peak = max(abs(v) for channel in expected for v in channel)
    if worst >= TOLERANCE:
        for c, (got, want) in enumerate(zip(recorded, expected)):
            first = next((n for n, (a, b) in enumerate(zip(got, want)) if abs(a - b) >= TOLERANCE), None)
            if first is not None:
                print(f'{name}: output {c + 1} first differs at frame {first}: {got[first]} instead of {want[first]}')

    # Control outputs, as Jalv shows them.
    # Under the known bug, Jalv shows ? for Status and Reported latency (and
    # for the meters, values the plug-in never sent).
    unread = monitors['latency'] == UNREAD and monitors['status'] == UNREAD
    if unread:
        seen.add('outputs')
        outputs_state = 'shown as ? by Jalv (known)'
    else:
        assert float(monitors['latency']) == latency, f'{name}: Reported latency {monitors["latency"]}'
        assert float(monitors['status']) == 0, f'{name}: Status {monitors["status"]}, not Active (0)'
        outputs_state = f'Reported latency {monitors["latency"]}, Status {monitors["status"]} (Active)'
    # The latency JACK holds for Jalv's ports.
    reported = classify_latency(ranges, sources, sinks, latency)
    if reported == 'reversed':
        seen.add('reversed')
    elif reported == 'none':
        # Jalv never learnt the Latency, so it cannot show where it reports it.
        assert unread, f'{name}: Jalv reads control outputs but tells JACK no latency'
        seen.add('reversed: masked')
    elif reported != 'correct':
        raise AssertionError(f'{name}: JACK latency ranges are {reported}')
    print(
        f'Jalv {name}: {inputs} in, {outputs} out, {frames} frames: worst error {worst:.3g} '
        f'(output peak {peak:.3g}); control outputs {outputs_state}; JACK latency {reported}',
        flush=True,
    )
    assert peak > 0.01, f'{name}: the expected output is silent'
    assert worst < TOLERANCE, f'{name}: error {worst} exceeds {TOLERANCE}'
    return worst


def jalv_version(path):
    result = subprocess.run([path, '-V'], capture_output=True, text=True, check=False, timeout=WAIT)
    found = re.search(r'jalv (\S+)', result.stdout + result.stderr)
    return found[1] if found else 'unknown'


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('bundle', type=pathlib.Path, help='the convolver.lv2 bundle')
    parser.add_argument('preset_tool', type=pathlib.Path, help='convolver-preset')
    parser.add_argument('--jalv', default=shutil.which('jalv'), help='Jalv (default: jalv on PATH)')
    args = parser.parse_args()
    if not args.jalv or not pathlib.Path(args.jalv).is_file():
        sys.exit('Jalv is missing: build it with its JACK backend, or name it with --jalv')
    if not shutil.which('jackd'):
        sys.exit('jackd is missing (Ubuntu: apt-get install jackd2)')
    if not shutil.which('gdb'):
        sys.exit('gdb is missing (Ubuntu: apt-get install gdb): the discrete-1-2 case runs Jalv under it')
    version = jalv_version(args.jalv)
    print(f'Jalv version: {version}', flush=True)
    seen = set()
    worst, played = 0.0, 0
    with tempfile.TemporaryDirectory() as temporary:
        directory = pathlib.Path(temporary)
        (directory / 'lv2').mkdir()
        shutil.copytree(args.bundle.resolve(), directory / 'lv2' / args.bundle.name)
        server_name = f'convolver-jalv-{os.getpid()}'
        environment = {
            **os.environ,
            'LV2_PATH': str(directory / 'lv2'),
            'JACK_DEFAULT_SERVER': server_name,
            'JACK_NO_START_SERVER': '1',
            'CONVOLVER_JALV': str(pathlib.Path(args.jalv).resolve()),
            'HOME': str(directory),
        }
        server = JackServer(server_name, environment)
        try:
            for case in CASES:
                error = check(case, args.preset_tool.resolve(), server, environment, directory, seen)
                if error is not None:
                    worst, played = max(worst, error), played + 1
        finally:
            server.stop()
    stopped = len(CASES) - played
    result = f'{played} of {len(CASES)} cases played and matched the oracle (worst error {worst:.3g})' + (
        f'; {stopped} stopped by a known Jalv bug' if stopped else ''
    )
    print(f'Jalv {version}: {result}')
    lines = []
    for key, text in KNOWN.items():
        if key in seen:
            state = 'seen, accepted'
        elif f'{key}: masked' in seen:
            state = 'cannot show, as Jalv never learnt the Latency'
        else:
            state = 'not seen: if Jalv fixed it, update docs/develop/host-testing.md#jalv-and-carla'
        lines.append(f'- Known Jalv bug ({state}): {text}.')
    print('\n'.join(lines))
    summary = os.environ.get('GITHUB_STEP_SUMMARY')
    if summary:
        with pathlib.Path(summary).open('a', encoding='utf-8') as out:
            out.write(f'### Jalv {version}\n\n{result}.\n\n')
            out.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
