# SPDX-License-Identifier: GPL-2.0-or-later
import sys, pickle, collections
sys.path.insert(0, '/tmp/research')
from harness import POLICIES
rows, expect = pickle.load(open('/tmp/research/synth_rows.pkl', 'rb'))
broad = [r for r in rows if r['band'] == 0]
verbose = len(sys.argv) > 1
def judge(row, policy):
    """-> 'ok', 'false' (reported where none expected), 'wrong' (reported, off), 'missed', 'refused-either', 'reported-either'"""
    want = expect[row['name']][row['metric']]
    reason = policy(row)
    t = row['fit_s'] if reason is None else None
    if want[0] == 'any':
        return 'ok'
    if want[0] == 'none':
        return 'ok' if t is None else 'false'
    _, value, tol = want
    if t is None:
        return 'missed' if want[0] == 'value' else 'either-refused'
    if abs(t - value) > tol * value:
        return 'wrong'
    return 'ok' if want[0] == 'value' else 'either-reported'
print(f"{'policy':6} {'false':>5} {'wrong':>5} {'missed':>6} {'either: reported/refused':>26}")
for pname, policy in POLICIES.items():
    c = collections.Counter(judge(r, policy) for r in broad)
    print(f"{pname:6} {c['false']:5} {c['wrong']:5} {c['missed']:6} {c['either-reported']:10}/{c['either-refused']}")
    if verbose and pname in sys.argv[1:]:
        for r in broad:
            j = judge(r, policy)
            if j in ('false', 'wrong', 'missed'):
                print(f"   {j:7} {r['name']:28} {r['metric']} want={expect[r['name']][r['metric']]} fit={r['fit_s']} reason={policy(r)} "
                      f"first={r['first_db']} last={r['last_db']} start={r['start_db']} end={r['end_db']} r={r['correlation']} worst={r['worst_db']} gap={r['gap_db']} range={r['range_db']} floor={r['floor']}")
