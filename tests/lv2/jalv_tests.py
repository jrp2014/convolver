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
3. waits until the plug-in has taken the filter: Jalv's `controls` command
   shows the file the plug-in names on its notify port, which it does only
   once the filter plays; for a Latency above 0, the plug-in's log line that
   the new Latency plays;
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
  then crashes Jalv (1.8.0 and 1.10.0).
- Jalv's JACK latency callback sets the plug-in's latency on its inputs'
  capture range and its outputs' playback range, the reverse of what JACK
  expects (1.6.8 and 1.8.0; 1.10.0 has the same callback).

Upstream reports for them are drafted for jrp to file. Each one, fixed,
passes and says so, so that the documentation can be updated; anything else
fails.

Needs jackd and libjack (JACK 2) and Jalv with its JACK backend. CI runs it
twice: on Jalv's newest release, built from source, and on Ubuntu's package,
which is what Ubuntu users run. Only Python's standard library is used:
libjack is called through ctypes.
"""

import argparse
import array
import contextlib
import ctypes
import ctypes.util
import json
import os
import pathlib
import queue
import re
import shutil
import signal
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

EXAMPLES = REPOSITORY / 'examples' / 'first-use'
REGISTRY = json.loads((REPOSITORY / 'plugins' / 'identities.json').read_text(encoding='utf-8'))
BASE_URI = REGISTRY['lv2']['base_uri']
LAYOUTS = {layout['id']: layout for layout in REGISTRY['fixed_layouts']}
BLOCK = 1024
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
    for output in range(outputs):
        # Taps at positions and gains unique to each output; dyadic gains are exact in float32.
        ir = sparse_ir(64, [(output, 0.5), (9 + 5 * output, -0.25), (40 + output, 0.125)])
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


class Jack:
    """The few calls of libjack this test needs, through ctypes: no module to install."""

    NO_START_SERVER, SERVER_NAME = 0x01, 0x04  # jack_options_t
    PORT_IS_INPUT, PORT_IS_OUTPUT = 0x1, 0x2  # JackPortFlags
    CAPTURE, PLAYBACK = 0, 1  # jack_latency_callback_mode_t
    AUDIO = b'32 bit float mono audio'

    class Range(ctypes.Structure):
        _fields_ = (('min', ctypes.c_uint32), ('max', ctypes.c_uint32))

    PROCESS = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_uint32, ctypes.c_void_p)

    def __init__(self):
        name = ctypes.util.find_library('jack') or 'libjack.so.0'
        lib = ctypes.CDLL(name)
        pointer, text, number = ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int
        signatures = {
            'jack_client_open': (pointer, [text, number, ctypes.POINTER(number)]),
            'jack_client_close': (number, [pointer]),
            'jack_port_register': (pointer, [pointer, text, text, ctypes.c_ulong, ctypes.c_ulong]),
            'jack_port_by_name': (pointer, [pointer, text]),
            'jack_port_get_buffer': (pointer, [pointer, ctypes.c_uint32]),
            'jack_port_get_latency_range': (None, [pointer, number, ctypes.POINTER(Jack.Range)]),
            'jack_recompute_total_latencies': (number, [pointer]),
            'jack_set_process_callback': (number, [pointer, Jack.PROCESS, pointer]),
            'jack_set_freewheel': (number, [pointer, number]),
            'jack_activate': (number, [pointer]),
            'jack_deactivate': (number, [pointer]),
            'jack_connect': (number, [pointer, text, text]),
        }
        for function, (result, arguments) in signatures.items():
            getattr(lib, function).restype = result
            getattr(lib, function).argtypes = arguments
        self.lib = lib

    def open(self, name, server):
        """A client of the named server, or None while it is not there. jack_client_open is
        variadic: the server's name follows the status pointer."""
        status = ctypes.c_int()
        client = self.lib.jack_client_open(
            name.encode(),
            Jack.NO_START_SERVER | Jack.SERVER_NAME,
            ctypes.byref(status),
            ctypes.c_char_p(server.encode()),
        )
        return client or None

    def latency(self, client, port_name, mode):
        port = self.lib.jack_port_by_name(client, port_name.encode())
        assert port, f'JACK has no port {port_name}'
        found = Jack.Range()
        self.lib.jack_port_get_latency_range(port, mode, ctypes.byref(found))
        return (found.min, found.max)


class JackServer:
    """A private jackd on the dummy driver: no sound card, and no other user's server."""

    def __init__(self, name, environment, api):
        self.name = name
        self.api = api
        command = ['jackd', '--no-realtime', '--name', name, '-d', 'dummy', '-r', str(RATE), '-p', str(BLOCK)]
        command += ['-C', '0', '-P', '0']
        print('+', ' '.join(command), flush=True)
        self.log = tempfile.TemporaryFile(mode='w+')  # noqa: SIM115 - read when jackd fails, closed by stop()
        self.process = subprocess.Popen(command, env=environment, stdout=self.log, stderr=subprocess.STDOUT)
        deadline = time.monotonic() + WAIT
        while True:
            client = api.open('convolver-probe', name)
            if client:
                api.lib.jack_client_close(client)
                return
            if self.process.poll() is not None or time.monotonic() > deadline:
                self.stop()
                self.log.seek(0)
                raise AssertionError(f'jackd did not start:\n{self.log.read()}')
            time.sleep(0.2)

    def stop(self):
        if self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=WAIT)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
        self.log.close()


def play(server, jalv_name, inputs, outputs, sound, frames):
    """Plays sound (planar) into Jalv's inputs and records `frames` of its outputs.

    The player and the recorder are two JACK clients, so JACK runs the player,
    then Jalv, then the recorder in every cycle: the recording of cycle n is
    Jalv's answer to the player's block n, with no other offset."""
    api, lib = server.api, server.api.lib
    blocks = -(-frames // BLOCK)
    blocks_out = [
        [
            array.array('f', (channel + [0.0] * (blocks * BLOCK))[b * BLOCK : (b + 1) * BLOCK]).tobytes()
            for b in range(blocks)
        ]
        for channel in sound
    ]
    silence = bytes(4 * BLOCK)
    state = {'cycle': -1, 'armed': False}
    recorded = [array.array('f') for _ in range(outputs)]
    done = threading.Event()
    player = api.open('convolver-player', server.name)
    recorder = api.open('convolver-recorder', server.name)
    assert player and recorder, 'cannot open the JACK clients that play and record'
    sources = [
        lib.jack_port_register(player, f'out_{n + 1}'.encode(), Jack.AUDIO, Jack.PORT_IS_OUTPUT, 0)
        for n in range(inputs)
    ]
    sinks = [
        lib.jack_port_register(recorder, f'in_{n + 1}'.encode(), Jack.AUDIO, Jack.PORT_IS_INPUT, 0)
        for n in range(outputs)
    ]
    assert all(sources) and all(sinks), 'cannot register the JACK ports that play and record'

    def _play(count, _argument):
        if state['armed']:
            state['cycle'] += 1
        cycle = state['cycle']
        for port, channel in zip(sources, blocks_out):
            data = channel[cycle] if 0 <= cycle < blocks and count == BLOCK else silence[: 4 * count]
            ctypes.memmove(lib.jack_port_get_buffer(port, count), data, len(data))
        return 0

    def _record(count, _argument):
        cycle = state['cycle']
        if 0 <= cycle < blocks and not done.is_set():
            for port, channel in zip(sinks, recorded):
                channel.frombytes(ctypes.string_at(lib.jack_port_get_buffer(port, count), 4 * count))
            if cycle == blocks - 1:
                done.set()
        return 0

    # ctypes must keep the callbacks alive while JACK may call them.
    callbacks = (Jack.PROCESS(_play), Jack.PROCESS(_record))
    lib.jack_set_process_callback(player, callbacks[0], None)
    lib.jack_set_process_callback(recorder, callbacks[1], None)
    try:
        assert lib.jack_activate(player) == 0 and lib.jack_activate(recorder) == 0, 'cannot activate the clients'
        for n in range(inputs):
            assert (
                lib.jack_connect(player, f'convolver-player:out_{n + 1}'.encode(), f'{jalv_name}:in_{n + 1}'.encode())
                == 0
            )
        for n in range(outputs):
            assert (
                lib.jack_connect(
                    recorder, f'{jalv_name}:out_{n + 1}'.encode(), f'convolver-recorder:in_{n + 1}'.encode()
                )
                == 0
            )
        lib.jack_recompute_total_latencies(recorder)
        time.sleep(0.2)
        ranges = {}
        for kind, count in (('in', inputs), ('out', outputs)):
            for n in range(count):
                for mode, label in ((Jack.CAPTURE, 'capture'), (Jack.PLAYBACK, 'playback')):
                    ranges[(kind, n, label)] = api.latency(recorder, f'{jalv_name}:{kind}_{n + 1}', mode)
        # Freewheeling, JACK runs the next cycle as soon as every client has
        # finished the last one: no deadline to miss, and no cycle dropped.
        lib.jack_set_freewheel(player, 1)
        state['armed'] = True
        finished = done.wait(timeout=WAIT * 4)
        lib.jack_set_freewheel(player, 0)
    finally:
        for client in (player, recorder):
            lib.jack_deactivate(client)
            lib.jack_client_close(client)
    assert finished, f'recorded {len(recorded[0])} of {blocks * BLOCK} frames before timing out'
    return [channel.tolist()[:frames] for channel in recorded], ranges


def classify_latency(ranges, latency):
    """'correct', 'reversed' (the known callback bug), 'none' (Jalv never learnt it) or a description."""

    def every(kind, mode, value):
        return all(r == (value, value) for (k, _, m), r in ranges.items() if k == kind and m == mode)

    if every('out', 'capture', latency) and every('in', 'playback', latency):
        return 'correct'
    if latency and every('in', 'capture', latency) and every('out', 'playback', latency):
        return 'reversed'
    if latency and all(r == (0, 0) for r in ranges.values()):
        return 'none'
    return 'unexpected: ' + ', '.join(f'{k}_{n + 1} {m} {r}' for (k, n, m), r in sorted(ranges.items()))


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
        command.append(str(preset))
    else:
        command.append(BASE_URI + layout_id)

    transcript = []
    jalv = Jalv(command, environment, transcript)
    try:
        jalv.expect(r'^JACK name: ', 'its JACK name')
        if delivery == 'path':
            jalv.send(f'set filter "{filter_path}"')
        if known:
            # The known bug's signature: Jalv crashes (SIGSEGV) as it takes the path.
            try:
                jalv.query('controls', ['filter'])
            except AssertionError:
                if jalv.process.wait() == -signal.SIGSEGV:
                    seen.add(known[0])
                    print(f'Jalv {name}: Jalv crashed as it took the path (known: {KNOWN[known[0]]})', flush=True)
                    return 0.0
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
        recorded, ranges = play(server, client, inputs, outputs, played, frames)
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
    if monitors['latency'] == UNREAD and monitors['status'] == UNREAD:
        seen.add('outputs')
        outputs_state = 'shown as ? by Jalv (known)'
    else:
        assert float(monitors['latency']) == latency, f'{name}: Reported latency {monitors["latency"]}'
        assert float(monitors['status']) == 0, f'{name}: Status {monitors["status"]}, not Active (0)'
        outputs_state = f'Reported latency {monitors["latency"]}, Status {monitors["status"]} (Active)'
    # The latency JACK holds for Jalv's ports.
    reported = classify_latency(ranges, latency)
    if reported == 'reversed':
        seen.add('reversed')
    elif reported == 'none':
        # Jalv never learnt the Latency, so it cannot show where it reports it.
        assert 'outputs' in seen, f'{name}: Jalv reads control outputs but tells JACK no latency'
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
    version = jalv_version(args.jalv)
    print(f'Jalv version: {version}', flush=True)
    seen = set()
    worst = 0.0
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
        server = JackServer(server_name, environment, Jack())
        try:
            for case in CASES:
                worst = max(worst, check(case, args.preset_tool.resolve(), server, environment, directory, seen))
        finally:
            server.stop()
    print(f'Jalv {version}: {len(CASES)} cases, worst error against the oracle {worst:.3g}')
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
            out.write(
                f'### Jalv {version}\n\n{len(CASES)} cases passed (worst error against the oracle {worst:.3g}).\n\n'
            )
            out.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
