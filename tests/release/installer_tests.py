# SPDX-License-Identifier: GPL-2.0-or-later
"""Installer ownership is an exact mapping, never a recursive removal scope."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))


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
                'presets/identity-48000-stereo/identity-48000-stereo.vstpreset',
                'bin/convolver-preset.exe',
            ],
            'Windows',
        )
        self.assertEqual(owned['bin/convolver-preset.exe'], '$INSTDIR\\bin\\convolver-preset.exe')
        self.assertEqual(
            owned['VST3/Convolver.vst3/Contents/x86_64-win/Convolver.vst3'],
            '$COMMONFILES64\\VST3\\Convolver.vst3\\Contents\\x86_64-win\\Convolver.vst3',
        )
        user_files = {'$INSTDIR\\presets\\my-own.vstpreset', '$COMMONFILES64\\VST3\\Other.vst3'}
        self.assertTrue(user_files.isdisjoint(owned.values()))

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
                ('x86_64', ['"x86_64"', '"$PROGRAMFILES64"', ' 64', ' 32', '"x64"']),
                ('x86', ['"x86"', '"$PROGRAMFILES32"', ' 32', ' 64', '"x86"']),
            ):
                stage, output = Path(temporary) / architecture, Path(temporary) / (architecture + '-installer')
                (stage / plugin).parent.mkdir(parents=True)
                (stage / plugin).write_bytes(b'owned')
                self.installers.prepare(stage, output, 'Windows', {'version': '1.2.3'}, architecture)
                defines = (output / 'architecture.nsh').read_text(encoding='utf-8').splitlines()
                self.assertEqual(
                    [line.split(' ', 2)[1] for line in defines],
                    [
                        'CONVOLVER_ARCHITECTURE',
                        'CONVOLVER_PROGRAM_FILES',
                        'CONVOLVER_REGISTRY_VIEW',
                        'CONVOLVER_OTHER_REGISTRY_VIEW',
                        'CONVOLVER_VC_RUNTIME',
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
                'presets/identity.vstpreset',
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
            preset = user_support / 'presets/custom.vstpreset'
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
