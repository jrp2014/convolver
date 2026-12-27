#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that each known false compiler warning is still given (CI-107).

Convolver's own sources build without warnings, and a warning that is wrong
is silenced at its line with the reason
(docs/develop/build.md#compilers-and-ci-machines). Each of those lines is a
`#pragma GCC diagnostic ignored` (or `clang`) inside
`#if ... !defined(CONVOLVER_CHECK_FALSE_WARNINGS)`. This builds the native
targets with CONVOLVER_CHECK_FALSE_WARNINGS defined, so every such pragma is
left out, in a Debug and a Release build with the compiler CMake finds (the
CXX environment variable chooses another), and reports for each silenced
warning whether the compiler still gives it there.

A warning the compiler no longer gives is reported as a GitHub Actions
warning and in the job summary: its workaround can go once no compiler CI
builds with gives it (jrp, 15 December 2026: check the newest compilers
periodically). The overnight full CI runs it with the newest GCC. It never
fails for that; it fails only when the build itself fails.

Usage: check_false_warnings.py [--build FOLDER] [CMAKE_ARGUMENT ...]
"""

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MACRO = 'CONVOLVER_CHECK_FALSE_WARNINGS'
GUARD = re.compile(r'^\s*#\s*if\b.*!\s*defined\s*\(\s*' + MACRO + r'\s*\)')
IGNORED = re.compile(r'^\s*#\s*pragma\s+(?:GCC|clang)\s+diagnostic\s+ignored\s+"(-W[\w=+-]+)"')
IF_DIRECTIVE = re.compile(r'^\s*#\s*(?:if|ifdef|ifndef)\b')
ENDIF = re.compile(r'^\s*#\s*endif\b')
SOURCES = ('include', 'portable', 'plugins', 'tests')
SUFFIXES = {'.c', '.cpp', '.h', '.hpp', '.inc', '.mm'}


def workarounds(root=ROOT):
    """Each silenced warning, as (path relative to root, line, warning)."""
    found = []
    for top in SOURCES:
        for path in sorted((root / top).rglob('*')):
            if path.suffix not in SUFFIXES or not path.is_file():
                continue
            depth = 0
            guard_depth = None
            for number, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
                if GUARD.match(line):
                    depth += 1
                    if guard_depth is None:
                        guard_depth = depth
                elif IF_DIRECTIVE.match(line):
                    depth += 1
                elif ENDIF.match(line):
                    if guard_depth is not None and depth == guard_depth:
                        guard_depth = None
                    depth = max(0, depth - 1)
                elif guard_depth is not None and (match := IGNORED.match(line)):
                    found.append((path.relative_to(root).as_posix(), number, match.group(1)))
    return found


# The lines GCC prints before a warning to say where it arose: the include
# chain, the function, and each call inlined into it.
CONTEXT = re.compile(r'(^|: )In (file included from |[a-z ]+ [\'\u2018])|^\s+from |inlined from ')


def given(log, path, warning):
    """Whether the build log holds `warning` reported in `path`, or in a
    header (such as the standard library's) inlined from it, which GCC
    names in the context lines just before the warning."""
    flagged = re.compile(r': warning: .*\[' + re.escape(warning.split('=')[0]) + r'[\]=]')
    named = re.compile(r'(^|[/\\\s])' + re.escape(path) + r':\d+')
    lines = log.splitlines()
    for number, line in enumerate(lines):
        if not flagged.search(line):
            continue
        context = [line]
        for before in reversed(lines[:number]):
            if not CONTEXT.search(before):
                break
            context.append(before)
        if any(named.search(text) for text in context):
            return True
    return False


def compiled(logs, path):
    """Whether the builds compiled `path`: a header is taken to be, and a
    source file is when the build names its object file."""
    if not path.endswith(('.c', '.cpp', '.mm')):
        return True
    pattern = re.compile(r'(?:^|[/\\\s])' + re.escape(path) + r'\.(?:o|obj)(?:\s|$)')
    fallback = re.compile(r'(?:^|[/\\\s])' + re.escape(Path(path).name) + r'\.(?:o|obj)(?:\s|$)')
    return any(pattern.search(log) or fallback.search(log) for log in logs.values())


def verdicts(found, logs):
    """For each workaround, the build types whose log still gives its
    warning, or None when no build compiled its file."""
    return [
        (
            path,
            line,
            warning,
            [kind for kind, log in logs.items() if given(log, path, warning)] if compiled(logs, path) else None,
        )
        for path, line, warning in found
    ]


def compiler_version(build):
    cache = build / 'CMakeCache.txt'
    text = cache.read_text(encoding='utf-8', errors='replace') if cache.exists() else ''
    compiler = re.search(r'^CMAKE_CXX_COMPILER:\w+=(.*)$', text, re.MULTILINE)
    if not compiler:
        return 'the compiler'
    result = subprocess.run([compiler.group(1), '--version'], capture_output=True, text=True, check=False)
    return result.stdout.splitlines()[0] if result.stdout else compiler.group(1)


def build(folder, kind, extra):
    folder.mkdir(parents=True, exist_ok=True)
    configure = [
        'cmake',
        '-S',
        str(ROOT),
        '-B',
        str(folder),
        f'-DCMAKE_BUILD_TYPE={kind}',
        f'-DCMAKE_CXX_FLAGS=-D{MACRO}',
        '-DCONVOLVER_WARNINGS_AS_ERRORS=OFF',
        *extra,
    ]
    env = dict(os.environ, CONVOLVER_WARNINGS_AS_ERRORS='OFF')
    subprocess.run(configure, check=True, env=env)
    # A clean build, so that every source is compiled and reports its warnings.
    result = subprocess.run(
        ['cmake', '--build', str(folder), '--clean-first'], capture_output=True, text=True, check=False, env=env
    )
    sys.stdout.write(result.stdout[-20000:])
    sys.stderr.write(result.stderr[-20000:])
    if result.returncode:
        sys.exit(f'check_false_warnings.py: the {kind} build failed')
    return result.stdout + result.stderr


def report(results, version):
    lines = [
        f'## Known false warnings with {version}',
        '',
        '| Workaround | Warning | Still given |',
        '| --- | --- | --- |',
    ]
    for path, line, warning, kinds in results:
        still = 'not built here' if kinds is None else ', '.join(kinds) or '**no**'
        lines.append(f'| {path}:{line} | `{warning}` | {still} |')
        if kinds == []:
            print(
                f'::warning file={path},line={line}::{version} no longer gives {warning} here in a Debug '
                'or Release build: remove the workaround once no compiler CI builds with gives it '
                '(docs/develop/build.md#compilers-and-ci-machines).'
            )
    if not results:
        lines.append('| none | | |')
    return '\n'.join(lines) + '\n'


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, default=ROOT / 'build-false-warnings')
    args, extra = parser.parse_known_args(argv)
    found = workarounds()
    logs = {kind: build(args.build / kind.lower(), kind, extra) for kind in ('Debug', 'Release')}
    text = report(verdicts(found, logs), compiler_version(args.build / 'release'))
    print(text)
    if summary := os.environ.get('GITHUB_STEP_SUMMARY'):
        with Path(summary).open('a', encoding='utf-8') as out:
            out.write(text)
    return 0


if __name__ == '__main__':
    sys.exit(main())
