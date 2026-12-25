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
        status, out, calls = self.run_fix([], batch_fails=True)
        self.assertEqual(status, 1)
        self.assertIn('failed when given all 3 files at once, but not for any one of them', out)
        self.assertFalse([call for call in calls if call.startswith('-i')], calls)


if __name__ == '__main__':
    unittest.main()
