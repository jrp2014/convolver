# SPDX-License-Identifier: GPL-2.0-or-later
import sys, zipfile, os
sys.path.insert(0,'/tmp/research')
from rangefile import RangeFile
out = '/tmp/hold/upv'; os.makedirs(out, exist_ok=True)
for name in ('Room_iTEAM_8G4C_mat', 'Room_Teleco_4D26_mat', 'Room_Teleco_4P13_mat'):
    f = RangeFile(f'https://zenodo.org/api/records/19371528/files/{name}.zip/content')
    z = zipfile.ZipFile(f)
    infos = z.infolist()
    with open(f'{out}/{name}.list.txt', 'w') as l:
        for i in infos: l.write(f'{i.filename}\t{i.file_size}\n')
    small = [i for i in infos if not i.is_dir() and not i.filename.endswith('_RIR.mat')]
    rirs = [i for i in infos if i.filename.endswith('_RIR.mat')]
    # Everything that is not a response (metadata, RT records), and three response files spread over the room.
    pick = small + [rirs[k] for k in sorted({0, len(rirs) // 2, len(rirs) - 1})]
    for i in pick:
        path = f'{out}/{i.filename}'
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as dst: dst.write(z.read(i.filename))
    print(name, len(rirs), 'response files; took', [i.filename for i in pick if i in rirs], f'{f.fetched/1e6:.0f} MB', flush=True)
