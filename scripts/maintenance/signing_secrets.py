#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check or set the credentials of the macOS signing environment (REL-25).

The signed candidate run (REL-1) reads eight secrets from the GitHub
environment `macos-signing`. GitHub never shows a secret's value again, so a
certificate file and the secret made from it can drift apart unnoticed until
a signing run fails at `security import`, as the first run did on
28 November 2026. Run this on the Mac that holds the exported identities:

  check  imports each .p12 you name into a throwaway keychain with the
         password you type, and says whose Developer ID it holds, its Team ID
         against packaging/release-policy.json and when it expires; checks a
         .p8 notary key looks like one; then, through `gh`, lists which of the
         eight secrets the environment has and when each was set, whether it
         needs a reviewer's approval, which branches and tags may use it and
         whether the repository holds duplicates of the names. It changes
         nothing.
  set    checks the files you name the same way, refuses if any check fails,
         asks you to type yes, then sets their secrets in the environment
         with `gh secret set`, passing each value on standard input (never on
         gh's command line, and never printed). Passwords are typed at a
         hidden prompt, so no newline or shell history is involved. Like the
         signing workflow, the check hands a .p12 password to `security
         import -P`, so it is in that one process's arguments while it runs.

Only a signed run proves the stored values: after `set`, run the trial on
main (docs/develop/releasing.md, "Sign a macOS candidate").

Exit status: 0 when nothing needs attention, 1 when something does, 2 on a
usage error.
"""

import argparse
import base64
import getpass
import json
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

REPOSITORY = Path(__file__).resolve().parents[2]
POLICY = REPOSITORY / 'packaging' / 'release-policy.json'
ENVIRONMENT = 'macos-signing'
# The names scripts/release/macos_signing.py reads; the tests keep them equal.
SECRETS = (
    'DEVELOPER_ID_APPLICATION_P12',
    'DEVELOPER_ID_APPLICATION_P12_PASSWORD',
    'DEVELOPER_ID_INSTALLER_P12',
    'DEVELOPER_ID_INSTALLER_P12_PASSWORD',
    'SIGNING_KEYCHAIN_PASSWORD',
    'NOTARY_KEY_P8',
    'NOTARY_KEY_ID',
    'NOTARY_ISSUER_ID',
)
# Each identity: the secret holding the file, and the tool the workflow
# grants access to it.
KINDS = {
    'Application': ('DEVELOPER_ID_APPLICATION_P12', '/usr/bin/codesign'),
    'Installer': ('DEVELOPER_ID_INSTALLER_P12', '/usr/bin/productsign'),
}
IDENTITY = re.compile(r'^\s*\d+\) [0-9A-Fa-f]{40} "(Developer ID (Application|Installer): .+ \(([A-Z0-9]{10})\))"\s*$')
KEY_ID = re.compile(r'^[A-Z0-9]{10}$')
ISSUER_ID = re.compile(r'^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$')


class StopError(Exception):
    """A problem that ends the command."""


HINTS = {
    'gh': 'Install GitHub\'s command-line tool with "brew install gh", then sign in with "gh auth login".',
    'security': 'The security tool comes with macOS; run this on a Mac.',
}


def tool(name):
    path = shutil.which(name)
    if not path:
        raise StopError(f'{name} not found on PATH. {HINTS.get(name, "")}'.strip())
    return path


def interactive():
    """True when a person is at the terminal to answer questions."""
    return sys.stdin.isatty() and sys.stdout.isatty()


def ask_path(question):
    """A file path typed or dragged in from Finder, or None for Enter."""
    while True:
        text = input(f'{question}\n  path, or Enter to skip: ').strip()
        if not text:
            return None
        if len(text) > 1 and text[0] == text[-1] and text[0] in '\'"':
            text = text[1:-1]
        # Terminal escapes spaces, brackets and quotes in a dragged-in path.
        path = Path(re.sub(r'\\(.)', r'\1', text)).expanduser()
        if path.is_file():
            return path
        print(f'  {path} is not a file. Type the path again, or press Enter to skip.')


def ask_text(question, pattern, explanation):
    while True:
        text = input(f'{question}: ').strip()
        if pattern.match(text):
            return text
        print(f'  {explanation}')


def ask_yes(question):
    return input(f'{question} [y/N]: ').strip().lower() in ('y', 'yes')


def run(*args, stdin=None):
    return subprocess.run([tool(args[0]), *args[1:]], capture_output=True, text=True, input=stdin, check=False)


def team_id():
    return json.loads(POLICY.read_text(encoding='utf-8'))['macos_signing_team_id']


def repository(name):
    if name:
        return name
    result = run('gh', 'repo', 'view', '--json', 'nameWithOwner', '-q', '.nameWithOwner')
    if result.returncode or not result.stdout.strip():
        raise StopError(
            "gh could not name this checkout's GitHub repository "
            f'({result.stderr.strip() or "no output"}). Run this from the checkout, or give --repo OWNER/NAME; '
            'if gh says you are not signed in, run "gh auth login".'
        )
    return result.stdout.strip()


def check_identity(path, kind, password, team):
    """Import path into a throwaway keychain; return (description, problems)."""
    if sys.platform != 'darwin':
        raise StopError('checking a .p12 file needs macOS: it uses the security tool')
    with tempfile.TemporaryDirectory(prefix='convolver-signing-check-') as folder:
        keychain = str(Path(folder) / 'check.keychain-db')
        try:
            made = run('security', 'create-keychain', '-p', secrets.token_urlsafe(24), keychain)
            if made.returncode:
                raise StopError(f'security could not make a throwaway keychain: {made.stderr.strip()}')
            imported = run(
                'security', 'import', str(path), '-f', 'pkcs12', '-k', keychain, '-P', password, '-T', KINDS[kind][1]
            )
            if imported.returncode:
                reason = imported.stderr.strip() or imported.stdout.strip() or f'exit {imported.returncode}'
                hint = ''
                if 'MAC verification failed' in reason:
                    hint = ' The password is wrong for this file.'
                elif 'Unknown format' in reason:
                    hint = ' Export it again from Keychain Access (OpenSSL 3 exports need -legacy).'
                return None, [f'{kind} file {path}: security could not import it: {reason}.{hint}']
            policy = 'codesigning' if kind == 'Application' else 'basic'
            listing = run('security', 'find-identity', '-v', '-p', policy, keychain).stdout
            found = [m.groups() for m in map(IDENTITY.match, listing.splitlines()) if m]
            if not found and policy != 'basic':
                # A swapped Installer certificate lacks the codesigning EKU, so check basic to report the swap.
                basic_listing = run('security', 'find-identity', '-v', '-p', 'basic', keychain).stdout
                basic_found = [m.groups() for m in map(IDENTITY.match, basic_listing.splitlines()) if m]
                if len(basic_found) == 1 and basic_found[0][1] != kind:
                    found = basic_found
            if len(found) != 1:
                names = ', '.join(name for name, _, _ in found) or 'no valid Developer ID identity'
                problem = f'{kind} file {path} should hold one valid Developer ID {kind} identity; it holds {names}'
                if not found:
                    # find-identity -v hides invalid identities; without -v it
                    # prints each with the reason, such as CSSMERR_TP_CERT_EXPIRED.
                    every = run('security', 'find-identity', '-p', policy, keychain).stdout
                    reasons = sorted({line.strip() for line in every.splitlines() if 'Developer ID' in line})
                    if reasons:
                        problem += '. security lists: ' + '; '.join(reasons)
                    if any('EXPIRED' in line for line in reasons):
                        problem += (
                            '. The certificate has expired: make a new one '
                            '(docs/develop/macos-signing.md, setup step 2).'
                        )
                return None, [problem]
            name, found_kind, found_team = found[0]
            problems = []
            if found_kind != kind:
                problems.append(f'{kind} file {path} holds a Developer ID {found_kind} identity: files swapped?')
            if found_team != team:
                problems.append(f'{kind} file {path} is for Team ID {found_team}; the release policy names {team}')
            return f'{name}, {expiry(name, keychain)}', problems
        finally:
            if Path(keychain).exists():
                deleted = run('security', 'delete-keychain', keychain)
                if deleted.returncode:
                    print(
                        f'  Could not delete the throwaway keychain; run: security delete-keychain {keychain}',
                        file=sys.stderr,
                    )


def expiry(name, keychain):
    pem = run('security', 'find-certificate', '-c', name, '-p', keychain)
    if pem.returncode or not shutil.which('openssl'):
        return 'expiry unknown'
    end = run('openssl', 'x509', '-noout', '-enddate', stdin=pem.stdout)
    text = end.stdout.strip()
    if end.returncode or not text.startswith('notAfter='):
        return 'expiry unknown'
    return 'expires ' + text.split('=', 1)[1]


def check_notary_key(path):
    if not path.is_file():
        return [f'notary key {path} not found']
    text = path.read_text(encoding='ascii', errors='replace').strip()
    if not (text.startswith('-----BEGIN PRIVATE KEY-----') and text.endswith('-----END PRIVATE KEY-----')):
        return [f'notary key {path} is not a .p8 private key (PEM "BEGIN PRIVATE KEY")']
    return []


def gh_json(*args):
    result = run('gh', *args)
    if result.returncode:
        raise StopError(
            f'gh {" ".join(args[:2])} failed: {result.stderr.strip() or result.stdout.strip()}. '
            'If gh says you are not signed in, run "gh auth login" and try again.'
        )
    try:
        return json.loads(result.stdout or 'null')
    except ValueError:
        raise StopError(f'gh {" ".join(args[:2])} did not answer in JSON; is gh up to date?') from None


def check_github(repo):
    """Print the environment's protection and secrets; return the problems."""
    problems = []
    print(f'GitHub environment {ENVIRONMENT} in {repo}:')
    try:
        environment = gh_json('api', f'repos/{repo}/environments/{ENVIRONMENT}')
    except StopError as error:
        print(f'  not readable: {error}')
        return [f'could not read the {ENVIRONMENT} environment']
    reviewers = [
        (r.get('reviewer') or {}).get('login') or (r.get('reviewer') or {}).get('name') or '?'
        for rule in environment.get('protection_rules') or []
        if rule.get('type') == 'required_reviewers'
        for r in rule.get('reviewers') or []
    ]
    print('  required reviewers: ' + (', '.join(reviewers) or 'none'))
    if not reviewers:
        problems.append(f"{ENVIRONMENT} needs no reviewer's approval: add jrp as a required reviewer")
    # Shown, not judged: no recorded rule asks for it either way.
    print('  administrators can bypass the review: ' + ('yes' if environment.get('can_admins_bypass') else 'no'))
    policy = environment.get('deployment_branch_policy')
    if not policy:
        print('  branches and tags allowed: all')
        problems.append(f'{ENVIRONMENT} allows every branch and tag: allow only main and v* tags')
    elif policy.get('custom_branch_policies'):
        rules = gh_json('api', f'repos/{repo}/environments/{ENVIRONMENT}/deployment-branch-policies')
        policies = (rules or {}).get('branch_policies') or []
        allowed = sorted(f'{p.get("type", "branch")} {p.get("name")}' for p in policies)
        print('  branches and tags allowed: ' + (', '.join(allowed) or 'none'))
        if allowed != ['branch main', 'tag v*']:
            problems.append(f'{ENVIRONMENT} should allow only branch main and tag v*')
    else:
        print('  branches and tags allowed: protected branches')
        problems.append(
            f'{ENVIRONMENT} allows protected branches and no tags, so a release tag cannot sign: '
            'choose "Selected branches and tags" and allow branch main and tag v*'
        )
    listed = gh_json('secret', 'list', '--env', ENVIRONMENT, '-R', repo, '--json', 'name,updatedAt') or []
    stored = {s['name']: s.get('updatedAt', '?') for s in listed}
    width = max(map(len, SECRETS))
    for name in SECRETS:
        print(f'  {name:<{width}}  ' + (f'set {stored[name]}' if name in stored else 'MISSING'))
    missing = [name for name in SECRETS if name not in stored]
    if missing:
        problems.append(
            'missing from the environment: ' + ', '.join(missing) + ". Add them with this script's set command."
        )
    repository_level = gh_json('secret', 'list', '-R', repo, '--json', 'name') or []
    duplicates = sorted(s['name'] for s in repository_level if s['name'] in SECRETS)
    print('  repository secrets with the same names: ' + (', '.join(duplicates) or 'none'))
    if duplicates:
        problems.append('repository secrets to remove once the environment holds them: ' + ', '.join(duplicates))
    return problems


def check_files(args, team, values=None):
    """Check each file named; collect secret values when values is a dict."""
    problems = []
    if args.application or args.installer or args.notary_key:
        print(f'Files on this Mac (Team ID {team} from packaging/release-policy.json):')
    for kind, path in (('Application', args.application), ('Installer', args.installer)):
        if not path:
            continue
        if not path.is_file():
            print(f'  {kind} {path}: not found')
            problems.append(f'{kind} file {path} not found')
            continue
        print(f'  Checking {path.name}: it is imported into a throwaway keychain, deleted straight afterwards.')
        password = getpass.getpass(f'  Password you chose when exporting {path.name} (not shown as you type): ')
        description, found = check_identity(path, kind, password, team)
        print(f'  {kind} {path}: ' + (description or 'not checked'))
        problems += found
        if values is not None and not found:
            name = KINDS[kind][0]
            values[name] = base64.b64encode(path.read_bytes()).decode('ascii')
            values[name + '_PASSWORD'] = password
    if args.notary_key:
        found = check_notary_key(args.notary_key)
        print(f'  notary key {args.notary_key}: ' + ('a .p8 private key' if not found else 'not a .p8 private key'))
        problems += found
        if values is not None and not found:
            values['NOTARY_KEY_P8'] = base64.b64encode(args.notary_key.read_bytes()).decode('ascii')
    return problems


def report(problems):
    if problems:
        print('\nNeeds attention:')
        for problem in problems:
            print(f'  - {problem}')
        return 1
    print('\nNothing found that needs attention.')
    return 0


def ask_check_files(args):
    print(
        'Name the files to check, or press Enter to skip any. Dragging a file from Finder into this window '
        'types its path.'
    )
    args.application = ask_path('The exported Developer ID Application identity (.p12)')
    args.installer = ask_path('The exported Developer ID Installer identity (.p12)')
    args.notary_key = ask_path("The App Store Connect team key (.p8, Apple's AuthKey_XXXXXXXXXX.p8)")
    print()


def ask_set_values(args):
    print(
        'Name each file whose secret you want to set or replace, or press Enter to skip it. Dragging a file '
        'from Finder into this window types its path. Nothing is sent until every file has been checked and '
        'you type yes.'
    )
    args.application = ask_path('The exported Developer ID Application identity (.p12)')
    args.installer = ask_path('The exported Developer ID Installer identity (.p12)')
    args.notary_key = ask_path("The App Store Connect team key (.p8, Apple's AuthKey_XXXXXXXXXX.p8)")
    if args.notary_key:
        ask_notary_ids(args)
    args.new_keychain_password = ask_yes(
        'Set SIGNING_KEYCHAIN_PASSWORD to a new random value? Needed only when it is missing: the runner '
        'makes a fresh keychain each time, so any value works and you never need to know it'
    )
    print()


def ask_notary_ids(args):
    print(
        "  The key's two IDs are on App Store Connect: Users and Access > Integrations > "
        'App Store Connect API > Team Keys.'
    )
    if not (args.key_id and KEY_ID.match(args.key_id)):
        args.key_id = ask_text('  Key ID', KEY_ID, 'The Key ID is 10 capital letters and digits, such as 2X9R4HXF34.')
    if not (args.issuer_id and ISSUER_ID.match(args.issuer_id)):
        args.issuer_id = ask_text(
            '  Issuer ID', ISSUER_ID, 'The Issuer ID is a UUID, such as 57246542-96fe-1a63-e053-0824d011072a.'
        )


def command_check(args):
    if interactive() and not (args.application or args.installer or args.notary_key):
        ask_check_files(args)
    team = team_id()
    problems = check_files(args, team)
    if not args.no_github:
        if problems:
            print()
        try:
            problems += check_github(repository(args.repo))
        except StopError as error:
            problems.append(f'GitHub not checked: {error}')
    return report(problems)


def command_set(args):
    values = {}
    repo = repository(args.repo)
    print(f'Secrets go to the {ENVIRONMENT} environment of {repo}.\n')
    problems = check_files(args, team_id(), values)
    if problems:
        print('\nNothing was set.')
        return report(problems)
    if args.notary_key:
        values['NOTARY_KEY_ID'] = args.key_id
        values['NOTARY_ISSUER_ID'] = args.issuer_id
    if args.new_keychain_password:
        values['SIGNING_KEYCHAIN_PASSWORD'] = secrets.token_urlsafe(32)
    names = [name for name in SECRETS if name in values]
    print(f'\nThis sets {len(names)} secrets in the {ENVIRONMENT} environment of {repo}, replacing any there:')
    for name in names:
        print(f'  {name}')
    if input('Type yes to set them: ').strip() != 'yes':
        print('Nothing was set.')
        return 1
    failed = []
    for name in names:
        result = run('gh', 'secret', 'set', name, '--env', ENVIRONMENT, '-R', repo, stdin=values[name])
        if result.returncode:
            failed.append(name)
            print(f'  {name}: gh failed: {result.stderr.strip()}')
        else:
            print(f'  {name}: set')
    values.clear()
    if failed:
        return report(
            [
                'not set: ' + ', '.join(failed) + '. A file and its password must match: run set again with the same '
                'file, so both are set together.'
            ]
        )
    print(
        '\nGitHub never shows a secret again, so only a signed run proves these values. Run the trial on main: '
        'Actions > Plug-in distribution candidates > Run workflow, branch main, tick "Sign and notarize both '
        'Mac packages", then approve macos-signing on the run page (docs/develop/releasing.md, '
        '"Sign a macOS candidate"). This script\'s check command lists what the environment now holds.'
    )
    return 0


GUIDE = """\
Run with no options and it asks for what it needs, explaining each step:

  python3 scripts/maintenance/signing_secrets.py check
  python3 scripts/maintenance/signing_secrets.py set

check changes nothing: it tests each .p12 you name with the password you
type, in a throwaway keychain, and reports whose Developer ID it holds, its
Team ID and when it expires; then it lists what the GitHub environment
macos-signing holds and how it is protected. Use it when a signed run fails
at "security import", or before a certificate expires.

set checks the files the same way, then replaces their secrets in the
environment after you type yes. Use it after exporting a renewed
certificate, or when check finds a secret missing. It needs GitHub's gh
tool, signed in ("brew install gh", then "gh auth login").

The eight secrets: DEVELOPER_ID_APPLICATION_P12 and its _PASSWORD and
DEVELOPER_ID_INSTALLER_P12 and its _PASSWORD (from the two .p12 files you
exported from Keychain Access), NOTARY_KEY_P8, NOTARY_KEY_ID and
NOTARY_ISSUER_ID (the App Store Connect team key and its IDs), and
SIGNING_KEYCHAIN_PASSWORD (any random value). Run it from the checkout's
top folder. Setup and renewal: docs/develop/macos-signing.md.
"""


def parser():
    top = argparse.ArgumentParser(
        description=__doc__.split('\n\n')[0], epilog=GUIDE, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    commands = top.add_subparsers(dest='command')
    for name, text in (
        ('check', 'check the files and the environment; changes nothing'),
        ('set', 'check the files, then set their secrets in the environment'),
    ):
        sub = commands.add_parser(
            name, help=text, description=text, epilog=GUIDE, formatter_class=argparse.RawDescriptionHelpFormatter
        )
        sub.add_argument('--application', type=Path, metavar='P12', help='the exported Developer ID Application')
        sub.add_argument('--installer', type=Path, metavar='P12', help='the exported Developer ID Installer')
        sub.add_argument('--notary-key', type=Path, metavar='P8', help='the App Store Connect team key')
        sub.add_argument('--repo', metavar='OWNER/NAME', help="the GitHub repository (default: this checkout's)")
        if name == 'check':
            sub.add_argument('--no-github', action='store_true', help='check only the files')
        else:
            sub.add_argument('--key-id', help="the notary key's Key ID")
            sub.add_argument('--issuer-id', help="the notary key's Issuer ID")
            sub.add_argument(
                '--new-keychain-password',
                action='store_true',
                help='set SIGNING_KEYCHAIN_PASSWORD to a new random value',
            )
    return top


def usage_problem(args):
    """The reason a set command cannot start, or None."""
    if args.notary_key:
        if not (args.key_id and args.issuer_id):
            return "--notary-key needs --key-id and --issuer-id, from App Store Connect's Team Keys page"
        if not KEY_ID.match(args.key_id):
            return '--key-id should be the 10 letters and digits App Store Connect shows'
        if not ISSUER_ID.match(args.issuer_id):
            return '--issuer-id should be the UUID App Store Connect shows'
    elif args.key_id or args.issuer_id:
        return '--key-id and --issuer-id go with --notary-key'
    if not (args.application or args.installer or args.notary_key or args.new_keychain_password):
        return 'name something to set: --application, --installer, --notary-key or --new-keychain-password'
    return None


def main(argv=None):
    top = parser()
    args = top.parse_args(argv)
    try:
        if not args.command:
            if not interactive():
                top.print_help()
                return 2
            print(__doc__.split('\n\n')[0] + '\n')
            print('  check  test the certificate files and see what GitHub holds (changes nothing)')
            print('  set    replace secrets in GitHub from the files (asks before changing anything)\n')
            choice = input('Which? Type check or set, or press Enter to stop: ').strip().lower()
            if choice not in ('check', 'set'):
                return 0
            args = top.parse_args([choice])
            print()
        if args.command == 'set':
            if interactive() and not (
                args.application or args.installer or args.notary_key or args.new_keychain_password
            ):
                ask_set_values(args)
            elif interactive() and args.notary_key:
                ask_notary_ids(args)
            if usage_problem(args):
                top.error(usage_problem(args))
        return command_check(args) if args.command == 'check' else command_set(args)
    except StopError as error:
        print(f'signing_secrets.py: {error}', file=sys.stderr)
        return 1
    except (KeyboardInterrupt, EOFError):
        print('\nStopped; nothing more was set.', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
