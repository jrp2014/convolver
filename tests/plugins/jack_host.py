# SPDX-License-Identifier: GPL-2.0-or-later
"""A private JACK server and a player and recorder for testing plug-in hosts that run as JACK clients.

The headless Jalv and Carla tests (HOST-23) start jackd on its dummy driver
(no sound card, no other user's server), play a known input into the
host's input ports and record its output ports in the same JACK cycles.
Only Python's standard library is used: libjack is called through ctypes,
so only jackd and libjack (JACK 2) need installing.
"""

import array
import ctypes
import ctypes.util
import subprocess
import tempfile
import threading
import time

RATE = 48000
BLOCK = 1024
WAIT = 30  # Seconds to wait for jackd or a recording.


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

    def __init__(self, name, environment, api=None):
        self.name = name
        self.api = api = api or Jack()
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
                self.end_process()
                self.log.seek(0)
                reason = self.log.read()
                self.log.close()
                raise AssertionError(f'jackd did not start:\n{reason}')
            time.sleep(0.2)

    def stop(self):
        self.end_process()
        self.log.close()

    def end_process(self):
        if self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=WAIT)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()


def play(server, sources, sinks, sound, frames):
    """Plays sound (planar, one channel for each port named in sources) into
    those JACK ports and records `frames` from the ports named in sinks.
    Returns the recording and, for every port named, its (capture, playback)
    latency ranges as JACK holds them while connected.

    The player and the recorder are two JACK clients, so JACK runs the
    player, then the host, then the recorder in every cycle: the recording of
    cycle n is the host's answer to the player's block n, with no other
    offset. Freewheeling, JACK runs the next cycle as soon as every client
    has finished the last one: no deadline to miss, and no cycle dropped."""
    api, lib = server.api, server.api.lib
    blocks = -(-frames // BLOCK)
    blocks_out = [
        [
            array.array('f', (channel + [0.0] * (blocks * BLOCK))[b * BLOCK : (b + 1) * BLOCK]).tobytes()
            for b in range(blocks)
        ]
        for channel in sound
    ]
    player = api.open('convolver-player', server.name)
    recorder = api.open('convolver-recorder', server.name)
    try:
        assert player and recorder, 'cannot open the JACK clients that play and record'
        outs = [
            lib.jack_port_register(player, f'out_{n + 1}'.encode(), Jack.AUDIO, Jack.PORT_IS_OUTPUT, 0)
            for n in range(len(sources))
        ]
        ins = [
            lib.jack_port_register(recorder, f'in_{n + 1}'.encode(), Jack.AUDIO, Jack.PORT_IS_INPUT, 0)
            for n in range(len(sinks))
        ]
        assert all(outs) and all(ins), 'cannot register the JACK ports that play and record'
        recorded, ranges, finished = _run(lib, api, player, recorder, sources, sinks, outs, ins, blocks_out, blocks)
    finally:
        for client in (player, recorder):
            if client:
                lib.jack_deactivate(client)
                lib.jack_client_close(client)
    assert finished, f'recorded {len(recorded[0])} of {blocks * BLOCK} frames before timing out'
    return [channel.tolist()[:frames] for channel in recorded], ranges


def _run(lib, api, player, recorder, sources, sinks, outs, ins, blocks_out, blocks):
    """Plays and records through registered ports; returns (recorded, ranges, finished)."""
    silence = bytes(4 * BLOCK)
    state = {'cycle': -1, 'armed': False}
    recorded = [array.array('f') for _ in sinks]
    done = threading.Event()

    def _play(count, _argument):
        if state['armed']:
            state['cycle'] += 1
        cycle = state['cycle']
        for port, channel in zip(outs, blocks_out):
            data = channel[cycle] if 0 <= cycle < blocks and count == BLOCK else silence[: 4 * count]
            ctypes.memmove(lib.jack_port_get_buffer(port, count), data, len(data))
        return 0

    def _record(count, _argument):
        cycle = state['cycle']
        if 0 <= cycle < blocks and not done.is_set():
            for port, channel in zip(ins, recorded):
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
        for n, target in enumerate(sources):
            source = f'convolver-player:out_{n + 1}'
            assert lib.jack_connect(player, source.encode(), target.encode()) == 0, f'cannot connect {target}'
        for n, source in enumerate(sinks):
            target = f'convolver-recorder:in_{n + 1}'
            assert lib.jack_connect(recorder, source.encode(), target.encode()) == 0, f'cannot connect {source}'
        lib.jack_recompute_total_latencies(recorder)
        time.sleep(0.2)
        ranges = {
            name: (api.latency(recorder, name, Jack.CAPTURE), api.latency(recorder, name, Jack.PLAYBACK))
            for name in [*sources, *sinks]
        }
        lib.jack_set_freewheel(player, 1)
        state['armed'] = True
        finished = done.wait(timeout=WAIT * 4)
        lib.jack_set_freewheel(player, 0)
    finally:
        # Before the callbacks go out of scope.
        for client in (player, recorder):
            lib.jack_deactivate(client)
    return recorded, ranges, finished
