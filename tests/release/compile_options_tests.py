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
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from concurrent.futures import ThreadPoolExecutor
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
        re.compile(r'convolver \S*generated\.cpp'),
    ),
    # The re-review of 4d6e724: a library given to the linker in a flag.
    # The link features are those of CMake 3.28's macOS and MSVC platforms.
    'whole archive as on macOS': (
        [
            *HIDDEN,
            'set(CMAKE_LINK_LIBRARY_USING_FORCE_LOAD "LINKER:-force_load <LIB_ITEM>")',
            'set(CMAKE_LINK_LIBRARY_USING_FORCE_LOAD_SUPPORTED TRUE)',
            'target_link_libraries(convolver PRIVATE $<LINK_LIBRARY:FORCE_LOAD,hidden>)',
        ],
        'hidden objects.cpp',
    ),
    'whole archive as with MSVC': (
        [
            *HIDDEN,
            'set(CMAKE_LINK_LIBRARY_USING_MSVC_WHOLE "/WHOLEARCHIVE:<LIBRARY>")',
            'set(CMAKE_LINK_LIBRARY_USING_MSVC_WHOLE_SUPPORTED TRUE)',
            'target_link_libraries(convolver PRIVATE $<LINK_LIBRARY:MSVC_WHOLE,hidden>)',
        ],
        'hidden objects.cpp',
    ),
    'library file in a linker flag': (
        [*HIDDEN, 'target_link_libraries(convolver PRIVATE "-Wl,$<TARGET_FILE:hidden>")'],
        'hidden objects.cpp',
    ),
    'library file in the link options': (
        [*HIDDEN, 'target_link_options(convolver PRIVATE $<TARGET_FILE:hidden>)'],
        'hidden objects.cpp',
    ),
    'library by -l name': (
        [*HIDDEN, 'target_link_libraries(convolver PRIVATE -L$<TARGET_FILE_DIR:hidden> -lhidden)'],
        'hidden objects.cpp',
    ),
    # The third review: other ways to name a library to the linker.
    'library by exact -l name': (
        [*HIDDEN, 'target_link_libraries(convolver PRIVATE -L$<TARGET_FILE_DIR:hidden> -l:libhidden.a)'],
        'hidden objects.cpp',
    ),
    'library by --library': (
        [*HIDDEN, 'target_link_options(convolver PRIVATE -L$<TARGET_FILE_DIR:hidden> -Wl,--library=hidden)'],
        'hidden objects.cpp',
    ),
    'library by Apple weak -l name': (
        [*HIDDEN, 'target_link_options(convolver PRIVATE -L$<TARGET_FILE_DIR:hidden> -Wl,-weak-lhidden)'],
        'hidden objects.cpp',
    ),
    'whole archive in MSVC dash spelling': (
        [*HIDDEN, 'target_link_options(convolver PRIVATE -WHOLEARCHIVE:$<TARGET_FILE:hidden>)'],
        'hidden objects.cpp',
    ),
    'library by file name in a link folder': (
        [
            *HIDDEN,
            'target_link_directories(convolver PRIVATE ${CMAKE_BINARY_DIR})',
            'target_link_libraries(convolver PRIVATE libhidden.a)',
        ],
        'hidden objects.cpp',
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
        cls.pool_dir = tempfile.TemporaryDirectory(prefix='convolver-compile-options-')
        cls.free_workspaces = {}
        cls.next_id = 0
        cls.lock = threading.Lock()

    @classmethod
    def tearDownClass(cls):
        cls.pool_dir.cleanup()

    def _borrow_workspace(self, configuration):
        """Borrow or create a warm (source, build, baseline_cache) workspace.

        Probing the C and C++ compilers once per worker instead of once per
        case keeps every CMake configure and file-API reply real while avoiding
        redundant compiler detection. With a multi-config generator, one
        workspace serves both Release and Debug.
        """
        cls = type(self)
        pool_key = 'multi' if generator() else configuration
        with cls.lock:
            free = cls.free_workspaces.setdefault(pool_key, queue.Queue())
        try:
            return pool_key, free.get_nowait()
        except queue.Empty:
            pass
        with cls.lock:
            index = cls.next_id
            cls.next_id += 1
        folder = Path(cls.pool_dir.name) / f'w{index}-{pool_key}'
        source, build, baseline = folder / 'source', folder / 'build', folder / 'CMakeCache.baseline'
        (source / 'portable').mkdir(parents=True, exist_ok=True)
        (source / 'sub').mkdir()
        for name in ('cli.cpp', 'portable/kernels.cpp', 'portable/kernels_avx2.cpp', 'objects.cpp', 'sub/sdk.cpp'):
            (source / name).write_text('int f() { return 0; }\n', encoding='utf-8')
        (source / 'fft.c').write_text('int g(void) { return 0; }\n', encoding='utf-8')
        (source / 'CMakeLists.txt').write_text(PROJECT.format(case=''), encoding='utf-8')
        (source / 'sub/CMakeLists.txt').write_text(SUBDIRECTORY.format(flags='', imported=''), encoding='utf-8')
        options = generator() or [f'-DCMAKE_BUILD_TYPE={configuration}']
        configured = subprocess.run(
            ['cmake', '-S', str(source), '-B', str(build), *options], capture_output=True, text=True, check=False
        )
        self.assertEqual(configured.returncode, 0, configured.stdout + configured.stderr)
        shutil.copyfile(build / 'CMakeCache.txt', baseline)
        return pool_key, (source, build, baseline)

    def _release_workspace(self, pool_key, workspace):
        type(self).free_workspaces[pool_key].put(workspace)

    def record(self, case, folder=None, configuration='Release', subdirectory=('', '')):
        """Configure the project with one case and read what it records."""
        borrowed = None
        if folder is None:
            borrowed = self._borrow_workspace(configuration)
            source, build, baseline = borrowed[1]
            shutil.copyfile(baseline, build / 'CMakeCache.txt')
            shutil.rmtree(build / '.cmake/api/v1/reply', ignore_errors=True)
        else:
            source, build = folder / 'source', folder / 'build'
            (source / 'portable').mkdir(parents=True, exist_ok=True)
            (source / 'sub').mkdir()
            for name in ('cli.cpp', 'portable/kernels.cpp', 'portable/kernels_avx2.cpp', 'objects.cpp', 'sub/sdk.cpp'):
                (source / name).write_text('int f() { return 0; }\n', encoding='utf-8')
            (source / 'fft.c').write_text('int g(void) { return 0; }\n', encoding='utf-8')
        try:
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
        finally:
            if borrowed is not None:
                self._release_workspace(*borrowed)

    def check(self, recorded):
        build = {'configuration': 'Release', 'flags': '-O3 -DNDEBUG', 'compile_options': recorded}
        self.verifier.check_build_flags(build)

    def test_refused(self):
        subdirectories = {
            'Release flags of a subdirectory': ('-march=x86-64-v3', ''),
            'imported library of a subdirectory': ('', '-mbmi2'),
        }

        def run_case(item):
            name, (case, scope) = item
            recorded = self.record(case, subdirectory=subdirectories.get(name, ('', '')))
            return name, scope, recorded

        workers = min(os.cpu_count() or 1, 6, len(REFUSED))
        with ThreadPoolExecutor(max_workers=workers) as pool:
            results = list(pool.map(run_case, REFUSED.items()))
        for name, scope, recorded in results:
            with self.subTest(name):
                pattern = scope.pattern if isinstance(scope, re.Pattern) else re.escape(scope)
                with self.assertRaisesRegex(ValueError, f'on {pattern}'):
                    self.check(recorded)

    def test_accepted(self):
        workers = min(os.cpu_count() or 1, 4, len(ACCEPTED))
        with ThreadPoolExecutor(max_workers=workers) as pool:
            results = list(pool.map(lambda item: (item[0], self.record(item[1])), ACCEPTED.items()))
        for name, recorded in results:
            with self.subTest(name):
                self.check(recorded)
                self.assertIn('-mavx2 -mfma', recorded['convolver_core portable/kernels_avx2.cpp'])

    def test_debug_records_its_own_options(self):
        """What Release leaves out is in Debug's record, so the record is resolved, not missing."""
        recorded = self.record(ACCEPTED['processor options for Debug only'], configuration='Debug')
        self.assertIn('-march=native -mavx2', recorded['convolver cli.cpp'])
        self.assertIn('-march=native', recorded['debug_code objects.cpp'])

    def test_a_prebuilt_object_is_refused(self):
        """Code compiled outside the build, with options nobody can see."""
        pool_key, workspace = self._borrow_workspace('Release')
        source, build, baseline = workspace
        prebuilt = source / 'prebuilt.o'
        try:
            prebuilt.write_bytes(b'')
            shutil.copyfile(baseline, build / 'CMakeCache.txt')
            shutil.rmtree(build / '.cmake/api/v1/reply', ignore_errors=True)
            case = ['target_sources(convolver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/prebuilt.o)']
            (source / 'CMakeLists.txt').write_text(PROJECT.format(case='\n'.join(case)), encoding='utf-8')
            (source / 'sub/CMakeLists.txt').write_text(SUBDIRECTORY.format(flags='', imported=''), encoding='utf-8')
            self.verifier.request_compile_options(build)
            options = generator() or ['-DCMAKE_BUILD_TYPE=Release']
            configured = subprocess.run(
                ['cmake', '-S', str(source), '-B', str(build), *options], capture_output=True, text=True, check=False
            )
            self.assertEqual(configured.returncode, 0, configured.stdout + configured.stderr)
            with self.assertRaisesRegex(ValueError, r'convolver: no target makes \S*prebuilt\.o'):
                self.verifier.recorded_compile_options(build, 'Release', ['convolver'])
        finally:
            prebuilt.unlink(missing_ok=True)
            self._release_workspace(pool_key, workspace)

    def test_nothing_recorded_is_refused(self):
        with tempfile.TemporaryDirectory() as temporary, self.assertRaisesRegex(ValueError, 'no file API reply'):
            self.verifier.recorded_compile_options(Path(temporary), 'Release', ['convolver'])

    def test_a_packaged_target_missing_from_the_model_is_refused(self):
        pool_key, workspace = self._borrow_workspace('Release')
        source, build, baseline = workspace
        try:
            shutil.copyfile(baseline, build / 'CMakeCache.txt')
            shutil.rmtree(build / '.cmake/api/v1/reply', ignore_errors=True)
            (source / 'CMakeLists.txt').write_text(PROJECT.format(case=''), encoding='utf-8')
            (source / 'sub/CMakeLists.txt').write_text(SUBDIRECTORY.format(flags='', imported=''), encoding='utf-8')
            self.verifier.request_compile_options(build)
            options = generator() or ['-DCMAKE_BUILD_TYPE=Release']
            configured = subprocess.run(
                ['cmake', '-S', str(source), '-B', str(build), *options], capture_output=True, text=True, check=False
            )
            self.assertEqual(configured.returncode, 0, configured.stdout + configured.stderr)
            with self.assertRaisesRegex(ValueError, 'not in the CMake code model: convolver_vst3'):
                self.verifier.recorded_compile_options(build, 'Release', ['convolver', 'convolver_vst3'])
        finally:
            self._release_workspace(pool_key, workspace)


class VisualStudioModel(unittest.TestCase):
    """Visual Studio's code model, as the Windows candidate's (4d6e724) gave it:
    an OBJECT library's objects named for every configuration at once."""

    def model(self, folder, objects):
        reply = folder / 'build/.cmake/api/v1/reply'
        reply.mkdir(parents=True)
        targets = {
            'convolver_io': {
                'type': 'SHARED_LIBRARY',
                'paths': {'build': '.', 'source': '.'},
                'sources': [
                    {'path': 'portable/io.cpp', 'compileGroupIndex': 0},
                    {'path': f'{folder.as_posix()}/build/{objects}'},
                ],
                'compileGroups': [{'sourceIndexes': [0], 'compileCommandFragments': [{'fragment': '/O2 /Ob2'}]}],
                'link': {'commandFragments': [{'fragment': 'kernel32.lib', 'role': 'libraries'}]},
                'artifacts': [{'path': 'Release/convolver_io.dll'}],
            },
            'convolver_configuration_objects': {
                'type': 'OBJECT_LIBRARY',
                'paths': {'build': '.', 'source': '.'},
                'sources': [{'path': 'portable/config.cpp', 'compileGroupIndex': 0}],
                'compileGroups': [
                    {'sourceIndexes': [0], 'compileCommandFragments': [{'fragment': '/O2 /Ob2 /arch:AVX2'}]}
                ],
                'artifacts': [{'path': 'convolver_configuration_objects.dir/Release/config.obj'}],
            },
        }
        entries = []
        for name, target in targets.items():
            (reply / f'target-{name}.json').write_text(json.dumps({'name': name, **target}), encoding='utf-8')
            entries.append({'name': name, 'jsonFile': f'target-{name}.json'})
        model = {
            'paths': {'build': f'{folder.as_posix()}/build'},
            'configurations': [{'name': 'Release', 'targets': entries}],
        }
        (reply / 'codemodel-v2.json').write_text(json.dumps(model), encoding='utf-8')
        responses = {'responses': [{'kind': 'codemodel', 'jsonFile': 'codemodel-v2.json'}]}
        index = {'reply': {'client-convolver': {'query.json': responses}}}
        (reply / 'index-1.json').write_text(json.dumps(index), encoding='utf-8')
        return folder

    def test_objects_named_for_every_configuration(self):
        verifier = importlib.util.module_from_spec(SPEC)
        SPEC.loader.exec_module(verifier)
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            self.model(folder, 'convolver_configuration_objects.dir/$(Configuration)/config.obj')
            recorded = verifier.recorded_compile_options(folder / 'build', 'Release', ['convolver_io'])
        self.assertEqual(recorded['convolver_configuration_objects portable/config.cpp'], '/O2 /Ob2 /arch:AVX2')

    def test_an_object_no_target_makes_is_refused(self):
        verifier = importlib.util.module_from_spec(SPEC)
        SPEC.loader.exec_module(verifier)
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            self.model(folder, 'elsewhere.dir/Release/other.obj')
            with self.assertRaisesRegex(ValueError, 'convolver_io: no target makes .*other.obj'):
                verifier.recorded_compile_options(folder / 'build', 'Release', ['convolver_io'])


if __name__ == '__main__':
    unittest.main()
