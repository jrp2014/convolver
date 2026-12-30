# SPDX-License-Identifier: GPL-2.0-or-later
"""Release policy rejects ambiguous or incomplete candidate contracts."""

import copy
import importlib.util
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]


class PolicyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        script = ROOT / 'scripts/release/contract.py'
        assert script.is_file(), 'release contract validator is missing'
        spec = importlib.util.spec_from_file_location('contract', script)
        cls.contract = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.contract)
        cls.policy = cls.contract.load_policy(ROOT / 'packaging/release-policy.json')

    def test_repository_policy(self):
        self.contract.validate_policy(self.policy, ROOT)

    def test_pinned_version_is_refused(self):
        # CI-6: the policy says where a dependency comes from; builds resolve
        # and record the release (scripts/release/resolve.py).
        for key in ('sha256', 'revision', 'version'):
            policy = copy.deepcopy(self.policy)
            policy['dependencies']['fftw'][key] = 'x'
            with self.assertRaisesRegex(ValueError, f'does not pin a {key}'):
                self.contract.validate_policy(policy, ROOT)

    def test_older_tags_use_vendored_pffft(self):
        policy = copy.deepcopy(self.policy)
        del policy['dependencies']['pffft']
        with self.assertRaisesRegex(ValueError, 'missing or unexpected'):
            self.contract.validate_policy(policy)
        policy['schema'] = 2
        self.contract.validate_policy(policy)

    def test_channel_is_named(self):
        # REL-21: the artifact manifest records the policy's channel.
        for value in (None, '', 1):
            policy = copy.deepcopy(self.policy)
            policy['channel'] = value
            with self.subTest(channel=value), self.assertRaisesRegex(ValueError, 'channel must name'):
                self.contract.validate_policy(policy, ROOT)

    def test_missing_upstream(self):
        policy = copy.deepcopy(self.policy)
        del policy['dependencies']['lv2']['upstream']
        with self.assertRaisesRegex(ValueError, 'lv2: missing https upstream'):
            self.contract.validate_policy(policy, ROOT)

    def test_submodule_fetched_by_commit(self):
        policy = copy.deepcopy(self.policy)
        policy['dependencies']['vst3-base']['url'] = 'https://example.org/vst3_base-{version}.tar.gz'
        with self.assertRaisesRegex(ValueError, 'vst3-base: a submodule archive is fetched by commit'):
            self.contract.validate_policy(policy, ROOT)
        policy = copy.deepcopy(self.policy)
        policy['dependencies']['vst3-base']['submodule_of'] = 'vst3-cmake'
        with self.assertRaisesRegex(ValueError, 'submodule_of must name a top-level dependency'):
            self.contract.validate_policy(policy, ROOT)

    def test_records_name_exact_releases(self):
        record = {
            'version': '1.18.10',
            'revision': '5' * 40,
            'url': 'https://example.org/lv2.tar.gz',
            'sha256': '0' * 64,
            'license': 'ISC',
            'archive': 'lv2.tar.gz',
            'directory': 'lv2',
        }
        self.contract.validate_records({'lv2': record})
        for key, value, message in (
            ('sha256', 'x', 'sha256'),
            ('revision', 'main', 'immutable revision'),
            ('url', 'http://example.org', 'URL'),
        ):
            with self.assertRaisesRegex(ValueError, message):
                self.contract.validate_records({'lv2': dict(record, **{key: value})})
        with self.assertRaisesRegex(ValueError, 'no record for dependencies'):
            self.contract.with_records(self.policy, {'lv2': record})

    def test_unknown_format(self):
        policy = copy.deepcopy(self.policy)
        policy['dependencies']['lv2']['formats'] = ['clap']
        with self.assertRaisesRegex(ValueError, 'formats'):
            self.contract.validate_policy(policy, ROOT)

    def test_missing_format_dependency(self):
        policy = copy.deepcopy(self.policy)
        del policy['dependencies']['audiounitsdk']
        with self.assertRaisesRegex(ValueError, 'missing or unexpected'):
            self.contract.validate_policy(policy, ROOT)

    def test_dependencies_follow_formats_and_backend(self):
        used = self.contract.used_dependencies
        vst3 = {'vst3sdk', 'vst3-base', 'vst3-cmake', 'vst3-pluginterfaces', 'vst3-public-sdk'}
        self.assertEqual(used(self.policy, ('vst3',), 'PFFFT'), vst3 | {'libsndfile', 'pffft'})
        self.assertEqual(used(self.policy, ('vst3',), 'OOURA'), vst3 | {'libsndfile'})
        self.assertEqual(used(self.policy, ('vst3',), 'FFTW'), vst3 | {'libsndfile', 'fftw'})
        self.assertEqual(used(self.policy, ('lv2',), 'PFFFT'), {'lv2', 'libsndfile', 'pffft'})
        self.assertEqual(used(self.policy, ('au',), 'ACCELERATE'), {'audiounitsdk', 'libsndfile'})
        for os_name, expected in [('Darwin', set()), ('Linux', {'pffft'}), ('Windows', {'pffft'})]:
            with self.subTest(os=os_name), mock.patch.object(self.contract, 'system', return_value=os_name):
                self.assertEqual(used(self.policy, ('vst3',), 'AUTO'), vst3 | {'libsndfile'} | expected)
        with self.assertRaisesRegex(ValueError, 'unknown plug-in formats'):
            used(self.policy, ('clap',))

    def test_conflicting_version(self):
        policy = copy.deepcopy(self.policy)
        policy['version'] = '99.0.0'
        with self.assertRaisesRegex(ValueError, 'version'):
            self.contract.validate_policy(policy, ROOT)

    def test_duplicate_artifact(self):
        policy = copy.deepcopy(self.policy)
        policy['platforms'][1]['artifact'] = policy['platforms'][0]['artifact']
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            self.contract.validate_policy(policy, ROOT)

    def test_missing_architecture_artifact(self):
        policy = copy.deepcopy(self.policy)
        del policy['platforms'][0]['artifact']
        with self.assertRaisesRegex(ValueError, 'artifact'):
            self.contract.validate_policy(policy, ROOT)

    def test_platform_formats(self):
        # Platform 0 is Windows, platform 1 macOS: no Audio Unit off macOS, VST3 always.
        self.assertEqual([p['os'] for p in self.policy['platforms'][:2]], ['Windows', 'Darwin'])
        for platform, formats in ((0, ['au', 'vst3']), (1, ['au']), (1, None), (1, ['vst3', 'clap'])):
            policy = copy.deepcopy(self.policy)
            policy['platforms'][platform]['formats'] = formats
            with self.subTest(platform=platform, formats=formats), self.assertRaisesRegex(
                ValueError, 'formats|Audio Unit'
            ):
                self.contract.validate_policy(policy, ROOT)

    def test_window_programs(self):
        # VST3-13: only a Linux package, each program by its name with the
        # desktop libraries it may need.
        linux = next(i for i, p in enumerate(self.policy['platforms']) if p['os'] == 'Linux')
        other = next(i for i, p in enumerate(self.policy['platforms']) if p['os'] != 'Linux')
        good = {'convolver-window-qt6': ['libQt6Widgets.so.6']}
        for platform, programs in (
            (other, good),
            (linux, ['convolver-window-qt6']),
            (linux, {'convolver-window-qt6': []}),
            (linux, {'convolver-window-qt6': 'libQt6Widgets.so.6'}),
            (linux, {'convolver-window-qt6': ['']}),
            (linux, {'../convolver-window-qt6': ['libQt6Widgets.so.6']}),
            (linux, {'window-qt6': ['libQt6Widgets.so.6']}),
        ):
            policy = copy.deepcopy(self.policy)
            policy['platforms'][platform]['window_programs'] = programs
            with self.subTest(platform=platform, programs=programs), self.assertRaisesRegex(
                ValueError, 'window_programs'
            ):
                self.contract.validate_policy(policy, ROOT)
        policy = copy.deepcopy(self.policy)
        policy['platforms'][linux]['window_programs'] = good
        self.contract.validate_policy(policy, ROOT)
        del policy['platforms'][linux]['window_programs']
        self.contract.validate_policy(policy, ROOT)

    def test_system_formats(self):
        # A corresponding-source rebuild makes what the candidates ship.
        self.assertEqual(self.contract.system_formats(self.policy, 'Darwin'), ['vst3', 'au'])
        self.assertEqual(self.contract.system_formats(self.policy, 'Linux'), ['vst3', 'lv2'])
        with self.assertRaisesRegex(ValueError, 'no packages'):
            self.contract.system_formats(self.policy, 'FreeBSD')
        # VST3-13: and on Linux the VST3 plug-in's window programs.
        self.assertTrue(self.contract.system_window(self.policy, 'Linux'))
        self.assertFalse(self.contract.system_window(self.policy, 'Darwin'))
        self.assertFalse(self.contract.system_window(self.policy, 'Windows'))

    def test_production_rules(self):
        # REL-1, jrp's decision of 26 November 2026: macOS signed and
        # notarized, Windows unsigned, no named-host test on Windows and Linux.
        # 6 December 2026: no upgrade test on Windows and Linux and no
        # uninstall test of the ZIPs, which no check runs on the shipped files.
        rules = {p['id']: p['production'] for p in self.policy['platforms']}
        self.assertEqual(rules['macos-arm64'], {'signed': True, 'unverified': ['uninstall']})
        self.assertEqual(
            rules['macos-x86_64'],
            {'signed': True, 'unverified': ['uninstall'], 'host_execution': ['native-intel', 'rosetta']},
        )
        for unsigned in ('windows-x86_64', 'windows-x86', 'linux-x86_64', 'linux-aarch64'):
            self.assertEqual(rules[unsigned], {'signed': False, 'unverified': ['host', 'upgrade', 'uninstall']})
        # A tag's policy from before these rules has none, and still loads.
        policy = copy.deepcopy(self.policy)
        del policy['platforms'][0]['production']
        self.contract.validate_policy(policy, ROOT)
        for change, words in [
            ({'signed': 'yes', 'unverified': []}, 'production must give'),
            ({'signed': True}, 'production must give'),
            ({'signed': False, 'unverified': ['host'], 'host_execution': ['rosetta']}, 'supported Intel Mac'),
            (
                {'signed': True, 'unverified': ['listening']},
                "evidence that production does not ask for: \\['listening'\\]",
            ),
        ]:
            policy = copy.deepcopy(self.policy)
            policy['platforms'][0]['production'] = change
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, words):
                self.contract.validate_policy(policy, ROOT)

    def test_production_switch_and_evidence_kinds(self):
        # REL-15: production_enabled is a JSON boolean, and the evidence
        # production asks for a list of distinct names. Both are required:
        # every tag's policy has them, and the gate reads them directly.
        for value in ('false', 0, None, []):
            policy = copy.deepcopy(self.policy)
            policy['production_enabled'] = value
            with self.subTest(production_enabled=value), self.assertRaisesRegex(ValueError, 'production_enabled'):
                self.contract.validate_policy(policy, ROOT)
        for value in ([], 'host', ['host', 'host'], ['host', 3], ['']):
            policy = copy.deepcopy(self.policy)
            policy['required_production_evidence'] = value
            with self.subTest(required=value), self.assertRaisesRegex(ValueError, 'required_production_evidence'):
                self.contract.validate_policy(policy, ROOT)
        for field in ('production_enabled', 'required_production_evidence'):
            policy = copy.deepcopy(self.policy)
            del policy[field]
            with self.subTest(missing=field), self.assertRaisesRegex(ValueError, field):
                self.contract.validate_policy(policy, ROOT)
        # A tag from before the per-platform production rules (v0.18.32) loads.
        policy = copy.deepcopy(self.policy)
        for platform in policy['platforms']:
            del platform['production']
        self.contract.validate_policy(policy, ROOT)

    def test_tested_without_evidence(self):
        policy = copy.deepcopy(self.policy)
        policy['platforms'][0]['status'] = 'tested'
        with self.assertRaisesRegex(ValueError, 'evidence'):
            self.contract.validate_policy(policy, ROOT)


if __name__ == '__main__':
    unittest.main()
