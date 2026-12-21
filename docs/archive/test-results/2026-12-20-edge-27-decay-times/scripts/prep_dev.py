# SPDX-License-Identifier: GPL-2.0-or-later
import sys, os, glob
sys.path.insert(0, '/tmp/research')
import numpy as np, h5py, soundfile as sf
from harness import write_wav
out = '/tmp/research/meas'
jobs = []
# Surrey real rooms: 37 azimuths x 2 ears, 48 kHz.
for room in ('Anechoic', 'Room_A', 'Room_B', 'Room_C', 'Room_D'):
    f = h5py.File(f'/tmp/data/RealRoomBRIRs/UniS_{room}_BRIR_48k.sofa', 'r')
    ir = f['Data.IR'][()]
    os.makedirs(f'{out}/surrey', exist_ok=True)
    for m in range(ir.shape[0]):
        for ear in range(2):
            path = f'{out}/surrey/{room}_{m:02}_{ear}.wav'
            write_wav(path, 48000, ir[m, ear])
            jobs.append((path, dict(dataset='surrey', room=room, name=f'{room}_{m:02}_{ear}')))
# Web Audio samples: a mix of measured rooms and synthetic effects; each channel on its own.
os.makedirs(f'{out}/webaudio', exist_ok=True)
for src in sorted(glob.glob('/tmp/data/web-audio-samples/src/sounds/impulse-responses/*.wav')):
    x, rate = sf.read(src, always_2d=True)
    base = os.path.basename(src)[:-4]
    for ch in range(x.shape[1]):
        path = f'{out}/webaudio/{base}_{ch}.wav'
        write_wav(path, rate, x[:, ch])
        jobs.append((path, dict(dataset='webaudio', room=base, name=f'{base}_{ch}')))
os.makedirs(f'{out}/openair', exist_ok=True)
for src in ('ir_sportscentre_omni', 'living_room_1'):
    x, rate = sf.read(f'/tmp/data/python-acoustics/tests/data/{src}.wav', always_2d=True)
    for ch in range(x.shape[1]):
        path = f'{out}/openair/{src}_{ch}.wav'
        write_wav(path, rate, x[:, ch])
        jobs.append((path, dict(dataset='openair', room=src, name=f'{src}_{ch}')))
import pickle
pickle.dump(jobs, open('/tmp/research/dev_jobs.pkl', 'wb'))
print(len(jobs))
