# SPDX-License-Identifier: GPL-2.0-or-later
"""Drive a live child, stopping the PCM clock between blocks."""

import array
import contextlib
import errno
import faulthandler
import http.client
import json
import math
import os
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import wave
from pathlib import Path
from urllib.parse import urlsplit

ENGINE = Path(sys.argv.pop(1)).resolve()
SCRIPT = Path(__file__).resolve().parents[2] / 'scripts' / 'stream_player.py'
sys.path.insert(0, str(SCRIPT.parent))
import stream_player  # noqa: E402

POSIX = os.name == 'posix'
PIPES = {'stdin': subprocess.PIPE, 'stdout': subprocess.PIPE, 'stderr': subprocess.PIPE}
# What a filter of the test plays 0.5 at, turned down by 6 dB or matched to one
# half as loud.
DECIBELS = 20 * math.log10(2)
BLOCK = struct.Struct('<256f')
RATE = 48000
FINAL = {'load': 0, 'gain_db': 0, 'gain_mode': 'manual', 'mix': 1, 'bypass': False}


def music(frames, start=0):
    """Deterministic test signal: two detuned tones and a decaying click every 0.1 s."""
    out = array.array('f')
    for n in range(start, start + frames):
        t = n / RATE
        click = 0.3 * math.exp(-(n % 4800) / 40) if n % 4800 < 400 else 0
        out.append(0.25 * math.sin(2 * math.pi * 220 * t) + 0.15 * math.sin(2 * math.pi * 331.5 * t) + click)
    return out


def halved(signal):
    return array.array('f', (x * 0.5 for x in signal))


class Stream(unittest.TestCase):
    def setUp(self):
        # A hang prints every thread's stack before CTest's limit, so the
        # failure names the test and the wait that never ended. Each test has
        # the time to itself: a busy Mac takes 45 s for all of them.
        faulthandler.dump_traceback_later(45, exit=True)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.files = []
        for name, tap in [('half', 16384), ('negative', -8192)]:
            path = Path(folder.name) / f'{name}.wav'
            with wave.open(str(path), 'wb') as f:
                f.setparams((1, 2, 48000, 1, 'NONE', ''))
                f.writeframes(struct.pack('<h', tap))
            self.files.append(path)
        self.files.append(Path(folder.name) / 'missing.wav')
        self.args = ['48000', '1', '1', *self.files]

    def start(self, *, web=False):
        if web:
            self.player = subprocess.Popen([sys.executable, SCRIPT, '--engine', ENGINE, *self.args], **PIPES)
        else:
            self.sock, child = socket.socketpair()
            self.sock.settimeout(5)
            self.addCleanup(self.sock.close)
            self.reader = self.sock.makefile('rb')
            self.addCleanup(self.reader.close)
            with child:
                cmd = [ENGINE, '--control-fd', str(child.fileno()), *self.args]
                self.player = stream_player.start(cmd, child, **PIPES)
        self.addCleanup(self.finish)

    def finish(self):
        if self.player is None:
            return
        if self.player.stdin and self.player.stdin.closed:
            # A test that ended the input closed it already, and some Python
            # releases (3.13.5, in the overnight GCC container) fail
            # communicate() on a closed stdin.
            self.player.stdin = None
        out, err = self.player.communicate(timeout=10)
        self.assertEqual(self.player.returncode, 0, err)
        self.assertEqual(out, b'')

    def block(self):
        self.player.stdin.write(BLOCK.pack(*([0.5] * 256)))
        self.player.stdin.flush()
        return BLOCK.unpack(self.player.stdout.read(BLOCK.size))

    def ask(self, **fields):
        self.sock.sendall(json.dumps(fields).encode() + b'\n')
        return json.loads(self.reader.readline())

    def drain(self):
        """Read stdout on a thread, so writes never wait on a full pipe."""
        chunks = []
        thread = threading.Thread(target=lambda: chunks.append(self.player.stdout.read()), daemon=True)
        thread.start()

        def result():
            thread.join(30)
            self.assertFalse(thread.is_alive(), 'the player did not close its output')
            out = array.array('f')
            out.frombytes(chunks[0])
            return out

        return result

    def write(self, samples):
        self.player.stdin.write(samples.tobytes())
        self.player.stdin.flush()

    def test_group(self):
        self.start()
        self.assertEqual(self.block(), (0.25,) * 256)
        self.assertEqual(
            self.ask(load=1, gain_db=-6, mix=0.5, bypass=False, gain_mode='manual'), {'ok': True, 'queued': 1}
        )
        before = self.ask(status=True)
        self.assertTrue(before['pending'])
        self.assertEqual((before['filter'], before['frames'], before['gain_db'], before['peaks']), (0, 256, 0, [0.25]))
        self.assertFalse(self.ask(bypass=True)['ok'])
        out = self.block()
        self.assertNotEqual(out[0], 0.25)
        self.assertAlmostEqual(out[-1], 0.25 - 0.0625 * 10 ** (-6 / 20), places=6)
        after = self.ask(status=True)
        self.assertEqual(
            (after['revision'], after['filter'], after['frames'], after['mix'], after['gain_db']), (1, 1, 512, 0.5, -6)
        )
        self.assertFalse(after['pending'])
        self.assertTrue(self.ask(bypass=True)['ok'])
        self.assertEqual(self.block()[-1], 0.5)
        for mode in ['clip-safe', 'estimated']:
            self.assertTrue(self.ask(gain_mode=mode, mix=1, bypass=False)['ok'])
            out = self.block()
            if mode == 'clip-safe':
                self.assertAlmostEqual(out[-1], -0.5, places=6)
            self.assertEqual(self.ask(status=True)['gain_mode'], mode)

    def test_clip_safe_cancellation(self):
        cfg = self.files[0].with_suffix('.cfg')
        paths = ''.join(f'half.wav\n0\n0\n{g}\n' for g in ('0', '0.00000006', '-0'))
        cfg.write_text('48000 1 1 0\n0\n0\n' + paths, encoding='ascii')
        self.args = ['48000', '1', '1', cfg]
        self.start()
        self.assertTrue(self.ask(gain_mode='clip-safe')['ok'])
        self.assertAlmostEqual(self.last(2), 0.5, places=6)

    def test_refusal_is_atomic(self):
        self.start()
        self.assertFalse(self.ask(load=2, mix=0, bypass=True)['ok'])
        self.assertFalse(self.ask(load=1, gain_db=-8, mix=1.1)['ok'])
        self.assertFalse(self.ask(load=3)['ok'])
        self.assertEqual(self.block(), (0.25,) * 256)
        self.assertEqual(self.ask(status=True)['revision'], 0)

    def test_framing(self):
        self.start()
        self.sock.sendall(b'{"gain_')
        self.sock.sendall(b'db":-1,"gain_db":-2}\n{"mix":.1}\n' + b' ' * 33000 + b'{}\n{"status":true}\r\n')
        for _ in range(3):
            self.assertFalse(json.loads(self.reader.readline())['ok'])
        self.assertEqual(json.loads(self.reader.readline())['revision'], 0)
        self.player.stdin.write(struct.pack('<f', 0.5))
        self.player.stdin.close()
        self.assertEqual(self.player.stdout.read(), struct.pack('<f', 0.25))

    def test_stereo(self):
        self.args[1:3] = ['2', '2']
        self.start()
        frames = struct.Struct('<512f')
        self.player.stdin.write(frames.pack(*([0.125, -0.25] * 256)))
        self.player.stdin.flush()
        self.assertEqual(frames.unpack(self.player.stdout.read(frames.size)), (0.0625, -0.125) * 256)
        self.assertEqual(self.ask(status=True)['peaks'], [0.0625, 0.125])

    def test_outputs(self):
        # EDGE-20: a group sets every output at one block, before and after
        # which each plays as its settings say; status gives them back.
        self.args[1:3] = ['2', '2']
        self.start()
        frames = struct.Struct('<512f')

        def last(blocks=1):
            for _ in range(blocks):
                self.player.stdin.write(frames.pack(*([0.5, 0.5] * 256)))
                self.player.stdin.flush()
                out = frames.unpack(self.player.stdout.read(frames.size))
            return [round(x, 5) for x in out[-2:]]

        neutral = {'trim_db': 0, 'delay_ms': 0, 'inverted': False, 'muted': False}
        self.assertEqual(last(), [0.25, 0.25])
        status = self.ask(status=True)
        self.assertEqual(
            (status['outputs'], status['soloed'], status['never_unfiltered']), ([neutral, neutral], [], False)
        )
        first = {'trim_db': -6.5, 'delay_ms': 1.5, 'inverted': True}
        self.assertTrue(self.ask(outputs=[first, {'muted': True}])['ok'])
        self.assertEqual(self.ask(status=True)['outputs'], [neutral, neutral])
        # The gain ramps within the block; the first delay fades in once the
        # line holds enough.
        trimmed = -round(0.25 * 10 ** (-6.5 / 20), 5)
        self.assertEqual(last(3), [trimmed, 0])
        self.assertEqual(self.ask(status=True)['outputs'], [{**neutral, **first}, {**neutral, 'muted': True}])
        # An output or a field left out is neutral; a group without
        # "outputs" leaves them alone.
        self.assertTrue(self.ask(outputs=[{}, {'trim_db': -6.5}])['ok'])
        self.assertEqual(last(3), [0.25, -trimmed])
        self.assertTrue(self.ask(gain_db=0)['ok'])
        self.assertEqual(last(), [0.25, -trimmed])
        self.assertTrue(self.ask(outputs=[], soloed=[1, 1])['ok'])
        self.assertEqual(last(), [0, 0.25])
        self.assertEqual(self.ask(status=True)['soloed'], [1])
        self.assertTrue(self.ask(soloed=[], bypass=True)['ok'])
        self.assertEqual(last(), [0.5, 0.5])
        self.assertTrue(self.ask(never_unfiltered=True)['ok'])
        self.assertEqual(last(), [0, 0])
        self.assertTrue(self.ask(status=True)['never_unfiltered'])

    def test_solo(self):
        # On a fresh player, so that nothing but solo was ever set; and in an
        # order of the client's own.
        self.args[1:3] = ['3', '3']
        self.start()
        frames = struct.Struct('<768f')

        def last():
            self.player.stdin.write(frames.pack(*([0.5] * 768)))
            self.player.stdin.flush()
            return list(frames.unpack(self.player.stdout.read(frames.size))[-3:])

        self.assertTrue(self.ask(soloed=[2, 0])['ok'])
        self.assertEqual(last(), [0.25, 0, 0.25])
        self.assertEqual(self.ask(status=True)['soloed'], [0, 2])
        self.assertTrue(self.ask(soloed=[])['ok'])
        self.assertEqual(last(), [0.25] * 3)

    def test_most_outputs(self):
        # One group holds every setting of the widest stream.
        self.args[1:3] = ['256', '256']
        self.start()
        every = [{'trim_db': -12.25, 'delay_ms': 12.25, 'inverted': True, 'muted': True}] * 256
        self.assertTrue(self.ask(outputs=every, soloed=list(range(256)))['ok'])
        self.player.stdin.write(BLOCK.pack(*([0.5] * 256)) * 256)
        self.player.stdin.flush()
        self.player.stdout.read(BLOCK.size * 256)
        self.assertEqual(self.ask(status=True)['outputs'], every)

    def slots(self):
        """The filter each slot holds, what matching takes off it and what it plays at."""
        slots = self.ask(status=True)['slots']
        return {
            letter: held and (held['filter'], round(held['matched_db'], 3), round(held['plays_at_db'], 3))
            for letter, held in slots.items()
        }

    def last(self, blocks=1):
        for _ in range(blocks):
            out = self.block()
        return round(out[-1], 6)

    def test_compare(self):
        # EDGE-4: a second filter beside the first, and the switch.
        self.start()
        self.assertEqual(self.last(), 0.25)
        self.assertEqual(self.slots(), {'A': (0, 0, 0), 'B': None})
        self.assertTrue(self.ask(load=1, slot='B')['ok'])
        # The first plays on, turned down to match the second.
        self.assertEqual(self.last(), 0.125)
        self.assertEqual(self.slots(), {'A': (0, -6.021, -6.021), 'B': (1, 0, 0)})
        self.assertTrue(self.ask(play='B')['ok'])
        self.assertEqual(self.ask(status=True)['playing'], 'A')
        self.assertEqual(self.last(), -0.125)
        status = self.ask(status=True)
        self.assertEqual((status['playing'], status['filter'], status['waiting_frames']), ('B', 1, 0))
        # Settings are for both.
        self.assertTrue(self.ask(gain_db=-DECIBELS, match_levels=False)['ok'])
        self.assertEqual(self.last(), -0.0625)
        self.assertTrue(self.ask(play='A')['ok'])
        self.assertEqual(self.last(), 0.125)
        self.assertEqual(self.slots(), {'A': (0, 0, -6.021), 'B': (1, 0, -6.021)})
        # A load without a slot replaces the filter that plays, and one into
        # the other slot leaves it alone.
        self.assertTrue(self.ask(load=1)['ok'])
        self.assertEqual(self.last(), -0.0625)
        self.assertTrue(self.ask(load=0, slot='B')['ok'])
        self.assertEqual(self.last(), -0.0625)
        self.assertEqual(self.slots(), {'A': (1, 0, -6.021), 'B': (0, 0, -6.021)})

    def test_remove(self):
        # The filter that stays plays on as loud as it was compared at, which
        # Gain then says, whichever of the two played.
        self.start()
        self.block()
        self.assertTrue(self.ask(load=1, slot='B')['ok'])
        self.assertEqual(self.last(2), 0.125)
        self.assertTrue(self.ask(remove='B')['ok'])
        for x in [*self.block(), *self.block()]:
            self.assertAlmostEqual(x, 0.125, places=6)
        status = self.ask(status=True)
        self.assertAlmostEqual(status['gain_db'], -DECIBELS, places=6)
        self.assertEqual((status['gain_mode'], status['playing']), ('manual', 'A'))
        self.assertEqual(self.slots(), {'A': (0, 0, -6.021), 'B': None})
        # Beside it again, both under that Gain; then the one that plays goes.
        self.assertTrue(self.ask(load=1, slot='B')['ok'])
        self.assertEqual(self.last(), 0.0625)
        self.assertTrue(self.ask(remove='A')['ok'])
        out = [x for _ in range(4) for x in self.block()]
        self.assertLessEqual(max(map(abs, out)), 0.0625 + 1e-6)
        self.assertAlmostEqual(out[-1], -0.0625, places=6)
        self.assertEqual(self.slots(), {'A': None, 'B': (1, 0, -6.021)})
        self.assertEqual(self.ask(status=True)['playing'], 'B')
        # A loudness is still known for the next comparison, now in slot A.
        self.assertTrue(self.ask(load=0, slot='A', play='A')['ok'])
        self.assertAlmostEqual(self.last(2), 0.0625, places=6)

    def test_remove_keeps_a_level_of_its_own_gain_mode(self):
        # Clip-safe plays 0.5 at 1 through each, so the two differ only with an
        # echo in one: its bound is higher for the same first tap.
        self.write_filter('echo', [16384, 0, 8192])
        self.start()
        self.assertTrue(self.ask(gain_mode='clip-safe')['ok'])
        self.assertAlmostEqual(self.last(3), 0.5, places=5)
        self.assertTrue(self.ask(load=3, slot='B')['ok'])
        before = self.last(3)
        self.assertLess(before, 0.5)
        self.assertTrue(self.ask(remove='B')['ok'])
        for x in [*self.block(), *self.block()]:
            self.assertAlmostEqual(x, before, places=5)
        self.assertEqual(self.ask(status=True)['gain_mode'], 'manual')

    def test_a_group_straight_after_a_removal(self):
        # It is in force from its first block, whatever it asks for. The filter
        # that stays is the one matching had turned down, and Gain with it: the
        # Gain of before the removal is a change too.
        for gain in [-DECIBELS, 0, -4 * DECIBELS]:
            for removed, stays, kept in [('B', 0, 0.25), ('A', 0, 0.25), ('A', 1, -0.125)]:
                with self.subTest(gain=gain, removed=removed, kept=kept):
                    first = stays if removed == 'B' else stays ^ 1
                    self.start()
                    self.assertTrue(self.ask(load=first, gain_db=-DECIBELS)['ok'])
                    self.last(2)
                    self.assertTrue(self.ask(load=first ^ 1, slot='B')['ok'])
                    self.last(2)
                    self.assertTrue(self.ask(remove=removed)['ok'])
                    self.assertAlmostEqual(self.last(), math.copysign(0.0625, kept), places=6)
                    self.assertTrue(self.ask(gain_db=gain)['ok'])
                    self.assertAlmostEqual(self.last(), kept * 10 ** (gain / 20), places=5)
                    self.finish()
                    self.player = None

    def test_remove_without_matching_changes_nothing(self):
        self.start()
        self.assertTrue(self.ask(gain_mode='estimated', match_levels=False)['ok'])
        self.block()
        self.assertTrue(self.ask(load=1, slot='B')['ok'])
        before = self.last(2)
        self.assertGreater(before, 0)
        self.assertTrue(self.ask(remove='B')['ok'])
        for x in [*self.block(), *self.block()]:
            self.assertAlmostEqual(x, before, places=6)
        status = self.ask(status=True)
        self.assertEqual((status['gain_db'], status['gain_mode']), (0, 'estimated'))

    def test_remove_where_gain_cannot_go_so_low(self):
        # The filter keeps what matching took off, through a reload too, until
        # another file takes its place.
        self.write_filter('faint', [8])
        self.start()
        self.assertTrue(self.ask(gain_db=-60)['ok'])
        self.block()
        self.assertTrue(self.ask(load=3, slot='B')['ok'])
        self.last(2)
        self.assertTrue(self.ask(remove='B')['ok'])
        self.assertAlmostEqual(self.last(2) * 1e3, 0, places=2)
        status = self.ask(status=True)
        self.assertEqual((status['gain_db'], status['gain_mode']), (-60, 'manual'))
        self.assertAlmostEqual(status['slots']['A']['plays_at_db'], -60 - 66.227, places=3)
        faint = 0.5 * 8 / 32768
        self.assertTrue(self.ask(gain_db=0)['ok'])
        self.assertAlmostEqual(self.block()[-1] / faint, 1, places=4)
        self.assertTrue(self.ask(load=0)['ok'])
        self.assertAlmostEqual(self.block()[-1] / faint, 1, places=4)
        self.assertAlmostEqual(self.ask(status=True)['slots']['A']['plays_at_db'], -66.227, places=3)
        self.assertTrue(self.ask(load=1)['ok'])
        self.assertEqual(self.last(), -0.125)

    def test_removal_of_what_plays_while_the_other_waits(self):
        # It plays as it did until the other has heard its tail, which then
        # plays as loud as it was matched to.
        self.write_filter('long', [-16384] + [0] * 2000 + [1])
        self.start()
        self.assertEqual(self.last(), 0.25)
        self.assertTrue(self.ask(load=1)['ok'])
        self.assertEqual(self.last(), -0.125)
        self.assertTrue(self.ask(load=3, slot='B')['ok'])
        self.assertEqual(self.last(), -0.125)
        self.assertTrue(self.ask(remove='A')['ok'])
        for _ in range(4):
            self.assertEqual(self.last(), -0.125)
        self.assertAlmostEqual(self.last(8), -0.125, places=4)
        self.assertTrue(self.ask(gain_db=0)['ok'])
        self.assertAlmostEqual(self.last(), -0.25, places=4)
        # A louder Gain sent meanwhile is for the filter that stays alone.
        self.assertTrue(self.ask(load=1, slot='A', play='A')['ok'])
        self.assertEqual(self.last(2), -0.125)
        self.assertTrue(self.ask(load=3, slot='B')['ok'])
        self.assertEqual(self.last(), -0.125)
        self.assertTrue(self.ask(remove='A')['ok'])
        self.assertEqual(self.last(), -0.125)
        self.assertTrue(self.ask(gain_db=0)['ok'])
        for _ in range(4):
            self.assertEqual(self.last(), -0.125)
        self.assertAlmostEqual(self.last(8), -0.25, places=4)

    def write_filter(self, name, taps):
        path = self.files[0].with_name(f'{name}.wav')
        with wave.open(str(path), 'wb') as f:
            f.setparams((1, 2, RATE, len(taps), 'NONE', ''))
            f.writeframes(struct.pack(f'<{len(taps)}h', *taps))
        self.args.append(path)

    def test_a_switch_that_waits(self):
        # A filter is heard once it has heard its whole tail, with what its
        # group brought; the one before keeps its own level, and its mute.
        self.write_filter('long', [-16384] + [0] * 2000 + [1])
        self.start()
        self.assertEqual(self.last(), 0.25)
        self.assertTrue(self.ask(load=3, slot='B', play='B', gain_db=-DECIBELS, soloed=[], bypass=False)['ok'])
        for left in [2001 - 256 * k for k in range(1, 6)]:
            self.assertEqual(self.block(), (0.25,) * 256)
            status = self.ask(status=True)
            self.assertEqual((status['playing'], status['gain_db']), ('B', -DECIBELS))
            self.assertAlmostEqual(status['waiting_frames'], left, delta=1)
        self.assertAlmostEqual(self.last(5), -0.125, places=4)
        self.assertEqual(self.ask(status=True)['waiting_frames'], 0)
        # The newest request wins: back before the other was ever heard.
        self.assertTrue(self.ask(load=3, slot='A', play='A')['ok'])
        self.assertAlmostEqual(self.last(2), -0.125, places=4)
        self.assertGreater(self.ask(status=True)['waiting_frames'], 0)
        self.assertTrue(self.ask(play='B')['ok'])
        self.assertAlmostEqual(self.last(12), -0.125, places=4)
        self.assertEqual(self.ask(status=True)['playing'], 'B')

    def test_mutes_stay_until_a_switch_is_heard(self):
        self.write_filter('long', [-16384] + [0] * 2000 + [1])
        self.start()
        self.assertTrue(self.ask(outputs=[{'muted': True}])['ok'])
        self.assertEqual(self.last(2), 0)
        # Lifted for the filter that comes, not for the one that plays on.
        self.assertTrue(self.ask(load=3, slot='B', play='B', outputs=[])['ok'])
        out = [x for _ in range(12) for x in self.block()]
        self.assertLessEqual(max(out), 0)
        self.assertAlmostEqual(out[-1], -0.25, places=4)
        # A filter that is only compared with holds no setting back.
        self.assertTrue(self.ask(outputs=[{'muted': True}])['ok'])
        self.assertEqual(self.last(2), 0)
        self.assertTrue(self.ask(load=3, slot='A', outputs=[])['ok'])
        self.assertAlmostEqual(self.last(2), -0.25, places=4)

    def test_a_cancelled_switch(self):
        self.write_filter('long', [-16384] + [0] * 2000 + [1])
        self.start()
        self.assertTrue(self.ask(gain_db=-DECIBELS, outputs=[{'muted': True}])['ok'])
        self.assertEqual(self.last(2), 0)
        for cancel in [{'play': 'A'}, {'remove': 'B'}]:
            # What else came with the switch stays in force.
            self.assertTrue(self.ask(load=3, slot='B', play='B', gain_db=0, outputs=[])['ok'])
            self.assertEqual(self.last(2), 0)
            self.assertTrue(self.ask(**cancel)['ok'])
            self.assertAlmostEqual(self.last(2), 0.25, places=4)
            # Unless the old settings come first.
            self.assertTrue(self.ask(gain_db=-DECIBELS, outputs=[{'muted': True}])['ok'])
            self.assertEqual(self.last(2), 0)
            self.assertTrue(self.ask(load=3, slot='B', play='B', gain_db=0, outputs=[])['ok'])
            self.assertEqual(self.last(2), 0)
            self.assertTrue(self.ask(gain_db=-DECIBELS, outputs=[{'muted': True}])['ok'])
            self.assertEqual(self.last(), 0)
            self.assertTrue(self.ask(**cancel)['ok'])
            self.assertEqual([x for _ in range(10) for x in self.block()], [0] * 2560)
            status = self.ask(status=True)
            self.assertEqual(status['playing'], 'A')
            self.assertAlmostEqual(status['gain_db'], -DECIBELS, places=4)

    def test_mutes_of_a_filter_replaced_while_another_waits(self):
        # The filter still heard is the one replaced, not the one chosen: it
        # keeps its mute until both have made way.
        self.write_filter('long', [-16384] + [0] * 2000 + [1])
        self.start()
        self.assertTrue(self.ask(outputs=[{'muted': True}])['ok'])
        self.assertEqual(self.last(2), 0)
        self.assertTrue(self.ask(load=3, slot='B')['ok'])
        self.block()
        self.assertTrue(self.ask(play='B')['ok'])
        self.block()
        self.assertTrue(self.ask(load=1, slot='A', outputs=[], match_levels=False)['ok'])
        out = [x for _ in range(12) for x in self.block()]
        self.assertLessEqual(max(out), 0)
        self.assertAlmostEqual(out[-1], -0.25, places=4)

    def test_settings_with_a_filter_only_compared(self):
        # They act on what plays at once, not when the other is ready.
        self.write_filter('long', [-16384] + [0] * 2000 + [1])
        self.start()
        self.assertEqual(self.last(), 0.25)
        self.assertTrue(self.ask(load=3, slot='B', gain_db=-DECIBELS)['ok'])
        self.assertAlmostEqual(self.last(), 0.125, places=4)

    def test_refused_comparisons(self):
        self.start()
        self.block()

        def refused(**fields):
            self.assertFalse(self.ask(**fields)['ok'], fields)

        for slot in ['A', 'B']:
            refused(remove=slot)
        refused(play='B')
        refused(slot='B')
        refused(load=1, slot='C')
        refused(load=1, slot=1)
        refused(load=1, play='B')
        refused(load=2, slot='B')
        refused(load=1, match_levels=False)
        self.assertEqual((self.last(), self.ask(status=True)['revision']), (0.25, 0))
        self.assertTrue(self.ask(load=1, slot='B')['ok'])
        self.assertEqual(self.last(), 0.125)
        refused(play='B', gain_db=0)
        refused(play='B', outputs=[])
        refused(play='B', load=0, slot='A')
        refused(remove='A', gain_db=0)
        self.assertEqual((self.last(), self.ask(status=True)['revision']), (0.125, 1))
        # The one that plays may be named beside anything.
        self.assertTrue(self.ask(play='A', mix=1)['ok'])

    def test_comparing_never_clicks(self):
        # Many comparisons in a row over a steady signal: nothing louder than
        # the first filter was, and no step a 256-frame crossfade or a 64-frame
        # ramp would not make.
        self.start()
        out = [*self.block()]
        for k in range(120):
            new, old = 'BA' if k // 4 % 2 == 0 else 'AB'
            group = [{'load': k // 4 % 2 ^ 1, 'slot': new}, {'play': new}, {'remove': old}, {'gain_db': 0}][k % 4]
            reply = self.ask(**group)
            self.assertTrue(reply['ok'], (k, group, reply))
            out += self.block()
        self.assertLessEqual(max(map(abs, out)), 0.25 + 1e-6)
        self.assertLessEqual(max(abs(a - b) for a, b in zip(out, out[1:])), 0.25 / 64 + 1e-6)

    def test_faults(self):
        def faulty():
            self.player.stdin.write(BLOCK.pack(math.nan, *([0.5] * 255)))
            self.player.stdin.flush()
            return BLOCK.unpack(self.player.stdout.read(BLOCK.size))

        self.start()
        self.assertEqual(faulty(), (0, *([0.25] * 255)))
        # Neither filter is prepared again, whichever goes, and the settings
        # that follow a removal are in force at once.
        self.assertTrue(self.ask(load=1, slot='B')['ok'])
        self.assertEqual(self.last(), 0.125)
        self.assertTrue(self.ask(remove='B')['ok'])
        self.assertAlmostEqual(self.last(2), 0.125, places=6)
        self.assertTrue(self.ask(load=1, gain_db=0)['ok'])
        self.assertEqual(self.last(), -0.125)
        self.assertTrue(self.ask(load=0, slot='B')['ok'])
        self.block()
        self.assertTrue(self.ask(remove='A')['ok'])
        self.assertAlmostEqual(faulty()[-1], 0.125, places=6)
        self.assertTrue(self.ask(gain_db=0)['ok'])
        self.assertEqual(self.last(), 0.25)
        status = self.ask(status=True)
        self.assertEqual((status['input_faults'], status['output_faults'], status['playing']), (2, 0, 'B'))

    def test_a_mute_lifted_with_a_filter(self):
        # The filter before keeps its mute, and its delay's worth after it,
        # until it has gone: the new one is negative, so any positive sample
        # is the old one's.
        self.start()
        self.assertTrue(self.ask(outputs=[{'muted': True, 'delay_ms': 20}])['ok'])
        for _ in range(8):
            self.block()
        self.assertEqual(self.block(), (0,) * 256)
        self.assertTrue(self.ask(load=1, outputs=[])['ok'])
        out = [x for _ in range(8) for x in self.block()]
        self.assertLessEqual(max(out), 0)
        self.assertEqual((out[0], out[-1]), (0, -0.125))

    def test_refused_outputs(self):
        self.start()
        for request in [
            '{"outputs":[{"trim_db":0.1}]}',
            '{"outputs":[{"trim_db":-24.1}]}',
            '{"outputs":[{"delay_ms":50.1}]}',
            '{"outputs":[{"delay_ms":-1}]}',
            '{"outputs":[{"muted":1}]}',
            '{"outputs":[{"muted":true,"muted":true}]}',
            '{"outputs":[{"name":"Left"}]}',
            '{"outputs":[{"trim_db":[-1]}]}',
            '{"outputs":[{},{}]}',
            '{"outputs":[{},]}',
            '{"outputs":[,{}]}',
            '{"outputs":[{}}',
            '{"outputs":{}}',
            '{"outputs":[{"muted":true}}',
            '{"outputs":true}',
            '{"soloed":[1]}',
            '{"soloed":[-1]}',
            '{"soloed":[00]}',
            '{"soloed":[0,]}',
            '{"load":01}',
            '{"load":18446744073709551616}',
            '{"soloed":[0.0]}',
            '{"soloed":[0 0]}',
            '{"soloed":0}',
            '{"never_unfiltered":1}',
            '{"mix":[0.5]}',
            '{"load":[0]}',
            '{"mix":0,"outputs":[{"muted":true}],"soloed":[2]}',
            '{}',
        ]:
            self.sock.sendall(request.encode() + b'\n')
            self.assertFalse(json.loads(self.reader.readline())['ok'], request)
        self.assertEqual(self.block(), (0.25,) * 256)
        self.assertEqual(self.ask(status=True)['revision'], 0)
        self.sock.sendall(b' { "soloed" : [ 0 ] , "outputs" : [ { } ] } \n')
        self.assertTrue(json.loads(self.reader.readline())['ok'])

    @unittest.skipUnless(POSIX, 'sends Ctrl-C to one process')
    def test_stop_controller(self):
        cmd = [sys.executable, '-X', 'faulthandler', SCRIPT, '--engine', ENGINE, *self.args]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
            self.assertTrue(proc.stderr.readline().startswith(b'http://127.0.0.1:'))
            proc.send_signal(signal.SIGINT)
            try:
                code = proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                # Say where each thread was. The end of the input ends the
                # player, which shares the script's stderr.
                proc.send_signal(signal.SIGABRT)
                proc.stdin.close()
                self.fail('still running 10 s after Ctrl-C:\n' + proc.stderr.read().decode(errors='replace'))
            self.assertEqual(code, 130)
            self.assertNotIn(b'Traceback', proc.stderr.read())

    @unittest.skipUnless(POSIX, 'runs a script as the player')
    def test_stop_while_a_request_waits(self):
        # ROBUST-66: a player that never answers, and one that ignores the
        # request to end as well, which the script then kills after 5 s.
        for ignores in (False, True):
            with self.subTest(ignores=ignores), tempfile.TemporaryDirectory() as folder:
                engine, asked = Path(folder) / 'player', Path(folder) / 'asked'
                engine.write_text(
                    f'#!{sys.executable}\n'
                    'import pathlib, signal, socket, sys, time\n'
                    f'if {ignores}: signal.signal(signal.SIGTERM, signal.SIG_IGN)\n'
                    "control = socket.socket(fileno=int(sys.argv[sys.argv.index('--control-fd') + 1]))\n"
                    'control.recv(1)\n'
                    f'pathlib.Path({str(asked)!r}).touch()\n'
                    'time.sleep(60)\n',
                    encoding='utf-8',
                )
                engine.chmod(0o755)
                cmd = [sys.executable, SCRIPT, '--engine', engine, *self.args]
                with subprocess.Popen(cmd, **PIPES) as proc:
                    try:
                        url = urlsplit(proc.stderr.readline().decode().strip())
                        headers = {
                            'Origin': f'http://{url.netloc}',
                            'Content-Type': 'application/json',
                            'X-Control': url.fragment,
                        }
                        conn = http.client.HTTPConnection(url.hostname, url.port, timeout=20)
                        self.addCleanup(conn.close)
                        conn.request('POST', '/control', '{"status":true}', headers)
                        until = time.monotonic() + 10
                        while not asked.exists():
                            self.assertLess(time.monotonic(), until, 'the player was never asked')
                            time.sleep(0.01)
                        proc.send_signal(signal.SIGINT)
                        self.assertEqual(proc.wait(timeout=15), 130)
                    finally:
                        proc.kill()

    @unittest.skipUnless(POSIX, 'sends Ctrl-C to one thread')
    def test_ctrl_c_that_does_not_wake_the_wait(self):
        # TEST-12, TEST-30: a SIGINT that another thread takes, or that comes
        # just before the main thread's wait begins, is noted but wakes
        # nothing. The test above timed out for the first reason on macOS CI on
        # 26 December 2026, and most likely for the second on the 27th. Here a
        # thread sends it to itself once the main thread waits.
        code = (
            'import runpy, signal, sys, threading, time\n'
            'def interrupt():\n'
            '    signal.sigwait({signal.SIGUSR1})\n'
            '    time.sleep(0.5)\n'
            '    signal.pthread_kill(threading.get_ident(), signal.SIGINT)\n'
            'signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGUSR1})\n'
            'threading.Thread(target=interrupt, daemon=True).start()\n'
            'del sys.argv[0]\n'
            "runpy.run_path(sys.argv[0], run_name='__main__')\n"
        )
        cmd = [sys.executable, '-c', code, SCRIPT, '--engine', ENGINE, *self.args]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
            self.assertTrue(proc.stderr.readline().startswith(b'http://127.0.0.1:'))
            proc.send_signal(signal.SIGUSR1)
            self.assertEqual(proc.wait(timeout=10), 130)
            self.assertNotIn(b'Traceback', proc.stderr.read())

    def test_browser_bridge(self):
        self.start(web=True)
        url = urlsplit(self.player.stderr.readline().decode().strip())
        self.assertEqual(url.hostname, '127.0.0.1')
        conn = http.client.HTTPConnection(url.hostname, url.port, timeout=5)
        self.addCleanup(conn.close)
        conn.request('GET', '/')
        self.assertIn(b'Apply together', conn.getresponse().read())
        good = {'Origin': f'http://{url.netloc}', 'Content-Type': 'application/json', 'X-Control': url.fragment}
        # Each request lacks one thing: the token, the page's own origin, the
        # JSON type that forces a browser's preflight, or the loopback host
        # name (a rebound DNS name reaching 127.0.0.1).
        for change in [
            {'X-Control': None},
            {'X-Control': 'x' * len(url.fragment)},
            {'Origin': 'http://evil.example'},
            {'Content-Type': 'text/plain'},
            {'Host': f'evil.example:{url.port}'},
        ]:
            headers = {k: v for k, v in {**good, **change}.items() if v is not None}
            conn.request('POST', '/control', '{"mix":0}', headers)
            response = conn.getresponse()
            response.read()
            self.assertEqual(response.status, 403, change)
        conn.request('GET', '/', headers={'Host': f'evil.example:{url.port}'})
        response = conn.getresponse()
        response.read()
        self.assertEqual(response.status, 404)
        conn.request('POST', '/control', '{"mix":0,"mix":1}', good)
        self.assertFalse(json.loads(conn.getresponse().read())['ok'])
        conn.request('POST', '/control', '{"mix":0}', good)
        self.assertEqual(json.loads(conn.getresponse().read())['queued'], 1)
        self.assertEqual(self.block()[-1], 0.5)
        conn.request('POST', '/control', '{"status":true}', good)
        status = json.loads(conn.getresponse().read())
        self.assertEqual(status['mix'], 0)
        self.assertEqual(status['levels'], [0.5])
        self.assertIn('half.wav', status['files'][0])

    def pages(self, count):
        """Open the browser page `count` times; the answer takes one step in one of them."""
        node = shutil.which('node')
        if not node:
            self.skipTest('Needs Node.js to run the page')
        self.start(web=True)
        url = self.player.stderr.readline().decode().strip()
        browser = subprocess.Popen(
            [node, Path(__file__).with_name('stream_page.mjs'), *[url] * count],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        )

        def close():
            browser.stdin.close()
            self.assertEqual(browser.wait(10), 0)
            browser.stdout.close()

        self.addCleanup(close)

        def step(page, **what):
            browser.stdin.write(json.dumps({'page': page, **what}).encode() + b'\n')
            browser.stdin.flush()
            return json.loads(browser.stdout.readline())

        return step

    def test_two_pages(self):
        # Nothing one page does brings back what the other has changed since,
        # Gain and Never play unfiltered sound above all.
        step = self.pages(2)

        def settle():
            self.last(2)
            return [step(page, refresh=True) for page in [0, 1]]

        settle()
        step(0, set={'load': '1', 'into': 'beside'}, submit=True)
        settle()
        # What page 0 does before it has looked again: Apply among them.
        for own in [
            {'click': 'playB'},
            {'set': {'match': False}, 'change': 'match'},
            {'set': {'gain': '-3'}, 'submit': True},
            {'set': {'load': '0'}, 'submit': True},
            {'click': 'removeA'},
        ]:
            with self.subTest(own=own):
                step(1, set={'gain': '-24', 'never': True}, submit=True)
                self.last(2)
                step(0, **own)
                self.last(2)
                shown = step(0, refresh=True)
                self.assertEqual((shown['gain'], shown['never']), (-24, True))
                self.assertIn('Changed from another page', shown['message'])
                step(0, submit=True)
                self.assertLessEqual(abs(self.last(2)), 0.25 * 10 ** (-24 / 20) + 1e-6)
                # Its next change is made on what it shows, and works.
                settle()
                step(0, **own)
                self.last(2)
                shown = step(0, refresh=True)
                self.assertIn('Applied revision', shown['message'])
                step(0, set={'gain': '0', 'never': False}, submit=True)
                self.assertEqual({page['gain'] for page in settle()}, {0})

    def test_a_new_revision_cancels_an_unsent_load(self):
        step = self.pages(2)
        step(0, set={'load': '1'})
        step(1, set={'gain': '-6'}, submit=True)
        before = self.last(2)
        shown = step(0, refresh=True)
        self.assertEqual((shown['gain'], shown['load']), (-6, ''))
        step(0, submit=True)
        self.assertEqual(self.last(2), before)

    def test_a_page_keeps_what_is_typed(self):
        # Its own changes at once leave the rest of the form alone, but for the
        # Gain that a removal sets, once.
        step = self.pages(1)
        step(0, set={'load': '1', 'into': 'beside'}, submit=True)
        self.last(2)
        step(0, refresh=True)
        step(0, set={'gain': '-3'}, click='playB')
        self.last(2)
        self.assertEqual(step(0, refresh=True)['gain'], -3)
        shown = step(0, click='playA')
        # Apply waits for what the player says of the change.
        self.assertFalse(shown['ready'])
        self.last(2)
        step(0, refresh=True)
        # Nor does an answer from before the change let Apply go, with the Gain
        # of before the removal.
        shown = step(0, click='removeB', late=True)
        self.assertEqual((shown['ready'], shown['message']), (False, 'Queued revision 4'))
        self.last(2)
        shown = step(0, refresh=True)
        self.assertAlmostEqual(shown['gain'], -DECIBELS, places=4)
        self.assertTrue(shown['ready'])
        step(0, set={'gain': '-20'})
        self.assertEqual(step(0, refresh=True)['gain'], -20)
        step(0, submit=True)
        self.assertAlmostEqual(self.last(2), 0.025, places=6)
        # The same when another change of its own follows before it looks: the
        # matched Gain is taken from the status that has both.
        step(0, refresh=True)
        step(0, set={'gain': '0', 'load': '1', 'into': 'beside'}, submit=True)
        self.last(2)
        step(0, refresh=True)
        step(0, click='removeB')
        self.last(2)
        step(0, set={'match': False}, change='match')
        self.last(2)
        shown = step(0, refresh=True)
        self.assertAlmostEqual(shown['gain'], -DECIBELS, places=4)
        step(0, submit=True)
        self.assertAlmostEqual(self.last(2), 0.125, places=6)

    def test_a_revision_already_changed(self):
        self.start()
        self.block()
        self.assertTrue(self.ask(gain_db=-DECIBELS, revision=0)['ok'])
        self.assertEqual(self.last(), 0.125)
        for revision in [0, 2, -1, 0.5, '1', None]:
            self.assertFalse(self.ask(gain_db=0, revision=revision)['ok'], revision)
            self.assertFalse(self.ask(load=1, slot='B', revision=revision)['ok'], revision)
        # These round to 1 in double precision. Neither is the revision sent.
        # Nothing has changed since, so the reply must not say that it has.
        for token in (b'1.00000000000000001', b'0.99999999999999999', b'1.0', b'01', b'-1', b'"1"'):
            self.sock.sendall(b'{"revision":' + token + b',"gain_db":0}\n')
            reply = json.loads(self.reader.readline())
            self.assertEqual(
                reply, {'ok': False, 'error': 'Send the revision as the exact whole number from a reply'}, token
            )
        self.assertEqual(self.ask(gain_db=0, revision=0)['error'], 'Settings changed since that revision')
        self.assertFalse(self.ask(revision=1)['ok'])
        self.assertEqual(self.last(), 0.125)
        # It does not count as another field of a group that goes alone.
        self.assertTrue(self.ask(load=1, slot='B', revision=1)['ok'])
        self.block()
        self.assertTrue(self.ask(play='B', revision=2)['ok'])
        self.block()
        self.assertTrue(self.ask(remove='A', revision=3)['ok'])
        self.block()
        self.assertEqual((self.ask(status=True)['revision'], self.last()), (4, -0.0625))

    def test_partial_frame(self):
        # The complete frames before a partial one at the end still play,
        # then the player says what it dropped and fails.
        self.start()
        self.player.stdin.write(struct.pack('<2f', 0.5, -0.5) + b'\0\0')
        self.player.stdin.close()
        self.assertEqual(self.player.stdout.read(), struct.pack('<2f', 0.25, -0.25))
        self.assertEqual(self.player.wait(timeout=10), 1)
        self.assertIn(b'its last 2 bytes were not played', self.player.stderr.read())
        self.player.stdout.close()
        self.player.stderr.close()
        self.player = None

    def test_quick_exits(self):
        # ROBUST-26: the player ends as soon as its input does, however soon
        # that is after its control thread starts. The pump used to shut the
        # socket down while the control thread entered recv(), which macOS
        # can miss: 25 of 3,600 such exits hung on a GitHub macOS runner
        # loaded with two busy processes per CPU, none on an idle one, and
        # Linux never misses it. So this guards the exit everywhere but
        # catches that regression only sometimes, on a loaded Mac.
        for i in range(100):
            sock, child = socket.socketpair()
            with child:
                cmd = [ENGINE, '--control-fd', str(child.fileno()), *self.args]
                player = stream_player.start(cmd, child, **PIPES)
            partial = i % 2
            try:
                out, err = player.communicate(struct.pack('<f', 0.5) + b'\0' * partial, timeout=10)
            except subprocess.TimeoutExpired:
                player.kill()
                player.communicate()
                self.fail(f'exit {i} hung after its input ended')
            finally:
                sock.close()
            self.assertEqual((player.returncode, out), (partial, struct.pack('<f', 0.25)), err)

    def test_exit_while_replies_wait(self):
        # A controller that sends requests and never reads the replies fills
        # both directions of the channel, so the control thread waits to
        # send. The end of the input still ends the player. This guards the
        # wait in reply(); before ROBUST-26 a shutdown() ended a blocked
        # send() instead.
        self.start()
        self.sock.settimeout(0)
        requests, sent = b'{"status":true}\n' * 64, 0
        while select.select([], [self.sock], [], 0.5)[1]:
            with contextlib.suppress(BlockingIOError):
                sent += self.sock.send(requests)
        self.assertGreater(sent, len(requests))
        self.player.stdin.close()

    @unittest.skipUnless(POSIX, 'needs a named pipe in the file system')
    def test_exit_during_a_slow_load(self):
        # A load that waits on file I/O (here a named pipe with a writer that
        # sends nothing) holds the control thread. When the input ends, the
        # controller still sees the channel close at once; the player exits
        # once the load returns.
        fifo = self.files[0].with_name('slow.wav')
        os.mkfifo(fifo)
        self.args.append(fifo)
        self.start()
        self.sock.sendall(b'{"load":3}\n')
        for _ in range(500):
            try:
                writer = os.open(fifo, os.O_WRONLY | os.O_NONBLOCK)
                break
            except OSError as error:
                self.assertEqual(error.errno, errno.ENXIO)
                time.sleep(0.01)
        else:
            self.fail('the player never opened the named pipe')
        try:
            self.player.stdin.close()
            self.assertEqual(self.reader.read(), b'')
        finally:
            os.close(writer)
            # The loader may open the file again: let each open see a writer
            # come and go until the player has ended.
            deadline = time.monotonic() + 10
            while self.player.poll() is None and time.monotonic() < deadline:
                with contextlib.suppress(OSError):
                    os.close(os.open(fifo, os.O_WRONLY | os.O_NONBLOCK))
                time.sleep(0.01)

    def test_extended_stream_with_changes(self):
        # Ten seconds of audio pass while 160 groups are queued, refused while
        # one waits and applied at block boundaries. Every frame comes back,
        # the counters only move forward, and once the last group has applied
        # and its ramps have ended the output is exactly the first filter's.
        self.start()
        result = self.drain()
        chunk, sent, applied, frames, revision = 2048, array.array('f'), 0, 0, 0
        groups = [
            {'load': 1, 'gain_db': -3.5},
            {'mix': 0.25, 'gain_mode': 'estimated'},
            {'load': 0, 'bypass': True},
            {'bypass': False, 'gain_mode': 'clip-safe', 'mix': 1},
            {'gain_db': 6, 'gain_mode': 'manual'},
        ]
        for k in range(10 * RATE // chunk):
            samples = music(chunk, len(sent))
            sent.extend(samples)
            self.write(samples)
            reply = self.ask(**groups[k % len(groups)])
            self.assertTrue(reply['ok'] or reply['error'] == 'Update pending', reply)
            applied += reply['ok']
            status = self.ask(status=True)
            self.assertGreaterEqual(status['frames'], frames)
            self.assertGreaterEqual(status['revision'], revision)
            self.assertTrue(all(math.isfinite(x) for x in status['peaks'] + status['levels']), status)
            frames, revision = status['frames'], status['revision']
        self.assertGreater(applied, 100)
        while not self.ask(**FINAL)['ok']:
            samples = music(256, len(sent))
            sent.extend(samples)
            self.write(samples)
        while (status := self.ask(status=True))['pending']:
            samples = music(256, len(sent))
            sent.extend(samples)
            self.write(samples)
        self.assertEqual(status['revision'], applied + 1)
        tail = music(RATE, len(sent))
        sent.extend(tail)
        self.write(tail)
        self.player.stdin.close()
        out = result()
        self.assertEqual(len(out), len(sent))
        self.assertTrue(all(math.isfinite(x) and abs(x) < 2 for x in out))
        self.assertEqual(out[-RATE // 2 :], halved(sent[-RATE // 2 :]))

    def test_controller_disconnect(self):
        # The controller queues a group and goes away, with half a request
        # left unsent. Audio keeps flowing, the group applies at the next
        # block, the partial line is never applied and EOF ends the run.
        self.start()
        self.assertEqual(self.block(), (0.25,) * 256)
        self.assertTrue(self.ask(load=1, gain_db=-6)['ok'])
        self.sock.sendall(b'{"bypass":tr')
        self.reader.close()
        self.sock.close()
        result = self.drain()
        signal_in = music(5 * RATE)
        for i in range(0, len(signal_in), 4096):
            self.write(signal_in[i : i + 4096])
        self.player.stdin.close()
        out = result()
        self.assertEqual(len(out), len(signal_in))
        expected = array.array('f', (x * -0.25 * 10 ** (-6 / 20) for x in signal_in[RATE:]))
        for got, want in zip(out[RATE:], expected):
            self.assertAlmostEqual(got, want, places=6)

    def test_launcher_and_browser_disconnect(self):
        # A browser that drops a request half sent changes nothing and the
        # page keeps working; a launcher killed outright leaves the player
        # streaming with the last applied settings until EOF.
        self.start(web=True)
        url = urlsplit(self.player.stderr.readline().decode().strip())
        headers = {'Origin': f'http://{url.netloc}', 'Content-Type': 'application/json', 'X-Control': url.fragment}
        broken = socket.create_connection((url.hostname, url.port), timeout=5)
        broken.sendall(
            b'POST /control HTTP/1.1\r\nHost: '
            + url.netloc.encode()
            + b'\r\nOrigin: http://'
            + url.netloc.encode()
            + b'\r\nContent-Type: application/json\r\nX-Control: '
            + url.fragment.encode()
            + b'\r\nContent-Length: 40\r\n\r\n{"bypass":true}'
        )
        # A whole, valid group, but shorter than announced: the browser went
        # away, so none of it may apply.
        broken.shutdown(socket.SHUT_WR)
        self.assertIn(b' 400 ', broken.recv(4096))
        broken.close()
        conn = http.client.HTTPConnection(url.hostname, url.port, timeout=5)
        self.addCleanup(conn.close)
        conn.request('POST', '/control', '{"status":true}', headers)
        self.assertEqual(json.loads(conn.getresponse().read())['revision'], 0)
        conn.request('POST', '/control', '{"load":1}', headers)
        self.assertEqual(json.loads(conn.getresponse().read())['queued'], 1)
        self.assertEqual(self.block()[-1], -0.125)
        conn.request('POST', '/control', '{"status":true}', headers)
        status = json.loads(conn.getresponse().read())
        self.assertEqual((status['revision'], status['filter'], status['mix']), (1, 1, 1))
        conn.close()
        self.player.kill()
        self.player.wait(timeout=10)
        for _ in range(400):
            self.assertEqual(self.block(), (-0.125,) * 256)
        # The player is the last holder of the output pipe: EOF there means
        # it has ended after its input did.
        self.player.stdin.close()
        self.assertEqual(self.player.stdout.read(), b'')
        self.player.stdout.close()
        self.player.stderr.close()
        self.player = None


if __name__ == '__main__':
    unittest.main()
