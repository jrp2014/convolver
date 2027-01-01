# SPDX-License-Identifier: GPL-2.0-or-later
"""Installer ownership is an exact mapping, never a recursive removal scope."""

import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch
from xml.etree import ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
from contract import macos_target  # noqa: E402


def write_lf(path, text):
    """Write text with LF line endings on every system, as the macOS scripts
    read it. REL-35: Path.write_text takes newline only from Python 3.10."""
    with path.open('w', encoding='utf-8', newline='\n') as stream:
        stream.write(text)


class InstallerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        assert (ROOT / 'scripts/release/installers.py').is_file(), 'installer ownership generator missing'
        import installers

        cls.installers = installers

    def test_macos_installer_accepts_what_the_build_targets(self):
        # CI-114: Distribution.xml writes the version again, so that Apple's
        # tools can read the file as it is; this holds it to CMakeLists.txt.
        distribution = ET.parse(ROOT / 'packaging/macos/Distribution.xml')  # noqa: S314 (repository template)
        self.assertEqual(distribution.find('volume-check').get('script'), 'true')
        versions = distribution.findall('volume-check/allowed-os-versions/os-version')
        self.assertEqual([version.attrib for version in versions], [{'min': macos_target()}])

    def test_program_copy_retries_a_refused_name(self):
        # TEST-12: Windows once refused to create install-probe.exe; the copy
        # retries, and a lasting failure still stops the build.
        with tempfile.TemporaryDirectory() as folder:
            source, target = Path(folder) / 'probe.exe', Path(folder) / 'install-probe.exe'
            source.write_bytes(b'probe')
            real = shutil.copyfile
            calls = []

            def refuse_once(*args):
                calls.append(args)
                if len(calls) == 1:
                    raise OSError(22, 'Invalid argument', str(target))
                return real(*args)

            with patch.object(self.installers.shutil, 'copyfile', refuse_once), patch.object(
                self.installers.time, 'sleep'
            ) as sleep, patch('builtins.print'):
                self.installers.copy_program(source, target)
            self.assertEqual(target.read_bytes(), b'probe')
            self.assertEqual(len(calls), 2)
            sleep.assert_called_once_with(0.5)
            refused = OSError(22, 'Invalid argument', str(target))
            with patch.object(self.installers.shutil, 'copyfile', side_effect=refused) as copy, patch.object(
                self.installers.time, 'sleep'
            ) as sleep, patch('builtins.print'), self.assertRaises(OSError) as raised:
                self.installers.copy_program(source, target)
            self.assertIs(raised.exception, refused)
            self.assertEqual(copy.call_count, 5)
            self.assertEqual([call.args[0] for call in sleep.call_args_list], [0.5, 1, 2, 4])
            # A missing program fails at once.
            with patch.object(self.installers.time, 'sleep') as sleep, self.assertRaises(FileNotFoundError):
                self.installers.copy_program(Path(folder) / 'missing.exe', target)
            sleep.assert_not_called()

    def test_owned_paths(self):
        owned = self.installers.destinations(
            [
                'VST3/Convolver.vst3/Contents/x86_64-win/Convolver.vst3',
                'examples/identity-48000-stereo/identity-48000-stereo.vstpreset',
                'bin/convolver-preset.exe',
            ],
            'Windows',
        )
        self.assertEqual(owned['bin/convolver-preset.exe'], '$INSTDIR\\bin\\convolver-preset.exe')
        self.assertEqual(
            owned['VST3/Convolver.vst3/Contents/x86_64-win/Convolver.vst3'],
            '$COMMONFILES64\\VST3\\Convolver.vst3\\Contents\\x86_64-win\\Convolver.vst3',
        )
        user_files = {'$INSTDIR\\examples\\my-own.vstpreset', '$COMMONFILES64\\VST3\\Other.vst3'}
        self.assertTrue(user_files.isdisjoint(owned.values()))
        # REL-32: packages hold examples/, so presets/ is no longer theirs.
        with self.assertRaisesRegex(ValueError, 'outside installer ownership'):
            self.installers.destinations(['presets/identity.vstpreset'], 'Windows')
        # Only the checks of an older candidate accept it.
        older = self.installers.destinations(['presets/identity.vstpreset'], 'Windows', older=True)
        self.assertEqual(older['presets/identity.vstpreset'], '$INSTDIR\\presets\\identity.vstpreset')

    def test_windows_32_bit_installer(self):
        # REL-28: the 32-bit installer owns the same files in the 32-bit
        # folders, and tells installer.nsi its registry view and runtime.
        plugin = 'VST3/Convolver.vst3/Contents/x86-win/Convolver.vst3'
        owned = self.installers.destinations([plugin, 'bin/convolver.exe'], 'Windows', architecture='x86')
        self.assertEqual(owned[plugin], '$COMMONFILES32\\VST3\\Convolver.vst3\\Contents\\x86-win\\Convolver.vst3')
        self.assertEqual(owned['bin/convolver.exe'], '$INSTDIR\\bin\\convolver.exe')
        with self.assertRaisesRegex(ValueError, 'architecture'):
            self.installers.destinations([plugin], 'Windows', architecture='arm64')
        with tempfile.TemporaryDirectory() as temporary:
            for architecture, expected in (
                (
                    'x86_64',
                    [
                        '"x86_64"',
                        '"$PROGRAMFILES64"',
                        ' 64',
                        ' 32',
                        '"x64"',
                        '"$COMMONFILES64\\VST3\\Convolver.vst3"',
                        'VST3"',
                        'copies"',
                        '"x86_64-win"',
                        '"x86-win"',
                    ],
                ),
                (
                    'x86',
                    [
                        '"x86"',
                        '"$PROGRAMFILES32"',
                        ' 32',
                        ' 64',
                        '"x86"',
                        '"$COMMONFILES32\\VST3\\Convolver.vst3"',
                        'VST3"',
                        'copies"',
                        '"x86-win"',
                        '"x86_64-win"',
                    ],
                ),
            ):
                stage, output = Path(temporary) / architecture, Path(temporary) / (architecture + '-installer')
                (stage / plugin).parent.mkdir(parents=True)
                (stage / plugin).write_bytes(b'owned')
                reader = Path(temporary) / (architecture + '-reader.exe')
                reader.write_bytes(b'reader ' + architecture.encode())
                probe = Path(temporary) / (architecture + '-probe.exe')
                probe.write_bytes(b'probe ' + architecture.encode())
                self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, architecture, reader, probe)
                # REL-55: and this architecture's check for files in use.
                self.assertEqual((output / 'install-probe.exe').read_bytes(), probe.read_bytes())
                # REL-31: the installer carries this architecture's reader.
                self.assertEqual((output / 'moduleinfo-reader.exe').read_bytes(), reader.read_bytes())
                defines = (output / 'architecture.nsh').read_text(encoding='utf-8').splitlines()
                self.assertEqual(
                    [line.split(' ', 2)[1] for line in defines],
                    [
                        'CONVOLVER_ARCHITECTURE',
                        'CONVOLVER_PROGRAM_FILES',
                        'CONVOLVER_REGISTRY_VIEW',
                        'CONVOLVER_OTHER_REGISTRY_VIEW',
                        'CONVOLVER_VC_RUNTIME',
                        'CONVOLVER_COMMON_BUNDLE',
                        'CONVOLVER_USER_VST3',
                        'CONVOLVER_USER_OLD_COPIES',
                        'CONVOLVER_PLUGIN_FOLDER',
                        'CONVOLVER_OTHER_PLUGIN_FOLDER',
                        'CONVOLVER_PROCESSOR_CID',
                    ],
                )
                for line, value in zip(defines, expected):
                    self.assertTrue(line.endswith(value), line)
                # The uninstaller removes the bundle's folders, never Common Files\VST3 itself.
                uninstall = (output / 'uninstall-files.nsh').read_text(encoding='utf-8')
                common = '$COMMONFILES32' if architecture == 'x86' else '$COMMONFILES64'
                self.assertIn(f'RMDir "{common}\\VST3\\Convolver.vst3"', uninstall)
                self.assertNotIn(f'RMDir "{common}\\VST3"\n', uninstall)

    def test_outside_owned_tree(self):
        for filename in [
            'VST3/Other.vst3/plugin',
            '../user',
            '/Library/user',
            'bin/../../user',
            'bin/evil$INSTDIR',
            'bin/a"b',
        ]:
            with self.subTest(filename=filename), self.assertRaises(ValueError):
                self.installers.destinations([filename], 'Windows')

    def test_audio_unit_owned_on_macos_only(self):
        # AU-5: the component goes beside other Audio Units, for all users.
        name = 'Components/Convolver.component/Contents/MacOS/Convolver'
        owned = self.installers.destinations([name], 'Darwin')
        self.assertEqual(owned[name], '/Library/Audio/Plug-Ins/Components/Convolver.component/Contents/MacOS/Convolver')
        for filename, system in (
            (name, 'Windows'),
            ('Components/Other.component/Contents/MacOS/Other', 'Darwin'),
            ('Components/Convolver.component', 'Darwin'),
        ):
            with self.subTest(filename=filename, system=system), self.assertRaises(ValueError):
                self.installers.destinations([filename], system)

    def test_macos_payloads(self):
        with tempfile.TemporaryDirectory() as temporary:
            stage, output = Path(temporary) / 'stage', Path(temporary) / 'installer'
            for name in (
                'VST3/Convolver.vst3/Contents/MacOS/Convolver',
                'Components/Convolver.component/Contents/MacOS/Convolver',
                'bin/convolver',
                'examples/try/echo.txt',
            ):
                (stage / name).parent.mkdir(parents=True, exist_ok=True)
                (stage / name).write_bytes(b'owned')
            self.installers.prepare(stage, output, 'Darwin', {'version': '1.2.3'})
            self.assertTrue((output / 'plugin-payload/Convolver.vst3/Contents/MacOS/Convolver').is_file())
            self.assertTrue((output / 'au-payload/Convolver.component/Contents/MacOS/Convolver').is_file())
            self.assertTrue((output / 'tools-payload/bin/convolver').is_file())
            self.assertEqual((output / 'examples-payload/examples/try/echo.txt').read_bytes(), b'owned')
            self.assertFalse((output / 'tools-payload/examples/try').exists())
            import plistlib

            for plist, bundle in (('component.plist', 'Convolver.vst3'), ('au-component.plist', 'Convolver.component')):
                with (output / plist).open('rb') as stream:
                    self.assertEqual(plistlib.load(stream)[0]['RootRelativeBundlePath'], bundle)
            script = (output / 'uninstall.sh').read_text(encoding='utf-8')
            self.assertIn('rmdir -- Library/Audio/Plug-Ins/Components/Convolver.component 2>/dev/null', script)
            self.assertNotIn('rmdir -- Library/Audio/Plug-Ins/Components 2>', script)

    def test_macos_uninstall_stays_in_either_selected_scope(self):
        with tempfile.TemporaryDirectory() as temporary:
            roots = [Path(temporary) / 'system', Path(temporary) / "User's Home"]
            paths = [
                'VST3/Convolver.vst3/Contents/MacOS/Convolver',
                'Components/Convolver.component/Contents/MacOS/Convolver',
                'examples/identity.vstpreset',
            ]
            mapping = self.installers.destinations(paths, 'Darwin')
            for root in roots:
                for dest in mapping.values():
                    path = root / dest.lstrip('/')
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(b'owned')
                support = root / 'Library/Application Support/Convolver'
                self.installers.write_uninstaller(mapping, support / 'uninstall.sh')
            user_support = roots[1] / 'Library/Application Support/Convolver'
            preset = user_support / 'examples/custom.vstpreset'
            preset.write_bytes(b'user preset')
            subprocess.run(['sh', user_support / 'uninstall.sh'], check=True)
            self.assertEqual(preset.read_bytes(), b'user preset')
            for dest in mapping.values():
                self.assertFalse((roots[1] / dest.lstrip('/')).exists())
                self.assertEqual((roots[0] / dest.lstrip('/')).read_bytes(), b'owned')
            support = roots[0] / 'Library/Application Support/Convolver'
            subprocess.run(['sh', support / 'uninstall.sh'], check=True)
            self.assertFalse(support.exists())
            self.assertEqual(preset.read_bytes(), b'user preset')
            self.assertTrue((roots[0] / 'Library/Audio/Plug-Ins/VST3').is_dir())

    def test_failed_home_update_cleans_only_the_fixture(self):
        import macos_installer

        identities = {'tools_package_id': 'org.example.rel27.tools'}
        with tempfile.TemporaryDirectory() as temporary:
            home = Path(temporary)
            support = home / macos_installer.SUPPORT.relative_to('/')
            receipt = home / 'Library/Receipts/org.example.rel27.tools.plist'
            sibling = support.parent / 'another product'
            sibling.mkdir(parents=True)

            def forget(command):
                self.assertEqual(command, ['pkgutil', '--volume', home, '--forget', identities['tools_package_id']])
                receipt.unlink()

            with patch.object(macos_installer, 'run', side_effect=forget), self.assertRaisesRegex(
                AssertionError, 'fixture failure'
            ), macos_installer.disposable_home(home, identities):
                support.mkdir()
                (support / 'VERSION.txt').write_text('old', encoding='utf-8')
                receipt.parent.mkdir(parents=True)
                receipt.touch()
                raise AssertionError('fixture failure')
            self.assertFalse(support.exists())
            self.assertFalse(receipt.exists())
            self.assertTrue(sibling.is_dir())
            support.mkdir()
            with self.assertRaisesRegex(RuntimeError, 'existing'), macos_installer.disposable_home(home, identities):
                self.fail('must refuse a pre-existing installation')
            self.assertTrue(support.is_dir())

    # REL-30: stand-ins for the macOS-only lines of the tidy script. Info.plist
    # files hold key=value lines, receipts a version, and nothing changes user.
    TIDY_ACCOUNT = (
        'home=${TIDY_HOME:?}',
        'system_root=${TIDY_SYSTEM:?}',
        'as_user() { "$@"; }',
        'plist() { sed -n "s/^$1=//p" "$2" 2>/dev/null | grep .; }',
        'home_receipt() { cat "$home/receipts/$1" 2>/dev/null; }',
        'forget() { rm -f "$home/receipts/$1"; }',
    )
    BUNDLES = (
        ('VST3', 'Convolver.vst3', 'org.example.vst3', 'org.example.pkg.vst3'),
        ('Components', 'Convolver.component', 'org.example.au', 'org.example.pkg.au'),
    )

    def tidy(self, root, home_versions, system_versions, tools=None, system_tools=None, *, trash=True):
        """Lay out a home and a system Library, run the tidy script, return its log."""
        home, system = root / 'home', root / 'system'
        home.mkdir(parents=True, exist_ok=True)
        if trash:
            (home / '.Trash').mkdir(exist_ok=True)
        for base, versions in ((home, home_versions), (system, system_versions)):
            for folder, name, identifier, receipt in self.BUNDLES:
                version = versions.get(folder)
                if version is None:
                    continue
                info = base / 'Library/Audio/Plug-Ins' / folder / name / 'Contents/Info.plist'
                info.parent.mkdir(parents=True)
                write_lf(info, f'CFBundleIdentifier={identifier}\nCFBundleShortVersionString={version}\n')
                if base == home:
                    (home / 'receipts').mkdir(exist_ok=True)
                    write_lf(home / 'receipts' / receipt, version)
        if system_tools:
            # The all-users tools themselves, as the package installs them.
            # Every fixture is written with LF, as on a Mac: the script's sed
            # would read a CRLF line's version as unknown.
            tools_folder = system / 'Library/Application Support/Convolver'
            (tools_folder / 'bin').mkdir(parents=True)
            # A script header, so Windows' sh counts it as executable too.
            (tools_folder / 'bin/convolver').write_bytes(b'#!/bin/sh\n')
            (tools_folder / 'bin/convolver').chmod(0o755)
            write_lf(tools_folder / 'VERSION.txt', f'Convolver {system_tools}\nRelease.\n')
        if tools:
            (home / 'receipts').mkdir(exist_ok=True)
            write_lf(home / 'receipts/org.example.pkg.tools', tools)
        script = root / 'postinstall'
        self.installers.write_tidy_script(
            script, '1.2.3', self.BUNDLES, 'org.example.pkg.tools', 'org.example.pkg.examples', self.TIDY_ACCOUNT
        )
        result = subprocess.run(
            ['sh', script],
            capture_output=True,
            text=True,
            check=True,
            env={'PATH': '/usr/bin:/bin', 'TIDY_HOME': str(home), 'TIDY_SYSTEM': str(system)},
        )
        self.assertEqual(result.stderr, '')
        return home, result.stdout

    def home_tools(self, home, uninstaller):
        """The account's tools, a file the account added, and an uninstaller."""
        support = home / 'Library/Application Support/Convolver'
        (support / 'bin').mkdir(parents=True)
        (support / 'bin/convolver').write_bytes(b'old tool')
        (support / 'presets').mkdir()
        (support / 'presets/mine.vstpreset').write_bytes(b'user preset')
        (support / 'examples/first-use').mkdir(parents=True)
        write_lf(support / 'uninstall.sh', uninstaller)
        return support

    def test_tidy_moves_older_copies_and_their_tools(self):
        # The 0.22.68 smoke test: an older copy in the account's own Library.
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            # An uninstaller from before REL-22, which leaves itself and its folders.
            support = self.home_tools(root / 'home', 'set -eu\ncd "$(dirname "$0")"\nrm -f bin/convolver\n')
            versions = {'VST3': '1.2.2', 'Components': '1.2.2'}
            home, log = self.tidy(root, versions, {'VST3': '1.2.3', 'Components': '1.2.3'}, '1.2.2', '1.2.3')
            trash = home / '.Trash'
            self.assertEqual(
                sorted(p.name for p in trash.iterdir()), ['Convolver 1.2.2.component', 'Convolver 1.2.2.vst3']
            )
            self.assertFalse((home / 'Library/Audio/Plug-Ins/VST3/Convolver.vst3').exists())
            # Only the account's own file is left, with no uninstaller and no empty folder.
            self.assertEqual(
                sorted(p.relative_to(support).as_posix() for p in support.rglob('*')),
                ['presets', 'presets/mine.vstpreset'],
            )
            self.assertEqual(sorted(p.name for p in (home / 'receipts').iterdir()), [])
            self.assertIn('moved', log)
            self.assertIn('kept your own files there', log)
            self.assertTrue((home / 'Library/Audio/Plug-Ins/VST3').is_dir(), 'shared plug-in folder removed')

    def test_tidy_removes_tools_folder_with_current_uninstaller(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            home = root / 'home'
            mapping = self.installers.destinations(['bin/convolver', 'examples/first-use/a.wav'], 'Darwin', prefix=home)
            support = home / 'Library/Application Support/Convolver'
            for target in mapping.values():
                Path(target).parent.mkdir(parents=True, exist_ok=True)
                Path(target).write_bytes(b'owned')
            self.installers.write_uninstaller(
                self.installers.destinations(['bin/convolver', 'examples/first-use/a.wav'], 'Darwin'),
                support / 'uninstall.sh',
            )
            home, log = self.tidy(root, {}, {}, '1.2.2', '1.2.3')
            self.assertFalse(support.exists(), log)
            # The script joins with /, which a Windows temporary folder does not use.
            self.assertIn('removed the tools (1.2.2) and ', log)
            self.assertTrue(log.rstrip().endswith('Library/Application Support/Convolver'), log)

    def test_tidy_plugin_only_examples(self):
        for version, old_tools, remove in (
            ('1.2.2', False, True),
            ('1.2.2', True, True),
            ('1.2.4', False, False),
            (None, False, False),
        ):
            with self.subTest(version=version, old_tools=old_tools), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                relative = 'Library/Application Support/Convolver'
                support = root / 'home' / relative
                for folder in (support, root / 'system' / relative):
                    (folder / 'examples/try').mkdir(parents=True)
                    (folder / 'examples/try/examples.json').write_bytes(b'owned')
                custom = support / 'examples/try/my-filter.cfg'
                custom.write_bytes(b'user')
                receipt = root / 'home/receipts/org.example.pkg.examples'
                if version:
                    receipt.parent.mkdir()
                    write_lf(receipt, version)
                script = support / 'uninstall-examples.sh'
                self.installers.write_uninstaller(
                    self.installers.destinations(['examples/try/examples.json'], 'Darwin'), script
                )
                if old_tools:
                    # An earlier tools uninstaller has never owned these files.
                    self.home_tools(root / 'home', 'set -eu\ncd "$(dirname "$0")"\nrm -f bin/convolver\n')
                self.tidy(root, {'VST3': '1.2.2'}, {'VST3': '1.2.3'}, '1.2.1' if old_tools else None, '1.2.3')
                self.assertEqual(script.exists(), not remove)
                self.assertEqual((support / 'examples/try/examples.json').exists(), not remove)
                self.assertEqual(receipt.exists(), version is not None and not remove)
                self.assertEqual(custom.read_bytes(), b'user')

    def test_tidy_keeps_tools_whose_uninstaller_would_remove_newer_examples(self):
        # REL-46: older account tools own examples/try, and a later
        # plug-in-only install updated the set. Their uninstaller must not
        # run when the set is newer than this package, its version is
        # unreadable, or the examples package installed it and its receipt is
        # gone. A set with neither receipt nor examples uninstaller is the
        # pre-REL-46 tools' own.
        for version, packaged, remove in (
            ('1.2.4', True, False),
            ('unknown', True, False),
            (None, True, False),
            ('1.2.3', True, True),
            (None, False, True),
        ):
            with self.subTest(version=version, packaged=packaged), tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                support = self.home_tools(
                    root / 'home', 'set -eu\ncd "$(dirname "$0")"\nrm -f bin/convolver examples/try/examples.json\n'
                )
                (support / 'examples/try').mkdir(parents=True)
                (support / 'examples/try/examples.json').write_bytes(b'owned')
                if packaged:
                    self.installers.write_uninstaller(
                        self.installers.destinations(['examples/try/examples.json'], 'Darwin'),
                        support / 'uninstall-examples.sh',
                    )
                system = root / 'system/Library/Application Support/Convolver/examples/try'
                system.mkdir(parents=True)
                (system / 'examples.json').write_bytes(b'owned')
                if version:
                    (root / 'home/receipts').mkdir(parents=True)
                    write_lf(root / 'home/receipts/org.example.pkg.examples', version)
                _, log = self.tidy(root, {}, {}, '1.2.2', '1.2.3')
                self.assertEqual((support / 'examples/try/examples.json').exists(), not remove, log)
                self.assertEqual((support / 'bin/convolver').exists(), not remove, log)
                self.assertEqual((support / 'presets/mine.vstpreset').read_bytes(), b'user preset')
                if not remove:
                    self.assertIn(
                        f'would also remove examples that may be newer ({version or "version unrecorded"})', log
                    )

    def test_tidy_keeps_newer_examples_without_manifest(self):
        # The tools uninstaller lists the files it owns even if examples.json is gone.
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            support = self.home_tools(root / 'home', '')
            example = support / 'examples/try/echo.wav'
            example.parent.mkdir(parents=True)
            example.write_bytes(b'newer')
            files = ['bin/convolver', 'examples/try/examples.json', 'examples/try/echo.wav']
            self.installers.write_uninstaller(self.installers.destinations(files, 'Darwin'), support / 'uninstall.sh')
            receipts = root / 'home/receipts'
            receipts.mkdir()
            write_lf(receipts / 'org.example.pkg.examples', '1.2.4')
            _, log = self.tidy(root, {}, {}, '1.2.2', '1.2.3')
            self.assertTrue(example.is_file(), log)
            self.assertEqual(example.read_bytes(), b'newer')
            self.assertTrue((support / 'bin/convolver').is_file(), log)
            self.assertIn('would also remove examples that may be newer (1.2.4)', log)

    def test_tidy_keeps_newer_unreplaced_and_foreign_copies(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            support = self.home_tools(root / 'home', 'rm -f "$0"\n')
            # A newer VST3 stays, and so do the tools its uninstaller would remove.
            home, log = self.tidy(
                root,
                {'VST3': '1.10.0', 'Components': '1.2.3'},
                {'VST3': '1.2.3', 'Components': '1.2.3'},
                '1.2.2',
                '1.2.3',
            )
            self.assertTrue((home / 'Library/Audio/Plug-Ins/VST3/Convolver.vst3').is_dir())
            self.assertEqual([p.name for p in (home / '.Trash').iterdir()], ['Convolver 1.2.3.component'])
            self.assertTrue((support / 'uninstall.sh').is_file())
            self.assertIn('kept the newer', log)
            self.assertIn('its uninstaller would also remove', log)
        with tempfile.TemporaryDirectory() as temporary:
            # No all-users Audio Unit (deselected): the account's stays.
            home, log = self.tidy(Path(temporary), {'Components': '1.0.0'}, {'VST3': '1.2.3'})
            self.assertTrue((home / 'Library/Audio/Plug-Ins/Components/Convolver.component').is_dir())
            self.assertIn('no all-users Convolver.component', log)
        with tempfile.TemporaryDirectory() as temporary:
            # Another product's bundle under Convolver's name stays.
            root = Path(temporary)
            other = root / 'home/Library/Audio/Plug-Ins/VST3/Convolver.vst3/Contents/Info.plist'
            other.parent.mkdir(parents=True)
            write_lf(other, 'CFBundleIdentifier=org.example.other\nCFBundleShortVersionString=1.0\n')
            home, log = self.tidy(root, {}, {'VST3': '1.2.3'})
            self.assertTrue(other.is_file())
            self.assertIn('not org.example.vst3', log)

    def test_tidy_keeps_copies_it_cannot_compare_or_replace(self):
        # jrp's review of REL-30: an unreadable version keeps the copy, and a
        # receipt without the all-users tools themselves keeps the account's.
        # No version, and malformed ones that a digits-and-dots check alone
        # would take (jrp found 1..2 moved to the Trash).
        for version in (None, '1..2', '.1', '1.', '1.2.'):
            with tempfile.TemporaryDirectory() as temporary:
                root = Path(temporary)
                info = root / 'home/Library/Audio/Plug-Ins/VST3/Convolver.vst3/Contents/Info.plist'
                info.parent.mkdir(parents=True)
                line = f'CFBundleShortVersionString={version}\n' if version else ''
                write_lf(info, 'CFBundleIdentifier=org.example.vst3\n' + line)
                _, log = self.tidy(root, {}, {'VST3': '1.2.3'})
                self.assertTrue(info.is_file(), version)
                self.assertIn('its version is unknown', log)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            support = self.home_tools(root / 'home', 'rm -f "$0"\n')
            stale = root / 'system/receipts/org.example.pkg.tools'
            stale.parent.mkdir(parents=True)
            write_lf(stale, '1.2.3')
            _, log = self.tidy(root, {}, {}, '1.2.2')
            self.assertTrue((support / 'bin/convolver').is_file())
            self.assertIn('no all-users tools', log)

    def test_tidy_needs_the_account_that_started_the_installation(self):
        # jrp's review of REL-30: never the console's account, which may be
        # someone else during a remote or managed installation.
        with tempfile.TemporaryDirectory() as temporary:
            script = Path(temporary) / 'postinstall'
            self.installers.write_tidy_script(
                script, '1.2.3', self.BUNDLES, 'org.example.pkg.tools', 'org.example.pkg.examples'
            )
            text = script.read_text(encoding='utf-8')
            self.assertNotIn('/dev/console', text)
            if getattr(os, 'geteuid', lambda: 1)() != 0:
                self.skipTest('the script returns at once unless it runs as root')
            for env in ({'USER': 'root'}, {'USER': 'root', 'SUDO_USER': 'root'}, {'USER': '../x'}):
                result = subprocess.run(
                    ['sh', script], capture_output=True, text=True, check=True, env={'PATH': '/usr/bin:/bin', **env}
                )
                self.assertIn('tidied no account', result.stdout, env)

    @unittest.skipUnless(os.name == 'posix' and Path('/usr/bin/perl').exists(), 'uses the system Perl and sh')
    def test_scripts_stay_after_their_last_line(self):
        # REL-69: now and then macOS loses the line written just before a
        # script ends.
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            tidy = root / 'postinstall'
            self.installers.write_tidy_script(
                tidy, '1.2.3', self.BUNDLES, 'org.example.pkg.tools', 'org.example.pkg.examples'
            )
            # Stands in for id, so that the script goes on without root.
            write_lf(root / 'id', '#!/bin/sh\necho 0\n')
            (root / 'id').chmod(0o755)
            support = root / 'Library/Application Support/Convolver'
            example = support / 'presets/README.md'
            example.parent.mkdir(parents=True)
            example.write_bytes(b'old')
            record = {'files': {'presets/README.md': hashlib.sha256(b'old').hexdigest()}}
            (support / 'artifact-manifest.json').write_text(json.dumps(record), encoding='utf-8')
            for command, line in (
                (['sh', tidy], 'tidied no account'),
                (['sh', ROOT / 'packaging/macos/prune-old-examples.sh', 'package.pkg', support], 'removed 1 unchanged'),
            ):
                with self.subTest(line=line):
                    environment = {'PATH': f'{root}:/usr/bin:/bin', 'USER': 'root'}
                    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True, env=environment) as script:
                        self.assertIn(line, script.stdout.readline())
                        written = time.monotonic()
                        self.assertEqual(script.stdout.read(), '')
                        self.assertEqual(script.wait(), 0)
                        self.assertGreater(time.monotonic() - written, 0.5)

    def test_tidy_names_never_collide_in_the_trash(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / 'home/.Trash/Convolver 1.2.2.vst3').mkdir(parents=True)
            (root / 'home/.Trash/Convolver 1.2.2.vst3/keep').write_bytes(b'earlier')
            home, _ = self.tidy(root, {'VST3': '1.2.2'}, {'VST3': '1.2.3'})
            self.assertEqual((home / '.Trash/Convolver 1.2.2.vst3/keep').read_bytes(), b'earlier')
            self.assertTrue((home / '.Trash/Convolver 1.2.2 2.vst3/Contents/Info.plist').is_file())

    @unittest.skipIf(sys.platform == 'win32', 'symbolic links may require administrator rights on Windows')
    def test_tidy_leaves_links(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            build = root / 'build/Convolver.vst3'
            (build / 'Contents').mkdir(parents=True)
            write_lf(
                build / 'Contents/Info.plist', 'CFBundleIdentifier=org.example.vst3\nCFBundleShortVersionString=1.0\n'
            )
            link = root / 'home/Library/Audio/Plug-Ins/VST3/Convolver.vst3'
            link.parent.mkdir(parents=True)
            link.symlink_to(build, target_is_directory=True)
            _, log = self.tidy(root, {}, {'VST3': '1.2.3'})
            self.assertTrue(link.is_symlink())
            self.assertIn('a folder above it is a link', log)
        with tempfile.TemporaryDirectory() as temporary:
            # A per-user VST3 folder linked to the all-users one: the all-users
            # copy is the one found there, and it must stay.
            root = Path(temporary)
            (root / 'home/Library/Audio/Plug-Ins').mkdir(parents=True)
            (root / 'system/Library/Audio/Plug-Ins/VST3').mkdir(parents=True)
            (root / 'home/Library/Audio/Plug-Ins/VST3').symlink_to(
                root / 'system/Library/Audio/Plug-Ins/VST3', target_is_directory=True
            )
            home, log = self.tidy(root, {}, {'VST3': '1.2.3'})
            self.assertTrue((root / 'system/Library/Audio/Plug-Ins/VST3/Convolver.vst3/Contents/Info.plist').is_file())
            self.assertEqual(list((home / '.Trash').iterdir()), [])
            self.assertIn('a folder above it is a link', log)

    def test_tidy_without_a_trash_moves_where_hosts_do_not_look(self):
        with tempfile.TemporaryDirectory() as temporary:
            home, log = self.tidy(Path(temporary), {'VST3': '1.2.2'}, {'VST3': '1.2.3'}, trash=False)
            moved = home / 'Library/Audio/Plug-Ins/Convolver older copies/Convolver 1.2.2.vst3'
            self.assertTrue((moved / 'Contents/Info.plist').is_file(), log)
            self.assertFalse((home / 'Library/Audio/Plug-Ins/VST3/Convolver.vst3').exists())
            self.assertIn('hosts now load', log)

    def test_tidy_reports_what_it_leaves(self):
        # The script alone decides, so every copy it finds gets a log line:
        # a file where a bundle should be, and tools without an uninstaller.
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stray = root / 'home/Library/Audio/Plug-Ins/VST3/Convolver.vst3'
            stray.parent.mkdir(parents=True)
            stray.write_bytes(b'not a bundle')
            support = root / 'home/Library/Application Support/Convolver'
            (support / 'bin').mkdir(parents=True)
            _, log = self.tidy(root, {}, {'VST3': '1.2.3'}, None, '1.2.3')
            self.assertTrue(stray.is_file())
            # The script joins paths with /, which a Windows run mixes with \.
            self.assertIn('VST3/Convolver.vst3: identifier unreadable', log)
            self.assertIn('it holds no uninstaller', log)

    def test_tidy_leaves_tools_of_unknown_version(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            support = self.home_tools(root / 'home', 'rm -f "$0"\n')
            # Without a receipt the notice cannot know the version, so the
            # script does not take it from VERSION.txt either.
            write_lf(support / 'VERSION.txt', 'Convolver 1.2.2\n')
            _, log = self.tidy(root, {}, {}, None, '1.2.3')
            self.assertTrue((support / 'uninstall.sh').is_file())
            self.assertIn('their version is unknown', log)

    def test_tidy_script_in_the_package(self):
        # The shipped script: generated per package, only for the formats it holds.
        with tempfile.TemporaryDirectory() as temporary:
            stage, output = Path(temporary) / 'stage', Path(temporary) / 'installer'
            for name in ('VST3/Convolver.vst3/Contents/MacOS/Convolver', 'bin/convolver'):
                (stage / name).parent.mkdir(parents=True, exist_ok=True)
                (stage / name).write_bytes(b'owned')
            self.installers.prepare(stage, output, 'Darwin', {'version': '1.2.3'})
            script = (output / 'tidy-scripts/postinstall').read_text(encoding='utf-8')
            registry = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))
            receipts = registry['macos_installer']
            self.assertIn(
                f'plugin VST3 Convolver.vst3 {registry["vst3"]["macos_bundle_id"]} {receipts["vst3_package_id"]}',
                script,
            )
            self.assertNotIn('plugin Components', script)
            self.assertIn(f'tools {receipts["tools_package_id"]}', script)
            self.assertIn('[ "$(id -u)" -eq 0 ] || exit 0', script)
            self.assertTrue(script.rstrip().endswith('exit 0'))
            if shutil.which('shellcheck'):
                subprocess.run(['shellcheck', '-s', 'sh', output / 'tidy-scripts/postinstall'], check=True)

    @unittest.skipUnless(Path('/usr/bin/perl').exists() and shutil.which('sh'), 'uses the macOS system Perl and sh')
    def test_old_examples_go_on_upgrade(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stage, output = root / 'stage', root / 'installer'
            (stage / 'bin').mkdir(parents=True)
            (stage / 'bin/convolver').write_bytes(b'owned')
            self.installers.prepare(stage, output, 'Darwin', {'version': '1.2.3'})
            script = output / 'tools-scripts/preinstall'
            support = root / 'home folder/Library/Application Support/Convolver'
            old = support / 'presets'
            echo = old / 'echo-48000-stereo'
            echo.mkdir(parents=True)
            owned = echo / 'impulse.wav'
            owned.write_bytes(b'old impulse')
            edited = echo / 'filter.cfg'
            edited.write_bytes(b'edited config')
            manifest = support / 'artifact-manifest.json'

            def upgrade():
                subprocess.run(['sh', script, 'package.pkg', support, '/'], check=True)

            for record in (None, '{', '[]', '{"files": []}', '{"files": {}}'):
                with self.subTest(record=record):
                    if record is not None:
                        manifest.write_text(record, encoding='utf-8')
                    upgrade()
                    self.assertEqual(owned.read_bytes(), b'old impulse')

            def digest(data):
                return hashlib.sha256(data).hexdigest()

            files = {
                'presets/echo-48000-stereo/impulse.wav': digest(owned.read_bytes()),
                'presets/echo-48000-stereo/filter.cfg': digest(b'shipped config'),
                'presets/identity-44100-mono/filter.cfg': digest(b'unchanged'),
                'presets/my-room.cfg': digest(b'own file'),
            }
            other = old / 'identity-44100-mono'
            other.mkdir()
            (other / 'filter.cfg').write_bytes(b'unchanged')
            (old / 'my-room.cfg').write_bytes(b'own file')
            linked = old / 'repeat-48000-mono'
            library = old / 'user-library'
            library.mkdir()
            library_ir = library / 'impulse.wav'
            library_ir.write_bytes(b'my library')
            linked.symlink_to(library, target_is_directory=True)
            files['presets/repeat-48000-mono/impulse.wav'] = digest(library_ir.read_bytes())
            independent = old / 'echo-44100-stereo'
            independent.mkdir()
            (independent / 'impulse.wav').write_bytes(b'unchanged')
            (independent / '.DS_Store').write_bytes(b'Finder metadata')
            files['presets/echo-44100-stereo/impulse.wav'] = digest(b'unchanged')
            custom = old / 'identity-44100-stereo'
            custom.mkdir()
            (custom / 'impulse.wav').write_bytes(b'unchanged')
            own = custom / 'filter.vstpreset'
            own.write_bytes(b'own preset')
            files['presets/identity-44100-stereo/impulse.wav'] = digest(b'unchanged')
            manifest.write_text(json.dumps({'files': files}), encoding='utf-8')
            upgrade()
            upgrade()  # A retry preserves the same files.
            self.assertEqual(owned.read_bytes(), b'old impulse')
            self.assertTrue(linked.is_symlink())
            self.assertEqual(library_ir.read_bytes(), b'my library')
            self.assertEqual((custom / 'impulse.wav').read_bytes(), b'unchanged')
            self.assertEqual(list(independent.iterdir()), [independent / '.DS_Store'])
            self.assertFalse(other.exists())
            self.assertEqual(edited.read_bytes(), b'edited config')
            self.assertEqual(own.read_bytes(), b'own preset')
            self.assertEqual((old / 'my-room.cfg').read_bytes(), b'own file')

    def test_windows_installer_replaces_a_copied_bundle(self):
        with tempfile.TemporaryDirectory() as temporary:
            plugin = 'VST3/Convolver.vst3/Contents/x86_64-win/Convolver.vst3'
            stage, output = Path(temporary) / 'stage', Path(temporary) / 'installer'
            (stage / plugin).parent.mkdir(parents=True)
            (stage / plugin).write_bytes(b'owned')
            (stage / 'bin').mkdir()
            (stage / 'bin/convolver.exe').write_bytes(bytes(3 * 2**20))
            reader, probe = Path(temporary) / 'reader.exe', Path(temporary) / 'probe.exe'
            # REL-31: no Windows installer without its moduleinfo.json reader,
            # nor (REL-55) its check for files in use.
            with self.assertRaisesRegex(ValueError, 'moduleinfo.json reader'):
                self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, reader=reader, probe=probe)
            reader.write_bytes(b'reader')
            with self.assertRaisesRegex(ValueError, 'files in use'):
                self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, reader=reader, probe=probe)
            self.assertFalse(output.exists())
            probe.write_bytes(b'probe')
            self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, reader=reader, probe=probe)
            install = (output / 'install-files.nsh').read_text(encoding='utf-8')
            self.assertLess(install.index('RMDir /r "$COMMONFILES64\\VST3\\Convolver.vst3"'), install.index('File '))
            self.assertNotIn('RMDir /r "$COMMONFILES64\\VST3"', install)
            # REL-34: the installer checks that bundle before it changes anything.
            architecture = (output / 'architecture.nsh').read_text(encoding='utf-8')
            self.assertIn('!define CONVOLVER_COMMON_BUNDLE "$COMMONFILES64\\VST3\\Convolver.vst3"', architecture)
            nsis = (ROOT / 'packaging/windows/installer.nsi').read_text(encoding='utf-8')
            on_init = nsis[nsis.index('Function .onInit') : nsis.index('FunctionEnd', nsis.index('Function .onInit'))]
            self.assertIn('Call CheckCommonCopy', on_init)
            # REL-55: before the previous uninstaller runs or the bundle is
            # replaced, the check covers the bundle and everything the
            # previous version installed in its folder (presets/ in packages
            # before REL-32); its uninstaller need only be movable (REL-54).
            main = nsis[nsis.index('Section "Convolver" SecMain') :]
            check = main.index('nsExec::ExecToStack \'"$PLUGINSDIR\\install-probe.exe"')
            self.assertLess(check, main.index('ExecWait'))
            self.assertLess(check, main.index('!include "${GENERATED}\\install-files.nsh"'))
            # The bundle is removed whole, so its folders are checked too.
            self.assertIn('--whole "${CONVOLVER_COMMON_BUNDLE}"', main[: main.index('ExecWait')])
            self.assertIn('--movable "Uninstall.exe"', main)
            # REL-55: and that each drive has room for the new files, with a
            # tenth more, rounded up, and 1 MB besides.
            self.assertLess(main.index('${DriveSpace}'), main.index('ExecWait'))
            self.assertEqual(
                (output / 'space.nsh').read_text(encoding='utf-8'),
                '!define CONVOLVER_BUNDLE_MB 2\n!define CONVOLVER_INSTALL_MB 5\n',
            )
            self.assertIn('!include "${GENERATED}\\space.nsh"', nsis)
            previous = (output / 'previous-files.nsh').read_text(encoding='utf-8')
            for name in ('bin', 'docs', 'examples', 'licenses', 'VERSION.txt', 'artifact-manifest.json', 'presets'):
                self.assertIn(f'"{name}"', previous)

    def test_silent_windows_installs_never_wait_for_an_answer(self):
        # REL-61: with /S, NSIS still shows a message box that gives no
        # answer of its own (/SD), and nobody may be there to close it.
        nsis = (ROOT / 'packaging/windows/installer.nsi').read_text(encoding='utf-8')
        boxes = [line.strip() for line in nsis.splitlines() if line.strip().startswith('MessageBox ')]
        self.assertTrue(boxes)
        self.assertEqual([box for box in boxes if not box.endswith(' /SD IDOK')], [])

    @unittest.skipIf(sys.platform == 'win32', 'symbolic links may require administrator rights on Windows')
    def test_macos_uninstall_refuses_link_to_other_scope(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            mapping = self.installers.destinations(['bin/convolver'], 'Darwin')
            support = root / 'user/Library/Application Support/Convolver'
            support.mkdir(parents=True)
            other = root / 'other-scope'
            other.mkdir()
            tool = other / 'convolver'
            tool.write_bytes(b'keep')
            (support / 'bin').symlink_to(other, target_is_directory=True)
            script = support / 'uninstall.sh'
            self.installers.write_uninstaller(mapping, script)
            result = subprocess.run(['sh', script], capture_output=True, text=True, check=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('symbolic link', result.stderr)
            self.assertTrue(script.exists())
            self.assertEqual(tool.read_bytes(), b'keep')


if __name__ == '__main__':
    unittest.main()
