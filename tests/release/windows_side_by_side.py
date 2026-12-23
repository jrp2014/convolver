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
3. each installed plug-in opened in the VSTHost of its own architecture
   (tests/vst3/vsthost.ps1), when --vsthost-cache is given, and with
   --bridge-evidence the 32-bit plug-in in the 64-bit VSTHost, through its
   bridge: kept as evidence (tests/vst3/vsthost_bridge.ps1), not checked;
4. the first uninstalled, then installed again, now after the second, then
   the second uninstalled, and last the first.

After every step it checks that the package not acted on kept every file,
byte for byte, and its registry values, and that each bundle holds only its
own architecture's binary. The candidate's files must match its ZIP.
"""

import argparse
import hashlib
import json
import os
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

    def installed(self):
        return bool(self.registry()[REGISTRY_KEY])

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
        assert (self.folder / 'Uninstall.exe').is_file(), f'the {self} uninstaller is missing'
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


def open_in_vsthost(package, cache, work):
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


def bridge_evidence(package, cache, evidence):
    """What the 64-bit VSTHost shows for the installed 32-bit plug-in, with
    both packages installed as a user's were (tests/vst3/vsthost_bridge.ps1
    always succeeds; it keeps a screenshot, window text and the log)."""
    subprocess.run(
        [
            'pwsh',
            '-NoProfile',
            '-File',
            str(ROOT / 'tests/vst3/vsthost_bridge.ps1'),
            '-Module',
            str(package.binary),
            '-Cache',
            str(cache),
            '-Evidence',
            str(evidence),
        ],
        check=False,
        timeout=300,
    )


def check(candidate, previous, first, work, vsthost_cache=None, bridge=None):
    packages = {architecture: Package(architecture) for architecture in PLATFORMS}
    for package in packages.values():
        if package.installed():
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

    def step(name, package, action):
        other = b if package is a else a
        before = other.snapshot() if other.installed() else None
        print(f'{name}', flush=True)
        action()
        if before is not None:
            unchanged(other, before, name)

    for package in order:
        step(
            f'Installing the previous {package}',
            package,
            lambda p=package: p.run(old_setup[p.architecture]),
        )
        package.check_installed(old_version[package.architecture])
    for package in order:
        step(f'Upgrading the {package}', package, lambda p=package: p.run(new_setup[p.architecture]))
        package.check_installed(new_version[package.architecture], unpacked[package.architecture])
    if vsthost_cache is not None:
        for package in order:
            print(f'Opening the installed {package} plug-in in its VSTHost', flush=True)
            open_in_vsthost(package, vsthost_cache, work / f'vsthost {package.architecture}')
        if bridge is not None:
            print('Opening the installed 32-bit plug-in in the 64-bit VSTHost (evidence only)', flush=True)
            bridge_evidence(packages['x86'], vsthost_cache, bridge)
    step(f'Uninstalling the {a}', a, a.uninstall)
    a.check_removed()
    step(f'Installing the {a} after the {b}', a, lambda: a.run(new_setup[a.architecture]))
    a.check_installed(new_version[a.architecture], unpacked[a.architecture])
    step(f'Uninstalling the {b}', b, b.uninstall)
    b.check_removed()
    a.check_installed(new_version[a.architecture], unpacked[a.architecture])
    a.uninstall()
    a.check_removed()
    print(f'Both Windows packages lived side by side ({a} first)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--candidate', type=Path, required=True, help="the run's complete-preview-candidate files")
    parser.add_argument('--previous', type=Path, required=True, help="the previous release's two Windows installers")
    parser.add_argument('--first', choices=sorted(PLATFORMS), required=True, help='the package installed first')
    parser.add_argument('--work', type=Path, required=True, help='a new folder for unpacked files and VSTHost')
    parser.add_argument('--vsthost-cache', type=Path, help='also open each plug-in in its VSTHost (vsthost.ps1)')
    parser.add_argument(
        '--bridge-evidence',
        type=Path,
        help='with --vsthost-cache, keep what the 64-bit VSTHost shows for the x86 one',
    )
    args = parser.parse_args()
    args.work.mkdir(parents=True)
    check(
        args.candidate.resolve(),
        args.previous.resolve(),
        args.first,
        args.work.resolve(),
        args.vsthost_cache,
        args.bridge_evidence,
    )
