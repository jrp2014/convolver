# SPDX-License-Identifier: GPL-2.0-or-later
"""Preparing a draft pre-release must refuse any run, tag or file that is not
the candidate it claims to be (REL-8), and attach only the published files:
every platform's packages and the source (REL-9). A full release must also
meet every production gate that jrp's current requirements ask for, and its
notes say what is unsigned or not verified (REL-1)."""

import contextlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock
from urllib.parse import parse_qs, urlsplit

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
import prepare_release  # noqa: E402
import tag_ci  # noqa: E402
from contract import load_policy, sha256  # noqa: E402

# Pre-commit runs these tests as a Git hook, whose GIT_DIR or GIT_INDEX_FILE
# would point the scratch repositories' commands, the script's among them,
# at the real one.
for key in [key for key in os.environ if key.startswith('GIT_')]:
    del os.environ[key]


def git(directory, *args):
    return subprocess.run(
        ['git', '-C', str(directory), *args], capture_output=True, text=True, check=True
    ).stdout.strip()


# How the notes give the fixture's host coverage (REL-1's beta gate names each test's own).
C = ', at 44.1, 48 and 96 kHz on mono and stereo tracks'


class TagCiTests(unittest.TestCase):
    def setUp(self):
        self.passed = {
            'id': 123,
            'run_number': 11,
            'run_attempt': 1,
            'event': 'workflow_dispatch',
            'head_branch': 'v1.2.3',
            'head_sha': 'abc',
            'status': 'completed',
            'conclusion': 'success',
        }

    def check(self, *pages, rehearsal=False, workloads=None):
        # Only the native workflow has this history. The other five pass, as
        # does the reported workloads run unless `workloads` gives its history.
        workflows = []

        def api(command, *, text):
            self.assertEqual(command[:-1], ['gh', 'api', '--paginate', '--slurp'])
            endpoint = urlsplit(command[-1])
            self.assertEqual(
                parse_qs(endpoint.query),
                {
                    'branch': ['v1.2.3'],
                    'head_sha': ['abc'],
                    'event': ['workflow_dispatch'],
                    'per_page': ['100'],
                },
            )
            workflow = re.fullmatch(r'repos/owner/repo/actions/workflows/(\w+)\.yml/runs', endpoint.path).group(1)
            workflows.append(workflow)
            history = pages if workflow == 'regression' else [[self.passed]]
            if workflow == 'workloads' and workloads is not None:
                history = workloads
            return json.dumps([{'workflow_runs': page} for page in history])

        with mock.patch.object(subprocess, 'check_output', side_effect=api), mock.patch('builtins.print') as log:
            result = tag_ci.check_tag_ci('owner/repo', 'v1.2.3', 'abc', rehearsal=rehearsal)
        self.assertCountEqual(workflows, ['regression', 'vst3', 'lv2', 'au', 'fuzz', 'lint', 'workloads'])
        self.lines = [call.args[0] for call in log.call_args_list]
        return result, log.call_args.args[0]

    def test_workloads_are_reported_but_do_not_block(self):
        # REL-48: the release steps run the everyday budget on the tag; a
        # failed or missing run is a warning for a person to settle, never
        # a pass and never a refusal by itself.
        failed = dict(self.passed, id=456, conclusion='failure')
        for history, expected in [
            ([[self.passed]], 'workloads: run 123 passed on v1.2.3.'),
            ([[failed]], '::warning::workloads: run 456 attempt 1 (completed, failure) on v1.2.3.'),
            ([[]], '::warning::workloads: no manual run on v1.2.3.'),
        ]:
            with self.subTest(expected=expected):
                result, last = self.check([self.passed], workloads=history)
                self.assertTrue(result)
                self.assertIn('every required CI workflow passed', last)
                self.assertTrue(any(line.startswith(expected) for line in self.lines), self.lines)

    def test_manual_cli_without_github_event_requires_passing_runs(self):
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            # Stub gh in the child interpreter. The CLI and its environment
            # are real, and Windows need not pass a URL through a batch shell.
            (work / 'sitecustomize.py').write_text(
                'from pathlib import Path\nfrom unittest.mock import patch\n'
                'def api(command, **kwargs):\n'
                "    name = 'candidate' if command[-1].endswith('/actions/runs/123') else 'history'\n"
                '    return Path(name).read_text()\n'
                "patch('subprocess.check_output', side_effect=api).start()\n",
                encoding='utf-8',
            )
            (work / 'candidate').write_text(json.dumps(self.passed), encoding='utf-8')
            env = dict(os.environ, PYTHONPATH=folder, GITHUB_REPOSITORY='owner/repo')
            env.pop('GITHUB_EVENT_NAME', None)
            for history, exit_code, message in [([self.passed], 0, 'passed on v1.2.3'), ([], 1, '::error::Full CI')]:
                with self.subTest(exit_code=exit_code):
                    (work / 'history').write_text(json.dumps([{'workflow_runs': history}]), encoding='utf-8')
                    result = subprocess.run(
                        [sys.executable, str(tag_ci.__file__), 'v1.2.3', 'abc', '123'],
                        cwd=work,
                        env=env,
                        capture_output=True,
                        text=True,
                        check=False,
                    )
                    self.assertEqual(result.returncode, exit_code, result.stderr)
                    self.assertIn(message, result.stdout)
                    self.assertEqual(result.stderr, '')

    def test_tag_ci_help_and_usage_errors(self):
        # Before argparse, --help raised "not enough values to unpack".
        env = dict(os.environ, GITHUB_REPOSITORY='owner/repo')
        result = subprocess.run(
            [sys.executable, str(tag_ci.__file__), '--help'], env=env, capture_output=True, text=True, check=False
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('usage: tag_ci.py [-h] tag sha run_id', result.stdout)
        env.pop('GITHUB_REPOSITORY')
        for args, message in ((['v1.2.3', 'abc'], 'required: run_id'), (['v1.2.3', 'abc', '1'], 'GITHUB_REPOSITORY')):
            with self.subTest(args=args):
                result = subprocess.run(
                    [sys.executable, str(tag_ci.__file__), *args], env=env, capture_output=True, text=True, check=False
                )
                self.assertEqual(result.returncode, 2)
                self.assertIn(message, result.stderr)
                self.assertNotIn('Traceback', result.stderr)

    def test_candidate_rerun_must_still_have_completed_successfully(self):
        for status, conclusion, expected in [
            ('completed', 'success', True),
            ('queued', None, False),
            ('in_progress', None, False),
            ('completed', 'failure', False),
        ]:
            with self.subTest(status=status, conclusion=conclusion):
                reply = json.dumps({'status': status, 'conclusion': conclusion})
                # The refusal is a GitHub Actions error command: keep it out of the job's
                # output, where it would show as an annotation on the release run.
                output = io.StringIO()
                patched = mock.patch.object(subprocess, 'check_output', return_value=reply)
                with patched as api, contextlib.redirect_stdout(output):
                    self.assertEqual(tag_ci.check_candidate_run('owner/repo', '123'), expected)
                    api.assert_called_once_with(['gh', 'api', 'repos/owner/repo/actions/runs/123'], text=True)
                if expected:
                    self.assertEqual(output.getvalue(), '')
                else:
                    self.assertIn(f'::error::Candidate run 123 is {status}', output.getvalue())

    def test_newer_dispatch_supersedes_old_success(self):
        for status, conclusion in [
            ('completed', 'failure'),
            ('completed', 'cancelled'),
            ('queued', None),
            ('in_progress', None),
        ]:
            with self.subTest(status=status, conclusion=conclusion):
                later = dict(self.passed, run_number=12, id=124, status=status, conclusion=conclusion)
                result, message = self.check([self.passed], [later])
                self.assertFalse(result)
                self.assertIn('::error::', message)
                self.assertIn(f'regression: run 124 attempt 1 ({status}', message)
                self.assertIn('rerun the listed run ID', message)

    def test_latest_attempt_of_newest_run_wins(self):
        failed = dict(self.passed, run_attempt=2, conclusion='failure')
        self.assertFalse(self.check([failed, self.passed])[0])
        self.assertTrue(self.check([dict(self.passed, run_attempt=3), failed])[0])
        self.assertTrue(self.check([dict(self.passed, run_number=12), failed])[0])

    def test_no_matching_manual_run(self):
        others = [
            dict(self.passed, event='push'),
            dict(self.passed, head_branch='main'),
            dict(self.passed, head_sha='older'),
        ]
        self.assertFalse(self.check(others)[0])
        result, message = self.check([], rehearsal=True)
        self.assertTrue(result)
        self.assertIn('::warning::', message)
        self.assertIn('regression: no manual run', message)

    def test_api_error_fails_even_a_rehearsal(self):
        failed = mock.patch.object(subprocess, 'check_output', side_effect=subprocess.CalledProcessError(1, 'gh'))
        with failed, self.assertRaises(subprocess.CalledProcessError):
            tag_ci.check_tag_ci('owner/repo', 'v1.2.3', 'abc', rehearsal=True)


class Fixture(unittest.TestCase):
    """A passed candidate run on the current version's tag."""

    # Platforms the tag's policy did not have yet (REL-28: a tag made before
    # the 32-bit Windows package).
    OLDER_TAG_LACKS = ()
    MACOS_BASELINE = 'macOS 15'

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        cls._template_dir = tempfile.TemporaryDirectory(prefix='convolver-prepare-template-')
        template = Path(cls._template_dir.name)
        cls._version = (ROOT / 'VERSION').read_text(encoding='utf-8').strip()
        cls._tag = 'v' + cls._version
        tagged = template / 'tagged'
        (tagged / 'packaging').mkdir(parents=True)
        shutil.copyfile(ROOT / 'VERSION', tagged / 'VERSION')
        # Every tag before REL-1 has a policy without production rules.
        policy = json.loads((ROOT / 'packaging/release-policy.json').read_text(encoding='utf-8'))
        for platform in policy['platforms']:
            platform.pop('production', None)
            if platform['os'] == 'Darwin':
                platform['baseline_candidate'] = cls.MACOS_BASELINE
        policy['platforms'] = [p for p in policy['platforms'] if p['id'] not in cls.OLDER_TAG_LACKS]
        (tagged / 'packaging/release-policy.json').write_text(json.dumps(policy, indent=2), encoding='utf-8')
        git(tagged, 'init', '-q')
        git(tagged, 'add', '.')
        git(tagged, '-c', 'user.name=t', '-c', 'user.email=t@example.org', 'commit', '-qm', 'fixture')
        cls._commit = git(tagged, 'rev-parse', 'HEAD')
        cls._policy = load_policy(tagged / 'packaging/release-policy.json')
        # The complete-preview-candidate files, as collect_candidate.py leaves them.
        root = template / 'candidate'
        root.mkdir()
        assets = [cls._make_asset(root, 'Convolver-source.tar.gz', 'source')]
        platforms = []
        for platform in cls._policy['platforms']:
            name = platform['artifact'].format(version=cls._version)
            assets.append(cls._make_asset(root, name, 'binary'))
            installers = []
            if platform['os'] in ('Darwin', 'Windows'):
                suffix = '-unsigned.pkg' if platform['os'] == 'Darwin' else '-unsigned-setup.exe'
                installers = [name.replace('.zip', suffix)]
                assets.append(cls._make_asset(root, installers[0], 'installer'))
            assets.append(cls._make_asset(root, platform['id'] + '-artifact-manifest.json', 'manifest'))
            platforms.append(
                {
                    'id': platform['id'],
                    'artifact': name,
                    'source_commit': cls._commit,
                    'formats': platform['formats'],
                    'source': 'Convolver-source.tar.gz',
                    'notices': ['licenses/Convolver.txt'],
                    'installers': installers,
                }
            )
        candidate = {
            'schema': 1,
            'version': cls._version,
            'source_commit': cls._commit,
            'assets': assets,
            'platforms': platforms,
        }
        (root / 'candidate.json').write_text(json.dumps(candidate), encoding='utf-8')
        (root / 'SHA256SUMS').write_text(
            ''.join(f'{a["sha256"]}  {a["name"]}\n' for a in sorted(assets, key=lambda a: a['name'])), encoding='utf-8'
        )
        cls._template_tagged = tagged
        cls._template_root = root

    @classmethod
    def tearDownClass(cls):
        cls._template_dir.cleanup()
        super().tearDownClass()

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.temp = Path(temp.name)
        self.version = self._version
        self.tag = self._tag
        self.tagged = self.temp / 'tagged'
        self.root = self.temp / 'candidate'
        shutil.copytree(self._template_tagged, self.tagged)
        shutil.copytree(self._template_root, self.root)
        self.commit = self._commit
        self.policy = load_policy(self.tagged / 'packaging/release-policy.json')
        self.run_record = {
            'id': 42,
            'path': '.github/workflows/release.yml',
            'event': 'workflow_dispatch',
            'conclusion': 'success',
            'head_branch': self.tag,
            'head_sha': self.commit,
            'html_url': 'https://github.com/owner/convolver/actions/runs/42',
        }
        self.output = self.temp / 'out'

    def asset(self, name, kind):
        return self._make_asset(self.root, name, kind)

    @staticmethod
    def _make_asset(root, name, kind):
        path = root / name
        path.write_bytes(name.encode() * 3)
        return {'name': name, 'sha256': sha256(path), 'kind': kind}


class PrepareReleaseTests(Fixture):
    def prepare(self, **changes):
        arguments = {
            'run': self.run_record,
            'root': self.root,
            'tagged': self.tagged,
            'tag': self.tag,
            'repository': 'owner/convolver',
            'qualification': 'Qualified on a named Mac: every entry passed.',
            'output': self.output,
        }
        arguments.update(changes)
        names, problems = prepare_release.prepare(**arguments)
        self.assertEqual(problems, [])
        return names

    def test_attaches_every_platform_and_the_source_but_no_manifest(self):
        # REL-9: Windows and Linux joined macOS from the second preview, and
        # REL-28 added the 32-bit Windows package.
        names = self.prepare()
        version = self.version
        self.assertEqual(
            names,
            [
                f'Convolver-{version}-macos-arm64.zip',
                f'Convolver-{version}-macos-arm64-unsigned.pkg',
                f'Convolver-{version}-macos-x86_64.zip',
                f'Convolver-{version}-macos-x86_64-unsigned.pkg',
                f'Convolver-{version}-windows-x86_64.zip',
                f'Convolver-{version}-windows-x86_64-unsigned-setup.exe',
                f'Convolver-{version}-windows-x86.zip',
                f'Convolver-{version}-windows-x86-unsigned-setup.exe',
                f'Convolver-{version}-linux-x86_64.zip',
                'Convolver-source.tar.gz',
            ],
        )
        sums = (self.output / 'SHA256SUMS').read_text(encoding='utf-8').splitlines()
        self.assertEqual([line.split('  ')[1] for line in sums], names)
        # REL-28: the 32-bit package has its own line under the download table.
        notes = (self.output / 'notes.md').read_text(encoding='utf-8')
        self.assertIn('Windows 11 (x64, and 32-bit hosts)', notes)
        self.assertIn('The `windows-x86` files are for hosts that are themselves 32-bit programs', notes)
        self.assertIn('for macOS 15 or later', notes)
        self.assertIn('macOS 15 or later, Intel', notes)
        self.assertIn('checked only automatically, on Windows Server 2025', notes)
        for line in sums:
            digest, name = line.split('  ')
            self.assertEqual(digest, sha256(self.root / name))
        self.assertEqual(
            (self.output / 'title.txt').read_text(encoding='utf-8'),
            f'Convolver {version} (unsigned developer preview)\n',
        )

    def test_attaches_convolver_doctor_after_the_installers(self):
        # DIAG-51: the 32-bit package's Convolver Doctor, attached on its own,
        # is that package's file byte for byte (its sealed manifest says so).
        candidate = json.loads((self.root / 'candidate.json').read_text(encoding='utf-8'))
        doctor = self.asset(f'Convolver-Doctor-{self.version}-windows-x86-unsigned.exe', 'tool')
        manifest = self.root / 'windows-x86-artifact-manifest.json'
        manifest.write_text(json.dumps({'files': {'bin/convolver-doctor.exe': doctor['sha256']}}), encoding='utf-8')
        for asset in candidate['assets']:
            if asset['name'] == manifest.name:
                asset['sha256'] = sha256(manifest)
        candidate['assets'].append(doctor)
        next(r for r in candidate['platforms'] if r['id'] == 'windows-x86')['tools'] = {
            doctor['name']: 'bin/convolver-doctor.exe'
        }
        (self.root / 'candidate.json').write_text(json.dumps(candidate), encoding='utf-8')
        (self.root / 'SHA256SUMS').write_text(
            ''.join(f'{a["sha256"]}  {a["name"]}\n' for a in sorted(candidate['assets'], key=lambda a: a['name'])),
            encoding='utf-8',
        )
        names = self.prepare()
        self.assertEqual(names[-2:], [doctor['name'], 'Convolver-source.tar.gz'])
        notes = (self.output / 'notes.md').read_text(encoding='utf-8')
        self.assertIn(f'| `{doctor["name"]}` | Windows, any processor | Convolver Doctor |', notes)
        self.assertIn(
            f'run [`{doctor["name"]}`](https://github.com/owner/convolver/releases/download/{self.tag}/{doctor["name"]})',
            notes,
        )
        self.assertIn('also paste the report Convolver Doctor copies.', notes)
        self.assertIn('`convolver-equalizer-apo`, on Windows Convolver Doctor, with example filters', notes)
        # The picker still offers each system's installer.
        self.assertIn(
            f'- Windows, for nearly every host: [`Convolver-{self.version}-windows-x86_64-unsigned-setup.exe`]', notes
        )

    def test_signed_preview_and_mixed_signing_use_each_attached_file(self):
        candidate_path = self.root / 'candidate.json'
        candidate = json.loads(candidate_path.read_text(encoding='utf-8'))
        evidence = {
            'signed': True,
            'notarized': True,
            'team_id': self.policy['macos_signing_team_id'],
            'notary_submission_id': 'a1234567-89ab-cdef-0123-456789abcdef',
        }
        mac = [r for r in candidate['platforms'] if r['id'].startswith('macos-')]
        mac[0].update(evidence)
        candidate_path.write_text(json.dumps(candidate), encoding='utf-8')
        self.prepare()
        mixed = (self.output / 'notes.md').read_text(encoding='utf-8')
        first = mixed.splitlines()[0]
        self.assertIn('Gatekeeper can block unsigned Mac downloads', mixed.split('## Known limitations')[1])
        self.assertIn(f'signing and notarization cover `{mac[0]["artifact"]}` (the contents for a ZIP).', first)
        self.assertIn(f'signing and notarization are absent from `{mac[0]["installers"][0]}`', first)
        self.assertIn(f'`{mac[1]["artifact"]}`', first)
        self.assertIn('The Windows files are unsigned.', first)
        self.assertEqual(
            (self.output / 'title.txt').read_text(encoding='utf-8'), f'Convolver {self.version} (developer preview)\n'
        )
        for record in mac:
            record.update(evidence)
            old = record['installers'][0]
            name = old.replace('-unsigned.pkg', '.pkg')
            (self.root / old).rename(self.root / name)
            next(a for a in candidate['assets'] if a['name'] == old)['name'] = name
            record['installers'] = [name]
            record['installer_evidence'] = {
                name: dict(evidence, notary_submission_id='b1234567-89ab-cdef-0123-456789abcdef')
            }
        candidate_path.write_text(json.dumps(candidate), encoding='utf-8')
        sums = self.root / 'SHA256SUMS'
        sums.write_text(sums.read_text(encoding='utf-8').replace('-unsigned.pkg', '.pkg'), encoding='utf-8')
        self.prepare()
        notes = (self.output / 'notes.md').read_text(encoding='utf-8')
        self.assertIn('The macOS plug-ins, tools and installers are Developer ID signed and notarized.', notes)
        self.assertNotIn('Gatekeeper', notes.split('## Known limitations')[1])
        self.assertNotIn('Unsigned developer preview', notes)
        self.assertIn('Windows shows a SmartScreen warning', notes)
        # Signed but not notarized: the gate refuses it before any notes, and
        # the notes' own reading counts it as unsigned, never as their words.
        record = mac[0]
        record['notarized'] = False
        candidate_path.write_text(json.dumps(candidate), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'not notarized despite signing evidence'):
            self.prepare()
        signers = prepare_release.macos_signing(candidate, {record['artifact']})
        self.assertEqual(signers, {record['artifact']: None})

    def test_notes_give_each_attached_sum_and_no_other(self):
        self.prepare()
        text = (self.output / 'notes.md').read_text(encoding='utf-8')
        for line in (self.output / 'SHA256SUMS').read_text(encoding='utf-8').splitlines():
            digest, name = line.split('  ')
            self.assertIn(f'| `{name}` |', text)
            self.assertIn(f'`{digest}`', text)
        self.assertNotIn('artifact-manifest.json', text)
        self.assertIn('Gatekeeper can block unsigned Mac downloads', text.split('## Known limitations')[1])
        # Each system's own checksum command, and what Windows and Linux lack.
        for words in ('shasum -a 256', 'Get-FileHash', 'sha256sum', 'SmartScreen', 'Visual C++'):
            self.assertIn(words, text)
        self.assertIn('On Linux the VST3 plug-in has no window yet', text)
        # The Windows window (VST3-12) has only been checked on CI.
        self.assertIn('Nobody has tried it in a Windows host', text)
        self.assertIn(
            f'https://github.com/owner/convolver/blob/{self.tag}/docs/use/first-sound-in-a-host.md#optional-load-a-preset',
            text,
        )
        self.assertIn('Nobody has used them in a host yet', text)
        # DOC-64: the user-guide website, at the repository's Pages address.
        self.assertIn('[user-guide website](https://owner.github.io/convolver/)', text)
        # REL-11: where the clean-machine checks ran, and the gap to the minimum systems.
        self.assertIn('ran under the x64 emulation built into Windows', text)
        self.assertIn('macOS 15', text)
        self.assertNotIn('macOS only', text)
        self.assertIn('Qualified on a named Mac: every entry passed.', text)
        self.assertIn(self.commit, text)
        self.assertIn('https://github.com/owner/convolver/actions/runs/42', text)
        self.assertIn(f'https://github.com/owner/convolver/blob/{self.tag}/docs/use/install.md#unsigned-previews', text)
        # What was not checked before publication (jrp's decision of 8 November 2026).
        self.assertIn('Not yet checked: listening in any host', text)
        # VST3-17 is fixed; the release notes' changes list says what is checked.
        self.assertNotIn('Audacity 4 does not keep it', text)
        # jrp checked the fix in Audacity on 21 November 2026; the notes say what is still unchecked.
        self.assertNotIn('not yet in Audacity', text)
        self.assertIn('checked in Audacity 4.0.2 on macOS', text)
        self.assertIn('Reload and reloading when the file changes are checked only by automated tests', text)
        # The new engine was published without a host listening session (jrp, 9 November 2026),
        # and some older projects open at the new default Latency (PERF-2).
        self.assertIn('nobody has listened to it in a host yet', text)
        self.assertIn('Some projects saved with 0.12.12', text)
        self.assertIn(f'https://github.com/owner/convolver/blob/{self.tag}/docs/use/plugin-settings.md#settings', text)
        self.assertIn(f'https://github.com/owner/convolver/blob/{self.tag}/CHANGELOG.md', text)
        # What earlier previews refuse (PLUG-35, jrp's decision of 12 November 2026;
        # the Gain mode's state), and what they play instead in the Audio Unit and LV2.
        self.assertIn('In the Audio Unit and LV2, previews before 0.13.20 have no Gain mode', text)
        self.assertIn('refused as damaged by the first preview, 0.12.12', text)
        self.assertIn('a Gain mode other than Manual is refused by every preview before 0.13.20', text)
        # LV2-9's 100 ms wait mitigates, not rules out, the JUCE host crash (jrp's review of 19 November 2026).
        self.assertIn('this mitigates a host crash rather than ruling it out', text)
        # What evidence each preview has for its changes (0.13.20, 0.14, 0.18.10, 0.18.12,
        # 0.18.29 and since the previous preview, which the notes page names).
        previous = prepare_release.notes_text()['previous']
        self.assertIn(f'Checks of the changes since {previous} include automated tests', text)
        self.assertIn(f'Since {previous}:', text)
        self.assertIn('new in 0.14, the quicker restore of the playing filter', text)
        # VST3-26 changed how the two VST3 halves keep in step. Later host checks name their build.
        self.assertIn("the VST3 plug-in's two halves keep in step", text)
        self.assertIn('https://github.com/owner/convolver/releases/tag/v0.18.12', text)
        self.assertIn('https://github.com/owner/convolver/releases/tag/v0.18.29', text)
        # The host checks not repeated on this version stay listed as unverified (jrp, 8 November 2026);
        # what jrp's live session checked on 0.18.10 is credited to 0.18.10 only.
        self.assertIn('Checked on 0.18.10, built from its tag on one Mac', text)
        self.assertIn('On the signed 0.22.27 and 0.22.33 Apple silicon VST3s, REAPER 7.86', text)
        # Check 10 ran on the 0.16.14 candidate; the chosen-file path changed after it (status.md).
        self.assertIn('a configuration list chosen before playing (failed on 0.18.10, fixed in 0.18.12)', text)
        self.assertIn('with a 0.16.14 test build', text)
        # What a crossover or mono filter gets in Ardour (HOST-10).
        self.assertIn(f'https://github.com/owner/convolver/blob/{self.tag}/docs/use/plugin-hosts.md#ardour', text)
        self.assertIn('new in 0.13.20, the Gain mode', text)
        # What changed since the previous preview, one line per change.
        words = prepare_release.notes_text()
        self.assertIn(f'Since {words["previous"]}:', text)
        base = 'https://github.com/owner/convolver'
        for change in words['changes']:
            # A change may link the tag's guides ({docs}), as limitations do.
            filled = change.replace('{docs}', f'{base}/blob/{self.tag}/docs/use').replace('{base}', base)
            self.assertIn(f'- {filled.replace("{tag}", self.tag)}\n', text)
        # A preview says what was not tried in a host (REL-13 keeps it to previews).
        self.assertIn('nobody has used it in a desktop host yet', text)
        self.assertIn('Nobody has tried it in a Windows host or with a screen reader yet', text)
        # How to report a problem, with what makes a report useful.
        self.assertIn('## Report a problem', text)
        self.assertIn(f'https://github.com/owner/convolver/blob/{self.tag}/docs/use/report-a-problem.md', text)
        for words in ('Copy Diagnostics', 'Convolver log', 'host and version', 'playback', 'export or reopening'):
            self.assertIn(words, text)
        self.assertIn(
            f'https://github.com/owner/convolver/blob/{self.tag}/docs/use/report-a-problem.md#2-collect-convolvers-messages',
            text,
        )
        # Preview users are asked for feedback as well as problems.
        self.assertIn('https://github.com/owner/convolver/issues/new?template=preview_feedback.yml', text)
        self.assertIn("Each preview's changes are in the [changelog]", text)
        # REL-33: a picker names one file per system, the installer where there is
        # one, before the folded table of every file and its SHA-256.
        download = text.split('## Download')[1].split('## Install and first use')[0]
        self.assertIn('**Which file should I download?**', download)
        for platform, name in [
            ('macos-arm64', f'Convolver-{self.version}-macos-arm64-unsigned.pkg'),
            ('macos-x86_64', f'Convolver-{self.version}-macos-x86_64-unsigned.pkg'),
            ('windows-x86_64', f'Convolver-{self.version}-windows-x86_64-unsigned-setup.exe'),
            ('windows-x86', f'Convolver-{self.version}-windows-x86-unsigned-setup.exe'),
            ('linux-x86_64', f'Convolver-{self.version}-linux-x86_64.zip'),
        ]:
            # Beside the 32-bit line, the x64 one says it is for nearly every host.
            chooser = (
                'Windows, for nearly every host' if platform == 'windows-x86_64' else prepare_release.CHOOSERS[platform]
            )
            self.assertIn(
                f'- {chooser}: [`{name}`](https://github.com/owner/convolver/releases/download/{self.tag}/{name})',
                download,
            )
        self.assertLess(download.index('Which file'), download.index('<details><summary>Every file'))
        # REL-38: each Windows runtime is named beside the picker, before the table.
        for runtime in ('`vc_redist.x64.exe`', '`vc_redist.x86.exe`'):
            self.assertLess(download.index(runtime), download.index('<details><summary>Every file'))
        self.assertIn('\n\n</details>', download)
        # The checks and notes on earlier versions are folded below the limitations.
        limitations = text.split('## Known limitations')[1].split('## Report a problem')[0]
        visible, folded = limitations.split('<details><summary>Checks and earlier versions</summary>')
        self.assertIn('Some projects saved with 0.12.12', folded)
        self.assertNotIn('Some projects saved with 0.12.12', visible)
        self.assertIn('On Linux the VST3 plug-in has no window yet', visible)

    def test_notes_text_is_read_as_its_page_says(self):
        # REL-13: the words come from packaging/release-notes.md; each entry's
        # wrapped lines are one line in the notes, and the markers decide
        # who reads a limitation.
        page = self.root / 'release-notes.md'
        good = (
            '# Release notes text\n\nAnything here.\n\n## Previous preview\n\n1.2.3\n\n'
            '## What changed\n\n- One change,\n  wrapped.\n- Another.\n\n'
            '## Known limitations\n\n- For all.\n- <!-- previews --> Previews,\n  only.\n'
            '- <!-- full releases --> Full only.\n- <!-- generated -->\n'
        )
        page.write_text(good, encoding='utf-8')
        self.assertEqual(
            prepare_release.notes_text(page),
            {
                'previous': '1.2.3',
                'changes': ['One change, wrapped.', 'Another.'],
                'limitations': [
                    ('both', 'For all.'),
                    ('preview', 'Previews, only.'),
                    ('production', 'Full only.'),
                    ('generated', ''),
                ],
                'earlier': [],
            },
        )
        # REL-33: the optional section folded below the limitations takes the
        # same markers, but not the generated entry.
        page.write_text(
            good + '\n## Checks and earlier versions\n\n- Old,\n  wrapped.\n- <!-- previews --> Preview.\n',
            encoding='utf-8',
        )
        self.assertEqual(
            prepare_release.notes_text(page)['earlier'], [('both', 'Old, wrapped.'), ('preview', 'Preview.')]
        )
        page.write_text(good + '\n## Checks and earlier versions\n\n- <!-- generated -->\n', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'belongs in "## Known limitations"'):
            prepare_release.notes_text(page)
        page.write_text(good + '\n## Checks and earlier versions\n\n- <!-- beta --> Old.\n', encoding='utf-8')
        with self.assertRaisesRegex(
            ValueError, re.escape('unknown marker \'<!-- beta -->\' in "## Checks and earlier versions"')
        ):
            prepare_release.notes_text(page)
        for old, new, words in [
            ('1.2.3', 'next', 'must hold one version'),
            ('## What changed', '## Changes', 'no "## What changed" section'),
            ('- Another.', 'Another.', 'holds only list entries'),
            ('- <!-- generated -->\n', '', 'exactly one "- <!-- generated -->"'),
            ('- <!-- generated -->\n', '- <!-- generated --> words\n', 'stands alone'),
            ('<!-- previews -->', '<!-- beta -->', "unknown marker '<!-- beta -->'"),
            ('<!-- previews -->', '<!--previews-->', 'a comment in "## Known limitations"'),
            ('- Another.', '- Another <!-- hidden -->.', 'a comment in "## What changed"'),
            ('- For all.', '- For {doc}/all.', 'unknown placeholder {doc}'),
            (
                '## Known limitations',
                '## What changed\n\n- Again.\n\n## Known limitations',
                'a second "## What changed"',
            ),
        ]:
            with self.subTest(words=words):
                page.write_text(good.replace(old, new), encoding='utf-8')
                with self.assertRaisesRegex(ValueError, re.escape(words)):
                    prepare_release.notes_text(page)

    def test_refuses_a_run_that_is_not_a_manual_successful_candidate_run_on_the_tag(self):
        for key, value, words in [
            ('path', '.github/workflows/vst3.yml', 'not the candidate workflow'),
            ('event', 'push', 'not by hand'),
            ('conclusion', 'failure', "not 'success'"),
            ('head_branch', 'main', 'not the tag'),
        ]:
            with self.subTest(key=key):
                run = dict(self.run_record, **{key: value})
                with self.assertRaisesRegex(ValueError, words):
                    self.prepare(run=run)
        self.assertFalse(self.output.exists())

    def test_refuses_a_tag_that_does_not_match(self):
        with self.assertRaisesRegex(ValueError, 'not a vX.Y.Z tag'):
            self.prepare(tag='preview', run=dict(self.run_record, head_branch='preview'))
        with self.assertRaisesRegex(ValueError, 'holds VERSION'):
            self.prepare(tag='v0.0.1', run=dict(self.run_record, head_branch='v0.0.1'))
        with self.assertRaisesRegex(ValueError, 'but run 42 built'):
            self.prepare(run=dict(self.run_record, head_sha='b' * 40))

    def test_refuses_a_changed_or_missing_file(self):
        name = f'Convolver-{self.version}-macos-arm64-unsigned.pkg'
        (self.root / name).write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError, 'changed asset hash'):
            self.prepare()

    def test_refuses_sums_that_differ_from_the_record(self):
        with (self.root / 'SHA256SUMS').open('a', encoding='utf-8') as sums:
            sums.write(f'{"0" * 64}  extra.txt\n')
        (self.root / 'extra.txt').write_bytes(b'')
        with self.assertRaisesRegex(ValueError, 'does not match its SHA256SUMS line'):
            self.prepare()
        # A correct sum for a file that the candidate record does not list.
        lines = (self.root / 'SHA256SUMS').read_text(encoding='utf-8').splitlines()[:-1]
        lines.append(f'{sha256(self.root / "extra.txt")}  extra.txt')
        (self.root / 'SHA256SUMS').write_text('\n'.join(lines) + '\n', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'list different files'):
            self.prepare()

    def test_needs_the_qualification_result(self):
        # Without the macOS CI job's result (a run before REL-44).
        with self.assertRaisesRegex(ValueError, 'REL-6.*has no macOS qualification result'):
            self.prepare(qualification='  ')

    def test_the_reference_result_says_which_way_and_where(self):
        # REL-48: any non-empty sentence passed before, even one that names
        # neither the machine nor what failed.
        for sentence in (
            'Not qualified on the reference Mac.',
            'Qualified.',
            'Looks fine on my Mac: no problems',
            'Qualified on : every entry passed.',
            # One sentence on one line, naming the machine without padding.
            'Qualified on  a named Mac: every entry passed.',
            'Qualified on a named Mac : every entry passed.',
            'Qualified on a named Mac: every entry passed.\nAU warm was slow.',
            'Qualified on a named\nMac: every entry passed.',
            'Qualified on a named Mac: every entry passed.\u2028AU warm was slow.',
        ):
            with self.subTest(sentence=sentence), self.assertRaisesRegex(ValueError, 'REL-48'):
                self.prepare(qualification=sentence)
        self.prepare(qualification='Not qualified on a MacBook Pro (M1 Pro, macOS 15.1): AU warm, 2 of 5 over.')
        self.assertIn('Not qualified on a MacBook Pro (M1 Pro, macOS 15.1): AU warm, 2 of 5 over.', self.loading())

    def responsiveness(self, *, qualified=True, commit=None):
        return {
            'qualified': qualified,
            'source_commit': commit or git(self.tagged, 'rev-parse', 'HEAD'),
            'run': 'https://example.invalid/run/7',
            'problems': [] if qualified else ['AU warm: 1 not qualified'],
            'text': "Qualified by the release's macOS CI job." if qualified else '',
        }

    def loading(self):
        notes = (self.output / 'notes.md').read_text(encoding='utf-8')
        return notes.split('## Loading responsiveness\n\n')[1].split('\n\n')[0]

    def test_a_qualified_ci_job_needs_no_other_result(self):
        # REL-44: the release's macOS CI job qualifies the candidate.
        self.prepare(qualification='', responsiveness=self.responsiveness())
        self.assertEqual(self.loading(), "Qualified by the release's macOS CI job.")

    def test_a_reference_measurement_follows_the_ci_result(self):
        self.prepare(qualification='Also measured on a named Mac.', responsiveness=self.responsiveness())
        self.assertEqual(self.loading(), "Qualified by the release's macOS CI job. Also measured on a named Mac.")

    def test_an_unqualified_ci_job_needs_the_reference_machine(self):
        # A green run whose timing did not qualify is not a qualification.
        with self.assertRaisesRegex(ValueError, 'REL-6.*did not qualify the candidate \\(AU warm: 1 not qualified\\)'):
            self.prepare(qualification='', responsiveness=self.responsiveness(qualified=False))

    def test_the_notes_say_when_ci_did_not_qualify(self):
        self.prepare(responsiveness=self.responsiveness(qualified=False))
        self.assertEqual(
            self.loading(),
            "The release's macOS CI job ([run](https://example.invalid/run/7)) did not qualify this candidate: "
            'AU warm: 1 not qualified. Qualified on a named Mac: every entry passed.',
        )

    def test_the_notes_say_when_ci_gave_no_result(self):
        self.prepare()
        self.assertEqual(
            self.loading(),
            "The release's macOS CI job gave no qualification result for this candidate. "
            'Qualified on a named Mac: every entry passed.',
        )

    def test_a_rerun_does_not_override_an_attempt_that_did_not_qualify(self):
        # A genuine failure is investigated, not replaced by a later pass.
        jobs = [
            {'run_attempt': 1, 'conclusion': 'failure', 'html_url': 'https://example.invalid/job/1'},
            {'run_attempt': 2, 'conclusion': 'success', 'html_url': 'https://example.invalid/job/2'},
        ]
        with self.assertRaisesRegex(ValueError, 'REL-6.*attempt 1 ended failure'):
            self.prepare(qualification='', responsiveness=self.responsiveness(), responsiveness_jobs=jobs)
        self.prepare(responsiveness=self.responsiveness(), responsiveness_jobs=jobs)
        self.assertIn('did not qualify this candidate: attempt 1 ended failure; another attempt', self.loading())

    def test_names_a_failed_attempt_when_the_run_has_no_result(self):
        jobs = [{'run_attempt': 1, 'conclusion': 'cancelled', 'html_url': 'https://example.invalid/job/1'}]
        with self.assertRaisesRegex(ValueError, 'no macOS qualification result \\(attempt 1 ended cancelled\\)'):
            self.prepare(qualification='', responsiveness_jobs=jobs)

    def test_refuses_a_result_for_another_commit(self):
        with self.assertRaisesRegex(ValueError, 'responsiveness result is for 0{40}'):
            self.prepare(responsiveness=self.responsiveness(commit='0' * 40))


class ProductionTests(Fixture):
    """--production: a full release, judged by this checkout's requirements."""

    def production(self, **changes):
        arguments = {
            'run': self.run_record,
            'root': self.root,
            'tagged': self.tagged,
            'tag': self.tag,
            'repository': 'owner/convolver',
            'qualification': 'Qualified on a named Mac: every entry passed.',
            'output': self.output,
            'production': True,
        }
        arguments.update(changes)
        return prepare_release.prepare(**arguments)

    def disabled(self):
        """This checkout's requirements with production_enabled false, as
        before jrp authorizes a release (true since 1.0's, 6 December 2026)."""
        policy = json.loads((ROOT / 'packaging/release-policy.json').read_text(encoding='utf-8'))
        policy['production_enabled'] = False
        requirements = self.temp / 'disabled'
        (requirements / 'packaging').mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / 'VERSION', requirements / 'VERSION')
        (requirements / 'packaging/release-policy.json').write_text(json.dumps(policy), encoding='utf-8')
        return requirements / 'packaging/release-policy.json'

    def test_refuses_while_production_is_disabled(self):
        # production_enabled is false until jrp authorizes a release.
        with self.assertRaisesRegex(ValueError, 'not ready for a production release: .*production_enabled'):
            self.production(requirements=self.disabled())
        self.assertFalse(self.output.exists())

    def test_dry_run_lists_every_unmet_gate_and_writes_the_notes(self):
        names, problems = self.production(dry_run=True, requirements=self.disabled())
        version = self.version
        self.assertIn('production_enabled', problems[0])
        for platform in ('macos-arm64', 'macos-x86_64'):
            self.assertIn(f'Convolver-{version}-{platform}.zip: not signed', problems)
            self.assertIn(f'Convolver-{version}-{platform}.zip: not notarized', problems)
            self.assertIn(f'Convolver-{version}-{platform}-unsigned.pkg: the file name says unsigned', problems)
        # jrp, 26 November 2026: Windows ships unsigned, and Windows and Linux without a named-host test.
        self.assertFalse([p for p in problems if 'windows' in p and ('not signed' in p or 'says unsigned' in p)])
        for problem in problems:
            if 'missing, failed or stale' in problem and ('windows' in problem or 'linux' in problem):
                self.assertNotIn('host', problem)
        # jrp, 26 November 2026: no file name says preview.
        self.assertFalse([p for p in problems if 'says preview' in p])
        self.assertEqual(len(names), 10)
        self.assertEqual((self.output / 'title.txt').read_text(encoding='utf-8'), f'Convolver {version}\n')
        text = (self.output / 'notes.md').read_text(encoding='utf-8')
        self.assertNotIn('preview.**', text)
        self.assertNotIn('Unsigned developer preview', text)
        self.assertIn('The macOS files have no Developer ID signature or notarization.', text)
        self.assertIn('The Windows files are not signed with a code-signing certificate', text)
        self.assertIn('- The Windows files are not signed: Windows shows a SmartScreen warning', text)
        self.assertIn(
            '- Not verified in a named host: no host test was accepted for VST3 on Windows, or for VST3 and LV2 on '
            'Linux ',
            text,
        )
        self.assertNotIn('- Unsigned: macOS asks you', text)
        self.assertNotIn('An early preview, published before its last checks', text)
        self.assertNotIn('#unsigned-previews', text)
        # REL-21: nothing the script writes calls a full release a preview.
        self.assertIn("Each release's changes are in the [changelog]", text)
        self.assertIn('open an [issue](https://github.com/owner/convolver/issues/new/choose).', text)
        self.assertNotIn('preview_feedback', text)
        self.assertNotIn("Each preview's changes", text)
        # What every release's notes give.
        for words in ('shasum -a 256', 'Get-FileHash', 'sha256sum', 'Visual C++', '## Report a problem'):
            self.assertIn(words, text)
        for line in (self.output / 'SHA256SUMS').read_text(encoding='utf-8').splitlines():
            digest, name = line.split('  ')
            self.assertIn(f'| `{name}` | ', text)
            self.assertIn(f'`{digest}`', text)

    def test_requirements_come_from_this_checkout_not_the_tag(self):
        # A tag made before a decision is judged by the decision: the tag's
        # policy without production rules still gets this checkout's.
        policy = json.loads((self.tagged / 'packaging/release-policy.json').read_text(encoding='utf-8'))
        for platform in policy['platforms']:
            platform['production'] = {'signed': True, 'unverified': []}
        requirements = self.temp / 'requirements'
        (requirements / 'packaging').mkdir(parents=True)
        shutil.copyfile(ROOT / 'VERSION', requirements / 'VERSION')
        (requirements / 'packaging/release-policy.json').write_text(json.dumps(policy), encoding='utf-8')
        _, problems = self.production(dry_run=True, requirements=requirements / 'packaging/release-policy.json')
        self.assertIn(f'Convolver-{self.version}-windows-x86_64.zip: not signed', problems)
        _, problems = self.production(dry_run=True)
        self.assertNotIn(f'Convolver-{self.version}-windows-x86_64.zip: not signed', problems)

    def test_a_platform_without_requirements_is_listed(self):
        policy = json.loads((ROOT / 'packaging/release-policy.json').read_text(encoding='utf-8'))
        del policy['platforms'][0]['production']
        requirements = self.temp / 'requirements'
        (requirements / 'packaging').mkdir(parents=True)
        shutil.copyfile(ROOT / 'VERSION', requirements / 'VERSION')
        (requirements / 'packaging/release-policy.json').write_text(json.dumps(policy), encoding='utf-8')
        _, problems = self.production(dry_run=True, requirements=requirements / 'packaging/release-policy.json')
        self.assertIn(
            f'Convolver-{self.version}-windows-x86_64.zip: the release policy gives no production rules '
            'for windows-x86_64',
            problems,
        )
        self.assertIn('Convolver ', (self.output / 'notes.md').read_text(encoding='utf-8'))

    def test_evidence_file_is_bound_to_the_files(self):
        name = f'Convolver-{self.version}-linux-x86_64.zip'
        evidence = {
            'schema': 1,
            'version': self.version,
            'evidence': [
                {
                    'kind': kind,
                    'result': 'passed',
                    'record': 'https://example.org/evidence',
                    'files': {name: sha256(self.root / name)},
                }
                for kind in self.policy['required_production_evidence']
                if kind != 'host'
            ],
        }
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertFalse([p for p in problems if p.startswith(name + ': missing')])
        evidence['evidence'][0]['files'][name] = 'f' * 64
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertIn(f'{name}: missing, failed or stale production evidence: automated', problems)
        with self.assertRaisesRegex(ValueError, 'not a platform ZIP or installer'):
            self.production(
                dry_run=True,
                evidence=dict(
                    evidence, evidence=[dict(evidence['evidence'][0], files={'Convolver-source.tar.gz': 'a' * 64})]
                ),
            )

    def test_host_fields_are_text_for_the_gate_and_the_notes_alike(self):
        """REL-20 (release audit of 0.22.0): a host version given as a list
        passed qualification, then the release notes raised TypeError. An
        evidence file is refused where it is read, naming the field; host
        evidence already in a candidate is not accepted by the gate, and so
        not named by the notes, which still write."""
        for key, value in [('host_version', ['7.86']), ('host', ''), ('os_build', 26100)]:
            evidence = self.full_evidence()
            host = next(e for e in evidence['evidence'] if e['kind'] == 'host')
            host[key] = value
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, f'gives {key} as .*not as text'):
                self.production(dry_run=True, evidence=evidence)
        policy, candidate = self.checked(self.full_evidence())
        record = candidate['platforms'][0]
        for test in record['evidence']['host'].values():
            test['host_version'] = ['7.86']
        problems = prepare_release.production_problems(candidate, policy)
        self.assertTrue(
            any(
                p.startswith(record['artifact']) and 'lacks required platform/rate/layout coverage' in p
                for p in problems
            ),
            problems,
        )
        sentence, _ = prepare_release.production_lines(policy, candidate, 'DOCS', 'BASE', 'TAG')
        self.assertNotIn("['7.86']", sentence)
        self.assertIn('REAPER 7.86', sentence)  # The other platforms' tests are still named.

    def full_evidence(self, host=None):
        """Every required kind passed on every platform file, with host tests
        as `host` gives them per platform id (default: a covering one)."""
        candidate = json.loads((self.root / 'candidate.json').read_text(encoding='utf-8'))
        entries = []
        for record in candidate['platforms']:
            platform = next(p for p in self.policy['platforms'] if p['id'] == record['id'])
            files = {name: sha256(self.root / name) for name in [record['artifact'], *record['installers']]}
            for kind in self.policy['required_production_evidence']:
                entry = {'kind': kind, 'result': 'passed', 'record': f'https://example.org/{record["id"]}/{kind}'}
                if kind == 'host':
                    fields = (host or {}).get(
                        record['id'],
                        {
                            'host': 'REAPER',
                            'host_version': '7.86',
                            'os_build': 'build ' + record['id'],
                            'architecture': platform['architecture'],
                            'sample_rates': [44100, 48000, 96000],
                            'channels': [1, 2],
                        },
                    )
                    if fields is not None and record['id'] == 'macos-x86_64':
                        fields = dict(fields, host_execution='rosetta')
                    if fields is None:
                        continue
                    # REL-17: one test for every format the platform ships.
                    entry.update({'formats': platform['formats'], **fields})
                entries.append(dict(entry, files=files))
        return {'schema': 1, 'version': self.version, 'evidence': entries}

    def checked(self, evidence, unverified=None):
        """The production policy (this checkout's rules, with `unverified`
        overriding a platform's by id) and the candidate with this evidence."""
        requirements = load_policy(ROOT / 'packaging/release-policy.json')
        for platform in requirements['platforms']:
            if platform['id'] in (unverified or {}):
                platform['production'] = dict(platform['production'], unverified=unverified[platform['id']])
        policy = prepare_release.production_policy(self.policy, requirements)
        candidate = prepare_release.with_evidence(
            json.loads((self.root / 'candidate.json').read_text(encoding='utf-8')), evidence, policy
        )
        return policy, candidate

    def facts(self, evidence, unverified=None):
        """verification_facts() by platform id, each file's facts by its
        kind ('zip' or 'installer')."""
        policy, candidate = self.checked(evidence, unverified)
        return {
            fact['platform']: {'zip' if f['label'] == 'ZIP archive' else 'installer': f for f in fact['files']}
            for fact in prepare_release.verification_facts(policy, candidate)
        }

    def lines(self, evidence, unverified=None):
        """The opening sentence and known limitations production_lines() makes."""
        policy, candidate = self.checked(evidence, unverified)
        return prepare_release.production_lines(policy, candidate, 'DOCS', 'BASE', 'TAG')

    def host_only(self, evidence, keep):
        """The evidence with each host test cut to the files `keep` accepts."""
        for entry in evidence['evidence']:
            if entry['kind'] == 'host':
                entry['files'] = {name: digest for name, digest in entry['files'].items() if keep(name)}
        return evidence

    def test_notes_say_a_macos_zip_test_ran_on_its_installer(self):
        # jrp, 6 December 2026: a Mac installer's host test counts for its
        # ZIP, whose files it installs byte for byte; the notes say the test
        # ran on the installer rather than that the ZIP was loaded in a host.
        evidence = self.host_only(self.full_evidence(), lambda name: not name.endswith('-macos-arm64.zip'))
        facts = self.facts(evidence)
        self.assertTrue(all(test.get('installed') for test in facts['macos-arm64']['zip']['hosts']))
        self.assertFalse([test for test in facts['macos-arm64']['installer']['hosts'] if 'installed' in test])
        sentence, limitations = self.lines(evidence)
        self.assertIn(
            '(https://example.org/macos-arm64/host) on macOS (build macos-arm64, arm64) for VST3 and the Audio '
            "Unit, with the installer, which installs the ZIP archive's files byte for byte,",
            sentence,
        )
        self.assertFalse([line for line in limitations if 'Not verified' in line], limitations)
        # The Intel Mac's ZIP, tested itself, is named as before.
        self.assertIn(
            '(https://example.org/macos-x86_64/host) on macOS (build macos-x86_64, x86_64 under Rosetta on Apple '
            'silicon) for VST3 and the Audio Unit, at',
            sentence,
        )

    @staticmethod
    def hostless(limitations):
        """The facts the named-host limitation carries: what lacks an
        accepted host test, and whether the notes say each of those files
        was checked automatically; None when there is no such limitation."""
        found = [line for line in limitations if 'named host' in line]
        if not found:
            return None
        (line,) = found
        named = re.fullmatch(
            r'- Not verified in a named host: no host test was accepted for (.+) in this release'
            r'(, and each was checked only automatically, on CI machines that had never built '
            r'Convolver)? \(\[status\]\(\S+/docs/project/status\.md\)\)\.',
            line,
        )
        assert named, line
        return named[1], bool(named[2])

    def test_notes_say_what_the_host_evidence_verified(self):
        # REL-12 (jrp's review of 7bd024f): with passing, hash-matched host
        # tests for Windows and Linux, the gate accepted them but the notes
        # still said nobody had tested those platforms in a host.
        evidence = self.full_evidence()
        facts = self.facts(evidence)
        version = self.version
        for platform, files in facts.items():
            self.assertEqual(sorted(files), ['zip'] if platform.startswith('linux') else ['installer', 'zip'])
            formats = next(p['formats'] for p in self.policy['platforms'] if p['id'] == platform)
            for file in files.values():
                self.assertEqual(
                    file['hosts'],
                    [
                        {
                            'host': 'REAPER',
                            'host_version': '7.86',
                            'os_build': 'build ' + platform,
                            'record': f'https://example.org/{platform}/host',
                            'format': format_name,
                            'sample_rates': (44100, 48000, 96000),
                            'channels': (1, 2),
                            **({'host_execution': 'rosetta'} if platform == 'macos-x86_64' else {}),
                        }
                        for format_name in formats
                    ],
                )
                self.assertEqual(file['outstanding'], [])
                self.assertEqual(file['verified'], self.policy['required_production_evidence'])
        self.assertEqual(facts['windows-x86_64']['zip']['name'], f'Convolver-{version}-windows-x86_64.zip')
        self.assertEqual(
            facts['windows-x86_64']['installer']['name'], f'Convolver-{version}-windows-x86_64-unsigned-setup.exe'
        )
        # The notes present those facts: host, version, system build and
        # architecture of each test, its record linked, nothing listed as untested.
        sentence, limitations = self.lines(evidence)
        self.assertIn('x86_64 under Rosetta on Apple silicon', sentence)
        self.assertFalse([line for line in limitations if 'Not verified' in line], limitations)
        self.assertIn(
            '[REAPER 7.86](https://example.org/windows-x86_64/host) on Windows (build windows-x86_64, x86_64) '
            f'for VST3{C};',
            sentence,
        )
        for platform in facts:
            self.assertIn(f'(https://example.org/{platform}/host) on ', sentence)
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertFalse([p for p in problems if 'evidence' in p], problems)
        text = (self.output / 'notes.md').read_text(encoding='utf-8')
        self.assertIn(sentence[sentence.index('Tested by hand') :], text)
        self.assertNotIn('Not verified in a named host', text)
        # The complete notes, not only the opening (Codex's review of #314,
        # REL-13): no retained limitation says nobody used the Windows window
        # in a host, which a Windows host test contradicts (the VST3 plug-in,
        # whose window it is, is Windows' only format); what no evidence
        # covers stays. REL-17: a host test names its formats, so a full
        # release with an LV2 host test no longer says nobody used the LV2
        # plug-in in a desktop host; without one, the generated line names
        # LV2 on Linux (test_policy_decides_which_missing_host_tests_may_ship).
        self.assertNotIn('Nobody has tried it in a Windows host', text)
        self.assertNotIn('nobody has used it in a desktop host', text)
        self.assertIn('a test in a desktop host, when the release has one, is named above', text)
        self.assertIn('VoiceOver on macOS and a screen reader on Windows', text)
        self.assertIn('It was checked automatically, with lilv', text)

    def test_policy_decides_which_missing_host_tests_may_ship(self):
        # Linux without a host test, which the policy allows: outstanding,
        # and the notes name Linux, and only Linux, as not verified in a host.
        evidence = self.full_evidence({'linux-x86_64': None})
        facts = self.facts(evidence)
        for file in facts['linux-x86_64'].values():
            self.assertEqual(file['hosts'], [])
            self.assertEqual(file['outstanding'], ['host:vst3', 'host:lv2'])
        self.assertEqual(facts['windows-x86_64']['zip']['outstanding'], [])
        sentence, limitations = self.lines(evidence)
        self.assertNotIn('on Linux', sentence)
        self.assertIn(f'on Windows (build windows-x86_64, x86_64) for VST3{C};', sentence)
        self.assertEqual(self.hostless(limitations), ('VST3 and LV2 on Linux', True))
        # A failed host test is never ignored, even where one may be missing.
        failed = self.full_evidence()
        for entry in failed['evidence']:
            if entry['kind'] == 'host' and any('linux' in name for name in entry['files']):
                entry['result'] = 'failed'
        self.assertEqual(self.facts(failed)['linux-x86_64']['zip']['outstanding'], ['host:vst3', 'host:lv2'])
        _, problems = self.production(dry_run=True, evidence=failed)
        self.assertIn(
            f'Convolver-{self.version}-linux-x86_64.zip: missing, failed or stale production evidence: '
            'host (vst3, lv2)',
            problems,
        )
        # A host test that names no layout it covered verifies nothing, and
        # the gate refuses it: such notes are never published.
        short = {
            'host': 'REAPER',
            'host_version': '7.86',
            'os_build': 'b',
            'architecture': 'x86_64',
            'sample_rates': [44100, 48000, 96000],
            'channels': [],
        }
        evidence = self.full_evidence({'windows-x86_64': short})
        self.assertEqual(self.facts(evidence)['windows-x86_64']['zip']['outstanding'], ['host:vst3'])
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertIn(
            f'Convolver-{self.version}-windows-x86_64.zip: vst3 host evidence lacks required platform/rate/layout '
            'coverage',
            problems,
        )
        # macOS may not ship untested: never outstanding, the gate refuses it.
        evidence = self.full_evidence({'macos-arm64': None})
        facts = self.facts(evidence)
        self.assertEqual(facts['macos-arm64']['zip']['hosts'], [])
        self.assertEqual(facts['macos-arm64']['zip']['outstanding'], [])
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertIn(
            f'Convolver-{self.version}-macos-arm64.zip: missing, failed or stale production evidence: host (vst3, au)',
            problems,
        )
        # REL-17 (pre-1.0 review of 0.19.21): a REAPER VST3 test does not
        # stand for the Audio Unit in the same macOS files.
        evidence = self.full_evidence()
        for entry in evidence['evidence']:
            if entry['kind'] == 'host' and any('macos' in name for name in entry['files']):
                entry['formats'] = ['vst3']
        _, problems = self.production(dry_run=True, evidence=evidence)
        for platform in ('macos-arm64', 'macos-x86_64'):
            self.assertIn(
                f'Convolver-{self.version}-{platform}.zip: missing, failed or stale production evidence: host (au)',
                problems,
            )
        # With a GarageBand Audio Unit test as well, the gate passes and the
        # notes name each test with its format.
        for entry in list(evidence['evidence']):
            if entry['kind'] == 'host' and any('macos' in name for name in entry['files']):
                evidence['evidence'].append(
                    dict(entry, formats=['au'], host='GarageBand', host_version='10.4', record=entry['record'] + '/au')
                )
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertFalse([p for p in problems if 'evidence' in p], problems)
        sentence, _ = self.lines(evidence)
        self.assertIn(
            f'[REAPER 7.86](https://example.org/macos-arm64/host) on macOS (build macos-arm64, arm64) for VST3{C}; '
            '[GarageBand 10.4](https://example.org/macos-arm64/host/au) on macOS (build macos-arm64, arm64) for '
            f'the Audio Unit{C};',
            sentence,
        )

    def test_notes_say_which_files_a_host_test_holds_for(self):
        # The independent review of #314: the gate judges each file on its
        # own evidence, so a host test given for the Windows ZIP alone is
        # accepted, and the notes must neither say nobody tested Windows in a
        # host nor claim the test for the installer.
        evidence = self.host_only(
            self.full_evidence(), lambda name: 'windows-x86_64' not in name or name.endswith('.zip')
        )
        facts = self.facts(evidence)['windows-x86_64']
        self.assertTrue(facts['zip']['hosts'])
        self.assertEqual(facts['zip']['outstanding'], [])
        self.assertEqual(facts['installer']['hosts'], [])
        self.assertEqual(facts['installer']['outstanding'], ['host:vst3'])
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertFalse([p for p in problems if 'evidence' in p], problems)
        sentence, limitations = self.lines(evidence)
        self.assertIn(
            '[REAPER 7.86](https://example.org/windows-x86_64/host) on Windows (build windows-x86_64, x86_64) for '
            f'VST3, with the ZIP archive{C};',
            sentence,
        )
        self.assertEqual(self.hostless(limitations), ('VST3 on the Windows (x86_64) installer', True))
        # Two different host tests for the two files: each named, with its record.
        evidence = self.full_evidence()
        for entry in list(evidence['evidence']):
            if entry['kind'] == 'host' and any('windows' in name for name in entry['files']):
                installer = {name: digest for name, digest in entry['files'].items() if name.endswith('.exe')}
                entry['files'] = {name: digest for name, digest in entry['files'].items() if name.endswith('.zip')}
                evidence['evidence'].append(
                    dict(
                        entry,
                        files=installer,
                        host='Bitwig Studio',
                        host_version='6.0',
                        os_build='other',
                        record='https://example.org/bitwig',
                    )
                )
        facts = self.facts(evidence)['windows-x86_64']
        self.assertEqual(facts['installer']['hosts'][0]['record'], 'https://example.org/bitwig')
        self.assertEqual(facts['zip']['hosts'][0]['record'], 'https://example.org/windows-x86_64/host')
        sentence, limitations = self.lines(evidence)
        self.assertIn(f'on Windows (build windows-x86_64, x86_64) for VST3, with the ZIP archive{C};', sentence)
        self.assertIn(
            '[Bitwig Studio 6.0](https://example.org/bitwig) on Windows (other, x86_64) for VST3, '
            f'with the installer{C};',
            sentence,
        )
        self.assertIsNone(self.hostless(limitations))
        # The independent review of #356: one host test covers VST3 in both
        # macOS files but the Audio Unit only in the ZIP archive, and another
        # host covers the installer's Audio Unit. Each format is named with
        # the files it holds for, never the Audio Unit for every file.
        evidence = self.full_evidence()
        for entry in list(evidence['evidence']):
            if entry['kind'] == 'host' and any('macos-arm64' in name for name in entry['files']):
                zip_only = {name: digest for name, digest in entry['files'].items() if name.endswith('.zip')}
                installer = {name: digest for name, digest in entry['files'].items() if not name.endswith('.zip')}
                entry['formats'] = ['vst3']
                evidence['evidence'].append(dict(entry, formats=['au'], files=zip_only))
                evidence['evidence'].append(
                    dict(
                        entry,
                        formats=['au'],
                        files=installer,
                        host='GarageBand',
                        host_version='10.4',
                        record='https://example.org/garageband',
                    )
                )
        _, problems = self.production(dry_run=True, evidence=evidence)
        self.assertFalse([p for p in problems if 'evidence' in p], problems)
        sentence, _ = self.lines(evidence)
        reaper = '[REAPER 7.86](https://example.org/macos-arm64/host) on macOS (build macos-arm64, arm64) for '
        self.assertIn(reaper + f'VST3{C};', sentence)
        self.assertIn(reaper + f'the Audio Unit, with the ZIP archive{C};', sentence)
        self.assertIn(
            '[GarageBand 10.4](https://example.org/garageband) on macOS (build macos-arm64, arm64) for '
            'the Audio Unit, with the installer',
            sentence,
        )
        self.assertNotIn('for VST3 and the Audio Unit', sentence.split('macos-arm64, arm64')[1].split(';')[0])

    def test_notes_name_the_architecture_only_part_of_a_system_lacks(self):
        # Rules that let both Macs ship without a host test and an upgrade
        # test, with only the Intel Mac lacking the host test: the host
        # limitation names its architecture, the upgrade one macOS alone.
        evidence = self.full_evidence({'macos-x86_64': None})
        for entry in list(evidence['evidence']):
            if entry['kind'] == 'upgrade' and any('macos' in name for name in entry['files']):
                evidence['evidence'].remove(entry)
        unverified = {'macos-arm64': ['host', 'upgrade'], 'macos-x86_64': ['host', 'upgrade']}
        facts = self.facts(evidence, unverified)
        self.assertEqual(facts['macos-arm64']['zip']['outstanding'], ['upgrade'])
        self.assertEqual(facts['macos-x86_64']['zip']['outstanding'], ['host:vst3', 'host:au', 'upgrade'])
        _, limitations = self.lines(evidence, unverified)
        self.assertEqual(self.hostless(limitations), ('VST3 and the Audio Unit on macOS (x86_64)', True))
        self.assertIn('- Not verified on macOS: installing over an earlier version.', limitations)
        # Without an accepted automatic check of those files, the notes do not claim one.
        for entry in evidence['evidence']:
            if entry['kind'] == 'clean_install' and any('macos-x86_64' in name for name in entry['files']):
                entry['result'] = 'failed'
        _, limitations = self.lines(evidence, unverified)
        self.assertEqual(self.hostless(limitations), ('VST3 and the Audio Unit on macOS (x86_64)', False))


class VerificationFactsTests(unittest.TestCase):
    """verification_facts() and the notes on candidates the fixture cannot
    build: several installers on one platform, a platform missing."""

    def entry(self, digest, host=None):
        entry = {'result': 'passed', 'artifact_sha256': digest, 'record': f'https://example.org/{digest}'}
        if host:
            entry.update(
                record=f'https://example.org/{host}',
                host=host,
                host_version='1',
                os_build='b',
                architecture='x86_64',
                sample_rates=[44100, 48000, 96000],
                channels=[1, 2],
            )
        return entry

    def evidence(self, digest, host):
        kinds = {'automated': self.entry(digest), 'clean_install': self.entry(digest)}
        if host:
            kinds['host'] = {'vst3': self.entry(digest, host)}
        return {'evidence': kinds}

    def short_smoke(self):
        """Windows x86-64 with only a ZIP, whose VST3 host test covered
        48 kHz in stereo."""
        rules = {'signed': False, 'unverified': []}
        platform = {'id': 'windows-x86_64', 'os': 'Windows', 'architecture': 'x86_64', 'formats': ['vst3']}
        policy = {
            'required_production_evidence': ['automated', 'clean_install', 'host'],
            'platforms': [dict(platform, production=rules)],
        }
        record = {'id': 'windows-x86_64', 'artifact': 'w.zip'}
        record.update(self.evidence('w.zip', 'REAPER'))
        record['evidence']['host']['vst3'].update(sample_rates=[48000], channels=[2])
        return policy, {'assets': [{'name': 'w.zip', 'sha256': 'w.zip'}], 'platforms': [record]}

    def lines(self, hosts):
        """Windows x86-64 with a ZIP and installers `a.exe` and `b.exe`, the
        host test of each file as `hosts` names it, and Windows on Arm,
        first in the policy, missing from the candidate."""
        rules = {'signed': False, 'unverified': ['host']}
        policy = {
            'required_production_evidence': ['automated', 'clean_install', 'host'],
            'platforms': [
                {
                    'id': 'windows-arm64',
                    'os': 'Windows',
                    'architecture': 'arm64',
                    'formats': ['vst3'],
                    'production': rules,
                },
                {
                    'id': 'windows-x86_64',
                    'os': 'Windows',
                    'architecture': 'x86_64',
                    'formats': ['vst3'],
                    'production': rules,
                },
            ],
        }
        names = ['w.zip', 'a.exe', 'b.exe']
        record = {'id': 'windows-x86_64', 'artifact': 'w.zip', 'installers': ['a.exe', 'b.exe']}
        record.update(self.evidence('w.zip', hosts.get('w.zip')))
        record['installer_evidence'] = {name: self.evidence(name, hosts.get(name)) for name in names[1:]}
        candidate = {'assets': [{'name': name, 'sha256': name} for name in names], 'platforms': [record]}
        facts = prepare_release.verification_facts(policy, candidate)
        sentence, limitations = prepare_release.production_lines(policy, candidate, 'DOCS', 'BASE', 'TAG')
        return facts, sentence, ProductionTests.hostless(limitations)

    def test_a_short_smoke_test_is_named_with_what_it_covered(self):
        # REL-1's beta gate (jrp, 5 December 2026): one rate and one layout
        # are enough, and the notes say which.
        policy, candidate = self.short_smoke()
        facts = prepare_release.verification_facts(policy, candidate)
        self.assertEqual(facts[0]['files'][0]['hosts'][0]['sample_rates'], (48000,))
        sentence, _ = prepare_release.production_lines(policy, candidate, 'DOCS', 'BASE', 'TAG')
        self.assertIn('for VST3, at 48 kHz on stereo tracks.', sentence)
        self.assertEqual(
            prepare_release.coverage((44100, 48000, 96000), (1, 2, 6)),
            'at 44.1, 48 and 96 kHz on mono, stereo and 6-channel tracks',
        )

    def test_several_installers_are_named_by_file(self):
        facts, sentence, hostless = self.lines({'w.zip': 'REAPER', 'a.exe': 'REAPER'})
        self.assertEqual(
            [f['label'] for f in facts[1]['files']], ['ZIP archive', 'installer `a.exe`', 'installer `b.exe`']
        )
        self.assertIn(f'on Windows (b, x86_64) for VST3, with the ZIP archive and installer `a.exe`{C}.', sentence)
        self.assertEqual(hostless, ('VST3 on the Windows (x86_64) installer `b.exe`', True))
        # No file is named both as tested and as lacking a host test.
        for file in facts[1]['files']:
            self.assertNotEqual(file['label'] in sentence, file['label'] in hostless[0], file)

    def test_a_platform_missing_from_the_candidate_hides_nothing(self):
        facts, sentence, hostless = self.lines({})
        self.assertEqual(facts[0]['files'], [])
        self.assertNotIn('Tested by hand', sentence)
        # Every Windows file this release has lacks one: Windows is named.
        self.assertEqual(hostless, ('VST3 on Windows', True))


class OlderTagTests(Fixture):
    """REL-28: a tag made before a platform was added has no package for it."""

    OLDER_TAG_LACKS = ('windows-x86',)
    MACOS_BASELINE = 'macOS 14'

    def test_publishes_the_platforms_the_tag_built(self):
        names, problems = prepare_release.prepare(
            run=self.run_record,
            root=self.root,
            tagged=self.tagged,
            tag=self.tag,
            repository='owner/convolver',
            qualification='Qualified on a named Mac: every entry passed.',
            output=self.output,
        )
        self.assertEqual(problems, [])
        self.assertIn(f'Convolver-{self.version}-windows-x86_64.zip', names)
        self.assertFalse([name for name in names if 'windows-x86.' in name or 'windows-x86-' in name], names)
        # Nothing the script adds speaks of a 32-bit package it does not attach
        # (the hand-written notes describe the next preview, which has one).
        notes = (self.output / 'notes.md').read_text(encoding='utf-8')
        self.assertIn('for macOS 14 or later', notes)
        self.assertIn('macOS 14 or later, Intel', notes)
        self.assertNotIn('The `windows-x86` files', notes)
        self.assertNotIn('Windows 11 (x64, and 32-bit hosts)', notes)
        self.assertNotIn(prepare_release.DESCRIPTIONS['windows-x86'], notes)
        # REL-33: nor does the picker, whose Windows line then says only Windows.
        self.assertNotIn(prepare_release.CHOOSERS['windows-x86'], notes)
        self.assertIn(f'- Windows: [`Convolver-{self.version}-windows-x86_64', notes)

    def test_a_platform_the_tag_lists_must_be_there(self):
        # The tag's own platforms stay required: the candidate lacks Linux.
        candidate = json.loads((self.root / 'candidate.json').read_text(encoding='utf-8'))
        candidate['platforms'] = [p for p in candidate['platforms'] if p['id'] != 'linux-x86_64']
        (self.root / 'candidate.json').write_text(json.dumps(candidate), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'missing/duplicate/unexpected platform'):
            prepare_release.prepare(
                run=self.run_record,
                root=self.root,
                tagged=self.tagged,
                tag=self.tag,
                repository='owner/convolver',
                qualification='Qualified on a named Mac: every entry passed.',
                output=self.output,
            )


if __name__ == '__main__':
    unittest.main()
