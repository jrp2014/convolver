#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for scripts/check_false_warnings.py (CI-107): which workarounds it
finds, and how it reads a build log, without building anything."""

import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('check_false_warnings', ROOT / 'scripts' / 'check_false_warnings.py')
check = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(check)

GUARDED = """\
// GCC wrongly warns here.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void f();
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
"""
UNGUARDED = """\
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic pop
"""


class Workarounds(unittest.TestCase):
    def test_finds_only_guarded_pragmas(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'tests' / 'native').mkdir(parents=True)
            (root / 'tests' / 'native' / 'a_tests.cpp').write_text(GUARDED, encoding='utf-8')
            (root / 'tests' / 'native' / 'b.hpp').write_text(UNGUARDED, encoding='utf-8')
            (root / 'tests' / 'native' / 'notes.txt').write_text(GUARDED, encoding='utf-8')
            self.assertEqual(check.workarounds(root), [('tests/native/a_tests.cpp', 4, '-Wmismatched-new-delete')])

    def test_the_repository_has_some(self):
        found = check.workarounds()
        self.assertTrue(found)
        self.assertTrue(all(warning.startswith('-W') for _, _, warning in found))


LOG = """\
[3/9] Building CXX object CMakeFiles/convolver_engine_tests.dir/tests/native/engine_tests.cpp.o
/src/tests/native/engine_tests.cpp:49:14: warning: 'void free(void*)' called on pointer returned \
from a mismatched allocation function [-Wmismatched-new-delete]
   49 |     std::free(p);
[4/9] Building CXX object CMakeFiles/convolver_host_lifecycle_tests.dir/tests/native/host_lifecycle_tests.cpp.o
In member function 'void Fake::create(const Host&, bool)',
    inlined from 'void run()' at /src/tests/native/host_lifecycle_tests.cpp:61:24:
/usr/include/c++/15/optional:301:9: warning: '*this.filter_' may be used uninitialized [-Wmaybe-uninitialized]
/usr/include/c++/15/optional:12:3: note: declared here
/usr/include/c++/15/bits/stl_algobase.h:9:1: warning: array subscript is above bounds [-Warray-bounds=]
"""


class Reading(unittest.TestCase):
    def test_warning_in_the_file(self):
        self.assertTrue(check.given(LOG, 'tests/native/engine_tests.cpp', '-Wmismatched-new-delete'))
        self.assertFalse(check.given(LOG, 'tests/native/engine_tests.cpp', '-Wshadow'))
        self.assertFalse(check.given(LOG, 'tests/native/io_tests.cpp', '-Wmismatched-new-delete'))

    def test_warning_in_a_header_inlined_from_the_file(self):
        self.assertTrue(check.given(LOG, 'tests/native/host_lifecycle_tests.cpp', '-Wmaybe-uninitialized'))
        # The context of one warning is not lent to the next.
        self.assertFalse(check.given(LOG, 'tests/native/host_lifecycle_tests.cpp', '-Warray-bounds'))

    def test_long_inlining_chain(self):
        chain = ''.join(
            f"    inlined from 'void step{i}()' at /usr/include/c++/15/bits/x.h:{i}:1:\n" for i in range(20)
        )
        log = (
            'In file included from /usr/include/c++/15/vector:66,\n'
            '                 from /src/tests/native/io_tests.cpp:5:\n'
            "In static member function 'static void f()',\n"
            "    inlined from 'void g()' at /src/tests/native/io_tests.cpp:61:24:\n"
            + chain
            + "/usr/include/c++/15/new:9:1: warning: 'free' called on pointer [-Wmismatched-new-delete]\n"
        )
        self.assertTrue(check.given(log, 'tests/native/io_tests.cpp', '-Wmismatched-new-delete'))
        self.assertFalse(check.given(log, 'tests/native/engine_tests.cpp', '-Wmismatched-new-delete'))

    def test_verdicts(self):
        found = [
            ('tests/native/engine_tests.cpp', 46, '-Wmismatched-new-delete'),
            ('tests/native/io_tests.cpp', 59, '-Wmismatched-new-delete'),
            ('tests/native/state_tests.cpp', 86, '-Wmismatched-new-delete'),
            ('tests/native/replaced_allocation.hpp', 22, '-Wmismatched-new-delete'),
        ]
        logs = {'Debug': '', 'Release': LOG + 'Building CXX object x/tests/native/io_tests.cpp.o\n'}
        self.assertEqual(
            check.verdicts(found, logs),
            [
                ('tests/native/engine_tests.cpp', 46, '-Wmismatched-new-delete', ['Release']),
                ('tests/native/io_tests.cpp', 59, '-Wmismatched-new-delete', []),
                ('tests/native/state_tests.cpp', 86, '-Wmismatched-new-delete', None),
                ('tests/native/replaced_allocation.hpp', 22, '-Wmismatched-new-delete', []),
            ],
        )

    def test_report_warns_only_where_no_longer_given(self):
        results = [
            ('a.cpp', 1, '-Wx', ['Debug']),
            ('b.cpp', 2, '-Wy', []),
            ('c.cpp', 3, '-Wz', None),
        ]
        text = check.report(results, 'g++ 15')
        self.assertIn('| a.cpp:1 | `-Wx` | Debug |', text)
        self.assertIn('| b.cpp:2 | `-Wy` | **no** |', text)
        self.assertIn('| c.cpp:3 | `-Wz` | not built here |', text)

    def test_nested_ifdef_inside_guard_keeps_later_pragmas(self):
        nested = """\
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#if defined(__x86_64__)
#pragma GCC diagnostic ignored "-Warray-bounds"
#endif
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#endif
"""
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'portable').mkdir()
            (root / 'portable' / 'a.cpp').write_text(nested, encoding='utf-8')
            self.assertEqual(
                check.workarounds(root),
                [
                    ('portable/a.cpp', 3, '-Warray-bounds'),
                    ('portable/a.cpp', 5, '-Wstringop-overflow'),
                ],
            )

    def test_relative_path_and_obj_extension(self):
        log = (
            '[1/2] Building CXX object CMakeFiles/t.dir/portable/a.cpp.obj\n'
            'portable/a.cpp:10:5: warning: bogus [-Warray-bounds]\n'
        )
        self.assertTrue(check.given(log, 'portable/a.cpp', '-Warray-bounds'))
        self.assertEqual(
            check.verdicts([('portable/a.cpp', 10, '-Warray-bounds')], {'Release': log}),
            [('portable/a.cpp', 10, '-Warray-bounds', ['Release'])],
        )


if __name__ == '__main__':
    unittest.main()
