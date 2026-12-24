# SPDX-License-Identifier: GPL-2.0-or-later
"""Both Windows packages on one computer (REL-56).

The x64 and 32-bit installers are built to live side by side: each has its
own folders, registry view, uninstall entry and Common Files bundle. Every
other installer check runs one package alone (windows_installer.py,
clean_machine.py), so this runs both, on a disposable Windows runner, as a
user who has both kinds of host would:

1. the previous published release of both, the first package then the
   second (--first chooses the order);
2. an upgrade of the first to the candidate, then of the second;
3. each installation's Convolver Doctor (DIAG-51), whose report must
   describe both installations and the seeded copy in the account's
   folder, and which must change nothing; then each installed plug-in
   opened in the VSTHost of its own architecture (tests/vst3/vsthost.ps1),
   when --vsthost-cache is given;
4. the first uninstalled, then installed again, now after the second, then
   the second uninstalled, and last the first. Open the surviving plug-in
   in a fresh host after the first uninstall, in both orders.

Between 1 and 2, the second package's previous release is also uninstalled
by its own, older uninstaller while the first is already the candidate,
and installed again.

After every step it checks that the package not acted on kept every file,
byte for byte, and its registry values, and that each bundle holds only its
own architecture's binary. The candidate's files must match its ZIP. What
the two share in the user's own folders must not change at any step: a
Convolver.vst3 in the account's VST3 folder holding both architectures'
binaries (which both installers leave in place), the Convolver log and the
folder of older copies, all seeded before the first step.
"""

import argparse
import hashlib
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import winreg
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
from candidate import extract_zip  # noqa: E402
from installers import destinations  # noqa: E402

PLATFORMS = {'x86': 'windows-x86', 'x86_64': 'windows-x86_64'}
PLUGIN_FOLDERS = {'x86': 'x86-win', 'x86_64': 'x86_64-win'}
VSTHOST = {'x86': 'x86', 'x86_64': 'x64'}
IDENTITIES = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))['windows_installer']
REGISTRY_KEY = IDENTITIES['registry_key']
UNINSTALL_KEY = 'Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\' + IDENTITIES['uninstall_key']
PROCESSOR_CID = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))['vst3']['processor_class_id']
# The folders both installations share, in the account that runs them: the
# installers name them $LOCALAPPDATA\Programs\Common\VST3 and
# $LOCALAPPDATA\Convolver (the log, and Older copies).
LOCAL = Path(os.environ.get('LOCALAPPDATA', ''))
USER_COPY = LOCAL / 'Programs/Common/VST3/Convolver.vst3'
USER_DATA = LOCAL / 'Convolver'
# windows_installer.py's bundle fixture, loaded by its path alone.
_spec = importlib.util.spec_from_file_location('windows_installer', ROOT / 'tests/release/windows_installer.py')
_installer_tests = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_installer_tests)


def seed_shared():
    """What a user of both packages may have in their own folders."""
    for path in (USER_COPY, USER_DATA):
        if path.exists():
            raise RuntimeError(f'refusing to run over an existing {path}')
    _installer_tests.seed_user_copy(USER_COPY, PLUGIN_FOLDERS['x86_64'], '0.0.1', PROCESSOR_CID, PLUGIN_FOLDERS['x86'])
    (USER_DATA / 'Older copies/Convolver 0.0.1.vst3').mkdir(parents=True)
    (USER_DATA / 'Older copies/Convolver 0.0.1.vst3/marker.txt').write_text('an older copy\n', encoding='utf-8')
    (USER_DATA / 'Convolver.log').write_text('a log line from an earlier session\n', encoding='utf-8')


def shared():
    """{path: SHA-256} of every file in the folders both installations share."""
    return {
        str(p): hashlib.sha256(p.read_bytes()).hexdigest()
        for folder in (USER_COPY, USER_DATA)
        if folder.exists()
        for p in sorted(folder.rglob('*'))
        if p.is_file()
    }


class Package:
    """One architecture's installation at the installer's default folders."""

    def __init__(self, architecture):
        self.architecture = architecture
        # Windows names these the same way in a 32-bit or 64-bit process.
        if architecture == 'x86':
            self.view = winreg.KEY_WOW64_32KEY
            programs = os.environ['PROGRAMFILES(X86)']
            common = os.environ['COMMONPROGRAMFILES(X86)']
        else:
            self.view = winreg.KEY_WOW64_64KEY
            programs, common = os.environ['PROGRAMW6432'], os.environ['COMMONPROGRAMW6432']
        self.folder = Path(programs) / 'Convolver'
        self.common = Path(common)
        self.bundle = self.common / 'VST3/Convolver.vst3'
        self.binary = self.bundle / 'Contents' / PLUGIN_FOLDERS[architecture] / 'Convolver.vst3'
        self.other_folder = self.bundle / 'Contents' / PLUGIN_FOLDERS['x86_64' if architecture == 'x86' else 'x86']

    def __str__(self):
        return 'x64' if self.architecture == 'x86_64' else '32-bit'

    def registry(self):
        """{key: {value name: data}} for both of its keys, empty when absent."""
        found = {}
        for key in (REGISTRY_KEY, UNINSTALL_KEY):
            try:
                with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key, 0, winreg.KEY_READ | self.view) as opened:
                    values, index = {}, 0
                    while True:
                        try:
                            name, data, _ = winreg.EnumValue(opened, index)
                        except OSError:
                            break
                        values[name] = data
                        index += 1
                    found[key] = values
            except FileNotFoundError:
                found[key] = {}
        return found

    def files(self):
        """{path: SHA-256} of everything in its folder and bundle."""
        return {
            str(p): hashlib.sha256(p.read_bytes()).hexdigest()
            for folder in (self.folder, self.bundle)
            if folder.exists()
            for p in sorted(folder.rglob('*'))
            if p.is_file()
        }

    def snapshot(self):
        return self.files(), self.registry()

    def run(self, setup):
        """The installer silently, to its default folder, as a user who keeps its choices."""
        result = subprocess.run([str(setup), '/S'], timeout=300, check=False)
        assert result.returncode == 0, f'{setup.name} exited with {result.returncode}'

    def uninstall(self):
        # _?= keeps the uninstaller in the foreground, so its status is the result.
        uninstaller = self.folder / 'Uninstall.exe'
        result = subprocess.run(
            subprocess.list2cmdline([str(uninstaller), '/S']) + f' _?={self.folder}', timeout=300, check=False
        )
        assert result.returncode == 0, f'the {self} uninstaller exited with {result.returncode}'
        # Run with _?=, the uninstaller cannot delete itself.
        uninstaller.unlink(missing_ok=True)
        if self.folder.exists():
            self.folder.rmdir()

    def check_installed(self, version, unpacked=None):
        registry = self.registry()
        assert Path(registry[REGISTRY_KEY].get('InstallDir', '')) == self.folder, (
            f'the {self} installation is not recorded at {self.folder}: {registry[REGISTRY_KEY]}'
        )
        assert registry[UNINSTALL_KEY].get('DisplayVersion') == version, (
            f'the {self} uninstall entry shows {registry[UNINSTALL_KEY].get("DisplayVersion")}, not {version}'
        )
        name = 'Convolver (32-bit)' if self.architecture == 'x86' else 'Convolver'
        assert registry[UNINSTALL_KEY].get('DisplayName') == name, (
            f'the {self} uninstall entry is named {registry[UNINSTALL_KEY].get("DisplayName")}, not {name}'
        )
        assert self.binary.is_file(), f'the {self} plug-in is missing: {self.binary}'
        assert not self.other_folder.exists(), f'the {self} bundle holds the other architecture: {self.other_folder}'
        uninstaller = self.folder / 'Uninstall.exe'
        assert registry[UNINSTALL_KEY].get('UninstallString') == f'"{uninstaller}"', (
            f'the {self} uninstall entry does not point to {uninstaller}: {registry[UNINSTALL_KEY]}'
        )
        assert uninstaller.is_file(), f'the {self} uninstaller is missing'
        if unpacked is not None:
            names = sorted(p.relative_to(unpacked).as_posix() for p in unpacked.rglob('*') if p.is_file())
            expected = {}
            for name, target in destinations(names, 'Windows', architecture=self.architecture).items():
                base, _, rest = target.partition('\\')
                expected[str((self.folder if base == '$INSTDIR' else self.common) / rest)] = name
            for path, name in expected.items():
                assert Path(path).read_bytes() == (unpacked / name).read_bytes(), f'{path} differs from the ZIP'
            uninstallers = {str(self.folder / 'Uninstall.exe'), str(self.folder / 'Uninstall-previous.exe')}
            extra = sorted(set(self.files()) - set(expected) - uninstallers)
            assert not extra, f'the {self} installation holds files its ZIP does not: {extra}'

    def check_removed(self):
        registry = self.registry()
        assert not any(registry.values()), f'the {self} uninstaller left registry values: {registry}'
        assert not self.bundle.exists(), f'the {self} uninstaller left {self.bundle}'
        left = sorted(self.files())
        assert not left, f'the {self} uninstaller left files: {left}'


def unchanged(package, before, step):
    after = package.snapshot()
    if after == before:
        print(f'  the {package} installation is unchanged', flush=True)
        return
    files_before, registry_before = before
    files_after, registry_after = after
    changed = sorted(set(files_before.items()) ^ set(files_after.items()))
    raise AssertionError(
        f'{step} changed the {package} installation: files {[path for path, _ in changed]}, '
        f'registry before {registry_before}, after {registry_after}'
    )


def find(folder, platform_id, suffix):
    found = sorted(folder.glob(f'Convolver-*-{platform_id}{suffix}'))
    assert len(found) == 1, f'expected one {platform_id}{suffix} in {folder}, found {[p.name for p in found]}'
    return found[0]


def version_of(path, platform_id):
    return path.name[len('Convolver-') : -len(f'-{platform_id}-unsigned-setup.exe')]


def doctor_report(package, versions, work):
    """DIAG-51: the installation's own Convolver Doctor, run as a user would
    with --save. Status 1, since the seeded copy in the account's folder
    holds no real binaries; its report names that copy, both entries and
    both installed binaries with the version inside each."""
    report = work / f'doctor {package.architecture}.txt'
    result = subprocess.run(
        [str(package.folder / 'bin/convolver-doctor.exe'), '--save', str(report)], timeout=120, check=False
    )
    assert result.returncode == 1, f'the {package} Convolver Doctor exited with {result.returncode}, not 1'
    assert report.is_file(), f'the {package} Convolver Doctor wrote no report'
    text = report.read_text(encoding='utf-8-sig')
    print(text, flush=True)
    made_by = '32-bit x86' if package.architecture == 'x86' else '64-bit x86 (x64)'
    x64, x86 = versions['x86_64'], versions['x86']
    for line in (
        f'This report: made by the {made_by} Convolver Doctor',
        f'64-bit entry: Convolver {x64}',
        f'32-bit entry: Convolver (32-bit) {x86}',
        f'Contents\\x86_64-win\\Convolver.vst3: 64-bit x86 (x64), Convolver {x64} inside',
        f'Contents\\x86-win\\Convolver.vst3: 32-bit x86, Convolver {x86} inside',
        '%LOCALAPPDATA%\\Programs\\Common\\VST3\\Convolver.vst3',
    ):
        assert line in text, f'the {package} Convolver Doctor report lacks {line!r}'


def open_in_vsthost(package, version, cache, work):
    """tests/vst3/vsthost.ps1 with the installed binary: the session and a
    stereo start in that VSTHost's Convolver log, or a warning and a skip
    when no verified VSTHost archive can be had."""
    subprocess.run(
        [
            'pwsh',
            '-NoProfile',
            '-File',
            str(ROOT / 'tests/vst3/vsthost.ps1'),
            '-Architecture',
            VSTHOST[package.architecture],
            '-ExpectedVersion',
            version,
            '-Module',
            str(package.binary),
            '-WorkDirectory',
            str(work),
            '-Cache',
            str(cache),
        ],
        check=True,
        timeout=300,
    )


def check(candidate, previous, first, work, vsthost_cache=None):
    packages = {architecture: Package(architecture) for architecture in PLATFORMS}
    for package in packages.values():
        if package.folder.exists() or package.bundle.exists() or any(package.registry().values()):
            raise RuntimeError(f'refusing to run over an existing {package} installation')
    order = [packages[first], packages['x86' if first == 'x86_64' else 'x86_64']]
    new_setup, old_setup, unpacked, new_version, old_version = {}, {}, {}, {}, {}
    for architecture, platform_id in PLATFORMS.items():
        new_setup[architecture] = find(candidate, platform_id, '-unsigned-setup.exe')
        old_setup[architecture] = find(previous, platform_id, '-unsigned-setup.exe')
        new_version[architecture] = version_of(new_setup[architecture], platform_id)
        old_version[architecture] = version_of(old_setup[architecture], platform_id)
        unpacked[architecture] = work / f'unpacked {platform_id}'
        extract_zip(find(candidate, platform_id, '.zip'), unpacked[architecture])
    a, b = order
    print(f'Previous release {old_version[a.architecture]}, then this candidate {new_version[a.architecture]}')

    seed_shared()
    seeded = shared()

    def step(name, package, action):
        other = b if package is a else a
        before = other.snapshot()
        print(f'{name}', flush=True)
        action()
        unchanged(other, before, name)
        assert shared() == seeded, f"{name} changed the user's own folders: {shared()} instead of {seeded}"

    for package in order:
        step(
            f'Installing the previous {package}',
            package,
            lambda p=package: p.run(old_setup[p.architecture]),
        )
        package.check_installed(old_version[package.architecture])
    step(f'Upgrading the {a}', a, lambda: a.run(new_setup[a.architecture]))
    a.check_installed(new_version[a.architecture], unpacked[a.architecture])
    step(f'Uninstalling the previous {b} with its own uninstaller', b, b.uninstall)
    b.check_removed()
    step(f'Installing the previous {b} again', b, lambda: b.run(old_setup[b.architecture]))
    b.check_installed(old_version[b.architecture])
    step(f'Upgrading the {b}', b, lambda: b.run(new_setup[b.architecture]))
    b.check_installed(new_version[b.architecture], unpacked[b.architecture])

    def open_installed(package, label):
        nonlocal seeded
        print(f'Opening the installed {package} plug-in in its VSTHost ({label})', flush=True)
        open_in_vsthost(
            package, new_version[package.architecture], vsthost_cache, work / f'vsthost {package.architecture} {label}'
        )
        # The plug-in itself may write preferences. The next installer
        # must preserve what the host left in the account's folders.
        seeded = shared()

    print("Running each installation's Convolver Doctor", flush=True)
    before = {package: package.snapshot() for package in order}
    for package in order:
        doctor_report(package, new_version, work)
    for package in order:
        unchanged(package, before[package], 'Convolver Doctor')
    assert shared() == seeded, f"Convolver Doctor changed the user's own folders: {shared()} instead of {seeded}"
    if vsthost_cache is not None:
        for package in order:
            open_installed(package, 'together')
    step(f'Uninstalling the {a}', a, a.uninstall)
    a.check_removed()
    if vsthost_cache is not None:
        open_installed(b, 'alone')
    step(f'Installing the {a} after the {b}', a, lambda: a.run(new_setup[a.architecture]))
    a.check_installed(new_version[a.architecture], unpacked[a.architecture])
    step(f'Uninstalling the {b}', b, b.uninstall)
    b.check_removed()
    a.check_installed(new_version[a.architecture], unpacked[a.architecture])
    step(f'Uninstalling the {a}', a, a.uninstall)
    a.check_removed()
    shutil.rmtree(USER_COPY)
    shutil.rmtree(USER_DATA)
    print(f'Both Windows packages lived side by side ({a} first)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--candidate', type=Path, required=True, help="the run's complete-preview-candidate files")
    parser.add_argument('--previous', type=Path, required=True, help="the previous release's two Windows installers")
    parser.add_argument('--first', choices=sorted(PLATFORMS), required=True, help='the package installed first')
    parser.add_argument('--work', type=Path, required=True, help='a new folder for unpacked files and VSTHost')
    parser.add_argument('--vsthost-cache', type=Path, help='also open each plug-in in its VSTHost (vsthost.ps1)')
    args = parser.parse_args()
    args.work.mkdir(parents=True)
    check(args.candidate.resolve(), args.previous.resolve(), args.first, args.work.resolve(), args.vsthost_cache)
