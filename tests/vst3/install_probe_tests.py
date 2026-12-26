#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Windows installer's check for files in use (REL-55), on every platform.

Status 0 when Windows would let the installer remove every file named or
below a folder named (a missing path passes), 1 with the first file it would
not, 2 for a path it cannot examine or a command line it cannot read. On Windows the files are also held
as other programs hold them: open sharing only reading, as a reader or an
uninstaller does; mapped as a running program or a loaded library, which a
--movable file may be (the installer renames it, REL-54); and open sharing
everything, which never stops an upgrade. A folder after --whole is removed
whole, so a folder in it held as a program's working folder is, stops it
too; a read-only file is free, since the installer clears the attribute.

Usage: install_probe_tests.py PROBE
"""

import ctypes
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def probe(program, *arguments):
    result = subprocess.run([str(program), *map(str, arguments)], capture_output=True, timeout=60, check=False)
    # The installer reads it in the ANSI code page.
    return result.returncode, result.stdout.decode('mbcs' if sys.platform == 'win32' else 'utf-8')


class Held:
    """A file held open with the given sharing (1 read, 2 write, 4 delete),
    or mapped as a program image when image is set."""

    def __init__(self, path, share, *, image=False, folder=False):
        from ctypes import wintypes

        kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
        kernel32.CreateFileW.restype = wintypes.HANDLE
        kernel32.CreateFileW.argtypes = [
            wintypes.LPCWSTR,
            wintypes.DWORD,
            wintypes.DWORD,
            ctypes.c_void_p,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.HANDLE,
        ]
        kernel32.CreateFileMappingW.restype = wintypes.HANDLE
        kernel32.CreateFileMappingW.argtypes = [
            wintypes.HANDLE,
            ctypes.c_void_p,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.LPCWSTR,
        ]
        kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
        self.kernel32 = kernel32
        generic_read, generic_execute, open_existing = 0x80000000, 0x20000000, 3
        backup_semantics = 0x02000000  # Needed to open a folder.
        self.handle = kernel32.CreateFileW(
            str(path),
            generic_read | generic_execute,
            share,
            None,
            open_existing,
            backup_semantics if folder else 0,
            None,
        )
        if self.handle in (None, wintypes.HANDLE(-1).value):
            raise ctypes.WinError(ctypes.get_last_error())
        self.mapping = None
        if image:
            page_readonly, sec_image = 0x02, 0x1000000
            self.mapping = kernel32.CreateFileMappingW(self.handle, None, page_readonly | sec_image, 0, 0, None)
            if not self.mapping:
                error = ctypes.get_last_error()
                kernel32.CloseHandle(self.handle)
                raise ctypes.WinError(error)
            # A loaded library's file is closed; its image section stays.
            kernel32.CloseHandle(self.handle)
            self.handle = None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        for handle in (self.handle, self.mapping):
            if handle:
                self.kernel32.CloseHandle(handle)


def main():
    program = Path(sys.argv[1]).resolve()
    failures = []

    def expect(name, actual, wanted):
        if actual != wanted:
            failures.append(f'{name}: {actual!r}, expected {wanted!r}')

    with tempfile.TemporaryDirectory(prefix='convolver-probe-') as temporary:
        root = Path(temporary)
        bundle = root / 'Convolver ü.vst3'
        binary = bundle / 'Contents/x86_64-win/Convolver.vst3'
        binary.parent.mkdir(parents=True)
        binary.write_bytes(b'plugin')
        (bundle / 'Contents/Resources').mkdir()
        (bundle / 'Contents/Resources/moduleinfo.json').write_bytes(b'{}')
        tool = root / 'tool.exe'
        tool.write_bytes(b'tool')
        expect('nothing held', probe(program, bundle, tool, '--movable', tool), (0, ''))
        expect('missing paths', probe(program, root / 'missing', '--movable', root / 'missing.exe'), (0, ''))
        expect('no paths', probe(program), (0, ''))
        expect('--movable without a path', probe(program, '--movable')[0], 2)
        expect('--whole without a path', probe(program, tool, '--whole')[0], 2)
        expect('a whole folder', probe(program, '--whole', bundle), (0, ''))
        # A path that is there, or may be, but cannot be examined is not "missing".
        if sys.platform != 'win32':
            expect('an over-long name', probe(program, root / ('x' * 300)), (2, ''))
            loop = root / 'loop'
            loop.symlink_to('loop')
            expect('a path through a link to itself', probe(program, loop / 'file'), (2, ''))
        if sys.platform == 'win32':
            share_read, share_write, share_delete = 0x1, 0x2, 0x4
            with Held(binary, share_read):
                expect('a file in a folder held by a reader', probe(program, tool, bundle), (1, str(binary)))
                expect('a movable file held by a reader', probe(program, '--movable', binary), (1, str(binary)))
            with Held(binary, share_read | share_write | share_delete):
                expect('a file held sharing everything', probe(program, bundle), (0, ''))
            # A program working in a folder holds it as a command prompt does.
            folder = binary.parent
            with Held(folder, share_read | share_write, folder=True):
                expect('a held folder, removed whole', probe(program, '--whole', bundle), (1, str(folder)))
                expect('a held folder, files only', probe(program, bundle), (0, ''))
            with Held(bundle, share_read | share_write, folder=True):
                expect('the held folder itself', probe(program, '--whole', bundle), (1, str(bundle)))
            # Windows opens a read-only file for writing to nobody.
            read_only = 0x1
            kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
            if not kernel32.SetFileAttributesW(str(tool), read_only):
                raise ctypes.WinError(ctypes.get_last_error())
            try:
                expect('a read-only file', probe(program, tool), (0, ''))
                with Held(tool, share_read):
                    expect('a read-only file held by a reader', probe(program, tool), (1, str(tool)))
            finally:
                kernel32.SetFileAttributesW(str(tool), 0x80)
            # A program as Windows maps it to run it, or a host its library.
            image = root / 'program.exe'
            shutil.copyfile(program, image)
            with Held(image, share_read | share_delete, image=True):
                expect('a running program', probe(program, image), (1, str(image)))
                expect('a running program, movable', probe(program, '--movable', image), (0, ''))
            expect('released', probe(program, bundle, image), (0, ''))
    for failure in failures:
        print(failure)
    print('install probe: ' + ('failed' if failures else 'passed'))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
