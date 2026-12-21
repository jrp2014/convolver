# SPDX-License-Identifier: GPL-2.0-or-later
import sys, os, pickle, collections
sys.path.insert(0, '/tmp/research')
import numpy as np
from harness import write_wav, run_many, POLICIES
from synth import all_cases

def main():
    out = '/tmp/research/synth_wav'
    os.makedirs(out, exist_ok=True)
    cases = list(all_cases('/tmp/decay-study/Convolver-decay-research/decay_probe.py'))
    jobs, expect = [], {}
    for name, family, rate, h, want in cases:
        path = f'{out}/{name}.wav'
        peak = np.max(np.abs(h))
        write_wav(path, rate, h / peak * 0.5 if peak > 0 else h)
        jobs.append((path, dict(name=name, family=family, rate=rate)))
        expect[name] = want
    rows = run_many(jobs)
    pickle.dump((rows, expect), open('/tmp/research/synth_rows.pkl', 'wb'))
    print(len(cases), 'cases', len(rows), 'rows')

if __name__ == '__main__':
    main()
