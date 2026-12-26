#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Formatter discovery accepts new stable releases without a hard-coded major."""

import contextlib
import importlib.util
import io
import os
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

spec = importlib.util.spec_from_file_location(
    'check_format', Path(__file__).resolve().parents[1] / 'scripts/check_format.py'
)
format_check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(format_check)


class FormatterTests(unittest.TestCase):
    def version_output(self, output):
        with patch.object(
            subprocess, 'run', return_value=subprocess.CompletedProcess(['clang-format', '--version'], 0, stdout=output)
        ):
            return format_check.major_version('clang-format')

    def test_accepts_future_stable_release(self):
        with patch.dict(os.environ, {'CLANG_FORMAT': '/tools/clang-format'}, clear=True), patch.object(
            format_check, 'major_version', return_value='99'
        ):
            self.assertEqual(format_check.find_clang_format(), '/tools/clang-format')

    def test_rejects_development_and_release_candidate_binaries(self):
        for suffix in ('git', '-rc1', 'rc2', 'dev'):
            with self.subTest(suffix=suffix):
                self.assertIsNone(self.version_output('clang-format version 99.0.0' + suffix))

    def test_recognises_stable_release_with_build_provenance(self):
        self.assertEqual(self.version_output('clang-format version 99.1.2 (https://llvm.org)'), '99')

    def test_explicit_invalid_binary_does_not_fall_back(self):
        with patch.dict(os.environ, {'CLANG_FORMAT': '/bad/formatter'}, clear=True), patch.object(
            format_check, 'major_version', return_value=None
        ), patch.object(format_check.shutil, 'which') as lookup:
            with self.assertRaises(SystemExit):
                format_check.find_clang_format()
            lookup.assert_not_called()

    def test_handles_missing_executable(self):
        with patch.object(subprocess, 'run', side_effect=FileNotFoundError):
            self.assertIsNone(format_check.major_version('/missing/clang-format'))


@unittest.skipIf(os.name == 'nt', 'the stand-in clang-format is a shell script')
class FixTests(unittest.TestCase):
    """--fix checks a clean tree in one clang-format run (the hook's usual
    case), names and reformats only the files that change, and exits 1 then."""

    def run_fix(self, unformatted, *, batch_fails=False):
        with tempfile.TemporaryDirectory(prefix='convolver-format-') as temporary:
            log = Path(temporary) / 'calls'
            fake = Path(temporary) / 'clang-format'
            # A stand-in clang-format: each call is logged; a dry run fails
            # when it is given a file named in UNFORMATTED.
            fake.write_text(
                '#!/bin/sh\n'
                f'echo "$*" >>"{log}"\n'
                'case "$1" in --version) echo "clang-format version 99.1.0"; exit 0 ;;\n'
                '  --dry-run) ;; *) exit 0 ;; esac\n'
                'if [ -n "$BATCH_FAILS" ] && [ $# -gt 3 ]; then echo "too many files" >&2; exit 1; fi\n'
                'rc=0\n'
                'for f; do case " $UNFORMATTED " in *" $f "*) '
                'echo "$f:1:1: error: not formatted" >&2; rc=1 ;; esac; done\n'
                'exit $rc\n',
                encoding='utf-8',
            )
            fake.chmod(0o755)
            files = ['a.cpp', 'b.cpp', 'c.hpp']
            out = io.StringIO()
            environment = {'UNFORMATTED': ' '.join(unformatted), 'BATCH_FAILS': '1' if batch_fails else ''}
            with patch.dict(os.environ, environment), patch.object(
                format_check, 'find_clang_format', return_value=str(fake)
            ), patch.object(format_check, 'sources', return_value=files), contextlib.redirect_stdout(out):
                status = format_check.main(['--fix'])
            calls = log.read_text(encoding='utf-8').splitlines()
        return status, out.getvalue(), [call for call in calls if call != '--version']

    def test_a_clean_tree_takes_one_run(self):
        status, out, calls = self.run_fix([])
        self.assertEqual(status, 0)
        self.assertIn('3 files already formatted', out)
        self.assertEqual(calls, ['--dry-run --Werror a.cpp b.cpp c.hpp'])

    def test_only_the_files_that_change_are_named_and_reformatted(self):
        status, out, calls = self.run_fix(['b.cpp'])
        self.assertEqual(status, 1)
        self.assertIn('reformatted 1 of 3 files:\n  b.cpp\n', out)
        self.assertEqual(calls[-1], '-i b.cpp')
        self.assertEqual(calls, ['--dry-run --Werror a.cpp b.cpp c.hpp', '-i b.cpp'])

    def test_multiple_unformatted_files_are_found_in_one_dry_run(self):
        status, out, calls = self.run_fix(['a.cpp', 'c.hpp'])
        self.assertEqual(status, 1)
        self.assertIn('reformatted 2 of 3 files:\n  a.cpp\n  c.hpp\n', out)
        self.assertEqual(calls, ['--dry-run --Werror a.cpp b.cpp c.hpp', '-i a.cpp c.hpp'])

    def test_a_batch_that_fails_for_no_single_file_says_so(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            status, out, calls = self.run_fix([], batch_fails=True)
        self.assertEqual(status, 1)
        self.assertIn('too many files', err.getvalue())
        self.assertIn('each file passed individually', err.getvalue())
        self.assertIn('Nothing was reformatted', out)
        self.assertFalse([call for call in calls if call.startswith('-i')], calls)


class ParallelTests(unittest.TestCase):
    def setUp(self):
        self.files = [f'{letter}.cpp' for letter in 'abcdefghi']

    def run_check(self, *args, dirty=(), fail_first=False):
        calls = []
        fixes = []

        def run(cmd, **kwargs):
            if cmd[1] == '--version':
                return subprocess.CompletedProcess(cmd, 0)
            if cmd[1] == '-i':
                fixes.append(cmd[2:])
                return subprocess.CompletedProcess(cmd, 0)
            self.assertEqual(cmd[1:3], ['--dry-run', '--Werror'])
            self.assertEqual(kwargs.get('encoding'), 'utf-8')
            self.assertEqual(kwargs.get('errors'), 'replace')
            names = cmd[3:]
            calls.append(names)
            if fail_first and len(names) > 1 and names[0] == 'a.cpp':
                return subprocess.CompletedProcess(cmd, 1, stderr='batch failed\n')
            stderr = ''.join(f'{name}:2:3: error: format → here\n' for name in names if name in dirty)
            return subprocess.CompletedProcess(cmd, int(bool(stderr)), stderr=stderr)

        out, err = io.StringIO(), io.StringIO()
        with patch.object(os, 'cpu_count', return_value=2), patch.object(
            format_check, 'find_clang_format', return_value='clang-format'
        ), patch.object(format_check, 'sources', return_value=self.files), patch.object(
            subprocess, 'run', side_effect=run
        ), contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = format_check.main(list(args))
        self.assertCountEqual([group for group in calls if len(group) > 1], [self.files[:5], self.files[5:]])
        return status, out.getvalue(), err.getvalue(), fixes, [group[0] for group in calls if len(group) == 1]

    def test_clean_chunks_in_both_modes(self):
        for args in ([], ['--fix']):
            with self.subTest(args=args):
                status, _, err, fixes, retries = self.run_check(*args)
                self.assertEqual((status, err, fixes, retries), (0, '', [], []))

    def test_fix_across_chunks_needs_no_retries_for_named_files(self):
        dirty = ['a.cpp', 'e.cpp', 'i.cpp']
        status, _, err, fixes, retries = self.run_check('--fix', dirty=dirty)
        self.assertEqual((status, err, fixes, retries), (1, '', [dirty], []))

    def test_unresolved_batch_is_reported_alongside_dirty_files(self):
        status, _, err, fixes, retries = self.run_check('--fix', dirty=['i.cpp'], fail_first=True)
        self.assertEqual((status, fixes, retries), (1, [['i.cpp']], self.files[:5]))
        self.assertIn('batch failed', err)
        self.assertIn('a.cpp', err)

    def test_recovered_files_keep_source_order(self):
        dirty = ['b.cpp', 'h.cpp']
        status, out, err, fixes, retries = self.run_check('--fix', dirty=dirty, fail_first=True)
        self.assertEqual((status, err, fixes, retries), (1, '', [dirty], self.files[:5]))
        self.assertIn('  b.cpp\n  h.cpp\n', out)

    def test_check_prints_diagnostics_in_chunk_order_without_editing(self):
        status, _, err, fixes, retries = self.run_check(dirty=['h.cpp', 'b.cpp'])
        self.assertEqual((status, fixes, retries), (1, [], []))
        self.assertTrue(err.startswith('b.cpp:2:3: error: format → here\nh.cpp:2:3: error: format → here\n'), err)

    def test_only_error_locations_identify_files_including_windows_paths(self):
        names = ['a.cpp', 'b.cpp', 'C:/src/c.cpp']
        stderr = 'a.cpp: unrelated\nb.cpp:1:1: warning: note\nC:\\src\\c.cpp:1:2: error: format\n'
        self.assertEqual(format_check.unformatted_from_stderr(names, stderr), [names[-1]])


if __name__ == '__main__':
    unittest.main()
