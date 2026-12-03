#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Windows installer's moduleinfo.json reader (REL-31), on every platform.

It reads with the VST3 SDK's parser: status 0 and the module's version for a
file naming Convolver's processor class, 1 for another product's file, 2 for
anything else. With --bundle, it also reads the bundle's own moduleinfo.json.

Usage: moduleinfo_reader_tests.py READER [--bundle BUNDLE --version VERSION]
"""

import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

from moduleinfo_fixture import commented_text, module_info, sdk_text

ROOT = Path(__file__).resolve().parents[2]
CID = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))['vst3']['processor_class_id']


def read(reader, path, cid=CID):
    result = subprocess.run([str(reader), str(path), cid], capture_output=True, timeout=30, check=False)
    return result.returncode, result.stdout.decode('utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reader', type=Path)
    parser.add_argument('--bundle', type=Path)
    parser.add_argument('--version')
    args = parser.parse_args()
    failures = []

    def expect(name, actual, wanted):
        if actual != wanted:
            failures.append(f'{name}: {actual!r}, expected {wanted!r}')

    if args.bundle:
        # As moduleinfotool wrote it for this build, trailing commas included.
        info = args.bundle / 'Contents/Resources/moduleinfo.json'
        expect('this build', read(args.reader, info), (0, args.version))
    with tempfile.TemporaryDirectory(prefix='convolver-moduleinfo-') as temporary:
        root = Path(temporary)
        cases = [
            # Layouts the installer must read, each with a class version that
            # would change its decision if it were read as the module's.
            ('SDK layout', sdk_text(module_info('0.0.1', CID, class_version='999.0.0')), (0, '0.0.1')),
            (
                'compact, classes first',
                json.dumps(
                    module_info('0.0.1', CID, class_version='999.0.0', classes_first=True), separators=(',', ':')
                ),
                (0, '0.0.1'),
            ),
            (
                'JSON5 comments',
                commented_text(module_info('0.0.1', CID, class_version='999.0.0'), '0.0.1'),
                (0, '0.0.1'),
            ),
            ('newer', sdk_text(module_info('999.0.0', CID)), (0, '999.0.0')),
            # Hand-edited: hosts read a class ID in either case.
            ('lower-case class ID', sdk_text(module_info('0.0.1', CID.lower())), (0, '0.0.1')),
            # Another product's module: left alone by the installer.
            ('another class', sdk_text(module_info('0.0.1', '0' * 32)), (1, '')),
            # Neither ours nor another's for certain: the installer leaves it and says so.
            ('no version', sdk_text(module_info(None, CID)), (2, '')),
            ('no version, classes first', sdk_text(module_info(None, CID, classes_first=True)), (2, '')),
            ('number version', json.dumps({**module_info('0.0.1', CID), 'Version': 1}), (2, '')),
            ('not JSON', 'Convolver 0.0.1', (2, '')),
            ('empty', '', (2, '')),
            ('unknown key', json.dumps({**module_info('0.0.1', CID), 'Extra': 1}), (2, '')),
        ]
        cases += [
            (f'malformed version {version!r}', sdk_text(module_info(version, CID)), (2, ''))
            for version in ('0..1', '.1', '1.', '1.a', '', ' 1.0', '1.0 ')
        ]
        for index, (name, text, wanted) in enumerate(cases):
            path = root / f'{index}.json'
            path.write_text(text, encoding='utf-8')
            expect(name, read(args.reader, path), wanted)
        expect('missing file', read(args.reader, root / 'missing.json'), (2, ''))
        expect('a folder', read(args.reader, root), (2, ''))
        # An account folder outside the ANSI code page (Windows' wide entry point).
        unicode_folder = root / 'Jürgen Ωmega' / 'Convolver.vst3'
        unicode_folder.mkdir(parents=True)
        (unicode_folder / 'moduleinfo.json').write_text(sdk_text(module_info('0.0.1', CID)), encoding='utf-8')
        expect('non-ASCII path', read(args.reader, unicode_folder / 'moduleinfo.json'), (0, '0.0.1'))
        usage = subprocess.run([str(args.reader)], capture_output=True, timeout=30, check=False)
        expect('no arguments', usage.returncode, 2)
    if failures:
        print('\n'.join(failures), file=sys.stderr)
        return 1
    print(f'moduleinfo reader: {len(cases) + 4 + bool(args.bundle)} cases passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
