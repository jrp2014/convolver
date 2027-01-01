# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate exact installer ownership lists from a private stage."""

import argparse
import json
import math
import shlex
import shutil
import time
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
        'plugin': 'x86_64-win',
    },
    'x86': {
        'common': '$COMMONFILES32',
        'programs': '$PROGRAMFILES32',
        'registry': 32,
        'other': 64,
        'runtime': 'x86',
        'plugin': 'x86-win',
    },
}


# What a package installs in the install folder (Windows) or Application
# Support (macOS): presets/ only in packages built before REL-32.
INSTALL_FOLDER_NAMES = ('bin', 'docs', 'examples', 'licenses', 'VERSION.txt', 'artifact-manifest.json')
OLDER_INSTALL_FOLDER_NAMES = ('presets',)


def windows_folders(architecture):
    try:
        return WINDOWS_FOLDERS[architecture]
    except KeyError:
        raise ValueError(f'no Windows installer for architecture {architecture!r}') from None


def destinations(files, system, prefix='/', architecture='x86_64', *, older=False):
    """older: the files of a package built before REL-32, which held its
    examples in presets/; the package checks pass it for an older candidate
    in a publishing dry run, and installers are never made with it."""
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
            not in (*(OLDER_INSTALL_FOLDER_NAMES if older else ()), 'VST3', 'Components', *INSTALL_FOLDER_NAMES)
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
    owned.append(support / output.name)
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


IDENTITIES = Path(__file__).resolve().parents[2] / 'plugins/identities.json'
# REL-30: how the macOS tidy script finds the installing account and reads
# bundles and receipts, as Installer runs it: as root after an installation
# for all users, as the account itself after one just for it. Tests replace
# these lines with stand-ins that run on any system.
MACOS_ACCOUNT = r"""
# Only an installation for all users can leave a shadowing copy behind.
[ "$(id -u)" -eq 0 ] || exit 0
# Now and then macOS loses the line a script writes just before it ends:
# stay for a moment after the last one (REL-69).
trap '/bin/sleep 1' EXIT
system_root=
# The account that started the installation: Installer.app gives it as
# USER, and installer(8) under sudo leaves USER root with SUDO_USER set.
# Without one, nothing is tidied: the account logged in at the console may
# be someone else, during a remote or managed installation.
user=
for candidate in "${USER:-}" "${SUDO_USER:-}"; do
    case "$candidate" in
        ''|root|_*|*[!A-Za-z0-9._-]*) ;;
        *) user=$candidate; break ;;
    esac
done
if [ -z "$user" ]; then
    say 'tidied no account: the installation does not name the account that started it'
    exit 0
fi
# dscl puts a value with a space on the next line, after a space (REL-37).
home=$(/usr/bin/dscl . -read "/Users/$user" NFSHomeDirectory 2>/dev/null |
    /usr/bin/sed -n -e 's/^NFSHomeDirectory: //p' -e '/^NFSHomeDirectory:$/{n;s/^ //p;}')
case "$home" in
    /*) ;;
    *) say "no home folder for $user"; exit 0 ;;
esac
# Act as that account in its own folders, so a link it controls cannot
# make root move or remove anything else.
as_user() { /usr/bin/sudo -n -u "$user" -- "$@"; }
plist() { /usr/libexec/PlistBuddy -c "Print :$1" "$2" 2>/dev/null; }
home_receipt() {
    as_user /usr/sbin/pkgutil --volume "$home" --pkg-info "$1" 2>/dev/null | /usr/bin/sed -n 's/^version: //p'
}
forget() { as_user /usr/sbin/pkgutil --volume "$home" --forget "$1" >/dev/null 2>&1 || :; }
""".strip().splitlines()

TIDY_BODY = r"""
# newer A B: A is a later dotted version than B.
newer() {
    /usr/bin/awk -v a="$1" -v b="$2" 'BEGIN {
        n = split(a, x, "."); m = split(b, y, "."); if (m > n) n = m
        for (i = 1; i <= n; i++) if (x[i] + 0 != y[i] + 0) exit !(x[i] + 0 > y[i] + 0)
        exit 1
    }'
}
# numbered VERSION: digits in each part, parts separated by single dots
# (0.22.68, not 1..2, .1 or 1.).
numbered() {
    case "$1" in
        ''|*[!0-9.]*|.*|*.|*..*) return 1 ;;
    esac
}
# linked PATH...: one of the paths is a symbolic link. A linked folder
# could lead to the all-users copy itself, or into another account.
linked() {
    for each in "$@"; do
        [ -L "$each" ] && return 0
    done
    return 1
}
# away PATH LABEL EXTENSION: move PATH, as the account, to its Trash, or to
# a folder hosts do not scan when there is no Trash or macOS refuses the
# move; print where it went.
away() {
    for folder in "$home/.Trash" "$home/Library/Audio/Plug-Ins/Convolver older copies"; do
        case "$folder" in
            */.Trash) ;;
            *) as_user /bin/mkdir -p -- "$folder" 2>/dev/null || continue ;;
        esac
        if [ -L "$folder" ] || [ ! -d "$folder" ]; then
            continue
        fi
        target="$folder/$2.$3"
        n=2
        while [ -e "$target" ] || [ -L "$target" ]; do
            target="$folder/$2 $n.$3"
            n=$((n + 1))
        done
        if as_user /bin/mv -- "$1" "$target" 2>/dev/null; then
            echo "$target"
            return 0
        fi
    done
    return 1
}
# packaged FOLDER: the version an installed package's VERSION.txt names.
packaged() {
    /usr/bin/sed -n '1s/^Convolver \([0-9][0-9.]*\)$/\1/p' "$1/VERSION.txt" 2>/dev/null
}
# plugin FOLDER BUNDLE IDENTIFIER RECEIPT: move the account's copy away when
# the all-users copy is at least as new, so hosts load that one.
plugin() {
    path="$home/Library/Audio/Plug-Ins/$1/$2"
    system="$system_root/Library/Audio/Plug-Ins/$1/$2"
    if linked "$home/Library" "$home/Library/Audio" "$home/Library/Audio/Plug-Ins" \
        "$home/Library/Audio/Plug-Ins/$1" "$path"; then
        say "left $path: it or a folder above it is a link"
        return
    fi
    [ -e "$path" ] || return 0
    identifier=$(plist CFBundleIdentifier "$path/Contents/Info.plist") || identifier=
    if [ "$identifier" != "$3" ]; then
        say "left $path: identifier ${identifier:-unreadable}, not $3"
        return
    fi
    installed=
    if [ "$(plist CFBundleIdentifier "$system/Contents/Info.plist")" = "$3" ]; then
        installed=$(plist CFBundleShortVersionString "$system/Contents/Info.plist") || installed=
    fi
    if ! numbered "$installed"; then
        say "left $path: no all-users $2 to load instead"
        return
    fi
    found=$(plist CFBundleShortVersionString "$path/Contents/Info.plist") || found=
    if ! numbered "$found"; then
        say "left $path: its version is unknown, so it may be newer than $system ($installed)"
        return
    fi
    if newer "$found" "$installed"; then
        say "kept the newer $path ($found); hosts load it before $system ($installed)"
        return
    fi
    if target=$(away "$path" "${2%.*} $found" "${2##*.}"); then
        forget "$4"
        say "moved $path ($found) to $target; hosts now load $system ($installed)"
    else
        say "could not move $path; hosts may keep loading it instead of $system ($installed)"
    fi
}
# REL-46: a plug-in-only install, or one whose older tools did not
# know about these filters. Never remove a newer or unrecorded set.
remove_examples() {
    recorded=$(home_receipt "$1") || recorded=
    if [ -e "$support/bin/convolver" ] || [ ! -f "$system/examples/try/examples.json" ] ||
        ! numbered "$recorded" || newer "$recorded" "$2"; then
        say "kept the examples in $support"
    elif as_user /bin/sh "$support/uninstall-examples.sh"; then
        forget "$1"
        say "removed the examples ($recorded) from $support"
    else
        say "the examples uninstaller in $support failed"
    fi
}
# tools TOOLS_RECEIPT EXAMPLES_RECEIPT VERSION: remove the account's tools with their own uninstaller when
# the all-users tools are at least as new and no plug-in of the account's is
# left for that uninstaller to remove. Files the account added stay.
tools() {
    support="$home/Library/Application Support/Convolver"
    if linked "$home/Library" "$home/Library/Application Support" "$support"; then
        say "left $support: it or a folder above it is a link"
        return
    fi
    [ -e "$support" ] || return 0
    if [ ! -f "$support/uninstall.sh" ] && [ ! -f "$support/uninstall-examples.sh" ]; then
        say "left $support: it holds no uninstaller"
        return
    fi
    for kept in VST3/Convolver.vst3 Components/Convolver.component; do
        if [ -e "$home/Library/Audio/Plug-Ins/$kept" ] || [ -L "$home/Library/Audio/Plug-Ins/$kept" ]; then
            say "left the tools in $support: its uninstaller would also remove $home/Library/Audio/Plug-Ins/$kept"
            return
        fi
    done
    system="$system_root/Library/Application Support/Convolver"
    if [ ! -f "$support/uninstall.sh" ]; then
        remove_examples "$2" "$3"
        return
    fi
    # Check the all-users tools themselves, including their VERSION.txt.
    installed=$(packaged "$system")
    if [ ! -x "$system/bin/convolver" ] || ! numbered "$installed"; then
        say "left the tools in $support: no all-users tools in $system to use instead"
        return
    fi
    # Only the receipt, which the installer's notice reads too (it cannot
    # read VERSION.txt), so the notice and this script agree.
    found=$(home_receipt "$1") || found=
    if ! numbered "$found"; then
        say "left the tools in $support: their version is unknown"
        return
    fi
    if newer "$found" "$installed"; then
        say "kept the newer tools in $support ($found)"
        return
    fi
    # Older tools' uninstallers also remove examples/try, which a later
    # plug-in-only install may have updated. Keep a newer or unreadable set,
    # and one from the examples package whose receipt is gone, as
    # remove_examples does. A set with neither belongs to pre-REL-46 tools.
    # The tools uninstaller can remove filters even if examples.json is missing.
    examples=$(home_receipt "$2") || examples=
    if [ -d "$support/examples/try" ] &&
        { [ -n "$examples" ] || [ -f "$support/uninstall-examples.sh" ]; } &&
        { ! numbered "$examples" || newer "$examples" "$3"; }; then
        examples=${examples:-version unrecorded}
        say "left the tools in $support: their uninstaller would also remove examples that may be newer ($examples)"
        return
    fi
    if ! as_user /bin/sh "$support/uninstall.sh"; then
        say "the uninstaller in $support failed; left the rest"
        return
    fi
    # Older uninstallers leave themselves and the folders they emptied.
    as_user /bin/rm -f -- "$support/uninstall.sh"
    as_user /usr/bin/find "$support" -depth -type d -empty -delete 2>/dev/null || :
    forget "$1"
    if [ -f "$support/uninstall-examples.sh" ]; then
        remove_examples "$2" "$3"
    elif [ ! -e "$support/examples/try/examples.json" ]; then
        forget "$2"
    fi
    if [ -e "$support" ]; then
        say "removed the tools ($found) from $support and kept your own files there"
    else
        say "removed the tools ($found) and $support"
    fi
}
""".strip().splitlines()


def write_tidy_script(output, version, bundles, tools_receipt, examples_receipt, account=None):
    """REL-30: the postinstall of the macOS installer's choice that moves older
    copies. After an installation for all users, for each Convolver plug-in in
    the installing account's own Library: when the all-users copy is at least as
    new, move the account's copy to its Trash, or to a folder hosts do not scan
    when the Trash refuses it (hosts look in the per-user folder first, so they
    would keep loading it); a newer copy, one of unknown version, a bundle with
    another identifier, or one reached through a link stays. Only the account
    that started the installation is tidied. Then, when none of the account's
    plug-ins is left
    and the all-users tools are installed and at least as new as the
    account's (both versions known), run the account's own
    uninstall.sh and remove what older uninstallers leave behind: the script,
    empty folders and the receipt. It never fails the installation; what it did
    goes to the installation log (/var/log/install.log).

    bundles: (folder below Library/Audio/Plug-Ins, bundle name, CFBundleIdentifier, receipt)."""
    lines = [
        '#!/bin/sh',
        '# SPDX-License-Identifier: GPL-2.0-or-later',
        '# REL-30: written by scripts/release/installers.py.',
        'set -u',
        f'say() {{ echo "Convolver {version}: $*"; }}',
        "# Installer's working folder may be one the account cannot read.",
        'cd / || exit 0',
        *(MACOS_ACCOUNT if account is None else account),
        *TIDY_BODY,
    ]
    lines += [f'plugin {" ".join(shlex.quote(part) for part in bundle)}' for bundle in bundles]
    lines += [f'tools {shlex.quote(tools_receipt)} {shlex.quote(examples_receipt)} {shlex.quote(version)}', 'exit 0']
    output.parent.mkdir(parents=True, exist_ok=True)
    # REL-35: Path.write_text takes newline only from Python 3.10.
    with output.open('w', encoding='utf-8', newline='\n') as stream:
        stream.write('\n'.join(lines) + '\n')
    output.chmod(0o755)


def moduleinfo_reader(build_dir):
    """REL-31: the Windows installer's moduleinfo.json reader in a build folder
    (convolver_vst3_moduleinfo_reader, plugins/vst3/CMakeLists.txt)."""
    found = list(Path(build_dir).glob('plugins/vst3/**/convolver-moduleinfo-reader.exe'))
    if len(found) != 1:
        raise ValueError(f'expected one convolver-moduleinfo-reader.exe in {build_dir}, found {len(found)}')
    return found[0]


def copy_program(source, target, attempts=5):
    """Copy a program that the installer carries. TEST-12: Windows once
    refused to create install-probe.exe in the folder made a moment before
    (Errno 22, which the C runtime gives for a Windows error it has no name
    for; the Windows x86 candidate on main, 26 December 2026), and the next run
    passed. Something on the machine, probably its virus scanner, held the
    new name. Retried for up to 7.5 s; a lasting failure still stops the
    build with the last error."""
    for attempt in range(attempts - 1):
        error = copy_or_error(source, target)
        if error is None:
            return
        print(f'Copying {Path(source).name} failed ({error}); retrying', flush=True)
        time.sleep(0.5 * 2**attempt)
    shutil.copyfile(source, target)


def copy_or_error(source, target):
    try:
        shutil.copyfile(source, target)
    except (FileNotFoundError, IsADirectoryError, shutil.SameFileError):
        raise  # Waiting does not change these.
    except OSError as error:
        return error
    return None


def install_probe(build_dir):
    """REL-55: the Windows installer's check for files in use in a build
    folder (convolver_vst3_install_probe, plugins/vst3/CMakeLists.txt)."""
    found = list(Path(build_dir).glob('plugins/vst3/**/convolver-install-probe.exe'))
    if len(found) != 1:
        raise ValueError(f'expected one convolver-install-probe.exe in {build_dir}, found {len(found)}')
    return found[0]


def prepare(stage, output, system, policy, architecture='x86_64', reader=None, probe=None):
    """The installer's generated sources in output. A Windows installer needs
    reader, from moduleinfo_reader(), and probe, from install_probe(), both
    built for its architecture."""
    if output.exists():
        raise ValueError('installer output directory must be new')
    if system == 'Windows' and (reader is None or not Path(reader).is_file()):
        raise ValueError(f'a Windows installer needs the moduleinfo.json reader; {reader} is not a file')
    if system == 'Windows' and (probe is None or not Path(probe).is_file()):
        raise ValueError(f'a Windows installer needs the check for files in use; {probe} is not a file')
    files = sorted(p.relative_to(stage).as_posix() for p in stage.rglob('*') if p.is_file())
    if any(p.is_symlink() for p in stage.rglob('*')):
        raise ValueError('installer stage must not contain symlinks')
    mapping = destinations(files, system, architecture=architecture)
    output.mkdir(parents=True)
    (output / 'owned-files.json').write_text(json.dumps(mapping, indent=2) + '\n', encoding='utf-8')
    if system == 'Windows':
        common = windows_folders(architecture)['common']
        bundle = common + '\\VST3\\Convolver.vst3'
        # REL-30: replace a copied bundle whole, so none of an older copy's
        # files stay inside it. The previous installation's own uninstaller
        # has already removed the files it owned. REL-34: the installer's
        # CheckCommonCopy has stopped before any change unless the bundle is
        # Convolver's, for this architecture alone.
        install = [
            f'${{If}} ${{FileExists}} "{bundle}\\*.*"',
            'ClearErrors',
            f'RMDir /r "{bundle}"',
            '${If} ${Errors}',
            f'${{OrIf}} ${{FileExists}} "{bundle}\\*.*"',
            'SetErrorLevel 1',
            f'Abort "Cannot replace {bundle}. Close plug-in hosts and retry."',
            '${EndIf}',
            '${EndIf}',
        ]
        uninstall, directories = [], set()
        for name, target in mapping.items():
            parent, basename = target.rsplit('\\', 1)
            source = str((stage / name).resolve()).replace('$', '$$').replace('"', '$\\"')
            install += [f'SetOutPath "{parent}"', f'File "/oname={basename}" "{source}"']
            uninstall += [
                'ClearErrors',
                f'Delete "{target}"',
                '${If} ${Errors}',
                'SetErrorLevel 1',
                'Abort "Close plug-in hosts and Convolver Doctor, then retry uninstall."',
                '${EndIf}',
            ]
            while parent not in ('$INSTDIR', common + '\\VST3', common):
                directories.add(parent)
                parent = parent.rsplit('\\', 1)[0]
        uninstall += [f'RMDir "{p}"' for p in sorted(directories, key=lambda p: (-p.count('\\'), p))]
        (output / 'install-files.nsh').write_text('\n'.join(install) + '\n', encoding='utf-8')
        (output / 'uninstall-files.nsh').write_text('\n'.join(uninstall) + '\n', encoding='utf-8')
        (output / 'version.nsh').write_text(f'!define CONVOLVER_VERSION "{policy["version"]}"\n', encoding='utf-8')
        # REL-31: run on a per-user copy's moduleinfo.json before installing.
        copy_program(reader, output / 'moduleinfo-reader.exe')
        # REL-55: run on the previous version's files before removing any.
        copy_program(probe, output / 'install-probe.exe')
        previous = ' '.join(f'"{name}"' for name in (*INSTALL_FOLDER_NAMES, *OLDER_INSTALL_FOLDER_NAMES))
        (output / 'previous-files.nsh').write_text(
            f"; REL-55: what the previous version installed in its install folder.\nStrCpy $0 '{previous}'\n",
            encoding='utf-8',
        )
        # REL-55: the room the new files take on each drive, checked before
        # the previous version is removed. Rounded up, with a tenth more for
        # the file system's own rounding and the uninstaller it writes.
        sizes = {'bundle': 0, 'install': 0}
        for name, target in mapping.items():
            sizes['bundle' if target.startswith(common + '\\') else 'install'] += (stage / name).stat().st_size
        megabytes = {part: math.ceil(size * 1.1 / 2**20) + 1 for part, size in sizes.items()}
        (output / 'space.nsh').write_text(
            f'!define CONVOLVER_BUNDLE_MB {megabytes["bundle"]}\n!define CONVOLVER_INSTALL_MB {megabytes["install"]}\n',
            encoding='utf-8',
        )
        # REL-28: the installer's architecture (packaging/windows/installer.nsi).
        folders = windows_folders(architecture)
        other = windows_folders('x86' if architecture == 'x86_64' else 'x86_64')
        registry = json.loads(IDENTITIES.read_text(encoding='utf-8'))
        (output / 'architecture.nsh').write_text(
            '\n'.join(
                [
                    f'!define CONVOLVER_ARCHITECTURE "{architecture}"',
                    f'!define CONVOLVER_PROGRAM_FILES "{folders["programs"]}"',
                    f'!define CONVOLVER_REGISTRY_VIEW {folders["registry"]}',
                    f'!define CONVOLVER_OTHER_REGISTRY_VIEW {folders["other"]}',
                    f'!define CONVOLVER_VC_RUNTIME "{folders["runtime"]}"',
                    # REL-34: the bundle install-files.nsh replaces whole.
                    f'!define CONVOLVER_COMMON_BUNDLE "{bundle}"',
                    # REL-30: the per-user VST3 folder hosts scan before Common
                    # Files, and the bundle folder of this architecture's binary.
                    '!define CONVOLVER_USER_VST3 "$LOCALAPPDATA\\Programs\\Common\\VST3"',
                    # Where an older per-user copy goes: beside the Convolver log.
                    '!define CONVOLVER_USER_OLD_COPIES "$LOCALAPPDATA\\Convolver\\Older copies"',
                    f'!define CONVOLVER_PLUGIN_FOLDER "{folders["plugin"]}"',
                    f'!define CONVOLVER_OTHER_PLUGIN_FOLDER "{other["plugin"]}"',
                    # A per-user copy counts only with Convolver's processor class.
                    f'!define CONVOLVER_PROCESSOR_CID "{registry["vst3"]["processor_class_id"]}"',
                ]
            )
            + '\n',
            encoding='utf-8',
        )
    else:
        # One payload per installer package: VST3/ and Components/ become
        # /Library/Audio/Plug-Ins/VST3 and .../Components, the rest Application Support.
        for name in files:
            if name.startswith('VST3/'):
                target = output / 'plugin-payload' / name[len('VST3/') :]
            elif name.startswith('Components/'):
                target = output / 'au-payload' / name[len('Components/') :]
            elif name.startswith('examples/try/'):
                target = output / 'examples-payload' / name
            else:
                target = output / 'tools-payload' / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(stage / name, target)
        # A plug-in-only install must not overwrite an older tools uninstaller.
        examples = {key: path for key, path in mapping.items() if key.startswith('examples/try/')}
        uninstall = mapping.copy()
        if examples:
            write_uninstaller(examples, output / 'examples-payload/uninstall-examples.sh')
            uninstall['uninstall-examples.sh'] = '/Library/Application Support/Convolver/uninstall-examples.sh'
        write_uninstaller(uninstall, output / 'uninstall.sh')
        shutil.copy2(output / 'uninstall.sh', output / 'tools-payload/uninstall.sh')
        scripts = output / 'tools-scripts'
        scripts.mkdir()
        preinstall = scripts / 'preinstall'
        shutil.copyfile(Path(__file__).resolve().parents[2] / 'packaging/macos/prune-old-examples.sh', preinstall)
        preinstall.chmod(0o755)
        # REL-30: the "move older copies" choice moves only the formats this package installs.
        registry = json.loads(IDENTITIES.read_text(encoding='utf-8'))
        receipts = registry['macos_installer']
        bundles = [
            (folder, bundle, registry[key]['macos_bundle_id'], receipts[f'{key}_package_id'])
            for folder, bundle, key in (('VST3', 'Convolver.vst3', 'vst3'), ('Components', 'Convolver.component', 'au'))
            if any(name.startswith(f'{folder}/{bundle}/') for name in files)
        ]
        write_tidy_script(
            output / 'tidy-scripts/postinstall',
            policy['version'],
            bundles,
            receipts['tools_package_id'],
            receipts['examples_package_id'],
        )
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
    parser.add_argument('--reader', type=Path, help='Windows only: convolver-moduleinfo-reader.exe')
    parser.add_argument('--probe', type=Path, help='Windows only: convolver-install-probe.exe')
    parser.add_argument(
        '--policy', type=Path, default=Path(__file__).resolve().parents[2] / 'packaging/release-policy.json'
    )
    args = parser.parse_args()
    prepare(
        args.stage.resolve(),
        args.output.resolve(),
        args.system,
        load_policy(args.policy),
        args.architecture,
        args.reader.resolve() if args.reader else None,
        args.probe.resolve() if args.probe else None,
    )
