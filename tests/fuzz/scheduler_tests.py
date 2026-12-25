# SPDX-License-Identifier: GPL-2.0-or-later
"""The fuzz scheduler's failure paths (CI-15), and the overnight corpus's
merge and bound (CI-109), with stand-in fuzzers.

scripts/fuzz_campaigns.sh runs the fuzz workflow's campaigns side by side
(CI-12). A successful CI run shows only that passing campaigns pass; these
tests check that a failing campaign, a campaign that never records its exit
status (even with a stale status file from an earlier run) and a missing
fuzzer fail the step, that the other campaigns still run, and that no more
campaigns run at once than the limit. scripts/fuzz_keep_corpus.sh keeps
what the overnight campaigns found: the tests check that it keeps the merged
corpus within its bound by dropping the largest inputs, and that a failed
merge or a missing corpus leaves the kept corpus as it was and fails the
step. Each stand-in is a small shell script named like a fuzz target;
nothing is compiled.
"""

import os
import shutil
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / 'scripts/fuzz_campaigns.sh'
KEEP = ROOT / 'scripts/fuzz_keep_corpus.sh'
TARGETS = ('alpha', 'beta', 'gamma', 'delta')

# Each stand-in notes its arguments, marks itself running for SLEEP seconds,
# notes how many campaigns were running then, and ends as BEHAVIOUR says.
STAND_IN = r"""#!/usr/bin/env bash
name=$(basename "$0")
printf '%s\n' "$@" > "$RECORD/$name.args"
printf '%s\n' "${ASAN_OPTIONS-unset}" > "$RECORD/$name.asan"
mkdir "$RECORD/running/$name"
ls "$RECORD/running" | wc -l >> "$RECORD/concurrency"
sleep "${SLEEP:-0}"
rmdir "$RECORD/running/$name"
echo "#2 DONE   cov: 1 ft: 1 corp: 1/1b"
echo "Done 2 runs in 0 second(s)"
case "$BEHAVIOUR" in
  fail) echo "==1==ERROR: AddressSanitizer: stand-in finding"; exit 1 ;;
  # The subshell that would record the exit status dies first, as when the
  # runner kills it.
  kill-recorder) kill -9 "$PPID"; exit 0 ;;
esac
exit 0
"""


def bash_supports_wait_n():
    bash = shutil.which('bash')
    if os.name != 'posix' or not bash:
        return False
    version = subprocess.run(
        [bash, '-c', 'echo "${BASH_VERSINFO[0]} ${BASH_VERSINFO[1]}"'], capture_output=True, text=True, check=False
    ).stdout.split()
    return len(version) == 2 and (int(version[0]), int(version[1])) >= (4, 3)


@unittest.skipUnless(bash_supports_wait_n(), 'needs bash 4.3 or later (macOS: install a newer bash)')
class SchedulerTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='convolver-fuzz-scheduler-')
        self.root = Path(self.temporary.name)
        self.source = self.root / 'source'
        self.build = self.root / 'build'
        self.output = self.root / 'out'
        self.record = self.root / 'record'
        (self.record / 'running').mkdir(parents=True)
        self.build.mkdir()
        for target in TARGETS:
            for kind in ('seeds', 'regressions'):
                folder = self.source / 'tests/fuzz' / kind / target
                folder.mkdir(parents=True)
                (folder / 'input').write_text(target, encoding='utf-8')
            self.stand_in(target)

    def tearDown(self):
        self.temporary.cleanup()

    def stand_in(self, target, behaviour='pass'):
        program = self.build / ('fuzz_' + target)
        text = STAND_IN.replace('"$BEHAVIOUR"', '"' + behaviour + '"')
        program.write_text(text, encoding='utf-8')
        program.chmod(program.stat().st_mode | stat.S_IXUSR)

    def run_scheduler(self, *arguments, jobs='2', sleep='0', targets=TARGETS, path=None, asan=None):
        command = [
            'bash',
            str(SCRIPT),
            '--build',
            str(self.build),
            '--output',
            str(self.output),
            '--source',
            str(self.source),
            '--seconds',
            '7',
        ]
        if jobs is not None:
            command += ['--jobs', jobs]
        command += list(arguments) + list(targets)
        environment = dict(os.environ, RECORD=str(self.record), SLEEP=sleep)
        environment.pop('ASAN_OPTIONS', None)
        if asan is not None:
            environment['ASAN_OPTIONS'] = asan
        if path:
            environment['PATH'] = path
        return subprocess.run(command, capture_output=True, text=True, env=environment, timeout=120, check=False)

    def concurrency(self):
        return [int(line) for line in (self.record / 'concurrency').read_text(encoding='utf-8').split()]

    def test_all_pass(self):
        result = self.run_scheduler()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for target in TARGETS:
            self.assertIn(f'== fuzz_{target} exited with 0', result.stdout)
            self.assertIn('Done 2 runs', (self.output / f'{target}.log').read_text(encoding='utf-8'))
            self.assertEqual((self.output / 'corpus' / target / 'input').read_text(encoding='utf-8'), target)
        # The arguments the workflow has always passed, with the time budget.
        self.assertEqual(
            (self.record / 'fuzz_alpha.args').read_text(encoding='utf-8').splitlines(),
            [
                str(self.output / 'corpus/alpha'),
                str(self.source / 'tests/fuzz/regressions/alpha'),
                '-max_total_time=7',
                '-max_len=65536',
                '-timeout=2',
                '-rss_limit_mb=512',
                f'-artifact_prefix={self.output}/alpha-',
            ],
        )
        # A quarantine small enough that ASan's own bookkeeping cannot reach
        # the memory limit (CI-137).
        self.assertEqual(self.asan_options('fuzz_alpha.asan'), 'quarantine_size_mb=64')

    def asan_options(self, name):
        return (self.record / name).read_text(encoding='utf-8').strip()

    def test_callers_asan_options_come_last(self):
        result = self.run_scheduler(asan='quarantine_size_mb=16:detect_leaks=0')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        # ASan reads its options in order, so the caller's own win.
        self.assertEqual(
            self.asan_options('fuzz_alpha.asan'), 'quarantine_size_mb=64:quarantine_size_mb=16:detect_leaks=0'
        )

    def test_failing_campaign_fails_the_step(self):
        self.stand_in('beta', 'fail')
        result = self.run_scheduler()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('== fuzz_beta exited with 1', result.stdout)
        self.assertIn('stand-in finding', result.stdout)
        # The others still ran to the end and are reported.
        for target in ('alpha', 'gamma', 'delta'):
            self.assertIn(f'== fuzz_{target} exited with 0', result.stdout)

    def test_last_campaign_failing_fails_the_step(self):
        self.stand_in('delta', 'fail')
        result = self.run_scheduler(jobs='1')
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('== fuzz_delta exited with 1', result.stdout)

    def test_missing_status_file_fails_the_step(self):
        self.stand_in('gamma', 'kill-recorder')
        result = self.run_scheduler()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('== fuzz_gamma left no exit status', result.stdout)
        self.assertFalse((self.output / 'gamma.status').exists())
        for target in ('alpha', 'beta', 'delta'):
            self.assertIn(f'== fuzz_{target} exited with 0', result.stdout)

    def test_stale_status_file_is_not_reused(self):
        (self.output).mkdir()
        (self.output / 'gamma.status').write_text('0\n', encoding='utf-8')
        self.stand_in('gamma', 'kill-recorder')
        result = self.run_scheduler()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('== fuzz_gamma left no exit status', result.stdout)

    def test_missing_fuzzer_fails_the_step(self):
        (self.build / 'fuzz_alpha').unlink()
        result = self.run_scheduler()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('== fuzz_alpha exited with 127', result.stdout)

    def test_missing_seed_folder_stops_before_any_campaign(self):
        shutil.rmtree(self.source / 'tests/fuzz/seeds/delta')
        result = self.run_scheduler()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('no seed folder', result.stderr)
        self.assertFalse((self.record / 'concurrency').exists())

    def test_concurrency_limit(self):
        # Each campaign runs for a second, long enough for the limit to be
        # reached; more than the limit at once would show in the record.
        for jobs in ('1', '2', '3'):
            with self.subTest(jobs=jobs):
                (self.record / 'concurrency').unlink(missing_ok=True)
                result = self.run_scheduler(jobs=jobs, sleep='1')
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn(f'Running {jobs} campaigns at a time', result.stdout)
                counts = self.concurrency()
                self.assertEqual(len(counts), len(TARGETS))
                self.assertLessEqual(max(counts), int(jobs))
                self.assertEqual(max(counts), int(jobs), 'the limit was never reached')

    def test_default_limit_is_at_least_one(self):
        result = self.run_scheduler(jobs=None)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertRegex(result.stdout, r'Running [1-9][0-9]* campaigns at a time')

    def test_default_limit_sources(self):
        # Stand-ins for lscpu, sysctl and getconf, first on PATH. lscpu's
        # parsable output lists one line per hardware thread: 4 threads on
        # 2 cores give 2 campaigns at a time, as on GitHub's Linux runner.
        lscpu_two_cores = 'printf "# CORE,SOCKET\\n0,0\\n0,0\\n1,0\\n1,0\\n"'
        cases = (
            ({'lscpu': lscpu_two_cores}, 'Running 2 campaigns', '2 physical cores (lscpu)'),
            ({'sysctl': 'echo 3'}, 'Running 3 campaigns', '3 physical cores (sysctl)'),
            ({'getconf': 'echo 5'}, 'Running 5 campaigns', '5 CPUs (getconf'),
            ({}, 'Running 1 campaigns', 'no CPU count found'),
        )
        for working, running, described in cases:
            with self.subTest(described=described):
                tools = self.root / 'tools'
                shutil.rmtree(tools, ignore_errors=True)
                tools.mkdir()
                for tool in ('lscpu', 'sysctl', 'getconf'):
                    program = tools / tool
                    program.write_text('#!/bin/sh\n' + working.get(tool, 'exit 1') + '\n', encoding='utf-8')
                    program.chmod(0o755)
                result = self.run_scheduler(jobs=None, path=f'{tools}{os.pathsep}{os.environ["PATH"]}')
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn(running + ' at a time', result.stdout)
                self.assertIn(described, result.stdout)

    def test_rejects_bad_numbers(self):
        for option, value in (('--jobs', '0'), ('--jobs', 'two'), ('--seconds', '-5'), ('--seconds', '')):
            with self.subTest(option=option, value=value):
                command = ['bash', str(SCRIPT), '--source', str(self.source), option, value, 'alpha']
                result = subprocess.run(command, capture_output=True, text=True, timeout=30, cwd=self.root, check=False)
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertFalse((self.record / 'concurrency').exists())


# A stand-in for libFuzzer's -merge=1 OUT IN: copies each input of IN into
# OUT, named by its checksum as libFuzzer names merged inputs by their SHA-1,
# so equal inputs merge into one; or fails, as MERGE says.
MERGE_STAND_IN = r"""#!/usr/bin/env bash
printf '%s\n' "$@" > "$RECORD/$(basename "$0").merge-args"
printf '%s\n' "${ASAN_OPTIONS-unset}" > "$RECORD/$(basename "$0").merge-asan"
if [ "$MERGE" = fail ]; then
  echo "==1==ERROR: stand-in merge failure"
  exit 1
fi
out=
in=
for argument; do
  case $argument in
    -*) ;;
    *) if [ -z "$out" ]; then out=$argument; else in=$argument; fi ;;
  esac
done
for file in "$in"/*; do
  cp "$file" "$out/$(cksum < "$file" | cut -d' ' -f1)"
done
"""


@unittest.skipUnless(bash_supports_wait_n(), 'needs bash 4.3 or later (macOS: install a newer bash)')
class KeepCorpusTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='convolver-fuzz-keep-')
        self.root = Path(self.temporary.name)
        self.build = self.root / 'build'
        self.output = self.root / 'out'
        self.kept = self.root / 'kept'
        self.record = self.root / 'record'
        for folder in (self.build, self.record):
            folder.mkdir()
        for target in ('alpha', 'beta'):
            program = self.build / ('fuzz_' + target)
            program.write_text(MERGE_STAND_IN, encoding='utf-8')
            program.chmod(program.stat().st_mode | stat.S_IXUSR)

    def tearDown(self):
        self.temporary.cleanup()

    def corpus(self, target, inputs):
        folder = self.output / 'corpus' / target
        folder.mkdir(parents=True, exist_ok=True)
        for name, size in inputs.items():
            (folder / name).write_bytes(name.encode()[:1] * size)

    def keep(self, *targets, max_kib='4', merge='pass', asan=None):
        command = ['bash', str(KEEP), '--build', str(self.build), '--output', str(self.output)]
        command += ['--kept', str(self.kept), '--max-kib', max_kib, *targets]
        environment = dict(os.environ, RECORD=str(self.record), MERGE=merge)
        environment.pop('ASAN_OPTIONS', None)
        if asan is not None:
            environment['ASAN_OPTIONS'] = asan
        return subprocess.run(command, capture_output=True, text=True, env=environment, timeout=60, check=False)

    def kept_sizes(self, target):
        return sorted(path.stat().st_size for path in (self.kept / target).iterdir())

    def test_keeps_the_merged_corpus(self):
        self.corpus('alpha', {'a': 100, 'b': 200})
        self.corpus('beta', {'c': 300})
        result = self.keep('alpha', 'beta')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.kept_sizes('alpha'), [100, 200])
        self.assertEqual(self.kept_sizes('beta'), [300])
        self.assertIn('alpha: kept 2 inputs, 1 KiB (bound 4 KiB)', result.stdout)
        self.assertNotIn('::warning', result.stdout)
        self.assertFalse((self.kept / 'alpha.merging').exists())
        # The campaigns' limits, then the merged folder before the corpus.
        self.assertEqual(
            (self.record / 'fuzz_alpha.merge-args').read_text(encoding='utf-8').splitlines(),
            [
                '-merge=1',
                '-max_len=65536',
                '-timeout=2',
                '-rss_limit_mb=512',
                str(self.kept / 'alpha.merging'),
                str(self.output / 'corpus/alpha'),
            ],
        )
        self.assertEqual(
            (self.record / 'fuzz_alpha.merge-asan').read_text(encoding='utf-8').strip(), 'quarantine_size_mb=64'
        )

    def test_merge_puts_callers_asan_options_last(self):
        self.corpus('alpha', {'a': 10})
        result = self.keep('alpha', asan='quarantine_size_mb=16')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(
            (self.record / 'fuzz_alpha.merge-asan').read_text(encoding='utf-8').strip(),
            'quarantine_size_mb=64:quarantine_size_mb=16',
        )

    def test_drops_the_largest_inputs_to_fit_the_bound(self):
        self.corpus('alpha', {'a': 1000, 'b': 2000, 'c': 1500, 'd': 3000})
        result = self.keep('alpha', max_kib='4')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.kept_sizes('alpha'), [1000, 1500])
        self.assertIn('::warning title=Fuzz corpus over its bound::alpha: kept 2 inputs, 3 KiB', result.stdout)
        self.assertIn('dropped the 2 largest to stay within 4 KiB', result.stdout)

    def test_replaces_the_previous_night(self):
        (self.kept / 'alpha').mkdir(parents=True)
        (self.kept / 'alpha' / 'old').write_text('old', encoding='utf-8')
        self.corpus('alpha', {'a': 10})
        result = self.keep('alpha')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.kept_sizes('alpha'), [10])

    def test_failed_merge_leaves_the_kept_corpus_and_fails(self):
        (self.kept / 'alpha').mkdir(parents=True)
        (self.kept / 'alpha' / 'old').write_text('old', encoding='utf-8')
        self.corpus('alpha', {'a': 10})
        result = self.keep('alpha', merge='fail')
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('alpha: the merge failed, so the kept corpus is unchanged', result.stderr)
        self.assertIn('stand-in merge failure', result.stderr)
        self.assertEqual([path.name for path in (self.kept / 'alpha').iterdir()], ['old'])
        self.assertFalse((self.kept / 'alpha.merging').exists())

    def test_missing_corpus_fails_after_keeping_the_others(self):
        self.corpus('beta', {'c': 10})
        result = self.keep('alpha', 'beta')
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('alpha: no corpus folder', result.stderr)
        self.assertEqual(self.kept_sizes('beta'), [10])

    def test_rejects_bad_arguments(self):
        for arguments in (['--max-kib', '0', 'alpha'], ['--max-kib', 'many', 'alpha'], []):
            with self.subTest(arguments=arguments):
                command = ['bash', str(KEEP), '--output', str(self.output), '--kept', str(self.kept), *arguments]
                result = subprocess.run(command, capture_output=True, text=True, timeout=30, check=False)
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertFalse(self.kept.exists())


if __name__ == '__main__':
    unittest.main()
