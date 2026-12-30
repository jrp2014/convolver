# SPDX-License-Identifier: GPL-2.0-or-later
"""The candidate's package phase takes only what its own build phase staged
(REL-1): the same platform, the same source archive, packaged once."""

import json
import shutil
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
import candidate  # noqa: E402
from contract import macos_target, sha256  # noqa: E402


class PhaseTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.temp = Path(temp.name)
        self.archive = self.temp / 'Convolver-source.tar.gz'
        self.archive.write_bytes(b'source')
        self.work = self.temp / 'work'
        (self.work / 'stage').mkdir(parents=True)
        self.output = self.temp / 'assets'

    def built(self, **changes):
        record = {'platform': 'linux-x86_64', 'archive_sha256': sha256(self.archive)}
        record.update(changes)
        (self.work / candidate.BUILT).write_text(json.dumps(record), encoding='utf-8')

    def package(self):
        candidate.package(self.archive, 'linux-x86_64', self.work, self.output)

    def test_needs_the_build_phase(self):
        with self.assertRaisesRegex(ValueError, 'run --phase build first'):
            self.package()

    def test_refuses_another_platform_or_archive(self):
        for changes in ({'platform': 'windows-x86_64'}, {'archive_sha256': '0' * 64}):
            with self.subTest(changes=changes):
                self.built(**changes)
                with self.assertRaisesRegex(ValueError, 'not linux-x86_64 from this archive'):
                    self.package()

    def test_packages_once(self):
        self.built()
        for packaged in (self.work / 'stage/artifact-manifest.json', self.work / 'package-source'):
            with self.subTest(packaged=packaged.name):
                packaged.write_text('{}', encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'already been packaged'):
                    self.package()
                packaged.unlink()

    def test_output_must_be_new(self):
        self.built()
        self.output.mkdir()
        with self.assertRaisesRegex(ValueError, 'output directory must be new'):
            self.package()
        self.assertFalse((self.work / 'stage/artifact-manifest.json').exists())

    def bundle_archive(self, changed=None):
        """A source archive whose bundle holds one script and its manifest."""
        bundle = self.temp / 'bundle/Convolver-source'
        script = bundle / 'convolver/scripts/release/verify_artifact.py'
        script.parent.mkdir(parents=True)
        script.write_text('checked', encoding='utf-8')
        manifest = {'schema': 2, 'files': {'convolver/scripts/release/verify_artifact.py': sha256(script)}}
        (bundle / 'source-manifest.json').write_text(json.dumps(manifest), encoding='utf-8')
        if changed:
            script.write_text(changed, encoding='utf-8')
        with tarfile.open(self.archive, 'w:gz') as tar:
            tar.add(bundle, arcname='Convolver-source')
        return manifest

    def test_packages_from_a_fresh_copy_of_the_archive(self):
        # The build and its tests ran as the same user and write into their
        # own copy: the package phase runs only the archive's scripts.
        manifest = self.bundle_archive()
        self.built()
        built_copy = self.work / 'Convolver-source/convolver/scripts/release'
        built_copy.mkdir(parents=True)
        (built_copy / 'verify_artifact.py').write_text('changed by a test', encoding='utf-8')
        bundle = self.work / 'package-source/Convolver-source'
        with self.assertRaises(FileNotFoundError) as raised:
            self.package()
        self.assertEqual(Path(raised.exception.filename), bundle / 'convolver/packaging/release-policy.json')
        self.assertEqual(candidate.checked_manifest(bundle), manifest)

    def test_refuses_an_archive_that_does_not_match_its_manifest(self):
        self.bundle_archive(changed='not what the manifest lists')
        self.built()
        with self.assertRaisesRegex(
            ValueError, 'inventory/hash mismatch: convolver/scripts/release/verify_artifact.py'
        ):
            self.package()

    def test_only_the_bundles_own_manifest_is_exempt(self):
        # REL-67: a file of the same name anywhere else is listed like any other.
        self.bundle_archive()
        bundle = self.temp / 'bundle/Convolver-source'
        (bundle / 'convolver/source-manifest.json').write_text('{}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'inventory/hash mismatch: convolver/source-manifest.json'):
            candidate.checked_manifest(bundle)

    def test_configure_passes_the_release_channel(self):
        # REL-26: the package's VERSION.txt names the channel the policy gives.
        policy = {'channel': 'production', 'dependencies': {}}
        platform = {'formats': ['vst3'], 'backend': 'FFTW', 'architecture': 'x86_64'}
        command = candidate.configure_command(
            'cmake', ROOT, Path('build'), Path('sdk'), Path('prefix'), Path('deps'), policy, platform
        )
        self.assertIn('-DCONVOLVER_RELEASE_CHANNEL=production', command)
        self.assertIn('-DCMAKE_OSX_DEPLOYMENT_TARGET=' + macos_target(ROOT), command)  # CI-114.
        # VST3-13: the window programs are built only for a platform whose
        # policy ships them.
        window = '-DCONVOLVER_BUILD_LINUX_WINDOW=ON'
        self.assertNotIn(window, command)
        with_programs = dict(platform, window_programs={'convolver-window-qt6': ['libQt6Widgets.so.6']})
        command = candidate.configure_command(
            'cmake', ROOT, Path('build'), Path('sdk'), Path('prefix'), Path('deps'), policy, with_programs
        )
        self.assertIn(window, command)

    def test_build_needs_a_new_work_directory(self):
        with self.assertRaisesRegex(ValueError, 'work directory must be new'):
            candidate.build(self.archive, 'linux-x86_64', self.work, 'cmake')


class ArchiveInstallerTests(unittest.TestCase):
    """REL-51: the installers are made by the source archive's installers.py
    from the archive's identities and scripts, never the checkout's, even
    where the two differ."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.temp = Path(temp.name)
        self.source = self.temp / 'archive/convolver'
        for name in (
            'VERSION',
            'packaging/release-policy.json',
            'scripts/helpers.py',
            'scripts/release/contract.py',
            'scripts/release/installers.py',
        ):
            (self.source / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, self.source / name)
        identities = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))
        identities['vst3']['processor_class_id'] = '0123456789ABCDEF0123456789ABCDEF'
        identities['macos_installer']['tools_package_id'] = 'org.example.archive.tools'
        (self.source / 'plugins').mkdir()
        (self.source / 'plugins/identities.json').write_text(json.dumps(identities), encoding='utf-8')
        (self.source / 'packaging/macos').mkdir()
        self.prune = "#!/bin/sh\n# The archive's own preinstall script.\n"
        (self.source / 'packaging/macos/prune-old-examples.sh').write_text(self.prune, encoding='utf-8')
        self.stage = self.temp / 'stage'
        for name in ('VST3/Convolver.vst3/Contents/Info.plist', 'bin/convolver', 'examples/try/a.wav'):
            (self.stage / name).parent.mkdir(parents=True, exist_ok=True)
            (self.stage / name).write_bytes(b'staged')

    def test_windows_installer_reads_the_archive_identities(self):
        reader = self.temp / 'convolver-moduleinfo-reader.exe'
        reader.write_bytes(b'reader')
        probe = self.temp / 'convolver-install-probe.exe'
        probe.write_bytes(b'probe')
        generated = self.temp / 'installer'
        candidate.installer_sources(self.source, self.stage, generated, 'Windows', 'x86_64', reader, probe)
        # REL-55: the installer carries the check for files in use.
        self.assertEqual((generated / 'install-probe.exe').read_bytes(), b'probe')
        architecture = (generated / 'architecture.nsh').read_text(encoding='utf-8')
        self.assertIn('0123456789ABCDEF0123456789ABCDEF', architecture)
        checkout = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))
        self.assertNotIn(checkout['vst3']['processor_class_id'], architecture)

    def test_macos_installer_reads_the_archive_identities_and_scripts(self):
        generated = self.temp / 'installer'
        candidate.installer_sources(self.source, self.stage, generated, 'Darwin')
        self.assertEqual((generated / 'tools-scripts/preinstall').read_text(encoding='utf-8'), self.prune)
        self.assertNotEqual((ROOT / 'packaging/macos/prune-old-examples.sh').read_text(encoding='utf-8'), self.prune)
        self.assertIn('org.example.archive.tools', (generated / 'tidy-scripts/postinstall').read_text(encoding='utf-8'))


if __name__ == '__main__':
    unittest.main()
