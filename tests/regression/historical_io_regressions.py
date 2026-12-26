#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise recovered descriptor/format helpers with a stub libsndfile boundary.

Compiles actual CWaveFileHandle, exception classes, SndFileFormat and tables.
The bundled libsndfile header supplies declarations and format constants; no
native Windows build, real descriptor I/O, or codec implementation is tested.
"""

import subprocess
import tempfile
from pathlib import Path

from harness_build import COMPILER, compile_harness

ROOT = Path(__file__).resolve().parents[2]


def fragments(wave, exception, tables):
    # Remove platform includes only; keep the complete libsndfile wrapper and
    # format helper. Adapt old MSVC exception specifications to modern C++.
    wave = wave[wave.index('class CWaveFileHandle') : wave.index('\n#else\n// Pull in Common DX classes')]
    exception = exception[exception.index('class convolutionException') : exception.index('\nclass filterException')]
    exception = exception.replace('virtual ~convolutionException()', 'virtual ~convolutionException() throw()')
    exception = exception.replace('virtual const char* what() const', 'virtual const char* what() const throw()')
    tables = '\n'.join(line for line in tables.splitlines() if not line.startswith('#include'))
    return exception + '\n' + wave + '\n' + tables


def main():
    sources = [
        (ROOT / 'historical/convolution' / name).read_text(encoding='latin-1')
        for name in ('wavefile.h', 'exception.h', 'wavefile.cpp')
    ]
    harness = Path(__file__).with_suffix('.cpp').read_text(encoding='utf-8')
    production = fragments(*sources)
    code = harness.replace('// INSERT_SOURCE', production)
    failures = 0
    cases = [
        'fd_raw',
        'fd_autodetect',
        'fd_write',
        'invalid_write',
        'open_failure',
        'diagnostics',
        'formats',
        'reject_formats',
        'path_compatibility',
        'default_handle',
        'stream_error',
        'explicit_close',
        'close_failure',
        'destructor_failure',
        'sync_failure',
        'sync_and_close_failure',
    ]
    with tempfile.TemporaryDirectory(prefix='convolver-historical-io-') as temp:
        source = Path(temp) / 'regressions.cpp'
        source.write_text(code, encoding='utf-8')
        # The harness uses C++11 conveniences; production must retain the older
        # language subset used by the historical Windows projects.
        compatibility = Path(temp) / 'compatibility.cpp'
        preamble = harness.split('// INSERT_SOURCE')[0]
        preamble = preamble.replace('#include <cstdint>', '').replace('uint32_t DWORD', 'unsigned long DWORD')
        compatibility.write_text(preamble + production, encoding='utf-8')
        subprocess.run(
            [COMPILER, '-std=c++98', '-fsyntax-only', '-I', str(ROOT / 'historical'), str(compatibility)], check=True
        )
        print('PASS production C++98 syntax', flush=True)
        tables_only = '\n'.join(line for line in sources[2].splitlines() if not line.startswith('#include'))
        compatibility.write_text(tables_only, encoding='utf-8')
        subprocess.run([COMPILER, '-std=c++98', '-fsyntax-only', str(compatibility)], check=True)
        print('PASS format tables disabled without LIBSNDFILE', flush=True)
        for build, options in [('debug', ['-D_DEBUG']), ('release', ['-DNDEBUG'])]:
            executable = Path(temp) / build
            compile_harness([source], executable, '-I', str(ROOT / 'historical'), *options)
            for case in cases:
                result = subprocess.run([str(executable), case], capture_output=True, text=True, check=False)
                print(f'{"PASS" if result.returncode == 0 else "FAIL"} {build}: {case}', flush=True)
                if result.returncode:
                    failures += 1
                    print(result.stdout + result.stderr, end='', flush=True)
    print(f'{len(cases) * 2 - failures}/{len(cases) * 2} cases passed')
    return bool(failures)


if __name__ == '__main__':
    raise SystemExit(main())
