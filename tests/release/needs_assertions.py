# SPDX-License-Identifier: GPL-2.0-or-later
"""Stops a package check that Python would run without its assertions (REL-66).

The package checks report what they find with `assert`. Python run with -O,
or with PYTHONOPTIMIZE set, leaves every assertion out, so a check would
print that a broken package passed. Each program here that asserts imports
this module, which then ends it before it has checked anything
(needs_assertions_tests.py holds every one of them to that).
"""

if not __debug__:
    raise SystemExit(
        'This package check was run by Python with optimisation on (-O, -OO or PYTHONOPTIMIZE), which leaves out '
        'the assertions it checks with, so it would pass a broken package. Nothing was checked. '
        'Run it again without -O and with PYTHONOPTIMIZE unset.'
    )
