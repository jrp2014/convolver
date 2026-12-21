# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare reliability rules, with one coverage and linearity policy, on the variants and the synthetic set."""
import sys, pickle, collections, re
sys.path.insert(0, '/tmp/research')
import harness
from harness import policy_g, reliability_gates, reliability_margin
rows = pickle.load(open(sys.argv[1], 'rb'))
synth_rows, expect = pickle.load(open('/tmp/research/synth_rows.pkl', 'rb'))
gap = float(sys.argv[2]) if len(sys.argv) > 2 else 0.10
tol = float(sys.argv[3]) if len(sys.argv) > 3 else 0.10
policy = lambda r: policy_g(r, gap, tol)
rules = {'gates+indet10': reliability_gates}
for m in (0, 3, 5, 6.4, 8, 10, 12):
    rules[f'margin{m}'] = lambda r, m=m: reliability_margin(r, m)
for m in (5, 6.4, 10):
    rules[f'gates+margin{m}'] = lambda r, m=m: reliability_margin(r, m, True)
harness.RELIABILITY = reliability_margin  # The strictest rule defines the references.
ref = {(r['source'], r['band'], r['metric']): r['fit_s'] for r in rows
       if r['variant'] == 'original' and policy_g(r, 0.10, 0.10) is None}
print(len(ref), 'references;  coverage', gap, 'linearity', tol)
print(f"{'rule':16} | variants: within5% 5-10% off>10% refused | by kind off>10% (cut fade noise) | synthetic: false wrong missed either-reported")
for name, rule in rules.items():
    harness.RELIABILITY = rule
    c = collections.Counter(); kinds = collections.Counter()
    for r in rows:
        k = (r['source'], r['band'], r['metric'])
        if r['variant'] == 'original' or k not in ref:
            continue
        if policy(r) is not None:
            c['refused'] += 1; continue
        err = abs(r['fit_s'] / ref[k] - 1)
        c['a' if err <= 0.05 else 'b' if err <= 0.10 else 'c'] += 1
        if err > 0.10:
            kinds[re.match(r'[a-z]+', r['variant']).group(0)] += 1
    s = collections.Counter()
    for r in synth_rows:
        if r['band'] != 0: continue
        want = expect[r['name']][r['metric']]
        t = r['fit_s'] if policy(r) is None else None
        if want[0] == 'any': continue
        if want[0] == 'none':
            s['false'] += t is not None
        elif t is None:
            s['missed'] += want[0] == 'value'
        elif abs(t - want[1]) > want[2] * want[1]:
            s['wrong'] += 1
        else:
            s['either'] += want[0] == 'either'
    print(f"{name:16} | {c['a']:6} {c['b']:5} {c['c']:5} {c['refused']:6} | {kinds['cut']:4} {kinds['fade']:4} {kinds['noise']:4} | {s['false']:3} {s['wrong']:3} {s['missed']:3} {s['either']:3}")
