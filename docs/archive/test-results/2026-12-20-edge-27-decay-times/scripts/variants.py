# SPDX-License-Identifier: GPL-2.0-or-later
"""Self-consistency: a time reported for a cut, faded or noisy copy of a response must agree
with the time of the response itself."""
import sys, os, pickle, collections
sys.path.insert(0, '/tmp/research')
import numpy as np, soundfile as sf
from harness import write_wav, run_many

def schroeder_db(x):
    e = np.cumsum((x.astype(float) ** 2)[::-1])[::-1]
    onset = int(np.argmax(np.abs(x) >= 0.1 * np.max(np.abs(x))))
    return 10 * np.log10(np.maximum(e / e[onset], 1e-30)), onset

def variants(x, rate, rng):
    db, onset = schroeder_db(x)
    for cut in (15, 20, 25, 30, 35, 40, 45, 50, 55, 60):
        below = np.nonzero(db[onset:] < -cut)[0]
        if len(below) == 0 or onset + below[0] >= len(x) - 2:
            continue
        n = onset + below[0]
        yield f'cut{cut}', x[:n]
        y = x[:n].copy()
        k = max(n // 10, 2)
        y[-k:] *= np.linspace(1, 0, k)
        yield f'fade{cut}', y
    peak_block = max(np.mean(x[i:i + rate // 100] ** 2) for i in range(0, len(x), rate // 100))
    for depth in (25, 30, 35, 40, 45, 50, 55, 60, 70):
        yield f'noise{depth}', x + np.sqrt(peak_block * 10 ** (-depth / 10)) * rng.standard_normal(len(x))

def main(sources, out, tag):
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(1)
    jobs = []
    for src in sources:
        x, rate = sf.read(src)
        base = os.path.basename(src)[:-4]
        jobs.append((src, dict(source=base, variant='original')))
        for name, y in variants(x, rate, rng):
            path = f'{out}/{base}__{name}.wav'
            write_wav(path, rate, y)
            jobs.append((path, dict(source=base, variant=name)))
    rows = run_many(jobs)
    pickle.dump(rows, open(f'/tmp/research/variants_{tag}.pkl', 'wb'))
    print(len(jobs), 'files', len(rows), 'rows')

if __name__ == '__main__':
    tag = sys.argv[1]
    main([l.strip() for l in open(sys.argv[2])], f'/tmp/research/var_{tag}', tag)
