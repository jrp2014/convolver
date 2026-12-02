# SPDX-License-Identifier: GPL-2.0-or-later
"""The release compile-option record and its check, together (REL-29).

A small CMake project, laid out like the package's targets, is configured
as candidate.py configures a candidate: asking CMake's file API for its
code model first. verify_artifact.py then reads what the compiler gets for
Release in the packaged target ("convolver") and everything it is built
from, and checks it, as the candidate's sealing does. Each case adds one
way an option can reach the compiler: the check refuses or accepts what
the compiler gets, whatever the CMake that put it there looks like.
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
add_library(convolver_core STATIC portable/kernels.cpp portable/kernels_avx2.cpp)
set_source_files_properties(portable/kernels.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
set_source_files_properties(portable/kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma;-ffp-contract=off")
add_library(Convolver::core ALIAS convolver_core)
add_executable(convolver cli.cpp)
target_link_libraries(convolver PRIVATE Convolver::core)
{case}
"""
SUBDIRECTORY = """
set(CMAKE_CXX_FLAGS_RELEASE "${{CMAKE_CXX_FLAGS_RELEASE}} {flags}")
add_library(sdk STATIC sdk.cpp)
add_library(headers INTERFACE IMPORTED)
set_target_properties(headers PROPERTIES INTERFACE_COMPILE_OPTIONS "{imported}")
target_link_libraries(sdk PRIVATE headers)
"""
HIDDEN = ['add_library(hidden STATIC objects.cpp)', 'target_compile_options(hidden PRIVATE -mavx512f)']
OBJECTS = ['set_source_files_properties(objects.cpp PROPERTIES COMPILE_OPTIONS -mavx512f)']

# Each case: the CMake lines it adds, and the start of the scope Release's
# check names (a target and the first of a group of its sources).
REFUSED = {
    # jrp's review of #487: a library linked only in Release, which gives
    # AVX2 to every target that links it.
    'interface library linked in Release': (
        [
            'add_library(extra INTERFACE)',
            'target_compile_options(extra INTERFACE -mavx2)',
            'target_link_libraries(convolver PRIVATE $<$<CONFIG:Release>:extra>)',
        ],
        'convolver cli.cpp',
    ),
    'interface library linked by a library': (
        [
            'add_library(extra INTERFACE)',
            'target_compile_options(extra INTERFACE $<$<COMPILE_LANGUAGE:CXX>:-march=x86-64-v3>)',
            'target_link_libraries(convolver_core PUBLIC extra)',
        ],
        'convolver_core portable/kernels.cpp',
    ),
    # jrp's review of #487: a newer AVX name the check did not know.
    'AVX10': (['target_compile_options(convolver_core PRIVATE -mavx10.2-512)'], 'convolver_core portable/kernels.cpp'),
    'AVX2 in another source': (
        ['set_source_files_properties(portable/kernels.cpp PROPERTIES COMPILE_OPTIONS -mavx2)'],
        'convolver_core portable/kernels.cpp',
    ),
    'more than AVX2 in the kernels': (
        ['set_source_files_properties(portable/kernels_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-mavx512f")'],
        'convolver_core portable/kernels_avx2.cpp',
    ),
    'target COMPILE_FLAGS': (['set_target_properties(convolver PROPERTIES COMPILE_FLAGS -mfma)'], 'convolver cli.cpp'),
    'directory definitions': (['add_definitions(-mavx512f)'], 'convolver cli.cpp'),
    'quoted SHELL: group': (['target_compile_options(convolver PRIVATE "SHELL:\\"-mavx512f\\"")'], 'convolver cli.cpp'),
    'C only': (
        [
            'add_library(fft STATIC fft.c)',
            'target_compile_options(fft PRIVATE $<$<COMPILE_LANGUAGE:C>:-mavx2>)',
            'target_link_libraries(convolver_core PRIVATE fft)',
        ],
        'fft fft.c',
    ),
    'OBJECT library': (
        [
            'add_library(objects OBJECT objects.cpp)',
            'target_compile_options(objects PRIVATE -mfma)',
            'target_sources(convolver PRIVATE $<TARGET_OBJECTS:objects>)',
        ],
        'objects objects.cpp',
    ),
    'OBJECT library in Release': (
        [
            'add_library(objects OBJECT objects.cpp)',
            'target_compile_options(objects PRIVATE -mfma)',
            'target_sources(convolver PRIVATE $<$<CONFIG:Release>:$<TARGET_OBJECTS:objects>>)',
        ],
        'objects objects.cpp',
    ),
    # The independent review of 70716f5: a library reached only through
    # another library's interface links.
    'library linked by an interface link': (
        [*HIDDEN, 'target_link_libraries(convolver_core INTERFACE hidden)'],
        'hidden objects.cpp',
    ),
    'library behind an interface library': (
        [
            *HIDDEN,
            'add_library(wrap INTERFACE)',
            'target_link_libraries(wrap INTERFACE hidden)',
            'target_link_libraries(convolver PRIVATE wrap)',
        ],
        'hidden objects.cpp',
    ),
    'source added in Release': (
        [*OBJECTS, 'target_sources(convolver PRIVATE $<$<CONFIG:Release>:${CMAKE_CURRENT_SOURCE_DIR}/objects.cpp>)'],
        'convolver objects.cpp',
    ),
    'interface library source': (
        [
            *OBJECTS,
            'add_library(sources INTERFACE)',
            'target_sources(sources INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/objects.cpp)',
            'target_link_libraries(convolver PRIVATE sources)',
        ],
        'convolver objects.cpp',
    ),
    'generated source': (
        [
            'add_custom_command(OUTPUT generated.cpp COMMAND ${CMAKE_COMMAND} -E copy objects.cpp generated.cpp)',
            'target_sources(convolver PRIVATE generated.cpp)',
            'set_source_files_properties(generated.cpp PROPERTIES COMPILE_OPTIONS -mavx512f)',
        ],
        'convolver ',
    ),
    'Release flags of a subdirectory': (
        ['add_subdirectory(sub)', 'target_link_libraries(convolver PRIVATE sdk)'],
        'sdk sub/sdk.cpp',
    ),
    # Imported in a subdirectory, so not a target the top level can see.
    'imported library of a subdirectory': (
        ['add_subdirectory(sub)', 'target_link_libraries(convolver PRIVATE sdk)'],
        'sdk sub/sdk.cpp',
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
        'add_library(debug_code STATIC objects.cpp)',
        'target_compile_options(debug_code PRIVATE -march=native)',
        'target_link_libraries(convolver PRIVATE $<$<CONFIG:Debug>:debug_only> $<$<CONFIG:Debug>:debug_code>)',
    ],
    'portable options': [
        'target_compile_options(convolver PRIVATE -O3 -mtune=generic -msse2 "SHELL:-include cstdio")',
        'set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -march=native")',
    ],
    # Built, but not into the package.
    'a target the package is not built from': [*HIDDEN],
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
        (source / 'CMakeLists.txt').write_text(PROJECT.format(case='\n'.join(case)), encoding='utf-8')
        flags, imported = subdirectory
        (source / 'sub/CMakeLists.txt').write_text(
            SUBDIRECTORY.format(flags=flags, imported=imported), encoding='utf-8'
        )
        self.verifier.request_compile_options(build)
        options = generator() or [f'-DCMAKE_BUILD_TYPE={configuration}']
        configured = subprocess.run(
            ['cmake', '-S', str(source), '-B', str(build), *options], capture_output=True, text=True, check=False
        )
        self.assertEqual(configured.returncode, 0, configured.stdout + configured.stderr)
        return self.verifier.recorded_compile_options(build, configuration, ['convolver'])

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
                with self.assertRaisesRegex(ValueError, f'on {re.escape(scope)}'):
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
        self.assertIn('-march=native -mavx2', recorded['convolver cli.cpp'])
        self.assertIn('-march=native', recorded['debug_code objects.cpp'])

    def test_nothing_recorded_is_refused(self):
        with tempfile.TemporaryDirectory() as temporary, self.assertRaisesRegex(ValueError, 'no file API reply'):
            self.verifier.recorded_compile_options(Path(temporary), 'Release', ['convolver'])

    def test_a_packaged_target_missing_from_the_model_is_refused(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            self.record([], folder)
            with self.assertRaisesRegex(ValueError, 'not in the CMake code model: convolver_vst3'):
                self.verifier.recorded_compile_options(folder / 'build', 'Release', ['convolver', 'convolver_vst3'])


if __name__ == '__main__':
    unittest.main()
