# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise actual NSIS upgrade and locked-file recovery on a disposable CI runner
(REL-55: an upgrade that a file in use stops leaves the previous version
whole, and one that was interrupted is put back by the next run), and
(REL-30) the replacement of a copied bundle and the per-user copy's move,
whole, out of the hosts' way, deciding with the moduleinfo.json reader built
for this architecture (REL-31), which also keeps a bundle in Common Files that
is not Convolver's alone (REL-34)."""

import argparse
import ctypes
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import winreg
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/release'))
from contract import load_policy, platform_policy  # noqa: E402
from installers import moduleinfo_reader, prepare, windows_folders  # noqa: E402

# REL-31: the VST3 tests' moduleinfo.json files in the SDK's layout, by its
# path alone, so that nothing else in that folder is importable here.
_spec = importlib.util.spec_from_file_location('moduleinfo_fixture', ROOT / 'tests/vst3/moduleinfo_fixture.py')
_fixture = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_fixture)
commented_text, module_info, sdk_text = _fixture.commented_text, _fixture.module_info, _fixture.sdk_text


def run(command, *, success=True):
    arguments = [str(arg) for arg in command]
    # NSIS parses these final tail arguments itself, including unquoted spaces.
    invocation = (
        subprocess.list2cmdline(arguments[:-1]) + ' ' + arguments[-1]
        if arguments[-1].startswith(('/D=', '_?='))
        else arguments
    )
    result = subprocess.run(invocation, timeout=90, check=False)
    if (result.returncode == 0) != success:
        raise AssertionError(f'unexpected installer status {result.returncode}: {command}')


def seed_user_copy(
    bundle,
    plugin_folder,
    version,
    cid,
    other_folder=None,
    *,
    class_version='0.0.1',
    classes_first=False,
    compact=False,
    text=None,
):
    """A copied bundle as the SDK lays it out: this architecture's binary (and
    the other's, for other_folder), and moduleinfo.json as moduleinfotool
    writes it (moduleinfo_fixture.py), with the module's version (none for
    version None) and the class, with its own version, after it, or before it
    for classes_first; compact puts the JSON on one line without spaces; text
    replaces the JSON. The class version is chosen so that reading it as the
    module's would change the installer's decision."""
    for folder in filter(None, (plugin_folder, other_folder)):
        binary = bundle / 'Contents' / folder / 'Convolver.vst3'
        binary.parent.mkdir(parents=True)
        binary.write_bytes(f'copied plugin fixture {version}'.encode())
    module = module_info(version, cid, class_version=class_version, classes_first=classes_first)
    info = bundle / 'Contents/Resources/moduleinfo.json'
    info.parent.mkdir(parents=True)
    if text is None:
        text = json.dumps(module, separators=(',', ':')) if compact else sdk_text(module)
    info.write_text(text + '\n', encoding='utf-8')


def contents(folder):
    """{relative path: bytes} of every file below folder."""
    return {p.relative_to(folder).as_posix(): p.read_bytes() for p in folder.rglob('*') if p.is_file()}


def seal(stage):
    """REL-55: the stage's artifact-manifest.json, as a package holds it
    (scripts/release/verify_artifact.py), whose list of files the next
    upgrade reads to move them aside."""
    manifest = stage / 'artifact-manifest.json'
    files = {
        p.relative_to(stage).as_posix(): '0' * 64 for p in sorted(stage.rglob('*')) if p.is_file() and p != manifest
    }
    manifest.write_text(json.dumps({'files': files}, indent=2) + '\n', encoding='utf-8')


class Held:
    """Holds a file open as another program can, sharing only reading (or
    nothing), so Windows refuses to move or delete it or the folders above it."""

    def __init__(self, path, *, share_read=True):
        self.kernel = ctypes.WinDLL('kernel32', use_last_error=True)
        self.kernel.CreateFileW.argtypes = [
            wintypes.LPCWSTR,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.LPVOID,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.HANDLE,
        ]
        self.kernel.CreateFileW.restype = wintypes.HANDLE
        self.kernel.CloseHandle.argtypes = [wintypes.HANDLE]
        self.path = path
        self.share = 0x1 if share_read else 0

    def __enter__(self):
        generic_read, open_existing = 0x80000000, 3
        self.handle = self.kernel.CreateFileW(str(self.path), generic_read, self.share, None, open_existing, 0, None)
        if self.handle == wintypes.HANDLE(-1).value:
            raise ctypes.WinError(ctypes.get_last_error())
        return self

    def __exit__(self, *exc):
        self.kernel.CloseHandle(self.handle)


def check(nsis, platform, build):
    policy = load_policy(ROOT / 'packaging/release-policy.json')
    # REL-28: the 32-bit installer uses the 32-bit folders and registry view.
    architecture = platform_policy(policy, platform)['architecture']
    folders = windows_folders(architecture)
    view = winreg.KEY_WOW64_32KEY if folders['registry'] == 32 else winreg.KEY_WOW64_64KEY
    plugin_folder = 'x86-win' if architecture == 'x86' else 'x86_64-win'
    # Never target a user's existing installation. CI runners are disposable.
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'Software\Convolver', 0, winreg.KEY_READ | view):
            raise RuntimeError('refusing installer tests over an existing installation')
    except FileNotFoundError:
        pass
    with tempfile.TemporaryDirectory(prefix='convolver-installer-') as temporary:
        root = Path(temporary)
        stage = root / 'stage'
        (stage / 'bin').mkdir(parents=True)
        (stage / 'bin/tool.exe').write_bytes(b'owned fixture')
        shared = root / 'Common Files'
        plugin = shared / f'VST3/Convolver.vst3/Contents/{plugin_folder}/Convolver.vst3'
        source = stage / f'VST3/Convolver.vst3/Contents/{plugin_folder}/Convolver.vst3'
        source.parent.mkdir(parents=True)
        source.write_bytes(b'owned plugin fixture')
        cid = json.loads((ROOT / 'plugins/identities.json').read_text(encoding='utf-8'))['vst3']['processor_class_id']
        # REL-34: as every published package's bundle, it names its class.
        info = stage / 'VST3/Convolver.vst3/Contents/Resources/moduleinfo.json'
        info.parent.mkdir(parents=True)
        info.write_text(sdk_text(module_info(policy['version'], cid)) + '\n', encoding='utf-8')
        user = root / 'User VST3'
        kept = root / 'Older copies'

        def compile_setup(name, payload, version):
            generated = root / name
            prepare(payload, generated, 'Windows', {'version': version}, architecture, moduleinfo_reader(build))
            # Keep the fixed shared plug-in location inside this test's private tree.
            for file in ('uninstall-files.nsh', 'architecture.nsh'):
                path = generated / file
                path.write_text(
                    path.read_text(encoding='utf-8').replace(folders['common'], str(shared)), encoding='utf-8'
                )
            # REL-30: and the account's own VST3 folder, which hosts scan first.
            path = generated / 'architecture.nsh'
            path.write_text(
                path.read_text(encoding='utf-8')
                .replace('$LOCALAPPDATA\\Programs\\Common\\VST3', str(user))
                .replace('$LOCALAPPDATA\\Convolver\\Older copies', str(kept)),
                encoding='utf-8',
            )
            assert str(user) in path.read_text(encoding='utf-8') and str(kept) in path.read_text(encoding='utf-8'), (
                'per-user folders not redirected'
            )
            setup = root / (name + '.exe')
            run(
                [
                    nsis,
                    '/DGENERATED=' + str(generated),
                    '/DOUTPUT=' + str(setup),
                    ROOT / 'packaging/windows/installer.nsi',
                ]
            )
            return setup

        seal(stage)
        setup = compile_setup('setup', stage, policy['version'])
        old, new = root / 'Install A', root / 'Install B'
        # REL-30: a file left in a bundle copied to Common Files, which goes
        # because the bundle is Convolver's for this architecture alone
        # (REL-34), and an older copied bundle for this architecture in the
        # account's own folder.
        common_copy = shared / 'VST3/Convolver.vst3'
        seed_user_copy(common_copy, plugin_folder, '0.0.1', cid)
        residue = common_copy / 'Contents/Resources/old-only.txt'
        residue.write_bytes(b'old')
        copy = user / 'Convolver.vst3'
        # Valid JSON in another layout than the SDK's: one line, no spaces,
        # the classes first, with a version that would keep the copy if it
        # were read as the module's.
        seed_user_copy(copy, plugin_folder, '0.0.1', cid, class_version='999.0.0', classes_first=True, compact=True)
        original = contents(copy)
        run([setup, '/S', '/D=' + str(old)])
        assert (old / 'bin/tool.exe').is_file(), 'installer did not create the requested destination'
        assert not residue.exists(), 'a copied bundle left a file inside the installed one'
        assert not copy.exists(), 'the older per-user copy was not moved'
        assert contents(kept / 'Convolver 0.0.1.vst3') == original, 'the moved copy is not whole'
        assert user.is_dir(), 'the per-user VST3 folder itself was removed'
        # Another older copy of the same version gets a name of its own. It is
        # hand-written JSON5, as the VST3 SDK reads it: its comments, which
        # hold a newer version and stray brackets, must be skipped.
        commented = commented_text(module_info('0.0.1', cid, class_version='999.0.0'), '0.0.1')
        seed_user_copy(copy, plugin_folder, '0.0.1', cid, text=commented)
        second = contents(copy)
        run([setup, '/S', '/D=' + str(old)])
        assert not copy.exists(), 'the commented older copy was not moved'
        assert contents(kept / 'Convolver 0.0.1 2.vst3') == second, 'the second moved copy is not whole'
        assert contents(kept / 'Convolver 0.0.1.vst3') == original, 'the first moved copy changed'
        # A newer copy stays: hosts would load it, and the installer says so.
        # Its classes, after the module's version, have an older one.
        seed_user_copy(copy, plugin_folder, '999.0.0', cid)
        custom = old / 'custom.vstpreset'
        custom.write_bytes(b'user')
        run([setup, '/S', '/D=' + str(new)])
        assert not (old / 'Uninstall.exe').exists(), 'obsolete uninstaller survived upgrade'
        assert not (old / 'bin/tool.exe').exists(), 'old owned tool survived upgrade'
        assert custom.read_bytes() == b'user' and plugin.exists()
        assert (copy / 'Contents/Resources/moduleinfo.json').is_file(), 'a newer per-user copy was moved'
        # An older copy stays when it is another product's (another class ID),
        # when it also holds the other architecture's binary for other hosts,
        # or when the SDK's parser cannot read its file, as with a missing or
        # malformed version (its classes' older version must not stand in for
        # it, in either order) or a file that is not module information.
        other_folder = 'x86_64-win' if architecture == 'x86' else 'x86-win'
        for kind, version, copy_cid, also in (
            ('foreign', '0.0.1', '0' * 32, None),
            ('shared', '0.0.1', cid, other_folder),
            ('unknown', None, cid, None),
            ('unknown, classes first', None, cid, None),
            ('malformed', '0..1', cid, None),
            ('unreadable', '0.0.1', cid, None),
        ):
            shutil.rmtree(copy)
            seed_user_copy(
                copy,
                plugin_folder,
                version,
                copy_cid,
                also,
                classes_first='first' in kind,
                text='not module information' if kind == 'unreadable' else None,
            )
            run([setup, '/S', '/D=' + str(new)])
            assert (copy / 'Contents/Resources/moduleinfo.json').is_file(), f'a {kind} per-user copy was moved'
        moved = sorted(p.name for p in kept.iterdir())
        assert moved == ['Convolver 0.0.1 2.vst3', 'Convolver 0.0.1.vst3'], 'a kept copy was moved'
        # REL-36: when the account's VST3 folder, or its Convolver.vst3, is a
        # junction to the all-users folder, the "per-user copy" is the one
        # being installed, of the same version, so it must stay where it is.
        shutil.rmtree(copy)
        user.rmdir()
        for link, target in ((user, shared / 'VST3'), (copy, common_copy)):
            link.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), str(target)], check=True, capture_output=True)
            run([setup, '/S', '/D=' + str(new)])
            assert (common_copy / f'Contents/{plugin_folder}/Convolver.vst3').is_file(), (
                f'a junction at {link.name} moved the installed copy out of Common Files'
            )
            assert sorted(p.name for p in kept.iterdir()) == moved, f'a junction at {link.name} moved a copy'
            # Removes the junction itself, not what it leads to.
            link.rmdir()
        assert plugin.is_file()
        # REL-34: a bundle in Common Files that is another product's, also
        # holds the other architecture's binary, or whose file cannot be read
        # stays whole, and the installer stops before changing anything, so
        # the installed version is still there.
        installed, refused = shared / 'VST3/Convolver.vst3.installed', root / 'Install C'
        common_copy.rename(installed)
        for kind, version, copy_cid, also, text in (
            ('foreign', '0.0.1', '0' * 32, None, None),
            ('shared', '0.0.1', cid, other_folder, None),
            ('unknown', None, cid, None, None),
            ('unreadable', '0.0.1', cid, None, 'not module information'),
            # Without the file, as an interrupted upgrade leaves it, but also
            # with the other architecture's binary, which this installer
            # would not put back.
            ('shared without moduleinfo.json', '0.0.1', cid, other_folder, None),
        ):
            seed_user_copy(common_copy, plugin_folder, version, copy_cid, also, text=text)
            (common_copy / 'Contents/Resources/other-product.txt').write_bytes(b'keep')
            if 'without' in kind:
                (common_copy / 'Contents/Resources/moduleinfo.json').unlink()
            before = contents(common_copy)
            run([setup, '/S', '/D=' + str(refused)], success=False)
            assert contents(common_copy) == before, f'a {kind} bundle in Common Files changed'
            assert (new / 'Uninstall.exe').is_file() and (new / 'bin/tool.exe').is_file(), (
                f'a {kind} bundle in Common Files did not stop the installer before it changed anything'
            )
            assert not refused.exists(), f'a {kind} bundle in Common Files did not stop the installation'
            shutil.rmtree(common_copy)
        installed.rename(common_copy)
        # What an upgrade stopped by a host holding the plug-in open leaves:
        # the previous uninstaller deleted moduleinfo.json first, and its
        # installation is still recorded. A retry replaces the rest.
        (common_copy / 'Contents/Resources/moduleinfo.json').unlink()
        run([setup, '/S', '/D=' + str(new)])
        assert (common_copy / 'Contents/Resources/moduleinfo.json').is_file(), 'a retried upgrade was refused'
        # REL-55: an upgrade moves the previous version aside before the
        # new one in, and puts it back when Windows refuses a move, so a file
        # in use (the uninstaller, the plug-in a host has open, a tool) stops
        # it with the previous version whole, a file of the user's own in an
        # installed folder included, and nothing of the attempt left. The
        # tool is moved after the bundle, which must go back too.
        own = new / 'bin/my-script.cmd'
        own.write_bytes(b'mine')
        installation = contents(new), contents(common_copy)
        staging = (shared / 'Convolver setup', new / 'Convolver setup')
        for what, path in (
            ('the uninstaller', new / 'Uninstall.exe'),
            ('the plug-in', plugin),
            ('a tool', new / 'bin/tool.exe'),
        ):
            with Held(path):
                run([setup, '/S', '/D=' + str(new)], success=False)
            assert (contents(new), contents(common_copy)) == installation, (
                f'an upgrade that {what} in use stopped changed the installation'
            )
            assert not any(folder.exists() for folder in staging), f'an upgrade that {what} stopped left {staging}'
        # What an interrupted upgrade leaves: the bundle and a tool moved
        # aside, its record, and nothing new in place. The next run puts
        # them back, then upgrades.
        aside = shared / 'Convolver setup/previous/Convolver.vst3'
        aside.parent.mkdir(parents=True)
        common_copy.rename(aside)
        (new / 'Convolver setup/previous/bin').mkdir(parents=True)
        (new / 'bin/tool.exe').rename(new / 'Convolver setup/previous/bin/tool.exe')
        with (shared / 'Convolver setup/upgrading.txt').open('w', encoding='utf-16', newline='') as record:
            record.write(f'{new}\r\n{new}\r\n')
        run([setup, '/S', '/D=' + str(new)])
        assert (contents(new), contents(common_copy)) == installation, 'an interrupted upgrade was not put back'
        assert not any(folder.exists() for folder in staging), 'an interrupted upgrade left its folders'
        own.unlink()
        print(f'NSIS upgrades stopped by files in use and an interrupted one passed ({architecture})')
        with Held(plugin, share_read=False):
            run([new / 'Uninstall.exe', '/S', '_?=' + str(new)], success=False)
            assert plugin.exists() and (new / 'Uninstall.exe').exists()
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'Software\Convolver', 0, winreg.KEY_READ | view):
                pass
        run([new / 'Uninstall.exe', '/S', '_?=' + str(new)])
        assert not plugin.exists() and custom.read_bytes() == b'user'

        # REL-46: run the old uninstaller with its own file list. Before
        # Try an Example it owned neither folder, then it owned both.
        current = build.parent / 'stage'
        upgrade = compile_setup('upgrade', current, policy['version'])
        (loader,) = build.rglob('convolver_try_examples_tests.exe')
        info.write_text(sdk_text(module_info('0.0.1', cid)) + '\n', encoding='utf-8')
        resources = Path('VST3/Convolver.vst3/Contents/Resources/Examples')
        for had_examples in (False, True):
            if had_examples:
                for folder in (stage / resources, stage / 'examples/try'):
                    folder.mkdir(parents=True)
                    (folder / 'echo.txt').write_bytes(b'old list')
                    (folder / 'obsolete.wav').write_bytes(b'old impulse')
            seal(stage)
            previous = compile_setup(f'previous-{had_examples}', stage, '0.0.1')
            target = root / f'Upgrade {had_examples}'
            tools = target / 'examples/try'
            bundled = shared / resources
            run([previous, '/S', '/D=' + str(target)])
            assert tools.exists() == bundled.exists() == had_examples
            preset = target / 'my-room.vstpreset'
            preset.write_bytes(b'user')
            run([upgrade, '/S', '/D=' + str(target)])
            assert contents(bundled) == contents(current / resources)
            assert contents(tools) == {'README.md': (current / 'examples/try/README.md').read_bytes()}
            run([loader, bundled])
            run([target / 'Uninstall.exe', '/S', '_?=' + str(target)])
            assert not bundled.exists() and not tools.exists() and preset.read_bytes() == b'user'
            print(f'NSIS upgrade passed ({architecture}, previous examples: {had_examples})')
    print(f'NSIS changed-directory upgrade, locked-file recovery and per-user copies passed ({architecture})')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--nsis', type=Path, required=True)
    parser.add_argument('--platform', default='windows-x86_64', help='windows-x86_64 or windows-x86 (REL-28)')
    parser.add_argument(
        '--build', type=Path, required=True, help="the platform's build folder, with convolver-moduleinfo-reader.exe"
    )
    args = parser.parse_args()
    check(args.nsis.resolve(), args.platform, args.build.resolve())
