# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch: repeat test_partial_frame's exchange; on a hang, dump the child's threads."""

import os
import select
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import wave
from pathlib import Path

engine, rounds, workers = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
folder = Path(tempfile.mkdtemp())
wav = folder / 'half.wav'
with wave.open(str(wav), 'wb') as f:
    f.setparams((1, 2, 48000, 1, 'NONE', ''))
    f.writeframes(struct.pack('<h', 16384))
lock = threading.Lock()
hangs, done, bad = [], [0], []


def dump(pid):
    for cmd in (
        ['sudo', 'sample', str(pid), '1', '-mayDie', '-file', f'/tmp/sample-{pid}.txt'],
        ['sudo', 'lldb', '-p', str(pid), '--batch', '-o', 'thread backtrace all', '-o', 'detach'],
    ):
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
            out = r.stdout + r.stderr
            if cmd[1] == 'sample' and os.path.exists(f'/tmp/sample-{pid}.txt'):
                out = Path(f'/tmp/sample-{pid}.txt').read_text()
            print(f'===== {cmd[1]} {pid} =====\n{out}', flush=True)
        except Exception as e:
            print(f'{cmd[1]} failed: {e}', flush=True)


def one():
    sock, child = socket.socketpair()
    p = subprocess.Popen(
        [engine, '--control-fd', str(child.fileno()), '48000', '1', '1', str(wav)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        pass_fds=(child.fileno(),),
    )
    child.close()
    p.stdin.write(struct.pack('<2f', 0.5, -0.5) + b'\0\0')
    p.stdin.close()
    out, start = b'', time.monotonic()
    fd = p.stdout.fileno()
    while True:
        left = 10 - (time.monotonic() - start)
        if left <= 0:
            with lock:
                hangs.append(p.pid)
                print(f'HANG pid {p.pid} after output {out!r}', flush=True)
                dump(p.pid)
            p.kill()
            break
        r, _, _ = select.select([fd], [], [], left)
        if r:
            chunk = os.read(fd, 4096)
            if not chunk:
                break
            out += chunk
    code = p.wait()
    err = p.stderr.read()
    p.stdout.close()
    p.stderr.close()
    sock.close()
    if p.pid not in hangs and (code != 1 or out != struct.pack('<2f', 0.25, -0.25) or b'last 2 bytes' not in err):
        with lock:
            bad.append((code, out, err))


def work():
    for _ in range(rounds):
        one()
        with lock:
            done[0] += 1


threads = [threading.Thread(target=work) for _ in range(workers)]
t0 = time.monotonic()
for t in threads:
    t.start()
for t in threads:
    t.join()
print(f'{done[0]} runs in {time.monotonic() - t0:.0f} s: {len(hangs)} hangs, {len(bad)} wrong results {bad[:3]}')
sys.exit(1 if hangs or bad else 0)
