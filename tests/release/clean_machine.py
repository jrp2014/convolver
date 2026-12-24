# SPDX-License-Identifier: GPL-2.0-or-later
"""Run one platform's exact preview files on a machine that never built
Convolver (REL-9, REL-11).

The "Draft preview release" workflow runs this on fresh Linux containers and
fresh Windows and macOS runners, with only Python added, before it makes a
draft. It takes the candidate run's `complete-preview-candidate` files and,
for the platform named:

- checks the platform's ZIP (and installer) against SHA256SUMS;
- unpacks the ZIP into a folder whose name has spaces and a non-ASCII letter,
  then runs package_smoke.py there: the tools render the first-use examples
  to their expected output, remake every shipped preset and export to
  Equalizer APO, and the guides' examples run (on macOS it also checks the
  bundles' signatures and the Audio Unit's bundle);
- loads the VST3 plug-in's library as a host does and asks its factory for
  its classes, which must be the processor and controller with the class IDs
  in plugins/identities.json (no instance is created and no audio runs);
- on Windows, with --install, runs the installer silently, checks that it
  installs exactly the ZIP's files, with their bytes, where it owns them,
  plus its uninstaller; renders a first-use example with the installed CLI,
  loads the installed plug-in's library, and runs the uninstaller silently,
  which must remove every file it installed and its registry keys; before
  that it installs again over itself with the uninstaller or the plug-in
  held open, which must stop and change nothing (REL-55);
- on macOS, with --install, installs the .pkg and checks it as the candidate
  run does on its build machine (macos_installer.py: exactly the ZIP's files
  in place, signatures, the installed Audio Unit through `auval -strict`,
  the installed CLI), then loads the installed VST3 library, renders a
  first-use example with the installed CLI, and runs the shipped uninstall.sh.

The build runners already check the packages (release.yml); this shows the
same files run on an image other than the build's, without the libraries,
SDKs and build tree the build used. The Linux images are stock distribution
images. GitHub's Windows images do include Visual Studio and the Visual C++
runtime, so a computer without that runtime is not tried here (the installer
refuses to run without it); its macOS images include Xcode. GitHub has no
Windows 11 image for x86-64, so the workflow tests both Mac packages on
macOS 15, their minimum, and the Windows x86-64 package on the
Windows 11 on Arm image, where the x86-64 files run under Windows' own x64
emulation (docs/develop/releasing.md#publishing-an-unsigned-preview). The
32-bit Windows package (REL-28) runs on Windows Server 2025 with a 32-bit
Python, which loads its 32-bit plug-in as a 32-bit host would. It is not a
host test: nothing here plays audio through a DAW.

With --validator, the VST3 SDK's validator built for the package's
architecture (the candidate run keeps it) also loads the installed plug-in
and processes audio through it, as a host of that architecture does. The
"Plug-in distribution candidates" workflow runs that on the newest and an older Windows
image (CI-88), and --summary writes what each case ran on to the job
summary: the image, the Microsoft C++ runtime installed, the files' SHA-256
and the result.
"""

import argparse
import ctypes
import json
import os
import platform
import subprocess
import sys
import sysconfig
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
sys.path.insert(0, str(ROOT / 'tests/release'))
from candidate import extract_zip  # noqa: E402
from contract import libsndfile_licence_problems, load_policy, platform_policy, sha256  # noqa: E402

# The version the package was built as: a dry run's scripts come from a later
# commit than the files, so the checkout's VERSION may differ.
from lv2_bundle import as_numbers  # noqa: E402
from lv2_bundle import package_version_at as package_version  # noqa: E402
from macos_signatures import verify_signed_installer  # noqa: E402
from promotion_gate import macos_signing_team  # noqa: E402
from scratch import temporary_directory  # noqa: E402
from signed_artifact import check_unpacked  # noqa: E402

# The plug-in library this interpreter can load: on Windows a 32-bit Python
# loads the 32-bit package's (REL-28), a 64-bit one the x64 package's.
PYTHON_32_BIT = ctypes.sizeof(ctypes.c_void_p) == 4
PLUGIN_BINARIES = {
    'Darwin': 'Contents/MacOS/Convolver',
    'Linux': 'Contents/x86_64-linux/Convolver.so',
    'Windows': f'Contents/{"x86-win" if PYTHON_32_BIT else "x86_64-win"}/Convolver.vst3',
}
SYSTEMS = {'linux': 'Linux', 'macos': 'Darwin', 'windows': 'Windows'}
AUDIO_MODULE_CLASS = b'Audio Module Class'
CONTROLLER_CLASS = b'Component Controller Class'


def class_id_bytes(hex_id, system):
    """A VST3 class ID as the factory reports it. Windows builds use COM's
    layout (the SDK's COM_COMPATIBLE): the first three fields little-endian."""
    plain = bytes.fromhex(hex_id)
    if system == 'Windows':
        return plain[3::-1] + plain[5:3:-1] + plain[7:5:-1] + plain[8:]
    return plain


class ClassInfo(ctypes.Structure):
    # Steinberg::PClassInfo: TUID cid, int32 cardinality, char8 category[32], char8 name[64].
    _fields_ = [
        ('cid', ctypes.c_ubyte * 16),
        ('cardinality', ctypes.c_int32),
        ('category', ctypes.c_char * 32),
        ('name', ctypes.c_char * 64),
    ]


def mac_bundle_ref(bundle):
    """A CFBundleRef for the bundle, as a macOS host passes to bundleEntry.
    The caller releases it with CFRelease after bundleExit."""
    core = ctypes.CDLL('/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation')
    core.CFURLCreateFromFileSystemRepresentation.argtypes = [
        ctypes.c_void_p,
        ctypes.c_char_p,
        ctypes.c_long,
        ctypes.c_bool,
    ]
    core.CFURLCreateFromFileSystemRepresentation.restype = ctypes.c_void_p
    core.CFBundleCreate.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    core.CFBundleCreate.restype = ctypes.c_void_p
    core.CFRelease.argtypes = [ctypes.c_void_p]
    path = os.fsencode(bundle)
    is_directory = True
    url = core.CFURLCreateFromFileSystemRepresentation(None, path, len(path), is_directory)
    assert url, f'{bundle}: no CFURL'
    try:
        reference = core.CFBundleCreate(None, url)
    finally:
        core.CFRelease(url)
    assert reference, f'{bundle}: CFBundleCreate failed'
    return core, reference


def factory_classes(binary, system):
    """Loads a VST3 module as a host does (module entry, then GetPluginFactory)
    and returns its classes as (class ID bytes, category, name)."""
    library = ctypes.CDLL(str(binary))
    core = reference = None
    if system == 'Darwin':
        # Contents/MacOS/Convolver: the bundle is three levels up.
        core, reference = mac_bundle_ref(binary.parents[2])
        entry, leave = library.bundleEntry, library.bundleExit
        entry.argtypes, entry.restype = [ctypes.c_void_p], ctypes.c_bool
        assert entry(reference), f'{binary.name}: bundleEntry failed'
    elif system == 'Linux':
        entry, leave = library.ModuleEntry, library.ModuleExit
        entry.argtypes, entry.restype = [ctypes.c_void_p], ctypes.c_bool
        # The module's own handle, as a host passes the one dlopen gave it.
        handle = ctypes.c_void_p(library._handle)  # noqa: SLF001 (ctypes has no public name for it)
        assert entry(handle), f'{binary.name}: ModuleEntry failed'
    else:
        entry, leave = library.InitDll, library.ExitDll
        entry.restype = ctypes.c_bool
        assert entry(), f'{binary.name}: InitDll failed'
    leave.restype = ctypes.c_bool
    try:
        get_factory = library.GetPluginFactory
        get_factory.restype = ctypes.c_void_p
        factory = get_factory()
        assert factory, f'{binary.name}: GetPluginFactory returned no factory'
        # IPluginFactory's table: FUnknown (queryInterface, addRef, release),
        # then getFactoryInfo, countClasses, getClassInfo, createInstance.
        # Its methods are PLUGIN_API: __stdcall on Windows, which matters on
        # 32-bit x86 only (REL-28); x64 has one calling convention.
        method = ctypes.WINFUNCTYPE if system == 'Windows' else ctypes.CFUNCTYPE
        table = ctypes.cast(factory, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p)))[0]
        release = method(ctypes.c_uint32, ctypes.c_void_p)(table[2])
        count_classes = method(ctypes.c_int32, ctypes.c_void_p)(table[4])
        get_class_info = method(ctypes.c_int32, ctypes.c_void_p, ctypes.c_int32, ctypes.POINTER(ClassInfo))(table[5])
        classes = []
        for index in range(count_classes(factory)):
            info = ClassInfo()
            result = get_class_info(factory, index, ctypes.byref(info))
            assert result == 0, f'{binary.name}: getClassInfo({index}) returned {result}'
            classes.append((bytes(info.cid), info.category, info.name))
        release(factory)
        return classes
    finally:
        assert leave(), f'{binary.name}: module exit failed'
        if reference:
            core.CFRelease(reference)


def check_plugin(bundle, system):
    """Loads the plug-in in a separate process, so that nothing here keeps its
    file open (Windows would refuse to uninstall it) or loaded (a later load
    of the installed copy must be the installed file)."""
    subprocess.run([sys.executable, str(Path(__file__).resolve()), '--plugin', str(bundle)], check=True)


def load_plugin(bundle, system):
    binary = bundle / PLUGIN_BINARIES[system]
    assert binary.is_file(), f'missing plug-in binary: {binary}'
    identities = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))['vst3']
    expected = {
        (class_id_bytes(identities['processor_class_id'], system), AUDIO_MODULE_CLASS, b'Convolver'),
        (class_id_bytes(identities['controller_class_id'], system), CONTROLLER_CLASS, b'Convolver Controller'),
    }
    classes = factory_classes(binary, system)
    assert set(classes) == expected and len(classes) == 2, f'{binary}: unexpected classes {classes}'
    print(f'Loaded {binary}: processor and controller classes as in plugins/identities.json', flush=True)


def check_sums(candidate_dir, names):
    sums = {}
    for line in (candidate_dir / 'SHA256SUMS').read_text(encoding='utf-8').splitlines():
        digest, _, name = line.partition('  ')
        sums[name] = digest
    for name in names:
        assert name in sums, f'SHA256SUMS does not list {name}'
        assert sha256(candidate_dir / name) == sums[name], f'{name} does not match its SHA256SUMS line'
        print(f'{name}: SHA-256 matches', flush=True)


def render_first_use(cli, examples):
    """The installed CLI renders the stereo first-use example to its expected output."""
    folder = examples / 'stereo'
    with temporary_directory(prefix='convolver-clean-') as temporary:
        render = Path(temporary) / 'render ü.wav'
        subprocess.run(
            [
                str(cli),
                '--filter',
                str(folder / 'filter.cfg'),
                '--input',
                str(folder / 'input.wav'),
                '--output',
                str(render),
            ],
            check=True,
            capture_output=True,
        )
        compared = subprocess.run(
            [str(cli), '--compare', str(render), str(folder / 'expected.wav')],
            capture_output=True,
            text=True,
            check=False,
        )
        assert compared.returncode == 0 and 'Match' in compared.stdout, compared.stdout + compared.stderr


def registry_key_exists(winreg, key, view):
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key, 0, winreg.KEY_READ | view):
            return True
    except FileNotFoundError:
        return False


class HeldAsImage:
    """REL-54: holds a program file as Windows does while it runs, or as x64
    emulation and virus scanners can for a moment after it has exited: the
    file is mapped as an image, which refuses a delete or an overwrite but
    allows a rename. (A running NSIS program also keeps its own file open
    without sharing delete, which refuses the rename too.)"""

    def __init__(self, path):
        from ctypes import wintypes

        kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
        kernel32.CreateFileW.restype = wintypes.HANDLE
        kernel32.CreateFileW.argtypes = [
            wintypes.LPCWSTR,
            wintypes.DWORD,
            wintypes.DWORD,
            ctypes.c_void_p,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.HANDLE,
        ]
        kernel32.CreateFileMappingW.restype = wintypes.HANDLE
        kernel32.CreateFileMappingW.argtypes = [
            wintypes.HANDLE,
            ctypes.c_void_p,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.LPCWSTR,
        ]
        kernel32.MapViewOfFile.restype = ctypes.c_void_p
        kernel32.MapViewOfFile.argtypes = [
            wintypes.HANDLE,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.DWORD,
            ctypes.c_size_t,
        ]
        kernel32.UnmapViewOfFile.argtypes = [ctypes.c_void_p]
        kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
        self.kernel32 = kernel32
        generic_read, generic_execute = 0x80000000, 0x20000000
        share_read, share_delete = 0x1, 0x4
        open_existing, page_readonly, sec_image, file_map_read = 3, 0x02, 0x1000000, 0x4
        handle = kernel32.CreateFileW(
            str(path), generic_read | generic_execute, share_read | share_delete, None, open_existing, 0, None
        )
        if handle in (None, wintypes.HANDLE(-1).value):
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            self.mapping = kernel32.CreateFileMappingW(handle, None, page_readonly | sec_image, 0, 0, None)
            if not self.mapping:
                raise ctypes.WinError(ctypes.get_last_error())
        finally:
            kernel32.CloseHandle(handle)
        self.view = kernel32.MapViewOfFile(self.mapping, file_map_read, 0, 0, 0)
        if not self.view:
            error = ctypes.get_last_error()
            kernel32.CloseHandle(self.mapping)
            raise ctypes.WinError(error)

    def close(self):
        self.kernel32.UnmapViewOfFile(self.view)
        self.kernel32.CloseHandle(self.mapping)


class HeldOpen:
    """REL-55: holds a file open as another program can, sharing only
    reading, so Windows refuses to delete or rename it."""

    def __init__(self, path):
        from ctypes import wintypes

        self.kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
        self.kernel32.CreateFileW.restype = wintypes.HANDLE
        self.kernel32.CreateFileW.argtypes = [
            wintypes.LPCWSTR,
            wintypes.DWORD,
            wintypes.DWORD,
            ctypes.c_void_p,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.HANDLE,
        ]
        self.kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
        self.path = path
        self.invalid = wintypes.HANDLE(-1).value

    def __enter__(self):
        generic_read, share_read, open_existing = 0x80000000, 0x1, 3
        self.handle = self.kernel32.CreateFileW(str(self.path), generic_read, share_read, None, open_existing, 0, None)
        if self.handle in (None, self.invalid):
            raise ctypes.WinError(ctypes.get_last_error())
        return self

    def __exit__(self, *exc):
        self.kernel32.CloseHandle(self.handle)


def check_windows_installer(setup, unpacked, architecture, validator=None, *, older_candidate=False):
    import winreg

    from installers import destinations, windows_folders

    # REL-28: the 32-bit installer uses the 32-bit folders and registry view.
    # Windows environment names ignore case; a 32-bit Python's ProgramFiles is
    # the 32-bit folder, and ProgramW6432 the 64-bit one in both.
    if windows_folders(architecture)['registry'] == 32:
        view = winreg.KEY_WOW64_32KEY
        programs, common_files = os.environ['PROGRAMFILES'], os.environ['COMMONPROGRAMFILES']
    else:
        view = winreg.KEY_WOW64_64KEY
        programs, common_files = os.environ['PROGRAMW6432'], os.environ['COMMONPROGRAMW6432']

    identities = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))['windows_installer']
    key = identities['registry_key']
    uninstall_key = 'Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\' + identities['uninstall_key']
    if registry_key_exists(winreg, key, view):
        raise RuntimeError('refusing to install over an existing Convolver installation')
    files = sorted(p.relative_to(unpacked).as_posix() for p in unpacked.rglob('*') if p.is_file())
    install_dir = Path(programs) / 'Convolver'
    common = Path(common_files)
    installed = {}
    # REL-32: a publishing dry run's older candidate holds presets/.
    older = 'examples/examples.json' not in files
    for name, target in destinations(files, 'Windows', architecture=architecture, older=older).items():
        base, _, rest = target.partition('\\')
        installed[name] = (install_dir if base == '$INSTDIR' else common) / rest
    # The installer's default folder, as a user who accepts it gets.
    result = subprocess.run([str(setup), '/S'], timeout=300, check=False)
    assert result.returncode == 0, f'installer exited with {result.returncode}'
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key, 0, winreg.KEY_READ | view) as opened:
        assert Path(winreg.QueryValueEx(opened, 'InstallDir')[0]) == install_dir
    for name, path in installed.items():
        assert path.is_file(), f'installer did not install {name} at {path}'
        assert path.read_bytes() == (unpacked / name).read_bytes(), f'{path} differs from the ZIP'
    uninstaller = install_dir / 'Uninstall.exe'
    bundle = common / 'VST3/Convolver.vst3'
    present = {p for folder in (install_dir, bundle) for p in folder.rglob('*') if p.is_file()}
    extra = sorted(str(p) for p in present - set(installed.values()) - {uninstaller})
    assert uninstaller.is_file() and not extra, f'installer added files the ZIP does not hold: {extra}'
    print(f'Installer put {len(installed)} files in place with the ZIP bytes', flush=True)
    # REL-55: installing again over this one while its uninstaller or its
    # plug-in is open in another program, sharing only reading, must stop
    # before it changes anything. An earlier tag's candidate in a pull
    # request's publishing dry run (--older-candidate) may predate the check,
    # so it is passed over there; a release run's own candidates always run it.
    if older_candidate:
        print(
            f'Installing again over files in use passed over: {package_version(unpacked)} may predate REL-55',
            flush=True,
        )
    else:
        before = {p: p.read_bytes() for p in present}
        for what, path in (('uninstaller', uninstaller), ('plug-in', bundle / PLUGIN_BINARIES['Windows'])):
            with HeldOpen(path):
                result = subprocess.run([str(setup), '/S'], timeout=300, check=False)
            assert result.returncode != 0, f'installing again over the {what} in use did not stop'
            after = {p for folder in (install_dir, bundle) for p in folder.rglob('*') if p.is_file()}
            assert after == set(before) and all(p.read_bytes() == before[p] for p in after), (
                f'installing again over the {what} in use changed the installation'
            )
            print(f'Installing again over the {what} in use stopped before changing anything', flush=True)
    # REL-54: an upgrade runs the installed uninstaller, then deletes it and
    # installs; in 1.4.68's walkthrough on Windows 11 on Arm Windows still
    # held that file after it exited, and the upgrade stopped with no
    # Convolver left. Installing again over this one takes the same path,
    # with the uninstaller held for certain (HeldAsImage). A pull request's publishing dry run runs
    # newer scripts on the last tag's candidate (--older-candidate); one from
    # before the fix (1.4.68 or older) is passed over, as on Arm it fails
    # even without the hold. A release run's own candidates always run it,
    # whatever VERSION says.
    version = package_version(unpacked)
    if older_candidate and as_numbers(version) <= (1, 4, 68):
        print(f'Installing again over a held uninstaller passed over: {version} predates REL-54', flush=True)
    else:
        held = HeldAsImage(uninstaller)
        try:
            result = subprocess.run([str(setup), '/S'], timeout=300, check=False)
        finally:
            held.close()
        assert result.returncode == 0, f'installing over the installed version exited with {result.returncode}'
        moved = install_dir / 'Uninstall-previous.exe'
        assert moved.is_file(), (
            'the held uninstaller was not moved aside to Uninstall-previous.exe (or holding it did not stop a delete)'
        )
        for name, path in installed.items():
            assert path.is_file(), f'installing again did not leave {name} at {path}'
            assert path.read_bytes() == (unpacked / name).read_bytes(), (
                f'{path} differs from the ZIP after installing again'
            )
        present = {p for folder in (install_dir, bundle) for p in folder.rglob('*') if p.is_file()}
        extra = sorted(str(p) for p in present - set(installed.values()) - {uninstaller, moved})
        assert uninstaller.is_file() and not extra, f'installing again left files the ZIP does not hold: {extra}'
        print('Installing again over a held uninstaller moved it aside and put the same files in place', flush=True)
    # REL-1: the installed licence materials (package_smoke.py says why an
    # older candidate is passed over).
    if 'licenses/Convolver-libsndfile.txt' in installed:
        problems = libsndfile_licence_problems(installed, macos=False)
        assert not problems, f'installed licence materials: {problems}'
    render_first_use(install_dir / 'bin/convolver.exe', install_dir / 'examples/first-use')
    check_plugin(common / 'VST3/Convolver.vst3', 'Windows')
    if validator:
        # CI-88: a host of the package's architecture processes audio
        # through the installed plug-in.
        subprocess.run(
            [sys.executable, str(ROOT / 'tests/vst3/validate_bundle.py'), str(validator), str(bundle)], check=True
        )
        print(f'The SDK validator processed audio through {bundle}', flush=True)
    # _?= keeps the uninstaller in the foreground, so its status is the result;
    # it then leaves only itself, which a user's uninstall removes too.
    result = subprocess.run(
        subprocess.list2cmdline([str(install_dir / 'Uninstall.exe'), '/S']) + f' _?={install_dir}',
        timeout=300,
        check=False,
    )
    assert result.returncode == 0, f'uninstaller exited with {result.returncode}'
    left = [str(path) for path in installed.values() if path.exists()]
    assert not left, f'uninstaller left installed files: {left}'
    # Run with _?=, the uninstaller cannot delete itself; nothing else may stay.
    remaining = sorted(str(p) for p in install_dir.rglob('*') if p != uninstaller) if install_dir.exists() else []
    assert not remaining, f'uninstaller left files or folders: {remaining}'
    for registered in (key, uninstall_key):
        assert not registry_key_exists(winreg, registered, view), f'uninstaller left HKLM\\{registered}'
    assert not bundle.exists(), 'uninstaller left the plug-in bundle'
    print('Uninstaller removed every installed file and registry key')


def check_macos_installer(installer, archive, unpacked, payload_team_id):
    """Installs the .pkg, checks it as the candidate run does on its build
    machine, and uses the installed files before the uninstaller runs."""
    from macos_installer import SUPPORT, VST3
    from macos_installer import check as check_installed

    def use_installed():
        check_plugin(VST3 / 'Convolver.vst3', 'Darwin')
        render_first_use(SUPPORT / 'bin/convolver', SUPPORT / 'examples/first-use')
        print('The installed plug-in loaded and the installed CLI rendered a first-use example', flush=True)

    check_installed(
        installer, archive, version=package_version(unpacked), also=use_installed, payload_team_id=payload_team_id
    )


def verified_macos_downloads(record, candidate_dir, unpacked):
    """Check each file against the publisher in this checkout before running any payload."""
    policy = load_policy(ROOT / 'packaging/release-policy.json')
    expected_team = policy.get('macos_signing_team_id')
    team = macos_signing_team(record['artifact'], record, expected_team=expected_team)
    if team:
        check_unpacked(unpacked, team)
    for name in record.get('installers', []):
        evidence = record.get('installer_evidence', {}).get(name, {})
        installer_team = macos_signing_team(name, evidence, expected_team=expected_team)
        if installer_team:
            verify_signed_installer(candidate_dir / name, installer_team)
            team = installer_team
    return team


def windows_runtime(architecture):
    """The Microsoft C++ runtime installed for `architecture` (x86 or
    x86_64), as its installer records it, or None."""
    import winreg

    name, view = ('x86', winreg.KEY_WOW64_32KEY) if architecture == 'x86' else ('x64', winreg.KEY_WOW64_64KEY)
    key = 'SOFTWARE\\Microsoft\\VisualStudio\\14.0\\VC\\Runtimes\\' + name
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key, 0, winreg.KEY_READ | view) as opened:
            return winreg.QueryValueEx(opened, 'Version')[0]
    except OSError:
        return None


def write_summary(platform_id, architecture, files, result):
    """CI-88: one line of the job summary for this case."""
    # GitHub's runner images name themselves in ImageOS and ImageVersion.
    names = (os.environ.get('ImageOS'), os.environ.get('ImageVersion'))  # noqa: SIM112
    image = ' '.join(filter(None, names)) or 'unknown image'
    release, build = platform.win32_ver()[:2]
    runtime = windows_runtime(architecture) or 'none recorded'
    digests = '; '.join(f'`{name}` {digest}' for name, digest in files.items()) or 'not read'
    line = f'| {platform_id} | {image} (Windows {release} build {build}) | {runtime} | {digests} | {result} |'
    summary = os.environ.get('GITHUB_STEP_SUMMARY')
    if summary:
        with Path(summary).open('a', encoding='utf-8') as output:
            output.write('| Package | Image | C++ runtime | SHA-256 | Result |\n| --- | --- | --- | --- | --- |\n')
            output.write(line + '\n')
    print(line, flush=True)


def describe_machine(system):
    """The system the files ran on, for the run's log."""
    if system == 'Darwin':
        detail = f'macOS {platform.mac_ver()[0]}'
    elif system == 'Windows':
        release, build = platform.win32_ver()[:2]
        detail = (
            f'Windows {release} {platform.win32_edition()} build {build}, {os.environ.get("PROCESSOR_IDENTIFIER", "")}'
        )
    else:
        detail = platform.platform()
    # sysconfig names the interpreter's own build (win-amd64 under x64
    # emulation), where platform.machine() names the native processor.
    print(f'Machine: {detail}; Python {platform.python_version()} built for {sysconfig.get_platform()}', flush=True)


def summarised_check(candidate_dir, platform_id, *, install=False, validator=None, older_candidate=False):
    """CI-88: check(), and a job-summary row for the case whether it passes
    or fails, even before the files' checksums are checked."""
    architecture = platform_policy(load_policy(ROOT / 'packaging/release-policy.json'), platform_id)['architecture']
    files = {}
    try:
        candidate = json.loads((candidate_dir / 'candidate.json').read_text(encoding='utf-8'))
        record = {record['id']: record for record in candidate['platforms']}[platform_id]
        for name in (record['artifact'], *record.get('installers', [])):
            files[name] = sha256(candidate_dir / name)
        check(candidate_dir, platform_id, install=install, validator=validator, older_candidate=older_candidate)
    except BaseException:
        write_summary(platform_id, architecture, files, 'failed')
        raise
    write_summary(platform_id, architecture, files, 'passed')


def check(candidate_dir, platform_id, *, install=False, validator=None, summary=False, older_candidate=False):
    if summary:
        assert platform.system() == 'Windows', '--summary records Windows cases (CI-88)'
        summarised_check(
            candidate_dir, platform_id, install=install, validator=validator, older_candidate=older_candidate
        )
        return
    system = platform.system()
    describe_machine(system)
    candidate = json.loads((candidate_dir / 'candidate.json').read_text(encoding='utf-8'))
    records = {record['id']: record for record in candidate['platforms']}
    assert platform_id in records, f'the candidate has no {platform_id} package'
    record = records[platform_id]
    expected_system = SYSTEMS.get(platform_id.split('-')[0])
    assert expected_system == system, f'{platform_id} needs a {expected_system} machine, not {system}'
    architecture = platform_policy(load_policy(ROOT / 'packaging/release-policy.json'), platform_id)['architecture']
    # A host loads a plug-in of its own architecture, and so must this check.
    assert (architecture == 'x86') == PYTHON_32_BIT, (
        f'{platform_id} needs a {"32" if architecture == "x86" else "64"}-bit Python, not {sysconfig.get_platform()}'
    )
    installers = record.get('installers', [])
    check_sums(candidate_dir, [record['artifact'], *installers])
    from package_smoke import check as smoke

    with temporary_directory(prefix='convolver-clean-') as temporary:
        unpacked = Path(temporary) / 'Convolver ü download'
        extract_zip(candidate_dir / record['artifact'], unpacked)
        payload_team = verified_macos_downloads(record, candidate_dir, unpacked) if system == 'Darwin' else None
        # The version the package was built as: a dry run's scripts come from
        # a later commit than the files, so the checkout's VERSION may differ.
        smoke(unpacked, version=package_version(unpacked))
        check_plugin(unpacked / 'VST3/Convolver.vst3', system)
        if install:
            assert system in ('Windows', 'Darwin') and len(installers) == 1, '--install needs the package installer'
            if system == 'Windows':
                check_windows_installer(
                    candidate_dir / installers[0], unpacked, architecture, validator, older_candidate=older_candidate
                )
            else:
                check_macos_installer(
                    candidate_dir / installers[0], candidate_dir / record['artifact'], unpacked, payload_team
                )
    print(f'{platform_id}: the published files ran on this clean machine')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--candidate', type=Path, help="the run's complete-preview-candidate files")
    parser.add_argument('--platform', help='linux-x86_64, windows-x86_64, windows-x86, macos-arm64 or macos-x86_64')
    parser.add_argument('--install', action='store_true', help='also install and uninstall (Windows and macOS)')
    parser.add_argument('--plugin', type=Path, help='only load this VST3 bundle and check its classes')
    parser.add_argument(
        '--validator', type=Path, help='with --install on Windows, the SDK validator to run on the installed plug-in'
    )
    parser.add_argument('--summary', action='store_true', help='write the case to the job summary (Windows, CI-88)')
    parser.add_argument(
        '--older-candidate',
        action='store_true',
        help="the candidate is an earlier tag's, run with this checkout's scripts (a pull request's dry run)",
    )
    args = parser.parse_args()
    if args.validator and not (args.install and platform.system() == 'Windows'):
        parser.error('--validator needs --install on Windows')
    if args.plugin:
        load_plugin(args.plugin.resolve(), platform.system())
    elif args.candidate and args.platform:
        check(
            args.candidate.resolve(),
            args.platform,
            install=args.install,
            validator=args.validator.resolve() if args.validator else None,
            summary=args.summary,
            older_candidate=args.older_candidate,
        )
    else:
        parser.error('give --candidate and --platform, or --plugin')
