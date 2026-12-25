#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check (default) or apply (--fix) the latest stable clang-format on the portable C++ sources.

Files are found by location, so a new adapter under plugins/ or a new test
folder is covered without editing a list. Historical code, vendored code and
the regression harnesses that slice historical source are excluded.

pre-commit runs this with --fix and the latest stable clang-format package (see
.pre-commit-config.yaml), so `pre-commit run` and the lint workflow own the
formatting check. Python rather than shell so the hook also runs on Windows.

Run from anywhere: python3 scripts/check_format.py [--fix]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from helpers import GitError, git

ROOT = Path(__file__).resolve().parent.parent
PATHSPECS = (
    'include/*.hpp',
    'include/*.h',
    'portable/*.hpp',
    'portable/*.cpp',
    'portable/*.h',
    'plugins/*.hpp',
    'plugins/*.cpp',
    'plugins/*.h',
    'plugins/*.mm',
    'tests/*.hpp',
    'tests/*.cpp',
    'tests/*.h',
    'tests/*.mm',
    ':!:portable/third_party/',
    ':!:tests/regression/',
)
INSTALL_HINT = """\
Install the latest stable package with 'python3 -m pip install --upgrade clang-format',
or run 'pre-commit clean' then 'pre-commit run clang-format --all-files'.
Set CLANG_FORMAT to the binary if it is somewhere else."""


def major_version(binary):
    """Return the major version of a stable clang-format binary, or None."""
    try:
        out = subprocess.run([binary, '--version'], capture_output=True, text=True, check=False).stdout
    except OSError:
        return None
    match = re.search(r'clang-format version (\d+)\.\d+\.\d+(?=\s|$)', out)
    return match.group(1) if match else None


def find_clang_format():
    """Use an explicit stable tool or the hook environment's installed release.

    Tool installation owns upgrades. The hook installs the latest stable package;
    CI keys its environment cache by that release. Discovery needs no network.
    """
    explicit = os.environ.get('CLANG_FORMAT')
    if explicit:
        candidates = [explicit]
    else:
        here = Path(sys.executable).parent
        candidates = [str(here / name) for name in ('clang-format', 'clang-format.exe') if (here / name).is_file()]
        candidates += [found for name in ('clang-format',) if (found := shutil.which(name))]
    seen = []
    for binary in candidates:
        version = major_version(binary)
        if version is not None:
            return binary
        seen.append(
            f'  {binary}: ' + (f'clang-format {version}' if version else 'could not be run, or is not clang-format')
        )
    if seen:
        sys.exit('A stable clang-format release is needed. Found:\n' + '\n'.join(seen) + '\n' + INSTALL_HINT)
    sys.exit('A stable clang-format was not found.\n' + INSTALL_HINT)


def sources():
    try:
        out = git('ls-files', '-z', '--cached', '--others', '--exclude-standard', '--', *PATHSPECS, cwd=ROOT)
    except (OSError, GitError) as error:
        sys.exit(f'Could not list the C++ sources with git ({error}); run this from a Git checkout with git on PATH.')
    return sorted({name for name in out.split('\0') if name})


def chunks(names, workers):
    """Split file names into at most `workers` non-empty chunks, preserving order."""
    if workers <= 1 or len(names) < 8:
        return [names]
    count = min(workers, len(names))
    size, extra = divmod(len(names), count)
    groups = []
    start = 0
    for index in range(count):
        end = start + size + (1 if index < extra else 0)
        groups.append(names[start:end])
        start = end
    return groups


def dry_run(binary, names):
    """Capture diagnostics independently so parallel runs can report in source order."""
    return subprocess.run(
        [binary, '--dry-run', '--Werror', *names],
        cwd=ROOT,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        encoding='utf-8',
        errors='replace',
        check=False,
    )


def failed_batches(binary, names):
    groups = chunks(names, min(os.cpu_count() or 1, 16))
    if len(groups) == 1:
        results = [dry_run(binary, groups[0])]
    else:
        with ThreadPoolExecutor(max_workers=len(groups)) as pool:
            results = list(pool.map(lambda group: dry_run(binary, group), groups))
    return [(group, result.stderr) for group, result in zip(groups, results) if result.returncode]


def unformatted_from_stderr(names, stderr):
    """Match error locations, including drive letters and Windows separators."""
    found = set()
    for line in stderr.splitlines():
        match = re.match(r'^(.+?):\d+:\d+:\s*error:', line)
        if match:
            found.add(match[1].replace('\\', '/'))
    return [name for name in names if name.replace('\\', '/') in found]


def files_to_fix(binary, failures):
    changed = []
    for group, stderr in failures:
        named = unformatted_from_stderr(group, stderr)
        if not named:
            # Resolve this batch before the next so recovered names keep their order.
            named = [name for name in group if dry_run(binary, [name]).returncode]
            if not named:
                sys.stderr.write(stderr)
                print(
                    f'clang-format failed on the batch starting with {group[0]} '
                    f'({len(group)} files), but each file passed individually.',
                    file=sys.stderr,
                )
        changed.extend(named)
    return changed


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--fix', action='store_true', help='reformat files in place (exits 1 if anything changed)')
    args = parser.parse_args(argv)

    binary = find_clang_format()
    subprocess.run([binary, '--version'], check=True)
    files = sources()
    if not files:
        sys.exit('No C++ sources found')

    failures = failed_batches(binary, files)
    if args.fix:
        if not failures:
            print(f'clang-format: {len(files)} files already formatted')
            return 0
        changed = files_to_fix(binary, failures)
        if not changed:
            print('Nothing was reformatted.')
            return 1
        subprocess.run([binary, '-i', *changed], cwd=ROOT, check=True)
        print(f'clang-format: reformatted {len(changed)} of {len(files)} files:')
        for name in changed:
            print(f'  {name}')
        print('Review the changes, then stage and commit them.')
        return 1

    if failures:
        for _, stderr in failures:
            sys.stderr.write(stderr)
        print(
            'clang-format: the files above are not formatted. Run '
            "'python3 scripts/check_format.py --fix'\n"
            "or 'pre-commit run --all-files' to reformat them, then commit the result.",
            file=sys.stderr,
        )
        return 1
    print(f'clang-format: {len(files)} files formatted correctly')
    return 0


if __name__ == '__main__':
    sys.exit(main())
