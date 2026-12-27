#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs one unittest file's tests side by side, one process for each processor.

For test files that spend their time in subprocesses or on one processor and
whose tests share nothing (each makes its own temporary folder). Every test the file
defines runs exactly once, as `python FILE` would run it; a failure prints
that test's output. pre-commit runs its slowest Python hooks through this
(CI-130).

    python scripts/run_tests_parallel.py tests/maintenance_tests.py
"""

import argparse
import importlib.util
import io
import multiprocessing
import os
import sys
import time
import unittest
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

_tests = {}


def load(path):
    """The file's tests by name, imported the way running the file would find its neighbours."""
    path = Path(path).resolve()
    sys.argv = [str(path)]
    if str(path.parent) not in sys.path:
        sys.path.insert(0, str(path.parent))
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[path.stem] = module
    spec.loader.exec_module(module)

    def flatten(suite):
        for item in suite:
            if isinstance(item, unittest.TestSuite):
                yield from flatten(item)
            else:
                yield item

    _tests.clear()
    _tests.update((test.id(), test) for test in flatten(unittest.defaultTestLoader.loadTestsFromModule(module)))
    return list(_tests)


def run(name):
    """Runs one test, class fixtures included: (tests run, skipped, passed, output)."""
    output = io.StringIO()
    result = unittest.TextTestRunner(stream=output, verbosity=0).run(unittest.TestSuite([_tests[name]]))
    return result.testsRun, len(result.skipped), result.wasSuccessful(), output.getvalue()


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0])
    parser.add_argument('file', help='the unittest file to run')
    parser.add_argument('--jobs', type=int, default=os.cpu_count() or 1, help='processes (default: one per processor)')
    options = parser.parse_args(arguments)
    jobs = max(1, options.jobs)
    started = time.monotonic()
    names = load(options.file)
    if not names:
        print(f'{options.file} defines no tests', file=sys.stderr)
        return 1
    # On fork platforms the child inherits _tests from the parent's load().
    init = {} if multiprocessing.get_start_method() == 'fork' else {'initializer': load, 'initargs': (options.file,)}
    with ProcessPoolExecutor(jobs, **init) as pool:
        results = dict(zip(names, pool.map(run, names)))  # map() keeps the order and length.
    failed = [name for name, (_, _, passed, _) in results.items() if not passed]
    for name in failed:
        print(f'{name}\n{results[name][3]}', file=sys.stderr)
    skipped = sum(result[1] for result in results.values())
    print(
        f'Ran {len(names)} tests in {time.monotonic() - started:.1f} s on {jobs} processes: '
        f'{len(failed)} failed, {skipped} skipped'
    )
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
