# SPDX-License-Identifier: GPL-2.0-or-later
"""The held-out measures, fixed in FROZEN.txt before this ran."""
import sys, pickle, collections, json, glob, os
sys.path.insert(0, '/tmp/research')
import numpy as np
import harness
from harness import policy_x, policy_a, policy_b, policy_none, reliability_margin, reliability_gates
rows = pickle.load(open('/tmp/research/hold_rows.pkl', 'rb'))
frozen_rel = lambda r: reliability_margin(r, 10, True)
def with_rel(rel, pol):
    def f(r):
        harness.RELIABILITY = rel
        return pol(r)
    return f
policies = {
    'frozen policy': with_rel(frozen_rel, lambda r: policy_x(r, .10, 10)),
    'range gates only': with_rel(reliability_gates, lambda r: policy_x(r, .10, 10)),
    'A: span 90%, r .99': with_rel(frozen_rel, policy_a),
    'B: worst error 10%': with_rel(frozen_rel, lambda r: policy_b(r, .10)),
    'step 10%, 20 per mille': with_rel(frozen_rel, lambda r: policy_x(r, .10, 20)),
    'no fit checks': with_rel(frozen_rel, policy_none),
}
datasets = ['dechorate', 'arni', 'upv', 'aachen']
out = {}
print('(1) Times reported, of the responses x bands analysed')
for d in datasets:
    n = sum(1 for r in rows if r['dataset'] == d and r['metric'] == 'edt')
    print(f'  {d}: {n} band curves')
    for name, pol in policies.items():
        c = collections.Counter(r['metric'] for r in rows if r['dataset'] == d and pol(r) is None)
        print(f"    {name:24} EDT {c['edt']:5} T20 {c['t20']:5} T30 {c['t30']:5}")
        out[('count', d, name)] = (n, c['edt'], c['t20'], c['t30'])
print('(1b) Why the frozen policy gives no time')
pol = policies['frozen policy']
for d in datasets:
    for m in ('edt', 't20', 't30'):
        c = collections.Counter(pol(r) or 'given' for r in rows if r['dataset'] == d and r['metric'] == m)
        print(f"  {d:10} {m}: " + ', '.join(f'{k} {v}' for k, v in sorted(c.items(), key=lambda kv: -kv[1])))
        out[('why', d, m)] = dict(c)
print('(2) Within a room configuration, band and metric (5 or more times): share further than 10% and 20% from the median')
for name, pol in policies.items():
    line = f'  {name:24}'
    for d in datasets:
        groups = collections.defaultdict(list)
        for r in rows:
            if r['dataset'] == d and r['metric'] in ('t20', 't30') and pol(r) is None:
                groups[(r['room'], r['band'], r['metric'])].append(r['fit_s'])
        n = far = vfar = 0
        for g in groups.values():
            if len(g) < 5: continue
            med = np.median(g); n += len(g)
            far += sum(abs(t / med - 1) > .10 for t in g); vfar += sum(abs(t / med - 1) > .20 for t in g)
        line += f' | {d}: {n:5} times, {100*far/max(n,1):5.1f}% >10%, {100*vfar/max(n,1):4.1f}% >20%'
        out[('rooms', d, name)] = (n, far, vfar)
    print(line)
print('(3) Arni: two sweeps of the same configuration and microphone')
pairs = collections.defaultdict(dict)
for r in rows:
    if r['dataset'] == 'arni':
        pairs[(r['room'], r['mic'], r['band'], r['metric'])][r['sweep']] = r
for name, pol in policies.items():
    both = one = 0; diffs = []
    for k, s in pairs.items():
        if 1 not in s or 2 not in s: continue
        a, b = pol(s[1]) is None, pol(s[2]) is None
        if a and b:
            both += 1; diffs.append(abs(s[1]['fit_s'] / s[2]['fit_s'] - 1))
        elif a or b:
            one += 1
    diffs = np.array(diffs)
    print(f"  {name:24} both given {both:5}, one only {one:4}; difference: median {100*np.median(diffs):.2f}%, 95th {100*np.percentile(diffs,95):.2f}%, over 5%: {int((diffs>.05).sum())}, over 10%: {int((diffs>.10).sum())}")
    out[('sweeps', name)] = (both, one, float(np.median(diffs)), float(np.percentile(diffs, 95)), int((diffs > .05).sum()), int((diffs > .10).sum()))
print("(5) UPV: the whole band against the dataset's own T20 and T30 for the same file (median over the file's responses)")
upv = {}
for meta in glob.glob('/tmp/hold/upv/*/*_metadata.json'):
    if 'backups' in meta: continue
    for e in json.load(open(meta))['room']['index']:
        upv[e['rir_file'][:-8]] = e['acoustics']
for name, pol in policies.items():
    line = f'  {name:24}'
    for m in ('t20', 't30'):
        by = collections.defaultdict(list)
        for r in rows:
            if r['dataset'] == 'upv' and r['band'] == 0 and r['metric'] == m and pol(r) is None:
                by[r['file']].append(r['fit_s'])
        errs = [float(np.median(v) / upv[f][m] - 1) for f, v in by.items() if f in upv and isinstance(upv[f].get(m), float)]
        line += f" | {m}: {len(errs)} of 9 files, ours/theirs - 1: " + ' '.join(f'{100*e:+.0f}%' for e in sorted(errs))
    print(line)
pickle.dump(out, open('/tmp/research/hold_out.pkl', 'wb'))

print("(5b) Aachen: median over positions, by band, against the article's mid-frequency reverberation time of about 4.6 s")
pol = policies['frozen policy']
for m in ('edt', 't20', 't30'):
    line = f'  {m}:'
    for band in (125, 250, 500, 1000, 2000, 4000):
        v = [r['fit_s'] for r in rows if r['dataset'] == 'aachen' and r['band'] == band and r['metric'] == m and pol(r) is None]
        line += f' {band} Hz {np.median(v):.2f} s ({len(v)})' if v else f' {band} Hz none'
    print(line)
