#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Regenerate the committed fuzz seeds from the compatibility corpus.

Usage: make_seeds.py [OUTPUT_DIRECTORY]   (default: tests/fuzz/seeds)
Cases that share an input keep one copy of it, named after the first of them.
host_state seeds are produced by the C++ encoder and are kept as committed files.
"""

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'compatibility'))
import generate_fixtures as fixtures  # noqa: E402


def keep_new(path, seen):
    """Remove the seed just written if its folder already holds the same bytes."""
    key = (path.parent, path.read_bytes())
    if key in seen:
        path.unlink()
    seen.add(key)


def main(argv):
    out = Path(argv[1]) if len(argv) > 1 else HERE / 'seeds'
    manifest = fixtures.load_manifest()
    text_dir, list_dir, ir_dir = out / 'config_text', out / 'config_list', out / 'ir_file'
    for d in (text_dir, list_dir, ir_dir):
        d.mkdir(parents=True, exist_ok=True)
    seen = set()
    for case in manifest['cases']:
        texts = []
        for name, spec in sorted(case['files'].items()):
            if 'text' in spec:
                data = spec['text'].replace('{root}', '/fuzz').encode('utf-8')
                if spec.get('crlf'):
                    data = data.replace(b'\n', b'\r\n')
                if spec.get('bom'):
                    data = b'\xef\xbb\xbf' + data
                texts.append((name, data))
                path = text_dir / ('{}-{}'.format(case['id'], name.replace('/', '_')))
                path.write_bytes(data)
                keep_new(path, seen)
            elif 'rate' in spec:
                path = ir_dir / ('{}-{}'.format(case['id'], name.replace('/', '_')))
                fixtures.write_wav(path, spec['rate'], spec['channels'], spec['format'])
                keep_new(path, seen)
        if texts:
            # The filter first (as f0), other texts after, references renamed to f<i>.
            texts.sort(key=lambda t: t[0] != case['filter'])
            names = {n: f'f{i}' for i, (n, _) in enumerate(texts[:8])}
            blobs = []
            for _, text in texts[:8]:
                data = text
                for original, short in names.items():
                    data = data.replace(original.encode('utf-8'), short.encode())
                blobs.append(data)
            path = list_dir / case['id']
            path.write_bytes(b'\0'.join(blobs))
            keep_new(path, seen)
    print('wrote seeds to', out)


if __name__ == '__main__':
    main(sys.argv)
