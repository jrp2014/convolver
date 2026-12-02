# SPDX-License-Identifier: GPL-2.0-or-later
"""The release compile-option record and its check, together (REL-29).

A small CMake project, laid out like the package's targets, records its
options with cmake/ConvolverCompileOptions.cmake, and verify_artifact.py
reads and checks them, as candidate.py's sealing does. Each case adds one
way an option can reach the compiler: what the compiler gets for Release
is refused or accepted, whatever the CMake that put it there looks like.
"""

import importlib.util
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
SPEC = importlib.util.spec_from_file_location('verify_artifact', ROOT / 'scripts/release/verify_artifact.py')

PROJECT = """
cmake_minimum_required(VERSION 3.20)
project(fixture C CXX)
include("{module}")
add_library(convolver_core STATIC portable/kernels.cpp portable/kernels_avx2.cpp)
set_source_files_properties(portable/kernels.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
set_source_files_properties(portable/kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma;-ffp-contract=off")
add_library(Convolver::core ALIAS convolver_core)
add_executable(convolver cli.cpp)
target_link_libraries(convolver PRIVATE Convolver::core)
{case}
convolver_record_compile_options("${{CMAKE_BINARY_DIR}}/release-compile-options" convolver)
"""
SUBDIRECTORY = """
set(CMAKE_CXX_FLAGS_RELEASE "${{CMAKE_CXX_FLAGS_RELEASE}} {flags}")
add_library(sdk STATIC sdk.cpp)
add_library(headers INTERFACE IMPORTED)
set_target_properties(headers PROPERTIES INTERFACE_COMPILE_OPTIONS "{imported}")
target_link_libraries(sdk PRIVATE headers)
"""

# Each case: the CMake lines it adds, and the scope Release's check names.
REFUSED = {
    # jrp's review of #487: a library linked only in Release, which gives
    # AVX2 to every target that links it.
    'interface library linked in Release': (
        [
            'add_library(extra INTERFACE)',
            'target_compile_options(extra INTERFACE -mavx2)',
            'target_link_libraries(convolver PRIVATE $<$<CONFIG:Release>:extra>)',
        ],
        'convolver',
    ),
    'interface library linked by a library': (
        [
            'add_library(extra INTERFACE)',
            'target_compile_options(extra INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-march=x86-64-v3>)',
            'target_link_libraries(convolver_core PUBLIC extra)',
        ],
        'convolver_core',
    ),
    # jrp's review of #487: a newer AVX name the check did not know.
    'AVX10': (['target_compile_options(convolver_core PRIVATE -mavx10.2-512)'], 'convolver_core'),
    'AVX2 in another source': (
        ['set_source_files_properties(portable/kernels.cpp PROPERTIES COMPILE_OPTIONS -mavx2)'],
        'convolver_core portable/kernels.cpp',
    ),
    'more than AVX2 in the kernels': (
        ['set_source_files_properties(portable/kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-mavx512f")'],
        'convolver_core portable/kernels_avx2.cpp',
    ),
    'target COMPILE_FLAGS': (['set_target_properties(convolver PROPERTIES COMPILE_FLAGS -mfma)'], 'convolver'),
    'C only': (
        [
            'add_library(fft STATIC fft.c)',
            'target_compile_options(fft PRIVATE $<$<COMPILE_LANGUAGE:C>:-mavx2>)',
            'target_link_libraries(convolver_core PRIVATE fft)',
        ],
        'fft',
    ),
    'OBJECT library': (
        [
            'add_library(objects OBJECT objects.cpp)',
            'target_compile_options(objects PRIVATE -mfma)',
            'target_sources(convolver PRIVATE $<TARGET_OBJECTS:objects>)',
        ],
        'objects',
    ),
    'Release flags of a subdirectory': (
        ['add_subdirectory(sub)', 'target_link_libraries(convolver PRIVATE sdk)'],
        'directory sub',
    ),
    # Imported in a subdirectory, so not a target the top level can see.
    'imported library of a subdirectory': (
        ['add_subdirectory(sub)', 'target_link_libraries(convolver PRIVATE sdk)'],
        'sdk',
    ),
}
# The CMake lines of builds the check accepts.
ACCEPTED = {
    'the package as it is': [],
    # jrp's review of #487: Debug's options are not Release's.
    'processor options for Debug only': [
        'target_compile_options(convolver PRIVATE $<$<CONFIG:Debug>:-march=native>)',
        'set_source_files_properties(cli.cpp PROPERTIES COMPILE_OPTIONS $<$<CONFIG:Debug>:-mavx2>)',
        'add_library(debug_only INTERFACE)',
        'target_compile_options(debug_only INTERFACE -mavx2)',
        'target_link_libraries(convolver PRIVATE $<$<CONFIG:Debug>:debug_only>)',
    ],
    'portable options': [
        'target_compile_options(convolver PRIVATE -O3 -mtune=generic -msse2 "SHELL:-include cstdio")',
        'set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -march=native")',
    ],
}


def generator():
    """Ninja Multi-Config records Release and Debug from one configuration,
    as Visual Studio and Xcode do; otherwise one configuration at a time."""
    return ['-G', 'Ninja Multi-Config'] if shutil.which('ninja') else []


@unittest.skipUnless(shutil.which('cmake'), 'needs CMake')
class CompileOptions(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.verifier = importlib.util.module_from_spec(SPEC)
        SPEC.loader.exec_module(cls.verifier)

    def record(self, case, folder, configuration='Release', subdirectory=('', '')):
        """Configure the project with one case and read what it records."""
        source, build = folder / 'source', folder / 'build'
        (source / 'portable').mkdir(parents=True)
        (source / 'sub').mkdir()
        for name in ('cli.cpp', 'portable/kernels.cpp', 'portable/kernels_avx2.cpp', 'objects.cpp', 'sub/sdk.cpp'):
            (source / name).write_text('int f() { return 0; }\n', encoding='utf-8')
        (source / 'fft.c').write_text('int g(void) { return 0; }\n', encoding='utf-8')
        module = (ROOT / 'cmake/ConvolverCompileOptions.cmake').as_posix()
        (source / 'CMakeLists.txt').write_text(PROJECT.format(module=module, case='\n'.join(case)), encoding='utf-8')
        flags, imported = subdirectory
        (source / 'sub/CMakeLists.txt').write_text(
            SUBDIRECTORY.format(flags=flags, imported=imported), encoding='utf-8'
        )
        options = generator() or [f'-DCMAKE_BUILD_TYPE={configuration}']
        configured = subprocess.run(
            ['cmake', '-S', str(source), '-B', str(build), *options], capture_output=True, text=True, check=False
        )
        self.assertEqual(configured.returncode, 0, configured.stdout + configured.stderr)
        return self.verifier.recorded_compile_options(build / 'release-compile-options', configuration)

    def check(self, recorded):
        build = {'configuration': 'Release', 'flags': '-O3 -DNDEBUG', 'compile_options': recorded}
        self.verifier.check_build_flags(build)

    def test_refused(self):
        subdirectories = {
            'Release flags of a subdirectory': ('-march=x86-64-v3', ''),
            'imported library of a subdirectory': ('', '-mbmi2'),
        }
        for name, (case, scope) in REFUSED.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as temporary:
                recorded = self.record(case, Path(temporary), subdirectory=subdirectories.get(name, ('', '')))
                with self.assertRaisesRegex(ValueError, f'on {re.escape(scope)}:'):
                    self.check(recorded)

    def test_accepted(self):
        for name, case in ACCEPTED.items():
            with self.subTest(name), tempfile.TemporaryDirectory() as temporary:
                recorded = self.record(case, Path(temporary))
                self.check(recorded)
                self.assertIn('-mavx2 -mfma', recorded['convolver_core portable/kernels_avx2.cpp'])

    def test_debug_records_its_own_options(self):
        """What Release leaves out is in Debug's record, so the record is resolved, not missing."""
        with tempfile.TemporaryDirectory() as temporary:
            recorded = self.record(ACCEPTED['processor options for Debug only'], Path(temporary), 'Debug')
        self.assertIn('-march=native', recorded['convolver'])
        self.assertIn('-mavx2', recorded['convolver'])
        self.assertIn('-mavx2', recorded['convolver cli.cpp'])

    def test_nothing_recorded_is_refused(self):
        with tempfile.TemporaryDirectory() as temporary, self.assertRaisesRegex(ValueError, 'no Release compile'):
            self.verifier.recorded_compile_options(Path(temporary), 'Release')


if __name__ == '__main__':
    unittest.main()
