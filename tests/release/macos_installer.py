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
import time
import zipfile
from contextlib import contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
sys.path.insert(0, str(ROOT / 'tests/release'))
import needs_assertions  # noqa: E402, F401
from contract import libsndfile_licence_problems  # noqa: E402
from installers import destinations  # noqa: E402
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


def seed_old_examples(support, *, system=False):
    """Stage old packaged paths, a local edit and an unlisted same-name preset.
    Use the same previous manifest and contents for both installer domains."""
    with tempfile.TemporaryDirectory() as temporary:
        stage = Path(temporary)
        example = stage / 'presets/echo-48000-stereo'
        example.mkdir(parents=True)
        for name in ('filter.cfg', 'impulse.wav'):
            shutil.copyfile(SUPPORT / 'examples/echo-48000-stereo' / name, example / name)
        untouched = stage / 'presets/repeat-48000-stereo'
        untouched.mkdir()
        shutil.copyfile(SUPPORT / 'examples/repeat-48000-stereo/impulse.wav', untouched / 'impulse.wav')
        files = {p.relative_to(stage).as_posix(): digest(p) for p in stage.rglob('*') if p.is_file()}
        (stage / 'artifact-manifest.json').write_text(json.dumps({'files': files}), encoding='utf-8')
        (example / 'filter.cfg').write_bytes(b'edited example')
        (example / 'filter.vstpreset').write_bytes(b'user preset')
        run([*(['sudo'] if system else []), 'cp', '-R', str(stage) + '/.', support])


def check_old_examples(support):
    example = support / 'presets/echo-48000-stereo'
    assert not (example.parent / 'repeat-48000-stereo').exists(), 'update left the unchanged example'
    assert digest(example / 'impulse.wav') == digest(SUPPORT / 'examples/echo-48000-stereo/impulse.wav'), (
        'update changed the impulse needed by the local filter'
    )
    assert (example / 'filter.cfg').read_bytes() == b'edited example', 'update changed the edited example'
    assert (example / 'filter.vstpreset').read_bytes() == b'user preset', 'update changed the unlisted preset'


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


def seed_home_bundle(home, folder, name, old, expected):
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
    return target


def install_choices(installer, selected, *, system=False):
    with tempfile.TemporaryDirectory() as temporary:
        changes = Path(temporary) / 'choices.plist'
        changes.write_bytes(
            plistlib.dumps(
                [
                    {'choiceIdentifier': item, 'choiceAttribute': 'selected', 'attributeSetting': 0}
                    for item in ('vst3', 'au', 'tools')
                    if item not in selected
                ]
            )
        )
        run(
            [
                *(['sudo'] if system else []),
                'installer',
                '-pkg',
                installer,
                '-target',
                '/' if system else 'CurrentUserHomeDirectory',
                '-applyChoiceChangesXML',
                changes,
            ]
        )


def plugin_update(installer, expected, choice, had_examples, loader):
    """Upgrade one plug-in without tools. A 1.3.22 bundle had its own
    examples even when there was no copy in Application Support."""
    home = Path.home()
    support = home / SUPPORT.relative_to('/')
    shared = support / 'examples/try'
    bundles = {'vst3': (VST3, 'Convolver.vst3'), 'au': (COMPONENTS, 'Convolver.component')}
    folder, name = bundles[choice]
    cli = support / 'bin/convolver'
    if had_examples:
        # Install tools alone to get a real receipt. Stale bytes distinguish
        # refreshing the examples from inadvertently updating the tools.
        install_choices(installer, ['tools'])
        cli.write_bytes(b'old tool')
        (shared / 'echo.txt').write_bytes(b'old shared list')
    target = seed_home_bundle(home, folder, name, '0.0.1', expected)
    private = target / 'Contents/Resources/Examples'
    private.mkdir(parents=True)
    (private / 'echo.txt').write_bytes(b'old bundled list')
    preset = support / 'presets/my-room.vstpreset'
    preset.parent.mkdir(parents=True, exist_ok=True)
    preset.write_bytes(b'user')
    install_choices(installer, [choice])
    assert not private.exists(), f'upgrade left old resources in {target}'
    run(['codesign', '--verify', '--deep', '--strict', target])
    if had_examples:
        assert cli.read_bytes() == b'old tool', 'plug-in-only upgrade changed tools'
    else:
        assert not (support / 'bin').exists(), 'plug-in-only upgrade installed tools'
    assert preset.read_bytes() == b'user'
    for key, (parent, bundle) in bundles.items():
        assert (home / parent.relative_to('/') / bundle).exists() == (key == choice)
    selected = [path for path in expected if path.startswith((folder.name + '/', 'examples/try/'))]
    assert 'examples/try/echo.txt' in selected
    for path, installed in destinations(selected, 'Darwin', prefix=home).items():
        assert digest(installed) == expected[path], f'plug-in-only upgrade left different bytes at {installed}'
    if loader:
        run([loader, shared])
    run(['sh', support / ('uninstall.sh' if had_examples else 'uninstall-examples.sh')])
    assert not shared.exists() and preset.read_bytes() == b'user'
    assert target.is_dir() == (not had_examples), 'wrong scope for the uninstaller'
    print(f'{choice} upgrade without tools passed (previous shared examples: {had_examples})')


def home_update(installer, expected, identities, version):
    """Exercise the native home domain without sudo, while the system install is in use."""
    home = Path.home()
    support = home / SUPPORT.relative_to('/')
    versions = {}
    for folder, name, old in ((VST3, 'Convolver.vst3', '0.0.1'), (COMPONENTS, 'Convolver.component', '0.0.2')):
        target = seed_home_bundle(home, folder, name, old, expected)
        versions[target] = old
        versions[folder / name] = version
    preset = support / 'presets/my-room.vstpreset'
    preset.parent.mkdir(parents=True)
    preset.write_bytes(b'user preset')
    renamed = 'examples/examples.json' in expected
    if renamed:
        seed_old_examples(support)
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
        check_old_examples(support)
    run(['sh', support / 'uninstall.sh'])
    assert preset.read_bytes() == b'user preset', 'uninstallation changed a user preset'
    assert not (support / 'uninstall.sh').exists()
    for target in owned.values():
        assert not Path(target).exists(), f'home uninstaller left {target}'
    for name, target in destinations(sorted(expected), 'Darwin', older=not renamed).items():
        assert digest(target) == expected[name], f'home uninstaller changed {target}'
    # Check the normal uninstaller before the fixture cleanup runs.
    retained = {preset.parent, preset}
    if renamed:
        check_old_examples(support)
        example = preset.parent / 'echo-48000-stereo'
        retained.update([example, example / 'filter.cfg', example / 'filter.vstpreset', example / 'impulse.wav'])
    assert set(support.rglob('*')) == retained
    for folder, name in ((VST3, 'Convolver.vst3'), (COMPONENTS, 'Convolver.component')):
        assert not (home / folder.relative_to('/') / name).exists()
    print('Per-user mixed-version update and uninstall passed with the system installation in place')


def system_update(installer, expected, *, shared_examples):
    """REL-32: installing over an all-users installation, as root, removes an
    earlier version's examples from presets/ and keeps a file of the
    account's own there. A candidate built before REL-32 has no such step."""
    if 'examples/examples.json' not in expected:
        print('Candidate made before REL-32: no examples in presets/ to remove')
        return
    if shared_examples:
        # Leave the all-users receipt in place but take away the filters.
        run(['sudo', 'sh', SUPPORT / 'uninstall-examples.sh'])
        assert not (SUPPORT / 'examples/try').exists()
        install_choices(installer, ['vst3', 'au'], system=True)
        for path, sha in expected.items():
            if path.startswith('examples/try/'):
                assert digest(SUPPORT / path) == sha, f'failed to restore {path}'
        print('All-users plug-in upgrade restored missing shared examples')
    seed_old_examples(SUPPORT, system=True)
    run(['sudo', 'installer', '-pkg', installer, '-target', '/'])
    check_old_examples(SUPPORT)
    example = SUPPORT / 'presets/echo-48000-stereo'
    run(['sudo', 'rm', example / 'filter.cfg', example / 'filter.vstpreset', example / 'impulse.wav'])
    run(['sudo', 'rmdir', example, example.parent])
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


def install_log():
    return Path('/var/log/install.log').read_text(encoding='utf-8', errors='replace').splitlines()


def tidy_report(version):
    """What the tidy script wrote to the installation log, one step a line."""
    marker = f'Convolver {version}: '
    return [line.split(marker, 1)[1] for line in install_log() if marker in line]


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
        # The system's logger writes install.log a moment after the script, so
        # the last line can still be on its way when installer returns. A line
        # that never comes is lost: macOS does that now and then to a line
        # written just before a script ends, so the script stays for a second
        # after its last one (REL-69).
        report = tidy_report(version)
        waited = time.monotonic() + 10
        while not any(line.startswith('removed the tools') for line in report) and time.monotonic() < waited:
            time.sleep(0.5)
            report = tidy_report(version)
        for path in moved:
            assert any(line.startswith('moved ') and str(path) in line for line in report), report
        assert any(line.startswith('removed the tools') for line in report), report
    except AssertionError:
        print('\n'.join(tidy_report(version)[-30:]))
        print('The end of /var/log/install.log:')
        print('\n'.join(install_log()[-80:]))
        raise
    finally:
        for path in moved:
            if path.is_dir() and not path.is_symlink():
                shutil.rmtree(path)
    print('An installation for all users moved the per-user copies to the Trash and removed the per-user tools')


def check(installer, archive, version=None, also=None, *, payload_team_id=None, require_home=False, loader=None):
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
    # A publishing dry run can exercise a package with examples in each bundle.
    if not require_home and (
        'examples/try/examples.json' not in expected
        or 'VST3/Convolver.vst3/Contents/Resources/Examples/examples.json' in expected
    ):
        del identities['examples_package_id']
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
        # Only what the ZIP holds, plus the uninstallers, in Convolver's own folders.
        installed = {
            str(path)
            for folder in (COMPONENTS / 'Convolver.component', VST3 / 'Convolver.vst3', SUPPORT)
            for path in folder.rglob('*')
            if path.is_file()
        }
        extra = installed - set(owned.values()) - {str(SUPPORT / 'uninstall.sh')}
        if 'examples_package_id' in identities:
            extra.discard(str(SUPPORT / 'uninstall-examples.sh'))
        assert not extra, f'installed files that the ZIP does not hold: {sorted(extra)}'
        # REL-1: the installed licence materials (package_smoke.py says why an
        # older candidate is passed over).
        if 'licenses/Convolver-libsndfile.txt' in owned:
            problems = libsndfile_licence_problems(owned, macos=True)
            assert not problems, f'installed licence materials: {problems}'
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
        system_update(installer, expected, shared_examples='examples_package_id' in identities)
        if also:
            also()
        if has_home:
            if 'examples_package_id' in identities:
                for choice in ('au', 'vst3'):
                    for had_examples in (False, True):
                        with disposable_home(Path.home(), identities):
                            plugin_update(installer, expected, choice, had_examples, loader)
            with disposable_home(Path.home(), identities):
                home_update(installer, expected, identities, version)
            with disposable_home(Path.home(), identities):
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
    parser.add_argument('--try-examples', type=Path, help='load the filters after each plug-in-only upgrade')
    parser.add_argument('--team-id', help='verify Developer ID signatures and notarization for this publisher')
    args = parser.parse_args()
    if args.team_id:
        verify_signed_installer(args.installer.resolve(), args.team_id)
    check(
        args.installer.resolve(),
        args.archive.resolve(),
        payload_team_id=args.team_id,
        require_home=True,
        loader=args.try_examples,
    )
