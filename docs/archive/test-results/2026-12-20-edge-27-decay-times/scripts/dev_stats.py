# SPDX-License-Identifier: GPL-2.0-or-later
import sys, pickle, collections
sys.path.insert(0, '/tmp/research')
import numpy as np
from harness import POLICIES, interval
rows = pickle.load(open(sys.argv[1], 'rb'))
key = sys.argv[2] if len(sys.argv) > 2 else 'room'
groups = collections.defaultdict(list)
for r in rows:
    groups[(r['dataset'], r[key] if key != 'dataset' else '', r['metric'])].append(r)
print(f"{'group':34} {'n':>4} | issues before any policy | reported by " + ' '.join(f'{p:>4}' for p in POLICIES) + " | med T (p10-p90) | q50/q90 gap% worst% 1-r2(permille)")
for g, rs in sorted(groups.items()):
    issues = collections.Counter(r['issue'] for r in rs)
    fits = [r for r in rs if r['issue'] == 'none']
    rep = [sum(1 for r in rs if p(r) is None) for p in POLICIES.values()]
    line = f"{g[0][:8]+' '+g[1][:20]+' '+g[2]:34} {len(rs):4} | " + ' '.join(f'{k}={v}' for k, v in sorted(issues.items())) + ' | ' + ' '.join(f'{x:4}' for x in rep)
    if fits:
        w = [interval(r)[0] - interval(r)[1] for r in fits]
        gap = np.array([r['gap_db'] / x * 100 for r, x in zip(fits, w)])
        worst = np.array([r['worst_db'] / x * 100 for r, x in zip(fits, w)])
        xi = np.array([1000 * (1 - r['correlation'] ** 2) for r in fits])
        T = np.array([r['fit_s'] for r in fits])
        line += f" | {np.median(T):.3f} ({np.percentile(T,10):.3f}-{np.percentile(T,90):.3f}) | {np.median(gap):.1f}/{np.percentile(gap,90):.1f} {np.median(worst):.1f}/{np.percentile(worst,90):.1f} {np.median(xi):.1f}/{np.percentile(xi,90):.1f}"
    print(line)
