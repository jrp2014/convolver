# SPDX-License-Identifier: GPL-2.0-or-later
# ruff: noqa: PLW1510, PTH100, PTH103, PTH107, PTH207
"""Scratch: repeat vst3.editor, first with the listener delayed, and explain each crash's dump."""

import collections
import glob
import os
import re
import subprocess
import sys
import time
import winreg

build = sys.argv[1]
loaded = os.environ['LOAD'].startswith('loaded')
dumps = os.path.abspath('dumps')
os.makedirs(dumps, exist_ok=True)
exe = 'convolver_vst3_editor_tests.exe'
KEY = r'SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps' + '\\' + exe
views = () if os.environ['LOAD'] == 'timing' else (winreg.KEY_WOW64_64KEY, winreg.KEY_WOW64_32KEY)
for view in views:
    with winreg.CreateKeyEx(winreg.HKEY_LOCAL_MACHINE, KEY, 0, winreg.KEY_WRITE | view) as k:
        winreg.SetValueEx(k, 'DumpFolder', 0, winreg.REG_EXPAND_SZ, dumps)
        winreg.SetValueEx(k, 'DumpType', 0, winreg.REG_DWORD, 2)
        winreg.SetValueEx(k, 'DumpCount', 0, winreg.REG_DWORD, 20)
cdb = glob.glob(r'C:\Program Files (x86)\Windows Kits\10\Debuggers\x86\cdb.exe')
print('cdb:', cdb, 'CPUs:', os.cpu_count(), flush=True)


def explain():
    for dump in glob.glob(dumps + r'\*.dmp'):
        if cdb:
            out = subprocess.run(
                [cdb[0], '-z', dump, '-lines', '-c', '.ecxr; kc 60; ~*kc 30; q'],
                check=False,
                capture_output=True,
                text=True,
                errors='replace',
                timeout=300,
            ).stdout
            print('---- dump', dump, '\n', out[-9000:], flush=True)
        os.remove(dump)


def run(env):
    from_ = time.time()
    done = subprocess.run(
        ['ctest', '--test-dir', build, '-C', 'Release', '-R', r'^vst3\.editor$', '-V'],
        capture_output=True,
        text=True,
        errors='replace',
        env=env,
    )
    out = done.stdout + done.stderr
    result = re.search(r'Test #\d+: vst3\.editor\s*\.*\s*(.*?)\s+[\d.]+ sec', out)
    ms = [int(m) for m in re.findall(r'SCRATCH listener (\d+) ms', out)]
    steps = re.findall(r'(?:SCRATCH step|step:) (\w+)', out)
    result = result.group(1).strip('* .') if result else f'no result, exit {done.returncode}'
    print(f'{time.time() - from_:6.1f} s  {result:40} listener {ms} last step {steps[-1:]}', flush=True)
    print(
        '\n'.join(line for line in out.splitlines() if 'SCRATCH calls' in line or 'the notification' in line),
        flush=True,
    )
    if 'Passed' not in result:
        print('\n'.join(out.splitlines()[-25:]), flush=True)
        time.sleep(3)
        explain()
    return result, ms


if os.environ['LOAD'] == 'threads':
    client = None
    for i in range(8):
        if i == 2:
            print('==== with a UI Automation client in another process', flush=True)
            shell = ['powershell', '-ExecutionPolicy', 'Bypass', '-File', 'scripts/scratch/client.ps1']
            client = subprocess.Popen(shell)
            time.sleep(5)
        run(dict(os.environ))
    client.kill()
    sys.exit()

if os.environ['LOAD'] in ('timing', 'unfixed'):
    # timing: as in CI, with no dump asked for, how long the crash takes.
    for i in range(6):
        run(dict(os.environ, SCRATCH_DELAY='3000') if os.environ['LOAD'] == 'timing' and i % 2 else dict(os.environ))
    sys.exit()

for ms in (3000, 3000, 3000, 35000):
    print('==== the listener', ms, 'ms late, on purpose', flush=True)
    run(dict(os.environ, SCRATCH_DELAY=str(ms)))

burners = []
if loaded:
    burn = 'while True: sum(i * i for i in range(10000))'
    burners = [subprocess.Popen([sys.executable, '-c', burn]) for _ in range(3 * os.cpu_count())]
print('==== as it is,', len(burners), 'busy processes beside it', flush=True)
seen, times = collections.Counter(), []
until = time.time() + 20 * 60
while time.time() < until:
    result, ms = run(dict(os.environ))
    seen[result] += 1
    times += ms
for b in burners:
    b.kill()
times.sort()
print('==== results:', dict(seen))
if times:
    print('listener start, ms: median', times[len(times) // 2], 'worst', times[-10:])
