# SPDX-License-Identifier: GPL-2.0-or-later
"""Qualify a candidate's loading responsiveness on macOS (REL-44).

jrp decided on 12 December 2026 that the release's macOS CI job qualifies
loading responsiveness, now that the load-timing harness qualifies on CI
(PERF-69); his Mac is the fallback when CI cannot, and the reference machine
(docs/develop/releasing.md#responsiveness-qualification).

From the candidate's own corresponding source, with the exact SDK and library
releases it records, this builds the VST3 and Audio Unit lifecycle tools as
the macOS candidate is configured (candidate.py), then runs the 24 cases of
the qualification: the 1, 10 and 30 s filters through each format's two
entry points, from an empty instance (cold) and from a full history
(--warm). The limits are the harness's (docs/develop/load-timing.md). The
verdicts are enforced: the run qualifies only if no entry failed or was not
qualified, so a skipped or unqualified timing test is never a pass. It
writes the records, a summary and the sentence for the release notes to
--output, and exits 1 unless the candidate qualified.
"""

import argparse
import json
import os
import platform
import shutil
import signal
import subprocess
import sys
from pathlib import Path

from build_dependencies import add_jobs_option, parallel
from candidate import configured

# The four runs: (format, kind, lifecycle tool, extra flags). Each judges six
# entries: two entry points with the 1, 10 and 30 s filters.
RUNS = (
    ('VST3', 'cold', 'plugins/vst3/convolver_vst3_lifecycle', ()),
    ('AU', 'cold', 'plugins/au/convolver_au_lifecycle', ()),
    ('VST3', 'warm', 'plugins/vst3/convolver_vst3_lifecycle', ('--warm',)),
    ('AU', 'warm', 'plugins/au/convolver_au_lifecycle', ('--warm',)),
)
CASES = 24
TARGETS = ('convolver_vst3_lifecycle', 'convolver_au_lifecycle')
# Longer than CTest's 600 s for one timing test: the warm runs play each
# filter's whole length unpaced first. A run that takes longer is a problem.
RUN_TIMEOUT = 1800


# The harness's exit code for each result its records give
# (tests/plugins/load_timing.cpp, overall() and exit_code()): the records
# already explain these.
EXPECTED_EXIT = {'PASSED': 0, 'FAILED': 1, 'NOT QUALIFIED': 77, 'REPORTED ONLY': 77}


def exit_problem(label, code, result):
    """The problem with a run's exit, or none. A run exits as its records'
    result says; one that crashed, was stopped or exited otherwise has not
    passed, whatever the records say. A result the harness never writes is
    a problem of the records (judge_one), so only a non-zero exit is added."""
    expected = EXPECTED_EXIT.get(result)
    if code is None or code == expected or (expected is None and code == 0):
        return []
    if code < 0:
        try:
            name = f' ({signal.Signals(-code).name})'
        except ValueError:
            name = ''
        records = f'its records ({result})' if result else 'its records'
        return [f'{label}: stopped by signal {-code}{name}, so {records} do not count']
    return [f'{label}: exited with code {code}' + (f', not {expected}' if expected is not None else '')]


def judge_one(label, records, code=0):
    """The problems with one run: its exit code and its records
    (FORMAT-load-timing.json), or none. `code` is None when the run timed out,
    and then it has no records."""
    if records is None:
        return [f'{label}: no records (the run did not finish)']
    problems = exit_problem(label, code, records.get('result'))
    if not records.get('limits_enforced'):
        problems.append(f'{label}: the build did not enforce the limits ({records.get("build")})')
    entries = records.get('entries')
    if entries is None:
        # The counts came with PERF-69; an older source cannot be judged here.
        return [*problems, f'{label}: the records have no entry counts (a source before PERF-69)']
    problems.extend(
        f'{label}: {entries[verdict]} {verdict.replace("_", " ")}'
        for verdict in ('failed', 'not_qualified')
        if entries.get(verdict)
    )
    if records.get('result') != 'PASSED':
        problems.append(f'{label}: {records.get("result")}')
    # A functional error fails its entry at once, with no retry (the
    # harness's verdict); counted here too, whatever the entry counts say.
    errors = sum(run.get('errors', 0) for run in records.get('runs', []))
    if errors:
        problems.append(f'{label}: {errors} functional errors')
    return problems


def retried_cases(label, records):
    """The entries that passed only after a run that did not, each with the
    verdicts and reasons of its earlier runs. jrp (12 December 2026): they
    count, are disclosed, and one that recurs for the same workload is
    investigated."""
    runs = {}
    for run in records.get('runs', []):
        runs.setdefault((run.get('workload'), run.get('entry')), []).append(run)
    return [
        {
            'run': label,
            'workload': workload,
            'entry': entry,
            'earlier': [{'verdict': r.get('verdict'), 'why': r.get('why', '')} for r in attempts[:-1]],
        }
        for (workload, entry), attempts in runs.items()
        if len(attempts) > 1 and attempts[-1].get('verdict') == 'passed'
    ]


def holds(records):
    """The longest judged hold of the host's thread in a passed run, in
    seconds: (filters up to 10 s, 30 s filters). Phases shown but not judged
    (the warm ones) have no hold."""
    short = long = 0.0
    for run in records.get('runs', []):
        if run.get('verdict') != 'passed' or run.get('hold') != 'passed':
            continue
        for phase in run.get('phases', []):
            held = phase.get('held')
            if held is None or phase.get('reported'):
                continue
            if run.get('filter_seconds', 0) > 10:
                long = max(long, held)
            else:
                short = max(short, held)
    return short, long


def unjudged_late(records):
    """Phases of passed runs that do not judge callbacks (the baselines and
    the full-history, warm, ones) where some were late or over half their
    period."""
    count = 0
    for run in records.get('runs', []):
        if run.get('verdict') != 'passed':
            continue
        for phase in run.get('phases', []):
            summary = phase.get('summary') or {}
            count += bool(summary.get('late') or summary.get('slow'))
    return count


def judge(results):
    """The verdict on the four runs: `results` is [(format, kind, records or
    None, exit code)], the exit code None when the run timed out. Qualified
    only when every run exited 0 and passed every entry it judged."""
    problems, passed, reported, retried, unjudged = [], 0, 0, [], 0
    short = long = 0.0
    for name, kind, records, code in results:
        label = f'{name} {kind}'
        problems += judge_one(label, records, code)
        if records and records.get('entries'):
            passed += records['entries'].get('passed', 0)
            reported += records['entries'].get('reported_only', 0)
            unjudged += unjudged_late(records)
            held, held_30s = holds(records)
            short, long = max(short, held), max(long, held_30s)
            # An entry that passed only after a run that did not: its earlier
            # runs are in the records, and the notes name it.
            retried += retried_cases(label, records)
    if len(results) != len(RUNS):
        problems.append(f'{len(results)} runs, not {len(RUNS)}')
    # Every case passed: one reported only could not be judged (none can be
    # for these formats, where every entry's hold has a limit).
    if passed != CASES and not problems:
        problems.append(f'{passed} cases passed, not {CASES}' + (f' ({reported} reported only)' if reported else ''))
    return {
        'qualified': not problems,
        'passed': passed,
        'reported_only': reported,
        'passed_after_a_run_that_did_not': len(retried),
        'retried_cases': retried,
        'unjudged_phases_with_late_callbacks': unjudged,
        'longest_hold': short,
        'longest_hold_30s': long,
        'problems': problems,
    }


def notes_text(verdict, machine, run_url):
    """The release notes' sentence for a qualified candidate. It claims what
    a pass means: no callback late or over half its period while a load, a
    replacement or a reset ran (the limits in docs/develop/load-timing.md)."""
    if not verdict['qualified']:
        raise ValueError('only a qualified candidate has a qualification sentence')
    retried = verdict.get('retried_cases', [])
    named = '; '.join(f'{c["run"]}, {c["workload"]} {c["entry"]}' for c in retried)
    unjudged = verdict.get('unjudged_phases_with_late_callbacks', 0)
    return (
        f"Qualified by the release's macOS CI job ([run]({run_url})) on {machine}: all {CASES} cold and "
        "warm VST3 and Audio Unit loading cases passed on the candidate's own source"
        + (
            f', {len(retried)} only after a run that did not pass ({named}; every run is kept in the records)'
            if retried
            else ''
        )
        + '. In each passing run no audio callback was late or over half its period while a load, a '
        'replacement or a reset ran'
        + (
            f' (some were in {unjudged} of the phases shown but not judged: the baselines and playing at full history)'
            if unjudged
            else ''
        )
        + f'. The longest host-thread hold was {verdict["longest_hold"] * 1000:.1f} ms (limit 100 ms), and '
        f'{verdict["longest_hold_30s"] * 1000:.1f} ms for 30-second filters (limit 250 ms).'
    )


def sysctl(name):
    try:
        return subprocess.run(['sysctl', '-n', name], capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ''


def machine():
    """The machine in words: processor, cores, memory and macOS version."""
    cpu = sysctl('machdep.cpu.brand_string') or platform.machine()
    memory = sysctl('hw.memsize')
    gigabytes = f', {round(int(memory) / 2**30)} GB' if memory.isdigit() else ''
    version = platform.mac_ver()[0] or platform.release()
    return f'a GitHub-hosted Mac ({cpu}, {os.cpu_count()} cores{gigabytes}, macOS {version})'


def summary_markdown(verdict, results, text):
    lines = [
        '## Loading responsiveness (REL-44)',
        '',
        '**Qualified.**' if verdict['qualified'] else '**Not qualified.** ' + '; '.join(verdict['problems']) + '.',
        '',
        '| Run | Result | Passed | Failed | Not qualified | Reported only |',
        '| --- | --- | ---: | ---: | ---: | ---: |',
    ]
    for name, kind, records, code in results:
        entries = (records or {}).get('entries') or {}
        result = (records or {}).get('result', 'no records')
        if exit_problem(name, code, result):
            result += f', exit {code}'
        lines.append(
            f'| {name} {kind} | {result} | {entries.get("passed", "-")} | '
            f'{entries.get("failed", "-")} | {entries.get("not_qualified", "-")} | '
            f'{entries.get("reported_only", "-")} |'
        )
    if verdict.get('retried_cases'):
        lines += [
            '',
            'Passed only after a run that did not (investigate one that recurs for the same workload):',
            '',
            '| Run | Filter | Entry | Earlier runs |',
            '| --- | --- | --- | --- |',
        ]
        lines += [
            f'| {c["run"]} | {c["workload"]} | {c["entry"]} | '
            + '; '.join(f'{e["verdict"]}: {e["why"]}'.replace('|', '/') for e in c['earlier'])
            + ' |'
            for c in verdict['retried_cases']
        ]
    if text:
        lines += ['', 'For the release notes:', '', text]
    return '\n'.join(lines) + '\n'


def qualify(archive, identifier, work, cmake, output, run_url, jobs=None):
    build_dir, manifest, _ = configured(archive, identifier, work, cmake, jobs)
    subprocess.run(
        [cmake, '--build', str(build_dir), '--config', 'Release', *parallel(jobs), '--target', *TARGETS], check=True
    )
    output.mkdir(parents=True, exist_ok=True)
    results = []
    # One at a time and nothing else running: the timings judge a quiet machine.
    for name, kind, tool, flags in RUNS:
        folder = work / f'{name.lower()}-{kind}'
        command = [str(build_dir / tool), '--load-timing', str(folder), *flags]
        print(f'::group::{name} {kind}: {" ".join(command)}', flush=True)
        # Its exit code says passed (0), failed or not qualified (77), and
        # the records say which entries. judge() requires both: a run that
        # wrote passing records and then crashed has not passed.
        # As in CTest, give each process a private log. The harness reads
        # the preparation stages from it after each timed call (PERF-75).
        env = dict(os.environ, CONVOLVER_LOG=str(folder / 'convolver.log'))
        try:
            code = subprocess.run(command, check=False, timeout=RUN_TIMEOUT, env=env).returncode
        except subprocess.TimeoutExpired:
            code = None
            print(f'::endgroup::\n{name} {kind}: stopped after {RUN_TIMEOUT} s', flush=True)
        else:
            print('::endgroup::', flush=True)
        path = folder / f'{name}-load-timing.json'
        # A run stopped part-way may have left an earlier run's or truncated records: none.
        records = None
        if path.is_file() and code is not None:
            try:
                records = json.loads(path.read_text(encoding='utf-8'))
            except (OSError, ValueError) as exc:
                print(f'{name} {kind}: unreadable load-timing records ({exc})', flush=True)
        if records is not None:
            shutil.copy(path, output / f'{name}-{kind}-load-timing.json')
        print(f'{name} {kind}: exit {code}, {(records or {}).get("result", "no records")}', flush=True)
        results.append((name, kind, records, code))
    verdict = judge(results)
    text = notes_text(verdict, machine(), run_url) if verdict['qualified'] else ''
    verdict.update(
        {
            'schema': 1,
            'source_commit': manifest['source_commit'],
            'machine': machine(),
            'run': run_url,
            'text': text,
        }
    )
    (output / 'qualification.json').write_text(json.dumps(verdict, indent=2) + '\n', encoding='utf-8')
    markdown = summary_markdown(verdict, results, text)
    (output / 'qualification.md').write_text(markdown, encoding='utf-8')
    print(markdown)
    if os.environ.get('GITHUB_STEP_SUMMARY'):
        with Path(os.environ['GITHUB_STEP_SUMMARY']).open('a', encoding='utf-8') as summary:
            summary.write(markdown)
    for case in verdict['retried_cases']:
        print(
            f'::warning title=Passed only on a retry::{case["run"]}, {case["workload"]} {case["entry"]}: '
            + '; '.join(f'{e["verdict"]}: {e["why"]}' for e in case['earlier'])
            + '. Investigate it if it recurs for the same workload.'
        )
    if not verdict['qualified']:
        print(
            '::error title=Loading responsiveness not qualified::'
            + '; '.join(verdict['problems'])
            + '. The release needs the qualification from a named reference machine instead '
            '(docs/develop/releasing.md#responsiveness-qualification).'
        )
    return verdict['qualified']


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--archive', type=Path, required=True, help="the candidate run's Convolver-source.tar.gz")
    parser.add_argument('--platform', default='macos-arm64', help='the candidate whose configuration to build')
    parser.add_argument('--work', type=Path, required=True, help='a new folder to build in')
    parser.add_argument('--output', type=Path, required=True, help='where the records and the result go')
    parser.add_argument('--cmake', default='cmake')
    parser.add_argument('--run-url', required=True, help='this run, for the release notes')
    add_jobs_option(parser)
    args = parser.parse_args()
    if platform.system() != 'Darwin':
        parser.error('the qualification runs on macOS, where both formats are built')
    qualified = qualify(
        args.archive.resolve(),
        args.platform,
        args.work.resolve(),
        args.cmake,
        args.output.resolve(),
        args.run_url,
        args.jobs,
    )
    sys.exit(0 if qualified else 1)


if __name__ == '__main__':
    main()
