# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare coverage and linearity policies under one reliability rule."""
import sys, pickle, collections, re
sys.path.insert(0, '/tmp/research')
import numpy as np
import harness
from harness import policy_x, policy_g, policy_a, policy_b, policy_iso, policy_none, reliability_margin
harness.RELIABILITY = lambda r: reliability_margin(r, 10, True)
var_rows = pickle.load(open(sys.argv[1], 'rb'))
meas_rows = pickle.load(open(sys.argv[2], 'rb'))
synth_rows, expect = pickle.load(open('/tmp/research/synth_rows.pkl', 'rb'))
policies = {'reliability only': policy_none, 'A span90 r.99': policy_a, 'ISO span90 xi10': policy_iso,
            'B 5%': lambda r: policy_b(r, .05), 'B 10%': lambda r: policy_b(r, .10), 'B 15%': lambda r: policy_b(r, .15)}
for gap in (5, 10, 20):
    for tol in (5, 7.5, 10, 12.5, 15):
        policies[f'G gap{gap} line{tol}'] = lambda r, g=gap, t=tol: policy_g(r, g / 100, t / 100)
for gap in (5, 10, 20):
    for xi in (5, 10, 20):
        policies[f'X gap{gap} xi{xi}'] = lambda r, g=gap, x=xi: policy_x(r, g / 100, x)
ref = {(r['source'], r['band'], r['metric']): r['fit_s'] for r in var_rows
       if r['variant'] == 'original' and policy_g(r, 0.10, 0.10) is None}
# Rooms measured at many positions: a time's distance from its room, band and metric median.
groups = collections.defaultdict(list)
for r in meas_rows:
    if r['dataset'] in GROUPED if (GROUPED := ('surrey', 'dechorate', 'arni', 'upv', 'aachen')) else False:
        groups[(r['dataset'], r['room'], r['band'], r['metric'])].append(r)
print(f"{'policy':18} | synthetic: false wrong missed either | variants: <=5% 5-10% >10% refused | measured reported: EDT T20 T30 of {sum(1 for r in meas_rows if r['metric']=='edt')} each | rooms: reported within 10% of the room's median, further")
for name, policy in policies.items():
    s = collections.Counter()
    for r in synth_rows:
        if r['band'] != 0: continue
        want = expect[r['name']][r['metric']]
        t = r['fit_s'] if policy(r) is None else None
        if want[0] == 'any': continue
        if want[0] == 'none': s['false'] += t is not None
        elif t is None: s['missed'] += want[0] == 'value'
        elif abs(t - want[1]) > want[2] * want[1]: s['wrong'] += 1
        else: s['either'] += want[0] == 'either'
    c = collections.Counter()
    for r in var_rows:
        k = (r['source'], r['band'], r['metric'])
        if r['variant'] == 'original' or k not in ref: continue
        if policy(r) is not None: c['refused'] += 1; continue
        err = abs(r['fit_s'] / ref[k] - 1)
        c['a' if err <= 0.05 else 'b' if err <= 0.10 else 'c'] += 1
    m = collections.Counter(r['metric'] for r in meas_rows if policy(r) is None)
    near = far = 0
    for g, rs in groups.items():
        got = [r['fit_s'] for r in rs if policy(r) is None]
        if len(got) < 5: continue
        med = np.median(got)
        near += sum(abs(t / med - 1) <= 0.10 for t in got)
        far += sum(abs(t / med - 1) > 0.10 for t in got)
    print(f"{name:18} | {s['false']:3} {s['wrong']:3} {s['missed']:3} {s['either']:3} | {c['a']:6} {c['b']:4} {c['c']:4} {c['refused']:6} | {m['edt']:5} {m['t20']:5} {m['t30']:5} | {near:5} {far:5} ({100*far/max(near+far,1):.1f}%)")
