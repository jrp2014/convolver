# SPDX-License-Identifier: GPL-2.0-or-later
"""Drive a live child, stopping the PCM clock between blocks."""

import http.client
import json
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path
from urllib.parse import urlsplit

ENGINE = Path(sys.argv.pop(1)).resolve()
SCRIPT = Path(__file__).resolve().parents[2] / 'scripts' / 'stream_player.py'
BLOCK = struct.Struct('<256f')


class Stream(unittest.TestCase):
    def setUp(self):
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
            cmd = [sys.executable, SCRIPT, '--engine', ENGINE, *self.args]
            fds = ()
        else:
            self.sock, child = socket.socketpair()
            self.sock.settimeout(5)
            self.addCleanup(self.sock.close)
            self.reader = self.sock.makefile('rb')
            self.addCleanup(self.reader.close)
            fds = (child.fileno(),)
            cmd = [ENGINE, '--control-fd', str(child.fileno()), *self.args]
        self.player = subprocess.Popen(
            cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, pass_fds=fds
        )
        self.addCleanup(self.finish)
        if not web:
            child.close()

    def finish(self):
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
        self.sock.sendall(b'db":-1,"gain_db":-2}\n{"mix":.1}\n' + b' ' * 5000 + b'{}\n{"status":true}\r\n')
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

    def test_stop_controller(self):
        cmd = [sys.executable, SCRIPT, '--engine', ENGINE, *self.args]
        with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
            self.assertTrue(proc.stderr.readline().startswith(b'http://127.0.0.1:'))
            proc.send_signal(signal.SIGINT)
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
        headers = {'Origin': f'http://{url.netloc}', 'Content-Type': 'application/json'}
        conn.request('POST', '/control', '{"mix":0}', headers)
        response = conn.getresponse()
        response.read()
        self.assertEqual(response.status, 403)
        headers['X-Control'] = url.fragment
        conn.request('POST', '/control', '{"mix":0,"mix":1}', headers)
        self.assertFalse(json.loads(conn.getresponse().read())['ok'])
        conn.request('POST', '/control', '{"mix":0}', headers)
        self.assertEqual(json.loads(conn.getresponse().read())['queued'], 1)
        self.assertEqual(self.block()[-1], 0.5)
        conn.request('POST', '/control', '{"status":true}', headers)
        status = json.loads(conn.getresponse().read())
        self.assertEqual(status['mix'], 0)
        self.assertEqual(status['levels'], [0.5])
        self.assertIn('half.wav', status['files'][0])


if __name__ == '__main__':
    unittest.main()
