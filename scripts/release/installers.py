# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate exact installer ownership lists from a private stage."""

import argparse
import json
import shlex
import shutil
from pathlib import Path, PurePosixPath

from contract import load_policy

# REL-28: where a Windows installer puts the plug-in (Common Files) and the
# tools (Program Files) for each architecture: a 32-bit installer uses the
# 32-bit folders (C:\Program Files (x86) on 64-bit Windows) and registry view.
WINDOWS_FOLDERS = {
    'x86_64': {
        'common': '$COMMONFILES64',
        'programs': '$PROGRAMFILES64',
        'registry': 64,
        'other': 32,
        'runtime': 'x64',
    },
    'x86': {'common': '$COMMONFILES32', 'programs': '$PROGRAMFILES32', 'registry': 32, 'other': 64, 'runtime': 'x86'},
}


def windows_folders(architecture):
    try:
        return WINDOWS_FOLDERS[architecture]
    except KeyError:
        raise ValueError(f'no Windows installer for architecture {architecture!r}') from None


def destinations(files, system, prefix='/', architecture='x86_64'):
    # macOS targets are POSIX paths on every host, so a Windows runner's tests
    # see the same paths as the Mac that builds the package.
    root = PurePosixPath(Path(prefix).as_posix())
    result = {}
    for name in files:
        path = PurePosixPath(name)
        if (
            path.is_absolute()
            or '..' in path.parts
            or any(c in name for c in '\\$"\r\n:')
            or not path.parts
            or path.parts[0]
            not in (
                'VST3',
                'Components',
                'bin',
                'docs',
                'examples',
                'presets',
                'licenses',
                'VERSION.txt',
                'artifact-manifest.json',
            )
        ):
            raise ValueError('path outside installer ownership: ' + name)
        if path.parts[0] == 'VST3' and (len(path.parts) < 3 or path.parts[1] != 'Convolver.vst3'):
            raise ValueError('unowned plug-in: ' + name)
        # The Audio Unit (AU-5): macOS only.
        if path.parts[0] == 'Components' and (
            system != 'Darwin' or len(path.parts) < 3 or path.parts[1] != 'Convolver.component'
        ):
            raise ValueError('unowned Audio Unit: ' + name)
        if system == 'Windows':
            base = windows_folders(architecture)['common'] if path.parts[0] == 'VST3' else '$INSTDIR'
            target = base + '\\' + name.replace('/', '\\')
        elif system == 'Darwin':
            base = (
                root / 'Library/Audio/Plug-Ins'
                if path.parts[0] in ('VST3', 'Components')
                else root / 'Library/Application Support/Convolver'
            )
            target = str(base / name)
        else:
            raise ValueError('installer platform must be Windows or Darwin')
        result[name] = target
    return result


def write_uninstaller(mapping, output):
    """Target the Library containing this installed script, even when invoked with sudo."""
    support = PurePosixPath('Library/Application Support/Convolver')
    owned = [PurePosixPath(path).relative_to('/') for path in mapping.values()]
    owned.append(support / 'uninstall.sh')
    directories = set()
    for path in owned:
        for parent in path.parents:
            if not {'Convolver', 'Convolver.vst3', 'Convolver.component'}.intersection(parent.parts):
                break
            directories.add(parent)
    lines = [
        '#!/bin/sh',
        '# SPDX-License-Identifier: GPL-2.0-or-later',
        'set -eu',
        '[ ! -L "$0" ] || { echo "Run the installed script directly." >&2; exit 1; }',
        'support=$(CDPATH= cd -L -- "$(dirname -- "$0")" && pwd -L)',
        'case "$support" in',
        '    */Library/Application\\ Support/Convolver) ;;',
        '    *) echo "Run the installed script in Library/Application Support/Convolver." >&2; exit 1 ;;',
        'esac',
        'root=${support%/Library/Application\\ Support/Convolver}',
        'cd -- "${root:-/}"',
        '# Refuse links into another installation before removing the first file.',
    ]
    ancestors = {parent for path in owned for parent in path.parents if parent.parts}
    lines.append('for directory in ' + ' '.join(shlex.quote(str(path)) for path in sorted(ancestors)))
    lines.append('do')
    lines.extend(
        [
            '    if [ -L "$directory" ]; then',
            '        echo "Refusing to uninstall through a symbolic link: $directory" >&2',
            '        exit 1',
            '    fi',
            'done',
        ]
    )
    lines.extend('rm -f -- ' + shlex.quote(str(path)) for path in owned)
    lines.extend(
        'rmdir -- ' + shlex.quote(str(path)) + ' 2>/dev/null || :'
        for path in sorted(directories, key=lambda p: (-len(p.parts), p))
    )
    output.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    output.chmod(0o755)


def prepare(stage, output, system, policy, architecture='x86_64'):
    if output.exists():
        raise ValueError('installer output directory must be new')
    files = sorted(p.relative_to(stage).as_posix() for p in stage.rglob('*') if p.is_file())
    if any(p.is_symlink() for p in stage.rglob('*')):
        raise ValueError('installer stage must not contain symlinks')
    mapping = destinations(files, system, architecture=architecture)
    output.mkdir(parents=True)
    (output / 'owned-files.json').write_text(json.dumps(mapping, indent=2) + '\n')
    if system == 'Windows':
        install, uninstall, directories = [], [], set()
        for name, target in mapping.items():
            parent, basename = target.rsplit('\\', 1)
            source = str((stage / name).resolve()).replace('$', '$$').replace('"', '$\\"')
            install += [f'SetOutPath "{parent}"', f'File "/oname={basename}" "{source}"']
            uninstall += [
                'ClearErrors',
                f'Delete "{target}"',
                '${If} ${Errors}',
                'SetErrorLevel 1',
                'Abort "Close plug-in hosts and retry uninstall."',
                '${EndIf}',
            ]
            common = windows_folders(architecture)['common']
            while parent not in ('$INSTDIR', common + '\\VST3', common):
                directories.add(parent)
                parent = parent.rsplit('\\', 1)[0]
        uninstall += [f'RMDir "{p}"' for p in sorted(directories, key=lambda p: (-p.count('\\'), p))]
        (output / 'install-files.nsh').write_text('\n'.join(install) + '\n', encoding='utf-8')
        (output / 'uninstall-files.nsh').write_text('\n'.join(uninstall) + '\n', encoding='utf-8')
        (output / 'version.nsh').write_text(f'!define CONVOLVER_VERSION "{policy["version"]}"\n')
        # REL-28: the installer's architecture (packaging/windows/installer.nsi).
        folders = windows_folders(architecture)
        (output / 'architecture.nsh').write_text(
            '\n'.join(
                [
                    f'!define CONVOLVER_ARCHITECTURE "{architecture}"',
                    f'!define CONVOLVER_PROGRAM_FILES "{folders["programs"]}"',
                    f'!define CONVOLVER_REGISTRY_VIEW {folders["registry"]}',
                    f'!define CONVOLVER_OTHER_REGISTRY_VIEW {folders["other"]}',
                    f'!define CONVOLVER_VC_RUNTIME "{folders["runtime"]}"',
                ]
            )
            + '\n'
        )
    else:
        # One payload per installer package: VST3/ and Components/ become
        # /Library/Audio/Plug-Ins/VST3 and .../Components, the rest Application Support.
        for name in files:
            if name.startswith('VST3/'):
                target = output / 'plugin-payload' / name[len('VST3/') :]
            elif name.startswith('Components/'):
                target = output / 'au-payload' / name[len('Components/') :]
            else:
                target = output / 'tools-payload' / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(stage / name, target)
        write_uninstaller(mapping, output / 'uninstall.sh')
        shutil.copy2(output / 'uninstall.sh', output / 'tools-payload/uninstall.sh')
        # Prevent macOS Installer relocating the bundle to an old test build.
        import plistlib  # noqa: PLC0415 (only macOS packages need it)

        for plist, bundle in (('component.plist', 'Convolver.vst3'), ('au-component.plist', 'Convolver.component')):
            if not (output / ('plugin-payload' if bundle.endswith('.vst3') else 'au-payload') / bundle).is_dir():
                continue
            with (output / plist).open('wb') as stream:
                plistlib.dump(
                    [
                        {
                            'BundleHasStrictIdentifier': True,
                            'BundleIsRelocatable': False,
                            'BundleIsVersionChecked': True,
                            'BundleOverwriteAction': 'upgrade',
                            'RootRelativeBundlePath': bundle,
                        }
                    ],
                    stream,
                )
    return mapping


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--system', choices=['Windows', 'Darwin'], required=True)
    parser.add_argument('--architecture', choices=sorted(WINDOWS_FOLDERS), default='x86_64', help='Windows only')
    parser.add_argument(
        '--policy', type=Path, default=Path(__file__).resolve().parents[2] / 'packaging/release-policy.json'
    )
    args = parser.parse_args()
    prepare(args.stage.resolve(), args.output.resolve(), args.system, load_policy(args.policy), args.architecture)
