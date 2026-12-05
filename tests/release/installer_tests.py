# SPDX-License-Identifier: GPL-2.0-or-later
"""Installer ownership is an exact mapping, never a recursive removal scope."""

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))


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
                self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, architecture, reader)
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
            ):
                (stage / name).parent.mkdir(parents=True, exist_ok=True)
                (stage / name).write_bytes(b'owned')
            self.installers.prepare(stage, output, 'Darwin', {'version': '1.2.3'})
            self.assertTrue((output / 'plugin-payload/Convolver.vst3/Contents/MacOS/Convolver').is_file())
            self.assertTrue((output / 'au-payload/Convolver.component/Contents/MacOS/Convolver').is_file())
            self.assertTrue((output / 'tools-payload/bin/convolver').is_file())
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
                (support / 'VERSION.txt').write_text('old')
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
        self.installers.write_tidy_script(script, '1.2.3', self.BUNDLES, 'org.example.pkg.tools', self.TIDY_ACCOUNT)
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
            self.installers.write_tidy_script(script, '1.2.3', self.BUNDLES, 'org.example.pkg.tools')
            text = script.read_text(encoding='utf-8')
            self.assertNotIn('/dev/console', text)
            if getattr(os, 'geteuid', lambda: 1)() != 0:
                self.skipTest('the script returns at once unless it runs as root')
            for env in ({'USER': 'root'}, {'USER': 'root', 'SUDO_USER': 'root'}, {'USER': '../x'}):
                result = subprocess.run(
                    ['sh', script], capture_output=True, text=True, check=True, env={'PATH': '/usr/bin:/bin', **env}
                )
                self.assertIn('tidied no account', result.stdout, env)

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

    def test_old_examples_list_is_every_published_example(self):
        # REL-32: what packaging/macos-old-examples.json holds (checked
        # against the captured packages by the upgrade check's harness tests),
        # and that the postinstall carries all of it.
        files = self.installers.old_examples()
        self.assertEqual(len(files), 56)
        self.assertIn('README.md', files)
        self.assertIn('examples.json', files)
        self.assertIn('echo-48000-stereo/echo-48000-stereo.vstpreset', files)
        # No published tools package installed the name before PLUG-28.
        self.assertNotIn('echo-48000-stereo/filter.vstpreset', files)
        with tempfile.TemporaryDirectory() as temporary:
            script = Path(temporary) / 'postinstall'
            self.installers.write_old_examples_script(script, '1.2.3')
            text = script.read_text(encoding='utf-8')
        for path, digests in files.items():
            for digest in digests:
                self.assertRegex(digest, '^[0-9a-f]{64}$')
                self.assertRegex(text, rf"(?m)^(owned=')?{re.escape(path)} {digest}'?$")

    @unittest.skipUnless(
        shutil.which('sh') and (shutil.which('shasum') or shutil.which('sha256sum')),
        'needs sh and shasum or sha256sum',
    )
    def test_old_examples_go_on_upgrade(self):
        # REL-32: macOS Installer leaves an earlier tools package's presets/
        # behind, so the tools package's postinstall removes its examples. A
        # file counts as the package's only when its path and contents are a
        # published package's, and an example's folder goes only when all of
        # it is the package's, so the account's own files, whatever their
        # names, and the IR files beside them stay (jrp's review of #525).
        # Here the published files are stand-ins.
        def contents(path, version):
            return f'{path} as version {version} shipped it\n'.encode()

        examples = ['echo-48000-stereo', 'identity-48000-stereo', 'repeat-48000-stereo', 'echo-44100-mono']
        shipped = ['README.md', 'examples.json']
        shipped += [
            f'{name}/{file}' for name in examples for file in ('impulse.wav', 'filter.cfg', f'{name}.vstpreset')
        ]
        files = {
            path: sorted(hashlib.sha256(contents(path, version)).hexdigest() for version in (1, 2)) for path in shipped
        }
        with tempfile.TemporaryDirectory() as temporary:
            stage, output = Path(temporary) / 'stage', Path(temporary) / 'installer'
            (stage / 'bin').mkdir(parents=True)
            (stage / 'bin/convolver').write_bytes(b'owned')
            self.installers.prepare(stage, output, 'Darwin', {'version': '1.2.3'})
            script = output / 'tools-scripts/postinstall'
            if shutil.which('shellcheck'):
                subprocess.run(['shellcheck', '-s', 'sh', script], check=True)
            # The same script for the stand-ins.
            with patch.object(self.installers, 'old_examples', return_value=files):
                self.installers.write_old_examples_script(script, '1.2.3')
            outside = Path(temporary) / 'my filters'
            for version, keep in ((1, False), (2, True)):
                support = Path(temporary) / f'home {keep}/Library/Application Support/Convolver'
                old = support / 'presets'
                for path in shipped:
                    (old / path).parent.mkdir(parents=True, exist_ok=True)
                    (old / path).write_bytes(contents(path, version))
                (old / 'repeat-48000-stereo/.DS_Store').write_bytes(b'Finder')
                if keep:
                    # A name an earlier generator gave the examples' presets,
                    # a copy of a shipped .cfg, a shipped file the account
                    # edited, and a new file.
                    (old / 'echo-48000-stereo/filter.vstpreset').write_bytes(b'user preset')
                    (old / 'echo-48000-stereo/copy.cfg').write_bytes(contents('echo-48000-stereo/filter.cfg', 2))
                    with (old / 'identity-48000-stereo/filter.cfg').open('ab') as edited:
                        edited.write(b'# Edited\n')
                    (old / 'mine.vstpreset').write_bytes(b'user preset')
                    # An example's folder that is a link to the account's
                    # own folder, holding unchanged copies.
                    shutil.move(str(old / 'echo-44100-mono'), str(outside))
                    try:
                        (old / 'echo-44100-mono').symlink_to(outside, target_is_directory=True)
                    except OSError:
                        self.skipTest('needs symbolic links (the postinstall runs only on macOS)')
                (support / 'examples').mkdir()
                result = subprocess.run(
                    ['sh', script, 'package.pkg', support.as_posix(), '/'], capture_output=True, text=True, check=True
                )
                self.assertEqual(result.stderr, '')
                left = sorted(p.relative_to(support).as_posix() for p in support.rglob('*'))
                if keep:
                    kept = ['impulse.wav', 'filter.cfg']
                    self.assertEqual(
                        left,
                        sorted(
                            [
                                'examples',
                                'presets',
                                'presets/echo-44100-mono',
                                'presets/mine.vstpreset',
                                'presets/echo-48000-stereo',
                                'presets/echo-48000-stereo/copy.cfg',
                                'presets/echo-48000-stereo/filter.vstpreset',
                                'presets/echo-48000-stereo/echo-48000-stereo.vstpreset',
                                'presets/identity-48000-stereo',
                                'presets/identity-48000-stereo/identity-48000-stereo.vstpreset',
                                *(f'presets/{name}/{file}' for name in examples[:2] for file in kept),
                            ]
                        ),
                    )
                    self.assertEqual((old / 'echo-48000-stereo/filter.vstpreset').read_bytes(), b'user preset')
                    self.assertEqual(len(list(outside.iterdir())), 3, 'a linked folder was followed')
                    self.assertIn('removed 5 example files', result.stdout)
                    self.assertIn('kept your own files there', result.stdout)
                else:
                    self.assertEqual(left, ['examples'])
                    self.assertIn(f'removed 14 example files of an earlier version and {old.as_posix()}', result.stdout)
            # Anywhere but a Convolver tools folder, nothing happens.
            elsewhere = Path(temporary) / 'elsewhere'
            (elsewhere / 'presets').mkdir(parents=True)
            (elsewhere / 'presets/README.md').write_bytes(contents('README.md', 1))
            subprocess.run(['sh', script, 'package.pkg', elsewhere.as_posix(), '/'], check=True)
            self.assertTrue((elsewhere / 'presets/README.md').exists())
            # A list with a path the script would have to quote is refused.
            with patch.object(self.installers, 'OLD_EXAMPLE_FILES', Path(temporary) / 'unsafe.json'):
                (Path(temporary) / 'unsafe.json').write_text(json.dumps({'files': {"it's/x": ['0' * 64]}}))
                with self.assertRaisesRegex(ValueError, 'unsafe path'):
                    self.installers.old_examples()

    def test_windows_installer_replaces_a_copied_bundle(self):
        with tempfile.TemporaryDirectory() as temporary:
            plugin = 'VST3/Convolver.vst3/Contents/x86_64-win/Convolver.vst3'
            stage, output = Path(temporary) / 'stage', Path(temporary) / 'installer'
            (stage / plugin).parent.mkdir(parents=True)
            (stage / plugin).write_bytes(b'owned')
            reader = Path(temporary) / 'reader.exe'
            # REL-31: no Windows installer without its moduleinfo.json reader.
            with self.assertRaisesRegex(ValueError, 'moduleinfo.json reader'):
                self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, reader=reader)
            self.assertFalse(output.exists())
            reader.write_bytes(b'reader')
            self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, reader=reader)
            install = (output / 'install-files.nsh').read_text(encoding='utf-8')
            self.assertLess(install.index('RMDir /r "$COMMONFILES64\\VST3\\Convolver.vst3"'), install.index('File '))
            self.assertNotIn('RMDir /r "$COMMONFILES64\\VST3"', install)
            # REL-34: the installer checks that bundle before it changes anything.
            architecture = (output / 'architecture.nsh').read_text(encoding='utf-8')
            self.assertIn('!define CONVOLVER_COMMON_BUNDLE "$COMMONFILES64\\VST3\\Convolver.vst3"', architecture)
            nsis = (ROOT / 'packaging/windows/installer.nsi').read_text(encoding='utf-8')
            on_init = nsis[nsis.index('Function .onInit') : nsis.index('FunctionEnd', nsis.index('Function .onInit'))]
            self.assertIn('Call CheckCommonCopy', on_init)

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
