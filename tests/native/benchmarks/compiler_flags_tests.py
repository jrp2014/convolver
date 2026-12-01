#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for compiler_flags.py's flag comparison (PERF-65) without a build.

The comparison runs by hand on GitHub's runners (workloads.yml, "flags"),
so these check what it reads and writes: the engine tests' worst oracle
error, the variants it builds, and a summary that names a failed oracle.
"""

import importlib.util
import pathlib
import sys
import unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location('compiler_flags', HERE / 'compiler_flags.py')
flags = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(flags)

# convolver_engine_tests' report (tests/native/engine_tests.cpp), each line cut short.
REPORT = (
    'Worst error against the double oracle, relative to the output peak, by group of cases and kernel set:\n'
    '  layouts, baseline                             2.52e-07 of peak (2.12 float epsilons); 7.3e-06 absolute\n'
    '  overall: layouts, AVX2+FMA                    3.19e-07 of peak (2.67 float epsilons); 8.07e-07 absolute\n'
    '  largest absolute: layouts, baseline           2.52e-07 of peak (2.12 float epsilons); 7.3e-06 absolute\n'
)


def row(variant, workload, ns, p99, number=1):
    return {
        'variant': variant,
        'round': str(number),
        'workload': workload,
        'ns_per_frame': str(ns),
        'p99_us': str(p99),
        'backend': 'PFFFT',
        'kernels': 'AVX2+FMA',
        'machine': 'test machine',
    }


class Oracle(unittest.TestCase):
    def test_reads_the_overall_worst_error_and_its_case(self):
        found = flags.ORACLE.search(REPORT)
        self.assertEqual((found.group(1), float(found.group(2))), ('layouts, AVX2+FMA', 3.19e-07))


class Variants(unittest.TestCase):
    def test_options(self):
        source = pathlib.Path('/source')
        self.assertEqual(
            flags.parse_variant('O3-lto=-O3 -DNDEBUG|lto', source),
            {'name': 'O3-lto', 'flags': '-O3 -DNDEBUG', 'source': source, 'lto': True, 'avx2': True},
        )
        self.assertFalse(flags.parse_variant('O3-baseline=-O3|baseline', source)['avx2'])
        self.assertFalse(flags.parse_variant('O3=-O3', source, no_avx2=True)['avx2'])
        with self.assertRaisesRegex(ValueError, 'unknown variant option pgo'):
            flags.parse_variant('O3=-O3|pgo', source)

    def test_callback_defaults_are_portable(self):
        """The callback comparison builds only settings a release may use (REL-29)."""
        sys.path.insert(0, str(HERE.parents[2] / 'scripts/release'))
        import verify_artifact

        for spec in flags.PORTABLE_VARIANTS + flags.MSVC_VARIANTS:
            variant = flags.parse_variant(spec, pathlib.Path())
            build = {'configuration': 'Release', 'flags': variant['flags'], 'compile_options': {}}
            verify_artifact.check_build_flags(build)

    def test_callback_workloads_exist(self):
        cases = flags.callback_cases(flags.CALLBACK_WORKLOADS)
        self.assertEqual([c['workload'] for c in cases], list(flags.CALLBACK_WORKLOADS))
        self.assertEqual({c['rate'] for c in cases}, {48000})
        with self.assertRaises(SystemExit):
            flags.callback_cases(['no such workload'])


class Summary(unittest.TestCase):
    def test_medians_speed_against_the_base_and_oracle_verdicts(self):
        rows = [
            row('O2', 'stereo correction', ns, p99, n)
            for n, (ns, p99) in enumerate([(120, 30), (100, 20), (110, 25)], 1)
        ]
        rows += [row('O3', 'stereo correction', ns, 10, n) for n, ns in enumerate([100, 80, 90], 1)]
        names = {'O2': ('-O2 -DNDEBUG', 'GNU 15.2.0'), 'O3': ('-O3 -DNDEBUG', 'GNU 15.2.0')}
        oracles = {'O2': (True, 3.19e-07, 'layouts, AVX2+FMA'), 'O3': (False, 2e-05, 'layouts, baseline')}
        out = flags.callback_summary(rows, oracles, names, 'O3', 'runner')
        self.assertIn('| O2 | GNU 15.2.0 | `-O2 -DNDEBUG` |', out)
        self.assertIn('| stereo correction | 110.0 (0.818×) | 25.0 | 90.0 (1.000×) | 10.0 |', out)
        self.assertIn('| O2 | pass | 3.19e-07 | layouts, AVX2+FMA |', out)
        self.assertIn('| O3 | FAIL | 2e-05 | layouts, baseline |', out)
        self.assertIn('rounds: 3', out)


if __name__ == '__main__':
    unittest.main()
