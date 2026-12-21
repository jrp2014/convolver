# SPDX-License-Identifier: GPL-2.0-or-later
import sys, pickle, collections, re
sys.path.insert(0, '/tmp/research')
import numpy as np
import harness
from harness import POLICIES
rows = pickle.load(open(sys.argv[1], 'rb'))
REF = POLICIES[sys.argv[2] if len(sys.argv) > 2 else 'G10']
show = sys.argv[3:] 
ref = {}
for r in rows:
    if r['variant'] == 'original' and REF(r) is None:
        ref[(r['source'], r['band'], r['metric'])] = r['fit_s']
print(len(ref), 'reference times')
def kind(v):
    return re.match(r'[a-z]+', v).group(0)
for pname, policy in POLICIES.items():
    out = collections.defaultdict(collections.Counter)
    bad = []
    for r in rows:
        k = (r['source'], r['band'], r['metric'])
        if r['variant'] == 'original' or k not in ref:
            continue
        reason = policy(r)
        g = (kind(r['variant']), r['metric'])
        if reason is not None:
            out[g]['refused'] += 1
            continue
        err = abs(r['fit_s'] / ref[k] - 1)
        out[g]['<=5%' if err <= 0.05 else '<=10%' if err <= 0.10 else '>10%'] += 1
        if err > 0.10:
            bad.append((err, r, ref[k]))
    print(f'-- {pname}')
    tot = collections.Counter()
    for g in sorted(out):
        c = out[g]; tot.update(c)
        print(f"   {g[0]:6} {g[1]:4} within 5%: {c['<=5%']:5}  5-10%: {c['<=10%']:4}  off >10%: {c['>10%']:4}  refused: {c['refused']:5}")
    print(f"   {'all':11} within 5%: {tot['<=5%']:5}  5-10%: {tot['<=10%']:4}  off >10%: {tot['>10%']:4}  refused: {tot['refused']:5}")
    if pname in show:
        for err, r, t in sorted(bad, key=lambda b: -b[0])[:40]:
            print(f"      {r['source'][:26]:26} {r['variant']:8} {int(r['band']):5} {r['metric']} ref={t:.3f} got={r['fit_s']:.3f} floor={r['floor']} range={r['range_db']} worst={r['worst_db']:.2f} gap={r['gap_db']:.2f} margin={r['end_margin_db']:.1f} r={r['correlation']:.4f}")
