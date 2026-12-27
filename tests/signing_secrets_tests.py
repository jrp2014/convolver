#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Behaviour tests for scripts/maintenance/signing_secrets.py (REL-25).

The contract under test: `check` imports each .p12 into a throwaway keychain
that is deleted afterwards, names the identity, its Team ID against the
release policy and its expiry, and reports a wrong password, swapped files,
another team, a missing secret, an unprotected environment and repository
duplicates; `set` uploads exactly the file's Base64 and the typed password
on standard input, only after every check passed and the user typed yes;
no secret value is ever printed or put on gh's command line; and the secret
names are the ones the signing step reads.

The tests fake discovery and execution of `security`, `openssl` and `gh`
in process. They do not require the real tools or check what they print.
"""

import ast
import base64
import contextlib
import io
import json
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / 'scripts' / 'maintenance' / 'signing_secrets.py'
sys.path.insert(0, str(SCRIPT.parent))
import signing_secrets  # noqa: E402

TEAM = json.loads((ROOT / 'packaging' / 'release-policy.json').read_text(encoding='utf-8'))['macos_signing_team_id']
APPLICATION = f'Developer ID Application: Test Person ({TEAM})'
INSTALLER = f'Developer ID Installer: Test Person ({TEAM})'


def run_fake_tool(folder, argv, *, stdin=None, gh_error=None):
    """In-process stand-ins for security, openssl and gh (identical contract to the CLI fakes)."""
    tool_name = Path(argv[0]).name
    args = list(argv[1:])
    out, err = io.StringIO(), io.StringIO()
    returncode = 0
    if tool_name == 'security':
        with (folder / 'security.log').open('a', encoding='utf-8') as f:
            f.write(json.dumps(args) + '\n')
        command, rest = args[0], args[1:]
        if command == 'create-keychain':
            Path(rest[-1]).write_text('[]', encoding='utf-8')
        elif command == 'import':
            tools = ('/usr/bin/codesign', '/usr/bin/productsign')
            if rest[rest.index('-f') + 1] != 'pkcs12' or rest[rest.index('-T') + 1] not in tools:
                err.write('fake security: import needs -f pkcs12 and -T codesign or productsign\n')
                returncode = 1
            else:
                keychain = Path(rest[rest.index('-k') + 1])
                password = rest[rest.index('-P') + 1]
                try:
                    p12 = json.loads(Path(rest[0]).read_text(encoding='utf-8'))
                except (ValueError, UnicodeDecodeError):
                    err.write('security: SecKeychainItemImport: Unknown format in import.\n')
                    returncode = 1
                else:
                    if p12['password'] != password:
                        err.write(
                            'security: SecKeychainItemImport: MAC verification failed during PKCS12 import '
                            '(wrong password?)\n'
                        )
                        returncode = 1
                    else:
                        existing = json.loads(keychain.read_text(encoding='utf-8'))
                        keychain.write_text(json.dumps(existing + p12['identities']), encoding='utf-8')
        elif command == 'find-identity':
            policy = rest[rest.index('-p') + 1]
            if policy not in ('basic', 'codesigning'):
                err.write(f'fake security: unexpected policy {policy}\n')
                returncode = 1
            else:
                identities = json.loads(Path(rest[-1]).read_text(encoding='utf-8'))
                if policy == 'codesigning':
                    identities = [i for i in identities if 'Developer ID Installer:' not in i]
                valid = [i for i in identities if not i.startswith('!')]
                if '-v' in rest:
                    for number, name in enumerate(valid, 1):
                        out.write(f'  {number}) {"AB" * 20} "{name}"\n')
                    out.write(f'     {len(valid)} valid identities found\n')
                else:
                    for number, name in enumerate(identities, 1):
                        text, _, reason = name.lstrip('!').partition('|')
                        out.write(f'  {number}) {"AB" * 20} "{text}"' + (f' ({reason})' if reason else '') + '\n')
        elif command == 'find-certificate':
            out.write('-----BEGIN CERTIFICATE-----\nfake\n-----END CERTIFICATE-----\n')
        elif command == 'delete-keychain':
            Path(rest[-1]).unlink()
    elif tool_name == 'openssl':
        out.write('notAfter=Nov 28 12:00:00 2031 GMT\n')
    elif tool_name == 'gh':
        if gh_error is not None:
            err.write(gh_error + '\n')
            returncode = 1
        else:
            with (folder / 'gh.log').open('a', encoding='utf-8') as f:
                f.write(json.dumps(args) + '\n')
            if args[:2] == ['repo', 'view']:
                out.write('owner/convolver\n')
            elif args[:2] == ['secret', 'list']:
                name = 'environment-secrets.json' if '--env' in args else 'repository-secrets.json'
                out.write((folder / name).read_text(encoding='utf-8') + '\n')
            elif args[0] == 'api':
                name = 'policies.json' if args[1].endswith('deployment-branch-policies') else 'environment.json'
                out.write((folder / name).read_text(encoding='utf-8') + '\n')
            elif args[:2] == ['secret', 'set']:
                with (folder / 'set.log').open('a', encoding='utf-8') as f:
                    f.write(json.dumps({'name': args[2], 'args': args, 'value': stdin or ''}) + '\n')
    else:
        raise AssertionError(f'unexpected tool {argv!r}')
    return subprocess.CompletedProcess(argv, returncode, stdout=out.getvalue(), stderr=err.getvalue())


GOOD_ENVIRONMENT = {
    'protection_rules': [{'type': 'required_reviewers', 'reviewers': [{'reviewer': {'login': 'jrp2014'}}]}],
    'can_admins_bypass': False,
    'deployment_branch_policy': {'protected_branches': False, 'custom_branch_policies': True},
}
GOOD_POLICIES = {'branch_policies': [{'name': 'main', 'type': 'branch'}, {'name': 'v*', 'type': 'tag'}]}


def escaped(path):
    """A path as Terminal types it when a file is dragged in."""
    return str(path).replace(' ', '\\ ').replace('(', '\\(').replace(')', '\\)')


class SigningSecrets(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='convolver-signing-secrets-')
        self.dir = Path(self.tmp.name)
        self.gh_error = None
        self.application = self.p12('application.p12', 'app-secret', [APPLICATION])
        self.installer = self.p12('installer.p12', 'inst-secret', [INSTALLER])
        self.key = self.dir / 'AuthKey.p8'
        self.key.write_text('-----BEGIN PRIVATE KEY-----\nMIGTAgEA\n-----END PRIVATE KEY-----\n', encoding='ascii')
        self.github(
            environment=GOOD_ENVIRONMENT,
            policies=GOOD_POLICIES,
            environment_secrets=[{'name': n, 'updatedAt': '2026-11-28T23:58:00Z'} for n in signing_secrets.SECRETS],
            repository_secrets=[],
        )
        self.passwords = {}
        patches = [
            unittest.mock.patch.object(signing_secrets.shutil, 'which', side_effect=lambda name: name),
            unittest.mock.patch.object(
                signing_secrets,
                'run',
                lambda *args, stdin=None: run_fake_tool(self.dir, args, stdin=stdin, gh_error=self.gh_error),
            ),
            unittest.mock.patch.object(signing_secrets.sys, 'platform', 'darwin'),
            unittest.mock.patch.object(signing_secrets.getpass, 'getpass', self.typed_password),
            unittest.mock.patch.object(signing_secrets, 'interactive', lambda: self.at_terminal),
        ]
        self.at_terminal = False
        for patch in patches:
            patch.start()
            self.addCleanup(patch.stop)
        self.addCleanup(self.tmp.cleanup)

    def p12(self, name, password, identities):
        path = self.dir / name
        path.write_text(json.dumps({'password': password, 'identities': identities}), encoding='utf-8')
        return path

    def github(self, environment, policies, environment_secrets, repository_secrets):
        for name, value in (
            ('environment.json', environment),
            ('policies.json', policies),
            ('environment-secrets.json', environment_secrets),
            ('repository-secrets.json', repository_secrets),
        ):
            (self.dir / name).write_text(json.dumps(value), encoding='utf-8')

    def typed_password(self, prompt):
        for name, password in self.passwords.items():
            if name in prompt:
                return password
        raise AssertionError(f'unexpected prompt {prompt!r}')

    def run_script(self, *argv, answer='yes'):
        out, err = io.StringIO(), io.StringIO()
        answers = iter(answer if isinstance(answer, list) else [answer] * 20)
        typed = unittest.mock.patch('builtins.input', lambda _prompt: next(answers))
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err), typed:
            try:
                status = signing_secrets.main(list(argv))
            except SystemExit as stop:
                status = stop.code
        return status, out.getvalue() + err.getvalue()

    def uploads(self):
        log = self.dir / 'set.log'
        return [json.loads(line) for line in log.read_text(encoding='utf-8').splitlines()] if log.exists() else []

    def security_calls(self):
        return [json.loads(line) for line in (self.dir / 'security.log').read_text(encoding='utf-8').splitlines()]

    def assert_keychains_deleted(self):
        calls = self.security_calls()
        made = [c[-1] for c in calls if c[0] == 'create-keychain']
        deleted = [c[-1] for c in calls if c[0] == 'delete-keychain']
        self.assertTrue(made)
        self.assertEqual(made, deleted)
        self.assertFalse(any(Path(path).exists() for path in made))

    def assert_no_secret_printed(self, output):
        for secret in (
            'app-secret',
            'inst-secret',
            'MIGTAgEA',
            base64.b64encode(self.application.read_bytes()).decode(),
        ):
            self.assertNotIn(secret, output)

    def test_names_match_the_signing_step(self):
        source = (ROOT / 'scripts' / 'release' / 'macos_signing.py').read_text(encoding='utf-8')
        for node in ast.parse(source).body:
            if isinstance(node, ast.Assign) and getattr(node.targets[0], 'id', None) == 'SECRETS':
                self.assertEqual(ast.literal_eval(node.value), signing_secrets.SECRETS)
                return
        self.fail('macos_signing.py defines no SECRETS')

    def test_check_good_files_and_environment(self):
        self.passwords = {'application.p12': 'app-secret', 'installer.p12': 'inst-secret'}
        status, output = self.run_script(
            'check',
            '--application',
            str(self.application),
            '--installer',
            str(self.installer),
            '--notary-key',
            str(self.key),
        )
        self.assertEqual(status, 0, output)
        self.assertIn(f'{APPLICATION}, expires Nov 28 12:00:00 2031 GMT', output)
        self.assertIn(INSTALLER, output)
        self.assertIn('owner/convolver', output)
        self.assertIn('required reviewers: jrp2014', output)
        self.assertIn('branch main, tag v*', output)
        self.assertIn('Nothing found that needs attention', output)
        self.assert_keychains_deleted()
        self.assert_no_secret_printed(output)
        self.assertEqual(self.uploads(), [])

    def test_check_wrong_password(self):
        self.passwords = {'application.p12': 'typo'}
        status, output = self.run_script('check', '--application', str(self.application), '--no-github')
        self.assertEqual(status, 1)
        self.assertIn('MAC verification failed', output)
        self.assertIn('The password is wrong for this file', output)
        self.assert_keychains_deleted()

    def test_check_unknown_format(self):
        self.application.write_bytes(b'\x30\x82not json')
        self.passwords = {'application.p12': 'app-secret'}
        status, output = self.run_script('check', '--application', str(self.application), '--no-github')
        self.assertEqual(status, 1)
        self.assertIn('Export it again from Keychain Access', output)
        self.assert_keychains_deleted()

    def test_check_swapped_files_and_other_team(self):
        other = self.p12('other.p12', 'x', ['Developer ID Application: Someone (ZZZZZZZZZZ)'])
        self.passwords = {'application.p12': 'app-secret', 'other.p12': 'x'}
        status, output = self.run_script(
            'check', '--application', str(other), '--installer', str(self.application), '--no-github'
        )
        self.assertEqual(status, 1)
        self.assertIn('Team ID ZZZZZZZZZZ', output)
        self.assertIn('holds a Developer ID Application identity: files swapped?', output)
        self.assert_keychains_deleted()

    def test_check_reports_environment_problems(self):
        listed = [{'name': n, 'updatedAt': 'x'} for n in signing_secrets.SECRETS if n != 'NOTARY_KEY_P8']
        self.github(
            environment={'protection_rules': [], 'can_admins_bypass': True, 'deployment_branch_policy': None},
            policies={},
            environment_secrets=listed,
            repository_secrets=[{'name': 'NOTARY_KEY_ID'}, {'name': 'UNRELATED'}],
        )
        status, output = self.run_script('check')
        self.assertEqual(status, 1)
        self.assertIn('NOTARY_KEY_P8', output.split('Needs attention:')[1])
        self.assertIn('needs no reviewer', output)
        self.assertIn('administrators can bypass the review: yes', output)
        self.assertNotIn('bypass', output.split('Needs attention:')[1])
        self.assertIn('allows every branch and tag', output)
        self.assertIn('repository secrets to remove once the environment holds them: NOTARY_KEY_ID', output)
        self.assertNotIn('UNRELATED', output)

    def test_check_files_need_macos(self):
        self.passwords = {'application.p12': 'app-secret'}
        with unittest.mock.patch.object(signing_secrets.sys, 'platform', 'linux'):
            status, output = self.run_script('check', '--application', str(self.application), '--no-github')
        self.assertEqual(status, 1)
        self.assertIn('needs macOS', output)

    def test_set_uploads_exact_values_on_standard_input(self):
        self.passwords = {'application.p12': 'app-secret', 'installer.p12': 'inst-secret'}
        status, output = self.run_script(
            'set',
            '--application', str(self.application),
            '--installer', str(self.installer),
            '--notary-key', str(self.key),
            '--key-id', 'ABCDE12345',
            '--issuer-id', '01234567-89ab-cdef-0123-456789abcdef',
            '--new-keychain-password',
        )  # fmt: skip
        self.assertEqual(status, 0, output)
        uploads = {u['name']: u for u in self.uploads()}
        self.assertEqual(sorted(uploads), sorted(signing_secrets.SECRETS))
        b64 = base64.b64encode
        self.assertEqual(uploads['DEVELOPER_ID_APPLICATION_P12']['value'], b64(self.application.read_bytes()).decode())
        self.assertEqual(uploads['DEVELOPER_ID_INSTALLER_P12']['value'], b64(self.installer.read_bytes()).decode())
        self.assertEqual(uploads['DEVELOPER_ID_APPLICATION_P12_PASSWORD']['value'], 'app-secret')
        self.assertEqual(uploads['DEVELOPER_ID_INSTALLER_P12_PASSWORD']['value'], 'inst-secret')
        self.assertEqual(uploads['NOTARY_KEY_P8']['value'], b64(self.key.read_bytes()).decode())
        self.assertEqual(uploads['NOTARY_KEY_ID']['value'], 'ABCDE12345')
        self.assertGreaterEqual(len(uploads['SIGNING_KEYCHAIN_PASSWORD']['value']), 32)
        for upload in uploads.values():
            self.assertEqual(upload['args'][3:], ['--env', 'macos-signing', '-R', 'owner/convolver'])
            self.assertNotIn(upload['value'], upload['args'])
            self.assertNotIn(upload['value'], output)
        self.assert_no_secret_printed(output)
        self.assert_keychains_deleted()

    def test_set_refuses_a_failed_check(self):
        self.passwords = {'application.p12': 'app-secret', 'installer.p12': 'wrong'}
        status, output = self.run_script(
            'set', '--application', str(self.application), '--installer', str(self.installer)
        )
        self.assertEqual(status, 1)
        self.assertIn('Nothing was set', output)
        self.assertEqual(self.uploads(), [])

    def test_set_needs_yes(self):
        self.passwords = {'application.p12': 'app-secret'}
        status, output = self.run_script('set', '--application', str(self.application), answer='y')
        self.assertEqual(status, 1)
        self.assertIn('Nothing was set', output)
        self.assertEqual(self.uploads(), [])

    def test_set_usage_errors(self):
        for argv in (
            ['set'],
            ['set', '--notary-key', 'k.p8'],
            ['set', '--notary-key', 'k.p8', '--key-id', 'short', '--issuer-id', '01234567-89ab-cdef-0123-456789abcdef'],
            ['set', '--key-id', 'ABCDE12345'],
        ):
            status, _ = self.run_script(*argv)
            self.assertEqual(status, 2, argv)
        self.assertEqual(self.uploads(), [])

    def test_set_refuses_a_notary_key_that_is_not_one(self):
        self.key.write_text('not a key', encoding='ascii')
        status, output = self.run_script(
            'set', '--notary-key', str(self.key), '--key-id', 'ABCDE12345',
            '--issuer-id', '01234567-89ab-cdef-0123-456789abcdef',
        )  # fmt: skip
        self.assertEqual(status, 1)
        self.assertIn('is not a .p8 private key', output)
        self.assertEqual(self.uploads(), [])

    def test_set_asks_for_what_it_needs(self):
        self.at_terminal = True
        self.passwords = {'application.p12': 'app-secret'}
        answers = [
            f'"{self.application}"',
            str(self.dir / 'missing.p12'),
            '',
            str(self.key),
            'short',
            'ABCDE12345',
            '01234567-89ab-cdef-0123-456789abcdef',
            'n',
            'yes',
        ]
        status, output = self.run_script('set', answer=answers)
        self.assertEqual(status, 0, output)
        self.assertIn('is not a file', output)
        self.assertIn('10 capital letters and digits', output)
        names = sorted(u['name'] for u in self.uploads())
        expected = ['DEVELOPER_ID_APPLICATION_P12', 'DEVELOPER_ID_APPLICATION_P12_PASSWORD']
        self.assertEqual(names, sorted([*expected, 'NOTARY_ISSUER_ID', 'NOTARY_KEY_ID', 'NOTARY_KEY_P8']))
        self.assert_no_secret_printed(output)

    def test_check_asks_for_files_and_takes_a_finder_path(self):
        self.at_terminal = True
        spaced = self.dir / 'my certs (2026)'
        spaced.mkdir()
        moved = spaced / 'installer.p12'
        self.installer.rename(moved)
        self.passwords = {'installer.p12': 'inst-secret'}
        status, output = self.run_script('check', answer=['', escaped(moved) + ' ', ''])
        self.assertEqual(status, 0, output)
        self.assertIn(INSTALLER, output)

    def test_no_command_offers_a_choice(self):
        self.at_terminal = True
        status, output = self.run_script(answer=['check', '', '', ''])
        self.assertEqual(status, 0, output)
        self.assertIn('check  test the certificate files', output)
        self.assertIn('required reviewers: jrp2014', output)
        self.at_terminal = False
        status, output = self.run_script()
        self.assertEqual(status, 2)
        self.assertIn('Run with no options and it asks for what it needs', output)

    def test_check_explains_an_expired_certificate(self):
        expired = self.p12('expired.p12', 'x', [f'!{APPLICATION}|CSSMERR_TP_CERT_EXPIRED'])
        self.passwords = {'expired.p12': 'x'}
        status, output = self.run_script('check', '--application', str(expired), '--no-github')
        self.assertEqual(status, 1)
        self.assertIn('CSSMERR_TP_CERT_EXPIRED', output)
        self.assertIn('The certificate has expired', output)
        self.assert_keychains_deleted()

    def test_check_refuses_protected_branches_only(self):
        environment = dict(GOOD_ENVIRONMENT, deployment_branch_policy={'protected_branches': True})
        listed = [{'name': n, 'updatedAt': 'x'} for n in signing_secrets.SECRETS]
        self.github(environment=environment, policies={}, environment_secrets=listed, repository_secrets=[])
        status, output = self.run_script('check')
        self.assertEqual(status, 1)
        self.assertIn('a release tag cannot sign', output)

    def test_check_reports_files_when_github_is_unreachable(self):
        self.passwords = {'application.p12': 'typo'}
        self.gh_error = 'not logged in'
        status, output = self.run_script('check', '--application', str(self.application))
        self.assertEqual(status, 1)
        self.assertIn('MAC verification failed', output)
        self.assertIn('GitHub not checked', output)
        self.assertIn('gh auth login', output)


if __name__ == '__main__':
    unittest.main()
