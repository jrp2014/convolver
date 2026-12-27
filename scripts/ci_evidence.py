#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Collect what a failed CI test run leaves behind, for upload as an artifact.

DIAG-1 (jrp's review of 24 October 2026): native and adapter failures keep
their evidence, as the distribution and fuzz workflows already do. For each
build folder given, this copies CTest's full output (Testing/Temporary/
LastTest*.log, which holds every test's output, sanitizer reports and the
lifecycle tests' failing operation sequences included), the JUnit report
(junit.xml, written by ctest --output-junit), the Convolver logs the plug-in
tests write (test-logs/<test>/convolver-tests.log under CTest, CI-76, or
convolver-adapter-tests.log and the like when run by hand,
with the ".old" file each rotates to past 1 MiB; CI-27), the load-timing
records (PERF-13) and CMakeCache.txt (compiler, flags and options).
identity.txt records the commit, runner image and compiler.

The failed tests of each folder (LastTestsFailed.log), or that another step
failed, also go to the job's summary with the run attempt, so they stay
listed when a re-run passes (CI-22): a pass on re-run does not explain a
failure.

Usage: ci_evidence.py [--advisory] OUTPUT BUILD [BUILD ...]. Missing folders
and files are skipped, so the step can run whichever stage failed.

--advisory is for a check that warns rather than fails, such as the newest
pluginval pre-release (CI-8): the evidence is collected the same way (with
the advisory run's advisory-junit.xml in place of junit.xml), but the summary
calls it an advisory problem, since the check only warns.
"""

import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path


def run(command):
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=60, check=False)
    except (OSError, subprocess.SubprocessError) as error:
        return f'({" ".join(command)}: {error})'
    return (result.stdout or result.stderr).strip()


def cache_value(cache, name):
    for line in cache.read_text(errors='replace', encoding='utf-8').splitlines():
        if line.startswith(name + ':'):
            return line.split('=', 1)[1]
    return ''


def collect(build, out, *, advisory=False):
    copied = []
    patterns = [
        'Testing/Temporary/LastTest*.log',
        # An advisory run's own JUnit report; the formal run's passed.
        'advisory-junit.xml' if advisory else 'junit.xml',
        'CMakeCache.txt',
        '**/convolver-*tests.log',
        '**/convolver-*tests.log.old',
        '*-load-timing/*-load-timing.json',
    ]
    for pattern in patterns:
        for found in sorted(build.glob(pattern)):
            if not found.is_file():
                continue
            target = out / found.relative_to(build)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(found, target)
            copied.append(str(found.relative_to(build)))
    return copied


def failed_tests(build):
    """The tests CTest recorded as failed in this folder (lines "N:name")."""
    log = build / 'Testing/Temporary/LastTestsFailed.log'
    if not log.is_file():
        return []
    return [
        line.split(':', 1)[-1].strip()
        for line in log.read_text(errors='replace', encoding='utf-8').splitlines()
        if line.strip()
    ]


def summarize(failures, *, advisory=False):
    """Appends this attempt's failure (or advisory problem) to the GitHub job
    summary, if there is one."""
    summary = os.environ.get('GITHUB_STEP_SUMMARY')
    if not summary:
        return
    attempt = os.environ.get('GITHUB_RUN_ATTEMPT', '?')
    heading = f'Advisory problem on attempt {attempt}' if advisory else f'Failed on attempt {attempt}'
    lines = [f'### {heading}', '']
    lines += [f'- `{name}` in `{build}`' for build, names in failures for name in names]
    if not failures:
        lines.append(
            'No CTest failures recorded: see the log of the advisory step.'
            if advisory
            else 'No CTest failures recorded: another step failed (see the job log).'
        )
    if advisory:
        lines += ['', 'This check only warns; its evidence is kept.', '']
    else:
        lines += [
            '',
            (
                'A later attempt that passes does not explain this failure: see [intermittent failures]'
                '(https://github.com/jrp2014/convolver/blob/main/docs/develop/ci.md#intermittent-failures).'
            ),
            '',
        ]
    with Path(summary).open('a', encoding='utf-8') as out:
        out.write('\n'.join(lines))


def main(argv):
    advisory = len(argv) > 1 and argv[1] == '--advisory'
    if advisory:
        argv = argv[:1] + argv[2:]
    if len(argv) < 3:
        print('usage: ci_evidence.py [--advisory] OUTPUT BUILD [BUILD ...]', file=sys.stderr)
        return 2
    output = Path(argv[1])
    output.mkdir(parents=True, exist_ok=True)
    identity = [
        f'commit: {run(["git", "rev-parse", "HEAD"])}',
        (
            f'workflow: {os.environ.get("GITHUB_WORKFLOW", "")} / job {os.environ.get("GITHUB_JOB", "")}'
            f' / run {os.environ.get("GITHUB_RUN_ID", "")} attempt {os.environ.get("GITHUB_RUN_ATTEMPT", "")}'
        ),
        (
            f'runner: {os.environ.get("RUNNER_OS", "")} {os.environ.get("RUNNER_ARCH", "")}, image '
            # GitHub's runner image variables are named in mixed case.
            f'{os.environ.get("ImageOS", "")} {os.environ.get("ImageVersion", "")}'  # noqa: SIM112
        ),
        f'platform: {platform.platform()} ({platform.machine()})',
    ]
    failures = []
    used_names = {}
    for name in argv[2:]:
        build = Path(name)
        if failed := failed_tests(build):
            failures.append((name, failed))
            identity.append(f'{name}: failed tests: {", ".join(failed)}')
        if not build.is_dir():
            identity.append(f'{name}: not built')
            continue
        count = used_names.get(build.name, 0) + 1
        used_names[build.name] = count
        dest = output / (build.name if count == 1 else f'{build.name}-{count}')
        copied = collect(build, dest, advisory=advisory)
        cache = build / 'CMakeCache.txt'
        if cache.is_file():
            compiler = cache_value(cache, 'CMAKE_CXX_COMPILER')
            identity.append(f'{name}: build type {cache_value(cache, "CMAKE_BUILD_TYPE")}, compiler {compiler}')
            if compiler:
                version = run([compiler, '--version'])
                identity.append('  ' + (version.splitlines()[0] if version else '(no version)'))
        identity.append(f'  kept: {", ".join(copied) if copied else "nothing"}')
    (output / 'identity.txt').write_text('\n'.join(identity) + '\n', encoding='utf-8')
    print('\n'.join(identity))
    summarize(failures, advisory=advisory)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
