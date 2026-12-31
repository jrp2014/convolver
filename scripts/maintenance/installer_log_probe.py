# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch: does macOS's install.log lose a package script's last line?"""

import subprocess
import sys
import tempfile
import time
from pathlib import Path

LOG = Path('/var/log/install.log')
ENDS = {'plain': 'exit 0', 'sleep': 'sleep 1\nexit 0'}


def log_lines(mark):
    return [line for line in LOG.read_text(encoding='utf-8', errors='replace').splitlines() if mark in line]


def main():
    rounds = int(sys.argv[1])
    load = [subprocess.Popen(['yes'], stdout=subprocess.DEVNULL) for _ in range(int(sys.argv[2]))]
    lost = {}
    with tempfile.TemporaryDirectory() as folder:
        packages = {}
        identity = Path(folder) / 'probe-id'
        for kind, end in ENDS.items():
            scripts = Path(folder) / kind
            scripts.mkdir()
            script = scripts / 'postinstall'
            script.write_text(
                f'#!/bin/sh\nsay() {{ echo "probe-$(cat {identity}): $*"; }}\n'
                f'say first\n/usr/bin/true\nsay middle\nsleep 0.2\n/usr/bin/true\nsay last\n{end}\n',
                encoding='utf-8',
            )
            script.chmod(0o755)
            package = Path(folder) / f'{kind}.pkg'
            subprocess.run(
                [
                    'pkgbuild',
                    '--nopayload',
                    '--scripts',
                    scripts,
                    '--identifier',
                    f'probe.{kind}',
                    '--version',
                    '1',
                    package,
                ],
                check=True,
                stdout=subprocess.DEVNULL,
            )
            packages[kind] = package
        for number in range(rounds):
            for kind, package in packages.items():
                mark = f'{kind}-{number}-{len(load)}'
                identity.write_text(mark, encoding='utf-8')
                subprocess.run(
                    ['sudo', 'installer', '-pkg', package, '-target', '/'], check=True, stdout=subprocess.DEVNULL
                )
                started = time.monotonic()
                found = log_lines(f'probe-{mark}: ')
                while len(found) < 3 and time.monotonic() < started + 5:
                    time.sleep(0.1)
                    found = log_lines(f'probe-{mark}: ')
                waited = time.monotonic() - started
                if waited > 0.1 or len(found) < 3:
                    print(f'{mark}: {len(found)} lines after {waited:.1f} s', flush=True)
                if len(found) < 3:
                    lost[mark] = found
    for process in load:
        process.kill()
    if lost:
        time.sleep(15)
    for mark in lost:
        late = [line.rsplit(': ', 1)[1] for line in log_lines(f'probe-{mark}: ')]
        print(f'{mark}: at the end {late}')
    for kind in ENDS:
        print(f'RESULT load {len(load)} {kind}: {sum(m.startswith(kind) for m in lost)} of {rounds} lost a line')
    for mark in list(lost)[:2]:
        print('--- the log around', mark)
        whole = LOG.read_text(encoding='utf-8', errors='replace').splitlines()
        at = max(i for i, line in enumerate(whole) if f'probe-{mark}: ' in line)
        print('\n'.join(whole[at - 6 : at + 10]))


main()
