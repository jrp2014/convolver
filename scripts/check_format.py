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


def dry_run(binary, names, *, quiet):
    """Run clang-format --dry-run --Werror on `names`, returning (ok, stderr)."""
    if quiet:
        result = subprocess.run(
            [binary, '--dry-run', '--Werror', *names],
            cwd=ROOT,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            text=True,
            check=False,
        )
        return result.returncode == 0, result.stderr
    result = subprocess.run([binary, '--dry-run', '--Werror', *names], cwd=ROOT, check=False)
    return result.returncode == 0, ''


def all_formatted(binary, names, *, quiet):
    """Whether clang-format would leave every one of the files unchanged."""
    workers = min(os.cpu_count() or 1, 16)
    groups = chunks(names, workers)
    if len(groups) == 1:
        ok, _ = dry_run(binary, groups[0], quiet=quiet)
        return ok
    with ThreadPoolExecutor(max_workers=len(groups)) as pool:
        results = list(pool.map(lambda group: dry_run(binary, group, quiet=True), groups))
    if all(ok for ok, _ in results):
        return True
    if not quiet:
        for ok, stderr in results:
            if not ok and stderr:
                sys.stderr.write(stderr)
    return False


def unformatted_from_stderr(names, stderr):
    """Extract files in `names` named at the start of a diagnostic line in `stderr`."""
    known = {name.replace('\\', '/'): name for name in names}
    found = set()
    for line in stderr.splitlines():
        head = line.partition(':')[0].replace('\\', '/')
        if head in known:
            found.add(known[head])
    return [name for name in names if name in found]


def find_unformatted(binary, names):
    """Return (all_ok, changed_files, failed_groups) across parallel dry-run chunks."""
    workers = min(os.cpu_count() or 1, 16)
    groups = chunks(names, workers)
    if len(groups) == 1:
        results = [dry_run(binary, groups[0], quiet=True)]
    else:
        with ThreadPoolExecutor(max_workers=len(groups)) as pool:
            results = list(pool.map(lambda group: dry_run(binary, group, quiet=True), groups))
    changed = []
    failed_groups = []
    all_ok = True
    for group, (ok, stderr) in zip(groups, results):
        if ok:
            continue
        all_ok = False
        named = unformatted_from_stderr(group, stderr)
        if named:
            changed.extend(named)
        else:
            failed_groups.append(group)
    return all_ok, changed, failed_groups


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--fix', action='store_true', help='reformat files in place (exits 1 if anything changed)')
    args = parser.parse_args(argv)

    binary = find_clang_format()
    subprocess.run([binary, '--version'], check=True)
    files = sources()
    if not files:
        sys.exit('No C++ sources found')

    if args.fix:
        # Check across parallel chunks and parse unformatted paths from
        # clang-format's stderr directly, avoiding a second pass over every file.
        all_ok, changed, failed_groups = find_unformatted(binary, files)
        if all_ok:
            print(f'clang-format: {len(files)} files already formatted')
            return 0
        # If a batch failed without naming any file, fall back to per-file checks
        # on that group alone so unexpected clang-format errors still report clearly.
        for group in failed_groups:
            changed.extend(name for name in group if not all_formatted(binary, [name], quiet=True))
        if not changed:
            # The batch failed but no single file did: let clang-format say why.
            for group in failed_groups:
                dry_run(binary, group, quiet=False)
            print(
                f'clang-format failed when given all {len(files)} files at once, but not for any one of them; '
                'nothing was reformatted. Its output is above.'
            )
            return 1
        subprocess.run([binary, '-i', *changed], cwd=ROOT, check=True)
        print(f'clang-format: reformatted {len(changed)} of {len(files)} files:')
        for name in changed:
            print(f'  {name}')
        print('Review the changes, then stage and commit them.')
        return 1

    if not all_formatted(binary, files, quiet=False):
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
