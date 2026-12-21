# SPDX-License-Identifier: GPL-2.0-or-later
"""EDGE-27: the held-out measures again, from the product's own JSON (python3 confirm.py CONVOLVER)."""
import collections, glob, json, os, pickle, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
import numpy as np

CLI = sys.argv[1]
METRICS = ('edt', 't20', 't30')


def rows(job):
    path, tags = job
    out = subprocess.run([CLI, '--inspect', str(path), '--response', '--json'], capture_output=True)
    assert out.returncode == 0, (path, out.stderr[:300])
    result = []
    for pair in json.loads(out.stdout)['configurations'][0]['response']['pairs']:
        for band in pair['decay']:
            for m in METRICS:
                t = band[m]
                result.append(dict(tags, band=band['centre_hz'] or 0, metric=m, seconds=t['seconds'],
                                   check=t['not_given']['check'] if t['not_given'] else 'given'))
    return result


def run(jobs):
    with ThreadPoolExecutor(4) as pool:
        return [r for rs in pool.map(rows, jobs) for r in rs]


hold = run(pickle.load(open('/tmp/research/hold_jobs.pkl', 'rb')))
print('(1) Times given, of the band curves analysed, and why not')
for d in ('dechorate', 'arni', 'upv', 'aachen'):
    rs = [r for r in hold if r['dataset'] == d]
    print(f"  {d}: {len(rs) // 3} band curves; given " + ' '.join(
        f"{m.upper()} {sum(1 for r in rs if r['metric'] == m and r['seconds'] is not None)}" for m in METRICS))
    for m in METRICS:
        c = collections.Counter(r['check'] for r in rs if r['metric'] == m)
        print(f"    {m}: " + ', '.join(f'{k} {v}' for k, v in c.most_common()))
print('(2) T20 and T30 within a room arrangement and band (5 or more): share further than 10% and 20% from the median')
for d in ('dechorate', 'arni', 'upv', 'aachen'):
    groups = collections.defaultdict(list)
    for r in hold:
        if r['dataset'] == d and r['metric'] != 'edt' and r['seconds'] is not None:
            groups[(r['room'], r['band'], r['metric'])].append(r['seconds'])
    n = far10 = far20 = 0
    for got in groups.values():
        if len(got) < 5:
            continue
        med = np.median(got)
        n += len(got)
        far10 += sum(abs(t / med - 1) > 0.10 for t in got)
        far20 += sum(abs(t / med - 1) > 0.20 for t in got)
    print(f"  {d}: {n} times, {100 * far10 / max(n, 1):.1f}% and {100 * far20 / max(n, 1):.1f}%")
print('(3) Arni: two sweeps of the same arrangement and microphone')
pairs = collections.defaultdict(dict)
for r in hold:
    if r['dataset'] == 'arni':
        pairs[(r['room'], r['closed'], r['mic'], r['band'], r['metric'])][r['sweep']] = r['seconds']
both = [(v[1], v[2]) for v in pairs.values() if len(v) == 2 and v[1] is not None and v[2] is not None]
one = sum(1 for v in pairs.values() if len(v) == 2 and (v[1] is None) != (v[2] is None))
diff = np.array([abs(a / b - 1) for a, b in both])
print(f"  both given {len(both)}, one only {one}; difference: median {100 * np.median(diff):.2f}%, "
      f"95th {100 * np.percentile(diff, 95):.2f}%, over 5%: {int(sum(diff > 0.05))}")
print('(4) Cut, faded and noisy copies of held-out responses against the response itself')
jobs = []
for src in [l.strip() for l in open('/tmp/research/var_sources_hold.txt')]:
    base = os.path.basename(src)[:-4]
    jobs.append((src, dict(source=base, variant='original')))
    for path in sorted(glob.glob(f'/tmp/research/var_hold/{glob.escape(base)}__*.wav')):
        jobs.append((path, dict(source=base, variant=os.path.basename(path)[:-4].split('__')[-1])))
var = run(jobs)
ref = {(r['source'], r['band'], r['metric']): r['seconds'] for r in var
       if r['variant'] == 'original' and r['seconds'] is not None}
c = collections.Counter()
kinds = collections.Counter()
for r in var:
    k = (r['source'], r['band'], r['metric'])
    if r['variant'] == 'original' or k not in ref:
        continue
    if r['seconds'] is None:
        c['not given'] += 1
        continue
    err = abs(r['seconds'] / ref[k] - 1)
    c['within 5%' if err <= 0.05 else '5 to 10%' if err <= 0.10 else 'more than 10% off'] += 1
    if err > 0.10:
        kinds[re.match(r'[a-z]+', r['variant']).group(0)] += 1
print(f"  {len(jobs)} files, {len(ref)} reference times; within 5%: {c['within 5%']}, 5 to 10%: {c['5 to 10%']}, "
      f"more than 10% off: {c['more than 10% off']} {dict(kinds)}, not given: {c['not given']}")
