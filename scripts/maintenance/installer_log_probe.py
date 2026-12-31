# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch: which timing of a script's end loses its last line?"""

import subprocess
import sys
import tempfile
import time
from pathlib import Path

LOG = Path('/var/log/install.log')
PARTS = 50
HOLD = 'kill -STOP $reader\n'
GO = 'kill -CONT $reader\n'
SPIN = 'i=0; while [ $i -lt 40 ]; do i=$((i+1)); done\n'
LAST = 'say last\n'
KINDS = {
    'plain': LAST,
    'go-then-exit': HOLD + LAST + GO,
    'go-spin-exit': HOLD + LAST + GO + SPIN,
    'exit-then-go': HOLD + LAST + '( kill -CONT $reader ) >/dev/null 2>&1 &\n',
    'low-priority': '/usr/bin/renice 20 $reader >/dev/null\n' + LAST,
}


def main():
    seconds = int(sys.argv[1])
    names = list(KINDS)
    with tempfile.TemporaryDirectory() as folder:
        identity = Path(folder) / 'probe-id'
        product = Path(folder) / 'product.pkg'
        packages = []
        for part in range(PARTS):
            kind = names[part % len(names)]
            script = Path(folder) / f'scripts-{part}/postinstall'
            script.parent.mkdir()
            script.write_text(
                f'#!/bin/sh\nid=$(cat {identity})\nreader=$PPID\n'
                f'say() {{ echo "probe-$id-{part}-: $*"; }}\nsay first\n{KINDS[kind]}exit 0\n',
                encoding='utf-8',
            )
            script.chmod(0o755)
            package = Path(folder) / f'part-{part}.pkg'
            command = ['pkgbuild', '--nopayload', '--scripts', script.parent, '--identifier', f'probe.part{part}']
            subprocess.run([*command, '--version', '1', package], check=True, stdout=subprocess.DEVNULL)
            packages += ['--package', package]
        subprocess.run(['productbuild', *packages, product], check=True, stdout=subprocess.DEVNULL)
        started = time.monotonic()
        rounds = 0
        while time.monotonic() < started + seconds:
            identity.write_text(f'r{rounds}', encoding='utf-8')
            subprocess.run(
                ['sudo', 'installer', '-pkg', product, '-target', '/'], check=True, stdout=subprocess.DEVNULL
            )
            rounds += 1
    time.sleep(8)
    text = LOG.read_text(encoding='utf-8', errors='replace')
    for number, kind in enumerate(names):
        marks = [f'probe-r{r}-{part}-: ' for r in range(rounds) for part in range(number, PARTS, len(names))]
        first, last = (sum(mark + word in text for mark in marks) for word in ('first', 'last'))
        print(f'RESULT {kind}: of {len(marks)} scripts, {first} logged the first line and {last} the last')
    other = [line for line in text.splitlines() if './postinstall: ' in line and 'probe-r' not in line]
    print('OTHER', other[:3])


main()
