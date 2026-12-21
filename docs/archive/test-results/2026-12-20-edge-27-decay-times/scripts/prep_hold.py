# SPDX-License-Identifier: GPL-2.0-or-later
import sys, os, glob, re, pickle
sys.path.insert(0, '/tmp/research')
import numpy as np, soundfile as sf, scipy.io
from harness import write_wav
out = '/tmp/research/hold'
jobs = []
os.makedirs(f'{out}/dechorate', exist_ok=True)
for src in sorted(glob.glob('/tmp/hold/dechorate/*.wav')):
    base = os.path.basename(src)[:-4]
    room = base.split('_')[0]
    jobs.append((src, dict(dataset='dechorate', room=room, name=base)))
for src in sorted(glob.glob('/tmp/hold/arni/*.wav')):
    m = re.match(r'IR_numClosed_(\d+)_numComb_(\d+)_mic_(\d+)_sweep_(\d+)', os.path.basename(src))
    jobs.append((src, dict(dataset='arni', room=f'comb{m[2]}', name=os.path.basename(src)[:-4], mic=int(m[3]), sweep=int(m[4]), closed=int(m[1]))))
os.makedirs(f'{out}/upv', exist_ok=True)
for src in sorted(glob.glob('/tmp/hold/upv/**/*_RIR.mat', recursive=True)):
    h = scipy.io.loadmat(src)['h_ctrl']
    base = os.path.basename(src)[:-8]
    room = src.split('/')[4].replace('_mat', '') + '_' + base.split('_')[1]
    for s in (0, 4):
        for r in range(0, h.shape[2], max(1, h.shape[2] // 7)):
            if s >= h.shape[1]: continue
            path = f'{out}/upv/{room}_{base}_s{s}_r{r}.wav'
            x = h[:, s, r]
            write_wav(path, 44100, x / max(np.max(np.abs(x)), 1e-30) * 0.5)
            jobs.append((path, dict(dataset='upv', room=room, name=f'{base}_s{s}_r{r}', file=base)))
os.makedirs(f'{out}/aachen', exist_ok=True)
for src in sorted(glob.glob('/tmp/hold/aachen/**/*.wav', recursive=True)):
    x, rate = sf.read(src, always_2d=True)
    base = os.path.basename(src)[:-4]
    path = f'{out}/aachen/{base}.wav'
    write_wav(path, rate, x[:, 0])  # W: the omnidirectional channel.
    jobs.append((path, dict(dataset='aachen', room=base.split('-')[0], name=base)))
pickle.dump(jobs, open('/tmp/research/hold_jobs.pkl', 'wb'))
import collections
print(collections.Counter(j[1]['dataset'] for j in jobs))
