#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Wall time and peak memory of --inspect with two builds, and of
--inspect --response with the second (EDGE-2):
python3 measure.py FOLDER MAIN_CONVOLVER BRANCH_CONVOLVER OUT.csv (Linux)."""

import os
import statistics
import subprocess
import sys
import time
from pathlib import Path

work, main_exe, branch_exe, out = Path(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4]
ROUNDS = int(os.environ.get('ROUNDS', '5'))

def run(cmd):
    t = time.perf_counter()
    p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    _, status, usage = os.wait4(p.pid, 0)
    elapsed = time.perf_counter() - t
    assert os.waitstatus_to_exitcode(status) == 0, (cmd, p.stderr.read())
    return elapsed, usage.ru_maxrss / 1024  # MiB (Linux reports KiB)

rows = []
for d in sorted(work.iterdir()):
    cfg = str(d / 'filter.cfg')
    plain = {'main': [], 'branch': []}
    for r in range(ROUNDS):
        order = ('main', 'branch') if r % 2 == 0 else ('branch', 'main')
        for who in order:
            exe = main_exe if who == 'main' else branch_exe
            plain[who].append(run([exe, '--inspect', cfg, '--json']))
    resp = [run([branch_exe, '--inspect', cfg, '--response', '--json']) for _ in range(max(1, ROUNDS // 2))]
    row = (d.name,
           statistics.median(t for t, _ in plain['main']), statistics.median(t for t, _ in plain['branch']),
           max(m for _, m in plain['main']), max(m for _, m in plain['branch']),
           statistics.median(t for t, _ in resp), max(m for _, m in resp))
    rows.append(row)
    print('%-28s plain main %.3f s branch %.3f s (%.0f / %.0f MiB); --response %.2f s, %.0f MiB' % row, flush=True)
with open(out, 'w') as f:
    f.write('workload,plain_main_s,plain_branch_s,plain_main_mib,plain_branch_mib,response_s,response_mib\n')
    for r in rows:
        f.write('%s,%.4f,%.4f,%.1f,%.1f,%.3f,%.1f\n' % r)
