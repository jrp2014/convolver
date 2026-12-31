# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch: does macOS's install.log lose a package script's last line?"""

import getpass
import subprocess
import sys
import tempfile
import time
from pathlib import Path

LOG = Path('/var/log/install.log')
PARTS = 50
# As the tidy script does before its last line.
AS_USER = f'/usr/bin/sudo -n -u {getpass.getuser()} -- /bin/rm -f -- /nonexistent\n'


def log_text():
    return LOG.read_text(encoding='utf-8', errors='replace').splitlines()


def main():
    seconds = int(sys.argv[1])
    with tempfile.TemporaryDirectory() as folder:
        identity = Path(folder) / 'probe-id'
        product = Path(folder) / 'product.pkg'
        packages = []
        for part in range(PARTS):
            scripts = Path(folder) / f'scripts-{part}'
            scripts.mkdir()
            script = scripts / 'postinstall'
            script.write_text(
                f'#!/bin/sh\nid=$(cat {identity})\nsay() {{ echo "probe-$id-{part}-: $*"; }}\n'
                f'say first\n/usr/bin/true\nsay middle\n{AS_USER if part % 2 else ""}/usr/bin/true\nsay last\nexit 0\n',
                encoding='utf-8',
            )
            script.chmod(0o755)
            package = Path(folder) / f'part-{part}.pkg'
            command = ['pkgbuild', '--nopayload', '--scripts', scripts, '--identifier', f'probe.part{part}']
            subprocess.run([*command, '--version', '1', package], check=True, stdout=subprocess.DEVNULL)
            packages += ['--package', package]
        subprocess.run(['productbuild', *packages, product], check=True, stdout=subprocess.DEVNULL)
        started = time.monotonic()
        rounds = 0
        while time.monotonic() < started + seconds:
            identity.write_text(f'r{rounds}', encoding='utf-8')
            busy = 6 if rounds % 2 else 0
            load = [subprocess.Popen(['yes'], stdout=subprocess.DEVNULL) for _ in range(busy)]
            subprocess.run(
                ['sudo', 'installer', '-pkg', product, '-target', '/'], check=True, stdout=subprocess.DEVNULL
            )
            rounds += 1
            for process in load:
                process.kill()
                process.wait()
    time.sleep(12)
    text = log_text()
    lines = [line for line in text if 'probe-r' in line]
    scripts_run = rounds * PARTS
    lost = []
    for number in range(rounds):
        for part in range(PARTS):
            found = [line.rsplit('-: ', 1)[1] for line in lines if f'probe-r{number}-{part}-: ' in line]
            if found != ['first', 'middle', 'last']:
                lost.append((number, part, found))
    print(f'RESULT {len(lost)} of {scripts_run} scripts in {rounds} installations lost or reordered a line')
    for number, part, found in lost[:10]:
        print('LOST', number, part, found)
        at = [i for i, line in enumerate(text) if f'probe-r{number}-{part}-: ' in line]
        if at and lost.index((number, part, found)) < 2:
            print('\n'.join(text[at[0] - 3 : at[-1] + 6]))
    print('--- sample\n' + '\n'.join(text[-40:]))


main()
