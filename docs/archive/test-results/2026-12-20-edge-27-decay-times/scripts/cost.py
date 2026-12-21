# SPDX-License-Identifier: GPL-2.0-or-later
"""--inspect --response with two builds, alternating: median wall time and peak memory."""
import os, statistics, subprocess, sys, time
from pathlib import Path
work, base, new = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
def run(exe, cfg):
    t = time.perf_counter()
    p = subprocess.Popen([exe, '--inspect', cfg, '--response', '--json'], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    _, status, usage = os.wait4(p.pid, 0)
    assert os.waitstatus_to_exitcode(status) == 0
    return time.perf_counter() - t, usage.ru_maxrss / 1024
print('workload,response_735_s,response_edge27_s,response_735_mib,response_edge27_mib')
for d in sorted(work.iterdir()):
    cfg = str(d / 'filter.cfg')
    r = {'base': [], 'new': []}
    for k in range(3):
        for which in (('base', 'new') if k % 2 == 0 else ('new', 'base')):
            r[which].append(run(base if which == 'base' else new, cfg))
    med = lambda rows, i: statistics.median(x[i] for x in rows)
    print(f"{d.name},{med(r['base'],0):.3f},{med(r['new'],0):.3f},{max(x[1] for x in r['base']):.1f},{max(x[1] for x in r['new']):.1f}", flush=True)
