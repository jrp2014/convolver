# SPDX-License-Identifier: GPL-2.0-or-later
"""Reject dependency leaks, incorrect architecture and changed package bytes."""

import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
from contract import libsndfile_licence_problems, load_policy, macos_target, sha256, version_lines  # noqa: E402


class ArtifactTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = ROOT / 'scripts/release/verify_artifact.py'
        assert path.is_file(), 'runtime artifact verifier is missing'
        spec = importlib.util.spec_from_file_location('verify_artifact', path)
        cls.verifier = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.verifier)
        cls.policy = load_policy(ROOT / 'packaging/release-policy.json')

    @unittest.skipUnless(shutil.which('cmake'), 'needs CMake')
    def test_build_info_strings_are_escaped_json(self):
        # REL-52: release-build-info-<config>.json holds the compiler flags,
        # which may hold quotes and backslashes (-DNAME="a\\b" on Windows).
        # Script mode leaves generator expressions alone, so none is tested here.
        script = ROOT / 'cmake/ConvolverJson.cmake'
        values = ('/DWIN32 /D_WINDOWS /EHsc', '-DNAME="a\\b" -O3', 'tab\tnew\nreturn\rend', 'bell\x07', 'ü;x')
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / 'value.json'
            for value in values:
                subprocess.run(
                    ['cmake', f'-DVALUE={value}', f'-DOUTPUT={output}', '-P', script], check=True, capture_output=True
                )
                self.assertEqual(json.loads(output.read_text(encoding='utf-8')), {'value': value})

    @unittest.skipUnless(shutil.which('cmake'), 'needs CMake')
    def test_version_text_names_the_release_channel(self):
        # REL-26: the file the packaging writes (cmake/ConvolverVersionText.cmake)
        # says preview only for the preview channel, and the verifier holds
        # each staged package to its policy's channel.
        script = ROOT / 'cmake/ConvolverVersionText.cmake'
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for channel, other in (('developer-preview', 'production'), ('production', 'developer-preview')):
                subprocess.run(
                    [
                        'cmake',
                        '-DVERSION=1.2.3',
                        f'-DCHANNEL={channel}',
                        f'-DOUTPUT={root / "VERSION.txt"}',
                        '-P',
                        script,
                    ],
                    check=True,
                    capture_output=True,
                )
                text = (root / 'VERSION.txt').read_text(encoding='utf-8')
                self.assertEqual(text, '\n'.join(version_lines('1.2.3', channel)) + '\n')
                self.assertEqual('preview' in text.lower(), channel == 'developer-preview', text)
                self.verifier.check_version_text(root, '1.2.3', channel)
                with self.assertRaisesRegex(ValueError, 'does not suit the release channel'):
                    self.verifier.check_version_text(root, '1.2.3', other)
                with self.assertRaisesRegex(ValueError, 'does not start with'):
                    self.verifier.check_version_text(root, '1.2.4', channel)
            # Only the exact text: not a missing, empty or other second line.
            for text in ('Convolver 1.2.3\n', 'Convolver 1.2.3\n\n', 'Convolver 1.2.3\nBeta.\n'):
                (root / 'VERSION.txt').write_text(text, encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'does not suit the release channel'):
                    self.verifier.check_version_text(root, '1.2.3', 'production')

    def test_verify_refuses_a_package_sealed_for_another_channel(self):
        # REL-26 (jrp's review of 26b3e60): verify() checks VERSION.txt
        # against the manifest's channel, so the manifest's channel must be
        # the policy's: a manifest and text that agree with each other but
        # not with the policy are refused before anything is read.
        platform = self.policy['platforms'][0]
        manifest = {
            'schema': 1,
            'platform': platform['id'],
            'version': self.policy['version'],
            'backend': platform['backend'],
            'formats': platform['formats'],
        }
        other = 'production' if self.policy['channel'] != 'production' else 'developer-preview'
        with tempfile.TemporaryDirectory() as temporary:
            missing = Path(temporary) / 'missing-source.tar.gz'
            for channel in (other, None):
                sealed = {**manifest, 'channel': channel} if channel else manifest
                with self.assertRaisesRegex(ValueError, 'sealed for the release channel'):
                    self.verifier.verify(Path(temporary), sealed, self.policy, missing)
            # With the policy's channel it goes on to the source archive.
            with self.assertRaisesRegex(ValueError, 'corresponding-source archive is required'):
                self.verifier.verify(
                    Path(temporary), {**manifest, 'channel': self.policy['channel']}, self.policy, missing
                )

    def test_one_set_of_try_examples(self):
        shared = Path('examples/try')
        vst = Path('VST3/Convolver.vst3/Contents/Resources/Examples')
        au = Path('Components/Convolver.component/Contents/Resources/Examples')
        for windows, owner in ((False, shared), (True, vst)):
            with self.subTest(windows=windows), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                (root / shared).mkdir(parents=True)
                (root / shared / 'README.md').touch()
                (root / owner).mkdir(parents=True, exist_ok=True)
                with self.assertRaisesRegex(ValueError, 'missing'):
                    self.verifier.check_try_examples(root, windows=windows)
                for name in ('examples.json', 'echo.txt', 'reservoir.txt'):
                    (root / owner / name).touch()
                self.verifier.check_try_examples(root, windows=windows)
                for other in {shared, vst, au} - {owner}:
                    extra = root / other / 'reservoir' / 'extra.wav'
                    extra.parent.mkdir(parents=True)
                    extra.touch()
                    with self.assertRaisesRegex(ValueError, 'duplicate'):
                        self.verifier.check_try_examples(root, windows=windows)
                    extra.unlink()

    def test_licence_materials_for_libsndfile(self):
        # REL-1 (jrp, 5 December 2026): libsndfile's Apple ALAC code is
        # Apache-2.0, so every package holds the GPLv3 and Apache-2.0 texts and
        # Apple's attribution beside libsndfile's licence, and the plug-ins
        # built with libsndfile say GPL-3.0-or-later; the macOS VST3 does not.
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            licences = root / 'licenses'
            licences.mkdir()
            self.assertEqual(
                libsndfile_licence_problems(root, macos=False),
                [
                    'missing licence: licenses/libsndfile.txt',
                    'missing licence: licenses/GPL-3.0.txt',
                    'missing licence: licenses/Apache-2.0.txt',
                    'missing licence: licenses/Convolver-libsndfile.txt',
                ],
            )
            self.assertEqual(
                libsndfile_licence_problems(root, macos=False, dependencies=False),
                [
                    'missing licence: licenses/GPL-3.0.txt',
                    'missing licence: licenses/Apache-2.0.txt',
                    'missing licence: licenses/Convolver-libsndfile.txt',
                ],
            )
            (licences / 'libsndfile.txt').write_text('GNU LESSER GENERAL PUBLIC LICENSE\n', encoding='utf-8')
            (licences / 'GPL-3.0.txt').write_text(
                'GNU GENERAL PUBLIC LICENSE\nVersion 3, 29 June 2007\n', encoding='utf-8'
            )
            shutil.copyfile(ROOT / 'packaging/licenses/Apache-2.0.txt', licences / 'Apache-2.0.txt')
            (licences / 'Convolver-libsndfile.txt').write_text('no attribution\n', encoding='utf-8')
            self.assertEqual(
                libsndfile_licence_problems(root, macos=False),
                ['licenses/Convolver-libsndfile.txt lacks "ALAC code: Copyright (c) 2011 Apple Inc."'],
            )
            shutil.copyfile(ROOT / 'packaging/licenses/Convolver-libsndfile.txt', licences / 'Convolver-libsndfile.txt')
            self.assertEqual(libsndfile_licence_problems(root, macos=False), [])
            notice = root / 'VST3/Convolver.vst3/Contents/Resources/NOTICE.txt'
            notice.parent.mkdir(parents=True)
            notice.write_text('Convolver is licensed under GPL-2.0-or-later.\n', encoding='utf-8')
            self.assertEqual(libsndfile_licence_problems(root, macos=True), [])
            self.assertEqual(
                libsndfile_licence_problems(root, macos=False),
                ['VST3/Convolver.vst3/Contents/Resources/NOTICE.txt should say GPL-3.0-or-later outside macOS'],
            )
            notice.write_text('distributed under GPL-3.0-or-later\n', encoding='utf-8')
            self.assertEqual(libsndfile_licence_problems(root, macos=False), [])
            turtle = root / 'LV2/convolver.lv2/convolver.ttl'
            turtle.parent.mkdir(parents=True)
            turtle.write_text('doap:license <https://spdx.org/licenses/GPL-2.0-or-later> ;\n', encoding='utf-8')
            self.assertEqual(
                libsndfile_licence_problems(root, macos=False),
                ['the LV2 bundle does not give GPL-3.0-or-later as its licence'],
            )
            turtle.write_text('doap:license <https://spdx.org/licenses/GPL-3.0-or-later> ;\n', encoding='utf-8')
            # An installer's files, by package name, as the installer checks pass them.
            installed = {p.relative_to(root).as_posix(): str(p) for p in root.rglob('*') if p.is_file()}
            self.assertEqual(libsndfile_licence_problems(installed, macos=False), [])
            del installed['licenses/Apache-2.0.txt']
            self.assertEqual(
                libsndfile_licence_problems(installed, macos=False), ['missing licence: licenses/Apache-2.0.txt']
            )

    def test_nonportable_flags(self):
        kernels = 'convolver_core portable/kernels_avx2.cpp'
        build = {
            'configuration': 'Release',
            'flags': ' -O3 -DNDEBUG',
            'c_flags': ' -O3 -DNDEBUG',
            'compile_options': {'convolver_core': '-Wall -Wextra', kernels: '-mavx2 -mfma -ffp-contract=off'},
        }
        self.verifier.check_build_flags(build)
        # REL-29: what the AVX2 kernels' file is given by each compiler
        # (CMakeLists.txt), and what other builds may add without asking
        # more of the processor.
        for options in (
            '-Xarch_x86_64 -mavx2 -Xarch_x86_64 -mfma -Xarch_x86_64 -ffp-contract=off',
            '/arch:AVX2',
            '/arch:AVX2 /clang:-mfma',
            'SHELL:-mavx2 -mfma -ffp-contract=off',
        ):
            self.verifier.check_build_flags({**build, 'compile_options': {kernels: options}})
        for flags in (
            ' -O3 -mtune=generic -msse2 -mno-avx',
            '/O2 /Ob2 /DNDEBUG /arch:SSE2',
            '-O2 -mshared',
            '-arch x86_64 -arch arm64',
        ):
            self.verifier.check_build_flags({**build, 'flags': flags})
        nonportable = (
            '-march=native',
            '-mcpu=native',
            '-march=x86-64-v3',
            '-march=haswell',
            '-mavx2',
            '-mavx',
            '-mavx512f',
            '-mavx10.2-512',
            '-mavx10.1-256',
            '-mfma',
            '-mf16c',
            '-msse4.2',
            '-mpopcnt',
            '/arch:AVX',
            '/arch:AVX2',
            '/arch:avx512',
            '/arch:AVX10.1',
            '/clang:-mfma',
            '-Xarch_x86_64 -mavx2',
            '-arch:AVX2',
            '-mcx16',
            '-msahf',
            '-madx',
            '-mrdrnd',
            '-mxsave',
            '-Xclang -target-feature -Xclang +avx2',
            '-Xclang -target-cpu -Xclang haswell',
            'SHELL:-mavx2',
            '"-mavx512f"',
            '-mabm',
            '-mtbm',
            '-mapxf',
            '-mapx-features=egpr,push2pop2',
            '-mcrc32',
            '-mpku',
            '-mprfchw',
            '-mevex512',
            '-arch x86_64h',
            '--target=x86_64h-apple-macos14',
        )
        for flag in nonportable:
            for key in ('flags', 'c_flags'):  # FFT-2: PFFFT is compiled as C.
                with self.subTest(flag=flag, key=key), self.assertRaisesRegex(ValueError, 'nonportable'):
                    self.verifier.check_build_flags({**build, key: f'-O3 {flag} -DNDEBUG'})
            # Nowhere else in the package, as a target's or a source's options.
            for scope in ('convolver_core', 'convolver_vst3', 'convolver_core portable/kernels.cpp'):
                with self.subTest(flag=flag, scope=scope), self.assertRaisesRegex(ValueError, 'nonportable'):
                    self.verifier.check_build_flags({**build, 'compile_options': {scope: f'-Wall {flag}'}})
        # The kernels' file may add AVX2 and FMA, and nothing more.
        for flag in ('-march=native', '-march=x86-64-v3', '-mavx512f', '/arch:AVX512'):
            with self.subTest(kernels=flag), self.assertRaisesRegex(ValueError, 'nonportable'):
                self.verifier.check_build_flags({**build, 'compile_options': {kernels: f'-mavx2 -mfma {flag}'}})
        with self.assertRaisesRegex(ValueError, 'nonportable'):
            self.verifier.check_build_flags({**build, 'configuration': 'Debug'})
        # A build whose compile options were not read is not sealed; what
        # the build records is tested in compile_options_tests.py.
        with self.assertRaises(KeyError):
            self.verifier.check_build_flags({k: v for k, v in build.items() if k != 'compile_options'})

    def test_pffft_build_and_notice_must_match_the_recorded_source(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            notice = root / 'licenses/PFFFT.txt'
            notice.parent.mkdir()
            notice.write_text('terms', encoding='utf-8')
            deps = {'pffft': {'revision': 'a' * 40, 'version': '1.3.2'}}
            build = {'pffft_revision': 'a' * 40, 'pffft_version': '1.3.2', 'pffft_notice_sha256': sha256(notice)}
            self.verifier.check_pffft_build(root, deps, build)
            for key in build:
                with self.subTest(key=key), self.assertRaisesRegex(ValueError, 'PFFFT'):
                    self.verifier.check_pffft_build(root, deps, {**build, key: 'different'})
            notice.write_text('different terms', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'PFFFT'):
                self.verifier.check_pffft_build(root, deps, build)

    def inspected(self, system, names):
        """verify_artifact.inspect on a package holding these binaries, as
        if on that system, each binary's own inspection left out."""
        candidate = {'os': system, 'architecture': 'x86', 'formats': ['vst3']}
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for name in names:
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_bytes(b'MZ fixture')
            system_patch = patch.object(self.verifier.platform, 'system', return_value=system)
            binary_patch = patch.object(self.verifier, 'inspect_binary', return_value={})
            with system_patch, binary_patch:
                return self.verifier.inspect(root, candidate, self.policy)

    def test_convolver_doctor_only_in_windows_packages(self):
        # DIAG-51.
        package = [
            'VST3/Convolver.vst3/Contents/x86-win/Convolver.vst3',
            'bin/convolver.exe',
            'bin/convolver-preset.exe',
            'bin/convolver-equalizer-apo.exe',
        ]
        doctor = 'bin/convolver-doctor.exe'
        self.assertIn(doctor, self.inspected('Windows', [*package, doctor]))
        with self.assertRaisesRegex(ValueError, 'missing Convolver Doctor'):
            self.inspected('Windows', package)
        with self.assertRaisesRegex(ValueError, 'Convolver Doctor in a package'):
            self.inspected('Linux', [*package, doctor])

    def test_linux_window_programs(self):
        # VST3-13: a Linux package holds exactly its policy's window
        # programs, beside the VST3 library.
        folder = 'VST3/Convolver.vst3/Contents/x86_64-linux/'
        package = [folder + 'Convolver.so', 'bin/convolver', 'bin/convolver-preset', 'bin/convolver-equalizer-apo']
        programs = {'convolver-window-qt6': ['libQt6Widgets.so.6'], 'convolver-window-gtk4': ['libgtk-4.so.1']}
        both = [folder + 'convolver-window-qt6', folder + 'convolver-window-gtk4']
        linux = {'os': 'Linux', 'architecture': 'x86_64', 'formats': ['vst3'], 'window_programs': programs}

        def inspected(candidate, names):
            with tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                for name in names:
                    (root / name).parent.mkdir(parents=True, exist_ok=True)
                    (root / name).write_bytes(b'\x7fELF fixture')
                system_patch = patch.object(self.verifier.platform, 'system', return_value='Linux')
                with system_patch, patch.object(self.verifier, 'inspect_binary', return_value={}) as binary:
                    self.verifier.inspect(root, candidate, self.policy)
                    return {
                        call.args[0].relative_to(root).as_posix(): tuple(call.args[3]) for call in binary.mock_calls
                    }

        # Only a window program is allowed its toolkit's libraries.
        allowed = inspected(linux, [*package, *both])
        self.assertEqual(allowed[both[0]], ('libQt6Widgets.so.6',))
        self.assertEqual(allowed[both[1]], ('libgtk-4.so.1',))
        self.assertEqual(allowed[folder + 'Convolver.so'], ())
        self.assertEqual(allowed['bin/convolver'], ())
        for names in (package, [*package, both[0]], [*package, *both, folder + 'convolver-window-web']):
            with self.assertRaisesRegex(ValueError, 'expected the window programs'):
                inspected(linux, names)
        # A program is not the plug-in, and is not looked for elsewhere.
        with self.assertRaisesRegex(ValueError, 'missing native plug-in binary'):
            inspected(linux, [*package[1:], *both])
        with self.assertRaisesRegex(ValueError, 'expected the window programs'):
            inspected(linux, [*package, both[0], 'bin/convolver-window-gtk4'])
        # A platform whose policy names none ships none.
        without = {key: value for key, value in linux.items() if key != 'window_programs'}
        inspected(without, package)
        with self.assertRaisesRegex(ValueError, 'expected the window programs'):
            inspected(without, [*package, both[0]])
        # Its toolkit's libraries, and no others.
        check = self.verifier.check_dependencies
        check('Linux', ['libc.so.6', 'libQt6Widgets.so.6'], self.policy, ['libQt6Widgets.so.6'])
        with self.assertRaisesRegex(ValueError, 'dependency'):
            check('Linux', ['libc.so.6', 'libQt6Widgets.so.6'], self.policy)
        with self.assertRaisesRegex(ValueError, 'dependency'):
            check('Linux', ['libgtk-4.so.1'], self.policy, ['libQt6Widgets.so.6'])

    def test_the_policy_ships_both_linux_window_programs(self):
        # VST3-13, jrp's decision of 26 December 2026: both programs, and
        # the plug-in itself needing neither toolkit.
        linux = next(p for p in self.policy['platforms'] if p['os'] == 'Linux')
        self.assertEqual(sorted(linux['window_programs']), ['convolver-window-gtk4', 'convolver-window-qt6'])
        for libraries in linux['window_programs'].values():
            self.assertFalse(set(libraries) & set(self.policy['system_libraries']['Linux']))
        for platform in self.policy['platforms']:
            if platform['os'] != 'Linux':
                self.assertNotIn('window_programs', platform)

    def test_macos_build_tree_dependency(self):
        with self.assertRaisesRegex(ValueError, 'dependency'):
            self.verifier.check_dependencies('Darwin', ['/tmp/build/libsndfile.dylib'], self.policy)

    def test_macos_unresolved_dependency(self):
        with self.assertRaisesRegex(ValueError, 'dependency'):
            self.verifier.check_dependencies('Darwin', ['@rpath/libmissing.dylib'], self.policy)

    def test_linux_missing_dependency(self):
        with self.assertRaisesRegex(ValueError, 'dependency'):
            self.verifier.check_dependencies('Linux', ['libfftw3f.so.3'], self.policy)

    def test_system_dependencies(self):
        self.verifier.check_dependencies('Linux', ['libc.so.6', 'libstdc++.so.6'], self.policy)
        self.verifier.check_dependencies(
            'Darwin',
            ['/usr/lib/libSystem.B.dylib', '/System/Library/Frameworks/Accelerate.framework/Versions/A/Accelerate'],
            self.policy,
        )

    def test_changed_bytes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / 'tool').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'hash'):
                self.verifier.verify_files(root, {'tool': '0' * 64})

    def test_unrecorded_file(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / 'extra').write_text('unexpected', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'inventory'):
                self.verifier.verify_files(root, {})

    def test_nested_manifest_is_inventory(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / 'nested').mkdir()
            (root / 'nested/artifact-manifest.json').write_text('unexpected', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'inventory'):
                self.verifier.verify_files(root, {})

    def test_source_archive_required(self):
        with tempfile.TemporaryDirectory() as temporary, self.assertRaisesRegex(ValueError, 'source archive'):
            self.verifier.source_record(Path(temporary) / 'missing.tar.gz')

    def test_macos_target_comes_from_cmake(self):
        # CI-114: CMakeLists.txt is its one home, and the policy's words for
        # the release notes agree with it.
        major = macos_target().partition('.')[0]
        for platform in self.policy['platforms']:
            if platform['os'] == 'Darwin':
                self.assertEqual(platform['baseline_candidate'], f'macOS {major}')
        with tempfile.TemporaryDirectory() as temporary:
            lists = Path(temporary) / 'CMakeLists.txt'
            line = 'set(CMAKE_OSX_DEPLOYMENT_TARGET "26.2" CACHE STRING "Oldest macOS")\n'
            lists.write_text('if(APPLE)\n    ' + line + 'endif()\n', encoding='utf-8')
            self.assertEqual(macos_target(temporary), '26.2')
            for text in ('', '# ' + line, line * 2, line.replace('26.2', '${TARGET}')):
                with self.subTest(text=text), self.assertRaisesRegex(ValueError, 'CMAKE_OSX_DEPLOYMENT_TARGET once'):
                    lists.write_text(text, encoding='utf-8')
                    macos_target(temporary)

    def test_macos_deployment_target(self):
        platform = next(p for p in self.policy['platforms'] if p['id'] == 'macos-arm64')
        for version in ('14.0', '15.0', '15.0.0', '15.0.1', '15.1'):
            with self.subTest(version=version), patch.object(
                self.verifier, 'output', side_effect=['arm64', 'tool:', f'cmd LC_BUILD_VERSION\n minos {version}']
            ):
                if version in ('15.0.1', '15.1'):
                    with self.assertRaisesRegex(ValueError, '15.0 deployment target'):
                        self.verifier.inspect_binary(Path('tool'), platform, self.policy)
                else:
                    record = self.verifier.inspect_binary(Path('tool'), platform, self.policy)
                    self.assertEqual(record['minimum_os'], [version])

    def test_old_libc_floor(self):
        with self.assertRaisesRegex(ValueError, 'GLIBC'):
            self.verifier.check_symbol_versions('GLIBC_2.36 GLIBC_2.2.5', '2.35')
        self.verifier.check_symbol_versions('GLIBC_2.2.5 GLIBC_2.35 GLIBC_2.35.0', '2.35')
        with self.assertRaisesRegex(ValueError, 'GLIBC_2.35.1'):
            self.verifier.check_symbol_versions('GLIBC_2.35.1', '2.35')

    def test_old_libstdcxx_floor(self):
        # readelf names libstdc++'s versions GLIBCXX_ and CXXABI_; GLIBC_ must
        # not match them, nor they it.
        text = 'GLIBC_2.34 GLIBCXX_3.4.31 GLIBCXX_3.4.9 CXXABI_1.3.14 CXXABI_1.3'
        with self.assertRaisesRegex(ValueError, 'GLIBCXX_3.4.31 exceeds'):
            self.verifier.check_symbol_versions(text, '3.4.30', 'GLIBCXX')
        with self.assertRaisesRegex(ValueError, 'CXXABI_1.3.14 exceeds'):
            self.verifier.check_symbol_versions(text, '1.3.13', 'CXXABI')
        self.assertEqual(self.verifier.check_symbol_versions(text, '2.35'), ['2.34'])
        accepted = 'GLIBC_2.35 GLIBCXX_3.4.30 GLIBCXX_3.4 CXXABI_1.3.13'
        self.assertEqual(self.verifier.check_symbol_versions(accepted, '3.4.30', 'GLIBCXX'), ['3.4', '3.4.30'])
        self.assertEqual(self.verifier.check_symbol_versions(accepted, '1.3.13', 'CXXABI'), ['1.3.13'])

    def test_linux_policy_names_each_runtime_floor(self):
        for linux in (p for p in self.policy['platforms'] if p['os'] == 'Linux'):
            for key in ('max_glibc', 'max_glibcxx', 'max_cxxabi'):
                self.assertRegex(linux[key], r'^\d+(\.\d+)+$', key)

    def test_linux_packages_hold_only_their_own_architecture(self):
        # REL-68: x86-64 and 64-bit Arm, by the machine readelf names.
        headers = {
            'x86_64': '  Machine:                           Advanced Micro Devices X86-64\n',
            'aarch64': '  Machine:                           AArch64\n',
            'arm': '  Machine:                           ARM\n',
        }
        packaged = {p['architecture']: p for p in self.policy['platforms'] if p['os'] == 'Linux'}
        self.assertEqual(sorted(packaged), ['aarch64', 'x86_64'])
        for architecture, candidate in packaged.items():
            for machine, header in headers.items():

                def output(command, header=header):
                    return header if command[1] == '-h' else ''

                with self.subTest(package=architecture, machine=machine), patch.object(self.verifier, 'output', output):
                    if machine == architecture:
                        record = self.verifier.inspect_binary(Path('Convolver.so'), candidate, self.policy)
                        self.assertEqual(record['architecture'], architecture)
                    else:
                        with self.assertRaisesRegex(ValueError, 'incorrect ELF architecture'):
                            self.verifier.inspect_binary(Path('Convolver.so'), candidate, self.policy)


if __name__ == '__main__':
    unittest.main()
