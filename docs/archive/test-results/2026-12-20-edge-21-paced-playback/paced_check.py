# SPDX-License-Identifier: GPL-2.0-or-later
"""EDGE-21 paced playback check, as run on 20 December 2026 (see README.md).

Usage: python3 paced_check.py MUSIC OUTPUT_FOLDER [CHROMIUM]

Decodes MUSIC to 44.1 kHz stereo float PCM in real time (ffmpeg -re),
plays it through scripts/stream_player.py and build/convolver-stream with
four Try an Example filters, and changes settings through the browser page
at fixed times. Needs FFmpeg, Python Playwright and a Chromium.
"""

import array
import json
import math
import subprocess
import sys
import threading
import time
from pathlib import Path

from playwright.sync_api import sync_playwright

REPO = Path(__file__).resolve().parents[4]
RATE = 44100
NAMES = ['identity.txt', 'concert-hall.txt', 'telephone.txt', 'echo.txt']
# Seconds from the start, a label, and what to change on the page.
EVENTS = [
    (8, 'concert hall', lambda pg: pg.select_option('#load', '1')),
    (16, 'manual -6 dB', lambda pg: pg.fill('#gain', '-6')),
    (22, 'mix 50%', lambda pg: pg.fill('#mix', '50')),
    (
        27,
        'telephone, 0 dB, mix 100%',
        lambda pg: (pg.select_option('#load', '2'), pg.fill('#gain', '0'), pg.fill('#mix', '100')),
    ),
    (32, 'bypass', lambda pg: pg.check('#bypass')),
    (35, 'echo, no bypass', lambda pg: (pg.select_option('#load', '3'), pg.uncheck('#bypass'))),
    (40, 'identity', lambda pg: pg.select_option('#load', '0')),
]


def decode(music, paced):
    return ['ffmpeg', '-v', 'error', *(['-re'] if paced else []), '-i', music, '-f', 'f32le', '-ac', '2', '-ar', str(RATE)]


def max_jump(samples, start, end):
    """The largest step between neighbouring samples of one channel."""
    jump, where = 0.0, 0
    for c in (0, 1):
        for n in range(max(start, 1), end):
            step = abs(samples[2 * n + c] - samples[2 * n - 2 + c])
            if step > jump:
                jump, where = step, n
    return round(jump, 4), round(where / RATE, 3)


def main():
    music, out_dir = Path(sys.argv[1]), Path(sys.argv[2])
    chromium = sys.argv[3] if len(sys.argv) > 3 else None
    out_dir.mkdir(parents=True, exist_ok=True)
    filters = [REPO / 'build' / 'try-examples' / n for n in NAMES]
    reference = subprocess.run([*decode(music, False), 'pipe:1'], capture_output=True, check=True).stdout
    source = subprocess.Popen([*decode(music, True), 'pipe:1'], stdout=subprocess.PIPE)
    t0 = time.monotonic()
    player = subprocess.Popen(
        [
            sys.executable,
            REPO / 'scripts' / 'stream_player.py',
            '--engine',
            REPO / 'build' / 'convolver-stream',
            str(RATE),
            '2',
            '2',
            *filters,
        ],
        stdin=source.stdout,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    source.stdout.close()
    url = player.stderr.readline().decode().strip()
    arrivals, chunks, errors = [], [], []

    def sink():
        while block := player.stdout.read1(65536):
            arrivals.append(time.monotonic() - t0)
            chunks.append(block)

    reader = threading.Thread(target=sink)
    reader.start()
    threading.Thread(target=lambda: errors.append(player.stderr.read()), daemon=True).start()

    log = []
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=chromium)
        page = browser.new_page(viewport={'width': 700, 'height': 640}, device_scale_factor=2)
        page.goto(url)
        page.wait_for_function("document.getElementById('load').options.length > 1")
        for revision, (when, label, change) in enumerate(EVENTS, 1):
            while time.monotonic() - t0 < when:
                time.sleep(0.01)
            change(page)
            page.click('button')
            clicked = time.monotonic() - t0
            page.wait_for_function(
                f"document.getElementById('message').textContent === 'Applied revision {revision}'", timeout=5000
            )
            log.append(
                {
                    'label': label,
                    't_click': round(clicked, 3),
                    't_applied': round(time.monotonic() - t0, 3),
                    'state': page.inner_text('#state'),
                }
            )
            if label.startswith('echo'):
                page.screenshot(path=out_dir / 'page.png')
        browser.close()
    player.wait()
    reader.join()
    source.wait()
    wall = time.monotonic() - t0

    out = b''.join(chunks)
    (out_dir / 'out.f32').write_bytes(out)
    x, y = array.array('f'), array.array('f')
    x.frombytes(reference)
    y.frombytes(out)
    gaps = [b - a for a, b in zip(arrivals, arrivals[1:])]
    frames = len(x) // 2

    def differing(start_s, end_frame):
        return sum(x[i] != y[i] for i in range(2 * int(start_s * RATE), 2 * end_frame))

    for event in log:
        start, end = int((event['t_click'] - 0.1) * RATE), int((event['t_applied'] + 0.6) * RATE)
        event['max_jump_out'] = max_jump(y, start, end)
        event['max_jump_in'] = max_jump(x, start, end)
    summary = {
        'duration_s': round(frames / RATE, 3),
        'wall_s': round(wall, 3),
        'in_samples': len(x),
        'out_samples': len(y),
        'player_exit': player.returncode,
        'stderr': errors[0].decode() if errors else '',
        'output_reads': len(arrivals),
        'first_output_s': round(arrivals[0], 3),
        'longest_gap_s': round(max(gaps), 4),
        'gaps_over_50_ms': sum(g > 0.05 for g in gaps),
        'differing_samples_first_7_s': differing(0, 7 * RATE),
        'differing_samples_from_42_s': differing(42, frames),
        'nonfinite': sum(not math.isfinite(v) for v in y),
        'max_jump_whole_in': max_jump(x, 0, frames),
        'max_jump_whole_out': max_jump(y, 0, len(y) // 2),
        'events': log,
    }
    (out_dir / 'summary.json').write_text(json.dumps(summary, indent=1) + '\n')
    print(json.dumps({k: v for k, v in summary.items() if k != 'events'}, indent=1))


if __name__ == '__main__':
    main()
