# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch: a script that ends while its reader is held back, with and without a pause."""

import subprocess
import sys
import tempfile
import time
from pathlib import Path

LOG = Path('/var/log/install.log')
# The reader is the script's parent. It is held for 0.3 s from just before the last line.
HOLD = 'reader=$PPID\nps -o comm= -p $reader >"$out"\nkill -STOP $reader\n'
GO = '( sleep 0.3; kill -CONT $reader ) >/dev/null 2>&1 &\n'
KINDS = {
    'plain': ('', HOLD, GO),
    'pause': ("trap '/bin/sleep 1' EXIT\n", HOLD, GO),
    'plain-not-held': ('', '', ''),
}


def main():
    rounds = int(sys.argv[1])
    with tempfile.TemporaryDirectory() as folder:
        reader = Path(folder) / 'reader'
        products = {}
        for kind, (start, hold, go) in KINDS.items():
            script = Path(folder) / kind / 'postinstall'
            script.parent.mkdir()
            script.write_text(
                f'#!/bin/sh\nset -u\nout={reader}\nsay() {{ echo "probe-{kind}: $*"; }}\n{start}'
                f'say first\n/usr/bin/true\n{hold}say last\n{go}exit 0\n',
                encoding='utf-8',
            )
            script.chmod(0o755)
            products[kind] = Path(folder) / f'{kind}.pkg'
            command = ['pkgbuild', '--nopayload', '--scripts', script.parent, '--identifier', f'probe.{kind}']
            subprocess.run([*command, '--version', '1', products[kind]], check=True, stdout=subprocess.DEVNULL)
        for _ in range(rounds):
            for product in products.values():
                subprocess.run(
                    ['sudo', 'installer', '-pkg', product, '-target', '/'], check=True, stdout=subprocess.DEVNULL
                )
        print('reader:', reader.read_text(encoding='utf-8').strip())
    time.sleep(11)
    text = LOG.read_text(encoding='utf-8', errors='replace').splitlines()
    for kind in KINDS:
        first, last = (sum(line.endswith(f'probe-{kind}: {word}') for line in text) for word in ('first', 'last'))
        print(f'RESULT {kind}: of {rounds} installations, {first} logged the first line and {last} the last')


main()
