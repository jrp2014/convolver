# SPDX-License-Identifier: GPL-2.0-or-later
import sys, pickle, collections, re
sys.path.insert(0, '/tmp/research')
import harness
from harness import policy_x, policy_a, policy_b, policy_none, reliability_margin, reliability_gates
rows = pickle.load(open(sys.argv[1], 'rb'))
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
}
ref_pol = policies['frozen policy']
ref = {(r['source'], r['band'], r['metric']): r['fit_s'] for r in rows if r['variant'] == 'original' and ref_pol(r) is None}
print(len(ref), 'reference times (the original response under the frozen policy)')
for name, pol in policies.items():
    c = collections.Counter(); kinds = collections.Counter()
    for r in rows:
        k = (r['source'], r['band'], r['metric'])
        if r['variant'] == 'original' or k not in ref: continue
        if pol(r) is not None: c['refused'] += 1; continue
        err = abs(r['fit_s'] / ref[k] - 1)
        c['a' if err <= .05 else 'b' if err <= .10 else 'c'] += 1
        if err > .10: kinds[re.match(r'[a-z]+', r['variant']).group(0)] += 1
    print(f"  {name:24} within 5%: {c['a']:6}  5-10%: {c['b']:4}  off by more than 10%: {c['c']:4} (cut {kinds['cut']}, faded {kinds['fade']}, noise {kinds['noise']})  refused: {c['refused']:6}")
