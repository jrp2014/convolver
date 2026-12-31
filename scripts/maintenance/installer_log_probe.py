# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch: is a script's last line lost as its installation ends?"""

import getpass
import subprocess
import sys
import tempfile
import time
from pathlib import Path

LOG = Path('/var/log/install.log')
AS_USER = f'/usr/bin/sudo -n -u {getpass.getuser()} -- /usr/sbin/pkgutil --pkgs >/dev/null'


def main():
    seconds = int(sys.argv[1])
    with tempfile.TemporaryDirectory() as folder:
        identity = Path(folder) / 'probe-id'
        product = Path(folder) / 'product.pkg'
        script = Path(folder) / 'scripts/postinstall'
        script.parent.mkdir()
        script.write_text(
            f'#!/bin/sh\nid=$(cat {identity})\nsay() {{ echo "probe-$id-: $*"; }}\n'
            f'say first\n/usr/bin/true\nsay middle\n{AS_USER}\nsay last\nexit 0\n',
            encoding='utf-8',
        )
        script.chmod(0o755)
        part = Path(folder) / 'part.pkg'
        command = ['pkgbuild', '--nopayload', '--scripts', script.parent, '--identifier', 'probe.part']
        subprocess.run([*command, '--version', '1', part], check=True, stdout=subprocess.DEVNULL)
        subprocess.run(['productbuild', '--package', part, product], check=True, stdout=subprocess.DEVNULL)
        started = time.monotonic()
        rounds = 0
        while time.monotonic() < started + seconds:
            identity.write_text(f'r{rounds}', encoding='utf-8')
            subprocess.run(
                ['sudo', 'installer', '-pkg', product, '-target', '/'], check=True, stdout=subprocess.DEVNULL
            )
            rounds += 1
    time.sleep(12)
    text = LOG.read_text(encoding='utf-8', errors='replace').splitlines()
    lost = []
    for number in range(rounds):
        at = [i for i, line in enumerate(text) if f'probe-r{number}-: ' in line]
        found = [text[i].rsplit('-: ', 1)[1] for i in at]
        if found != ['first', 'middle', 'last']:
            lost.append(number)
            print('LOST', number, found)
            if at and len(lost) < 4:
                print('\n'.join(text[at[0] - 4 : at[-1] + 14]))
    print(f'RESULT {len(lost)} of {rounds} installations lost or reordered a line')
    if lost:
        shown = subprocess.run(
            ['log', 'show', '--last', '20m', '--info', '--predicate', 'process == "package_script_service"'],
            capture_output=True,
            text=True,
            check=False,
        ).stdout
        for number in lost[:3]:
            print('LOG SHOW', number)
            print('\n'.join(line for line in shown.splitlines() if f'probe-r{number}-: ' in line))


main()
