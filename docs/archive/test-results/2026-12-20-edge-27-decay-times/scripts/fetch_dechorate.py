# SPDX-License-Identifier: GPL-2.0-or-later
import sys, os
sys.path.insert(0,'/tmp/research')
import numpy as np, h5py
from rangefile import RangeFile
from harness import write_wav
out = '/tmp/hold/dechorate'; os.makedirs(out, exist_ok=True)
f = RangeFile('https://zenodo.org/api/records/4626590/files/dechorate.hdf5/content', block=1 << 18)
h = h5py.File(f, 'r')
for room in h.keys():
    for src in ('1', '4'):
        if src not in h[room]['rir']: continue
        for mic in ('1', '6', '11', '16', '21', '26'):
            if mic not in h[room]['rir'][src]: continue
            x = h[room]['rir'][src][mic][()].reshape(-1)
            write_wav(f'{out}/{room}_s{src}_m{mic}.wav', 48000, x / max(np.max(np.abs(x)), 1e-30) * 0.5)
    print(room, f'{f.fetched/1e6:.0f} MB', flush=True)
