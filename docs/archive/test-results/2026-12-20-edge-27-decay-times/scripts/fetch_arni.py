# SPDX-License-Identifier: GPL-2.0-or-later
import sys, zipfile, re, os, random, collections
sys.path.insert(0,'/tmp/research')
from rangefile import RangeFile
out = '/tmp/hold/arni'; os.makedirs(out, exist_ok=True)
rng = random.Random(27)
for name in ('0-5', '6-15', '16-25', '26-35', '36-45', '46-55'):
    f = RangeFile(f'https://zenodo.org/api/records/6985104/files/IR_Arni_upload_numClosed_{name}.zip/content')
    z = zipfile.ZipFile(f)
    combos = collections.defaultdict(list)
    for i in z.infolist():
        m = re.match(r'IR_numClosed_(\d+)_numComb_(\d+)_mic_(\d+)_sweep_(\d+)\.wav', i.filename)
        if m: combos[(int(m[1]), int(m[2]))].append(i.filename)
    keys = sorted(combos)
    # Six combinations a file, spread over the numbers of closed panels; every microphone, two sweeps.
    by_closed = collections.defaultdict(list)
    for k in keys: by_closed[k[0]].append(k)
    closed = sorted(by_closed)
    pick = [rng.choice(by_closed[c]) for c in closed[::max(1, len(closed) // 6)][:6]]
    for k in pick:
        for fn in sorted(combos[k]):
            if re.search(r'sweep_[12]\.wav', fn):
                with open(f'{out}/{fn}', 'wb') as dst: dst.write(z.read(fn))
    print(name, pick, f'{f.fetched/1e6:.0f} MB', flush=True)
