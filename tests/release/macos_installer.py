#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install a macOS candidate's .pkg on a disposable CI runner and check the result.

PLUG-5 and AU-5: the installer puts exactly the ZIP's files in their places
(the VST3 plug-in in /Library/Audio/Plug-Ins/VST3, the Audio Unit in
/Library/Audio/Plug-Ins/Components, the rest in
/Library/Application Support/Convolver), with every byte as in the ZIP; the
installed bundles' signatures hold (including Developer ID and tickets for
signed packages); the installed component passes au.bundle's checks and
`auval -strict`, which lists and loads its window; the installed CLI runs;
an installation for all users moves the account's own copies to its Trash
and removes its own tools (REL-30); an update removes an earlier version's
examples from presets/ (REL-32); and the shipped uninstall.sh removes
every installed file.

This is an automated package check, not clean-install qualification: the
runner is not a fresh Mac, nothing is downloaded with quarantine, and no
named host loads the plug-ins (docs/develop/releasing.md).
"""

import argparse
import getpass
import hashlib
import json
import plistlib
import shutil
import subprocess
import sys
import tempfile
import zipfile
from contextlib import contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
from installers import destinations, old_examples  # noqa: E402
from macos_signatures import verify_signed_installer  # noqa: E402
from signed_artifact import check_payload  # noqa: E402

COMPONENTS = Path('/Library/Audio/Plug-Ins/Components')
VST3 = Path('/Library/Audio/Plug-Ins/VST3')
SUPPORT = Path('/Library/Application Support/Convolver')


def run(command, **kwargs):
    print('+', ' '.join(str(part) for part in command), flush=True)
    return subprocess.run([str(part) for part in command], check=True, **kwargs)


def zip_files(archive):
    """{member name: SHA-256} of the ZIP's regular files."""
    with zipfile.ZipFile(archive) as package:
        return {
            info.filename: hashlib.sha256(package.read(info)).hexdigest()
            for info in package.infolist()
            if not info.is_dir()
        }


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def published_examples(expected):
    """REL-32: the candidate's examples whose bytes a published tools package
    installed at the same path in presets/ (packaging/macos-old-examples.json),
    to stand for an earlier version's examples in the upgrade checks."""
    files = old_examples()
    found = sorted(name for name, digests in files.items() if expected.get(f'examples/{name}') in digests)
    print(f'{len(found)} of the earlier examples are byte for byte in this candidate')
    # Enough to test removal: an example's folder whole besides the one the
    # checks put a file of the account's own in. If the examples change,
    # plant the published bytes some other way rather than test nothing.
    folders = {name.split('/')[0] for name in found if '/' in name} - {'echo-48000-stereo'}
    assert any(all(name in found for name in files if name.startswith(f'{folder}/')) for folder in folders), (
        'no example in this candidate is byte for byte a published one, so removal would go untested'
    )
    return found


def require_empty_home(home, identities):
    folders = [
        home / path.relative_to('/') for path in (VST3 / 'Convolver.vst3', COMPONENTS / 'Convolver.component', SUPPORT)
    ]
    receipts = [
        home / 'Library/Receipts' / (package + suffix)
        for package in identities.values()
        for suffix in ('.plist', '.bom')
    ]
    for path in [*folders, *receipts]:
        if path.exists() or path.is_symlink():
            raise RuntimeError(f'refusing to install over an existing {path}')
    return folders


@contextmanager
def disposable_home(home, identities):
    # Recheck after the system install, immediately before taking ownership
    # of the three previously absent home directories on this disposable runner.
    folders = require_empty_home(home, identities)
    try:
        yield
    finally:
        for folder in folders:
            if folder.is_symlink():
                folder.unlink()
            elif folder.is_dir():
                shutil.rmtree(folder)
        for package in identities.values():
            base = home / 'Library/Receipts' / package
            if any(Path(str(base) + suffix).exists() for suffix in ('.plist', '.bom')):
                run(['pkgutil', '--volume', home, '--forget', package])


def home_update(installer, expected, identities, version):
    """Exercise the native home domain without sudo, while the system install is in use."""
    home = Path.home()
    support = home / SUPPORT.relative_to('/')
    versions = {}
    for folder, name, old in ((VST3, 'Convolver.vst3', '0.0.1'), (COMPONENTS, 'Convolver.component', '0.0.2')):
        target = home / folder.relative_to('/') / name
        info = Path('Contents/Info.plist')
        metadata = plistlib.loads((folder / name / info).read_bytes())
        metadata.update(CFBundleVersion=old, CFBundleShortVersionString=old)
        executable = Path('Contents/MacOS') / metadata['CFBundleExecutable']
        old_binary = target / executable
        old_binary.parent.mkdir(parents=True)
        old_binary.write_bytes(f'Inert {name} version {old} fixture'.encode())
        archive_path = (Path(folder.name) / name / executable).as_posix()
        assert digest(old_binary) != expected[archive_path], f'{name} fixture already contains the candidate binary'
        (target / info).write_bytes(plistlib.dumps(metadata))
        versions[target] = old
        versions[folder / name] = version
    preset = support / 'presets/my-room.vstpreset'
    preset.parent.mkdir(parents=True)
    preset.write_bytes(b'user preset')
    # REL-32: an earlier version's examples in presets/, which the tools
    # package's postinstall removes once the package holds examples/, and a
    # preset of the account's own with a name an earlier generator used,
    # which it keeps (jrp's review of #525).
    renamed = 'examples/examples.json' in expected
    earlier = published_examples(expected) if renamed else []
    old_examples = [support / 'presets' / name for name in earlier]
    own_example = support / 'presets/echo-48000-stereo/filter.vstpreset'
    for path, name in zip(old_examples, earlier):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes((SUPPORT / 'examples' / name).read_bytes())
    if renamed:
        own_example.parent.mkdir(parents=True, exist_ok=True)
        own_example.write_bytes(b'user preset')
    notice = check_choices(installer, 'CurrentUserHomeDirectory', version)
    versions[SUPPORT] = version
    for path, existing in versions.items():
        assert f'{path} — {existing}' in notice, f'update notice missed {path} at {existing}: {notice}'
    run(['installer', '-pkg', installer, '-target', 'CurrentUserHomeDirectory'])
    owned = destinations(sorted(expected), 'Darwin', prefix=home, older=not renamed)
    for name, target in owned.items():
        assert digest(target) == expected[name], f'home update left different bytes at {target}'
    for package in identities.values():
        receipt = home / 'Library/Receipts' / (package + '.plist')
        assert plistlib.loads(receipt.read_bytes())['PackageIdentifier'] == package
    assert preset.read_bytes() == b'user preset', 'update changed a user preset'
    if renamed:
        # The folder holding the account's file stays whole (its filters may
        # name the IR file beside it); the others go.
        left = [str(path) for path in old_examples if path.exists() != (path.parent == own_example.parent)]
        assert not left, f'the update removed or left the wrong examples: {left}'
        emptied = {path.parent for path in old_examples} - {own_example.parent, preset.parent}
        assert not [str(p) for p in emptied if p.exists()], 'the update left an empty example folder'
        assert own_example.read_bytes() == b'user preset', "the update changed the account's own preset"
        shutil.rmtree(own_example.parent)
    run(['sh', support / 'uninstall.sh'])
    assert preset.read_bytes() == b'user preset', 'uninstallation changed a user preset'
    assert not (support / 'uninstall.sh').exists()
    for target in owned.values():
        assert not Path(target).exists(), f'home uninstaller left {target}'
    for name, target in destinations(sorted(expected), 'Darwin', older=not renamed).items():
        assert digest(target) == expected[name], f'home uninstaller changed {target}'
    # Check the normal uninstaller before the fixture cleanup runs.
    assert set(support.rglob('*')) == {preset.parent, preset}
    for folder, name in ((VST3, 'Convolver.vst3'), (COMPONENTS, 'Convolver.component')):
        assert not (home / folder.relative_to('/') / name).exists()
    print('Per-user mixed-version update and uninstall passed with the system installation in place')


def system_update(installer, expected):
    """REL-32: installing over an all-users installation, as root, removes an
    earlier version's examples from presets/ and keeps a file of the
    account's own there. A candidate built before REL-32 has no such step."""
    if 'examples/examples.json' not in expected:
        print('Candidate made before REL-32: no examples in presets/ to remove')
        return
    earlier = published_examples(expected)
    old = [SUPPORT / 'presets' / name for name in earlier]
    for path, name in zip(old, earlier):
        run(['sudo', 'mkdir', '-p', path.parent])
        run(['sudo', 'cp', SUPPORT / 'examples' / name, path])
    # Files of the account's own: one with a name an earlier generator gave
    # the examples' presets (jrp's review of #525), and one of its own name.
    own = [SUPPORT / 'presets/echo-48000-stereo/filter.vstpreset', SUPPORT / 'presets/my-room.vstpreset']
    for path in own:
        run(['sudo', 'mkdir', '-p', path.parent])
        run(['sudo', 'sh', '-c', 'printf "user preset" > "$1"', 'sh', path])
    run(['sudo', 'installer', '-pkg', installer, '-target', '/'])
    # The folder holding the account's file stays whole; the others go.
    left = [str(path) for path in old if path.exists() != (path.parent == own[0].parent)]
    assert not left, f'the all-users update removed or left the wrong examples: {left}'
    emptied = {path.parent for path in old} - {path.parent for path in own}
    assert not [str(p) for p in emptied if p.exists()], 'the all-users update left an empty example folder'
    for path in own:
        assert path.read_bytes() == b'user preset', f"the all-users update changed the account's own {path}"
    run(['sudo', 'rm', '-r', SUPPORT / 'presets'])
    print("All-users update removed the earlier examples and kept the account's own file")


def read_choices(installer, target):
    """(the installation check's advisory, {choice identifier: choice})."""
    result = run(['installer', '-showChoicesXML', '-pkg', installer, '-target', target], capture_output=True)
    # Some Installer versions write the advisory to stdout ahead of the plist.
    before, declaration, plist = result.stdout.partition(b'<?xml')
    choices = {row['choiceIdentifier']: row for row in plistlib.loads(declaration + plist)[0]['childItems']}
    return (before + result.stderr).decode(), choices


def check_choices(installer, target, version):
    notice, choices = read_choices(installer, target)
    for name in ('vst3', 'au', 'tools'):
        choice = choices[name]
        assert choice['choiceIsSelected'] == 1 and choice['choiceIsEnabled'], (target, name, choice)
        assert version in choice['choiceTitle'], (target, name, choice['choiceTitle'])
    # REL-30: moving older copies is selected by default. Candidates made
    # before REL-30, which a publishing dry run may check, have no such choice.
    if 'tidy' in choices:
        assert choices['tidy']['choiceIsSelected'] == 1 and choices['tidy']['choiceIsEnabled'], (
            target,
            choices['tidy'],
        )
    return notice


def tidy_report(version):
    """What the tidy script wrote to the installation log, one step a line."""
    log = Path('/var/log/install.log').read_text(encoding='utf-8', errors='replace').splitlines()
    marker = f'Convolver {version}: '
    return [line.split(marker, 1)[1] for line in log if marker in line]


def home_tidy(installer, identities, version):
    """REL-30: with the account's own installation in place, an installation
    for all users moves the account's plug-ins at the same version to its Trash
    and removes its own tools with their uninstaller, keeping the account's
    files and leaving no uninstaller, empty folder or receipt behind."""
    if 'tidy' not in read_choices(installer, 'LocalSystem')[1]:
        print('Candidate made before REL-30: no older copies to move')
        return
    home = Path.home()
    support = home / SUPPORT.relative_to('/')
    run(['installer', '-pkg', installer, '-target', 'CurrentUserHomeDirectory'])
    preset = support / 'presets/my-room.vstpreset'
    preset.parent.mkdir(parents=True, exist_ok=True)
    preset.write_bytes(b'user preset')
    notice = check_choices(installer, 'LocalSystem', version)
    # The notice lists every copy and gives each destination's rule.
    for expected in (
        f'{home}/Library/Audio/Plug-Ins/VST3/Convolver.vst3 — {version}',
        'All users:',
        'goes to your Trash',
    ):
        assert expected in notice, notice
    trash = home / '.Trash'
    moved = [trash / f'Convolver {version}.vst3', trash / f'Convolver {version}.component']
    for path in moved:
        if path.exists():
            raise RuntimeError(f'refusing to run with an existing {path}')
    try:
        # As Installer.app does, name the account that starts the installation:
        # the tidy script tidies no account it cannot identify this way.
        run(['sudo', f'USER={getpass.getuser()}', 'installer', '-pkg', installer, '-target', '/'])
        for folder, name in ((VST3, 'Convolver.vst3'), (COMPONENTS, 'Convolver.component')):
            assert not (home / folder.relative_to('/') / name).exists(), f'{name} left in the home Library'
            assert (folder / name).is_dir(), f'the all-users {name} is missing'
        for path in moved:
            assert (path / 'Contents/Info.plist').is_file(), f'{path} is not in the Trash'
        left = set(support.rglob('*'))
        assert left == {preset.parent, preset}, f'the account tools left {sorted(left)}'
        # pkgutil exits 1 when a volume holds no receipts at all.
        listed = subprocess.run(
            ['pkgutil', '--volume', str(home), '--pkgs'], capture_output=True, text=True, check=False
        )
        receipts = listed.stdout.split()
        assert not set(receipts) & set(identities.values()), f'home receipts left: {receipts}'
        # The script alone decides, so its log is the account of what it did.
        report = tidy_report(version)
        for path in moved:
            assert any(line.startswith('moved ') and str(path) in line for line in report), report
        assert any(line.startswith('removed the tools') for line in report), report
    except AssertionError:
        print('\n'.join(tidy_report(version)[-30:]))
        raise
    finally:
        for path in moved:
            if path.is_dir() and not path.is_symlink():
                shutil.rmtree(path)
    print('An installation for all users moved the per-user copies to the Trash and removed the per-user tools')


def check(installer, archive, version=None, also=None, *, payload_team_id=None, require_home=False):
    """version: the package's, if not the source's VERSION; also: called with
    the package installed, before the uninstaller runs."""
    identities = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))['macos_installer']
    version = version or (ROOT / 'VERSION').read_text(encoding='utf-8').strip()
    domains = run(['installer', '-dominfo', '-pkg', installer], capture_output=True, text=True).stdout.splitlines()
    has_home = 'CurrentUserHomeDirectory' in domains
    if require_home:
        assert has_home, f'new candidate does not offer per-user installation: {domains}'
    if has_home:
        assert 'LocalSystem' in domains, domains
        for domain in ('CurrentUserHomeDirectory', 'LocalSystem'):
            check_choices(installer, domain, version)
        # Refuse to seed fixtures over files, symlinks or receipts from a real install.
        require_empty_home(Path.home(), identities)
    receipts = set(run(['pkgutil', '--pkgs'], capture_output=True, text=True).stdout.split())
    # Never touch an existing installation: CI runners are disposable.
    for path in (COMPONENTS / 'Convolver.component', VST3 / 'Convolver.vst3', SUPPORT):
        if path.exists() or path.is_symlink():
            raise RuntimeError(f'refusing to install over an existing {path}')
    if receipts & set(identities.values()):
        raise RuntimeError(f'refusing to install over existing receipts {sorted(receipts & set(identities.values()))}')
    expected = zip_files(archive)
    # REL-32: a publishing dry run's older candidate holds presets/.
    owned = destinations(sorted(expected), 'Darwin', older='examples/examples.json' not in expected)
    run(['sudo', 'installer', '-pkg', installer, '-target', '/'])
    try:
        receipts = set(run(['pkgutil', '--pkgs'], capture_output=True, text=True).stdout.split())
        missing = set(identities.values()) - receipts
        assert not missing, f'installer left no receipt for {sorted(missing)}'
        for name, target in owned.items():
            assert Path(target).is_file(), f'{name} was not installed at {target}'
            assert digest(target) == expected[name], f'{target} differs from {name} in the ZIP'
        # Only what the ZIP holds, plus the uninstaller, in Convolver's own folders.
        installed = {
            str(path)
            for folder in (COMPONENTS / 'Convolver.component', VST3 / 'Convolver.vst3', SUPPORT)
            for path in folder.rglob('*')
            if path.is_file()
        }
        extra = installed - set(owned.values()) - {str(SUPPORT / 'uninstall.sh')}
        assert not extra, f'installed files that the ZIP does not hold: {sorted(extra)}'
        if payload_team_id:
            check_payload(VST3 / 'Convolver.vst3', COMPONENTS / 'Convolver.component', SUPPORT / 'bin', payload_team_id)
        else:
            for bundle in (VST3 / 'Convolver.vst3', COMPONENTS / 'Convolver.component'):
                run(['codesign', '--verify', '--deep', '--strict', bundle])
        run(
            [
                sys.executable,
                ROOT / 'tests/au/bundle_tests.py',
                ROOT / 'plugins/identities.json',
                COMPONENTS / 'Convolver.component',
                version,
                'system-only',
            ]
        )
        run([SUPPORT / 'bin/convolver', '--version'], capture_output=True)
        validate_audio_unit()
        system_update(installer, expected)
        if also:
            also()
        if has_home:
            with disposable_home(Path.home(), identities):
                home_update(installer, expected, identities, version)
                home_tidy(installer, identities, version)
    finally:
        # REL-22: an uninstaller that removes itself must leave no folder. A
        # pull request's publishing dry run checks a candidate built before
        # REL-22, whose uninstaller does not, so its folder is not required gone.
        uninstaller = SUPPORT / 'uninstall.sh'
        removes_itself = uninstaller.is_file() and '/uninstall.sh' in uninstaller.read_text(encoding='utf-8')
        run(['sudo', 'sh', uninstaller])
        for package in identities.values():
            subprocess.run(['sudo', 'pkgutil', '--forget', package], check=False, capture_output=True)
    left = [target for target in owned.values() if Path(target).exists()]
    assert not left, f'uninstall.sh left {left}'
    # REL-22: uninstall.sh removes itself, so nothing is left in Application Support.
    for folder in (COMPONENTS / 'Convolver.component', VST3 / 'Convolver.vst3', *([SUPPORT] if removes_itself else [])):
        assert not folder.exists(), f'uninstall.sh left {folder}'
    print('Installed paths, signatures, Audio Unit validation and uninstall passed')


def validate_audio_unit():
    """auval against the installed component, as the Audio Unit workflow does
    for a build: strict, with the window listed."""
    # Make the component registrar rescan, as after an installer.
    subprocess.run(['killall', '-9', 'AudioComponentRegistrar'], check=False, capture_output=True)
    with tempfile.TemporaryDirectory() as temporary:
        log = Path(temporary) / 'auval.txt'
        with log.open('w', encoding='utf-8') as stream:
            result = subprocess.run(
                ['auval', '-strict', '-v', 'aufx', 'Conv', 'CONV'], stdout=stream, stderr=subprocess.STDOUT, check=False
            )
        text = log.read_text(encoding='utf-8', errors='replace')
    print(text)
    assert result.returncode == 0 and 'AU VALIDATION SUCCEEDED' in text, 'auval failed on the installed component'
    assert 'Cocoa Views Available: 1' in text, "auval did not find the component's window"


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--installer', type=Path, required=True, help='the candidate .pkg')
    parser.add_argument('--archive', type=Path, required=True, help="the same candidate's ZIP")
    parser.add_argument('--team-id', help='verify Developer ID signatures and notarization for this publisher')
    args = parser.parse_args()
    if args.team_id:
        verify_signed_installer(args.installer.resolve(), args.team_id)
    check(args.installer.resolve(), args.archive.resolve(), payload_team_id=args.team_id, require_home=True)
