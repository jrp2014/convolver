<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-12

## For contributors

- Robustness (ROBUST-12): three defensive checks from the second release
  audit of 0.22.0, none a reproduced fault. The Windows window moves the
  keyboard focus to itself after a click on a label only when the command
  came from a control. The noise estimate zeroes a silent path's taps,
  which may all be subnormal and would still be played on a CPU whose
  processing does not flush them (every CPU the builds target flushes
  them, so no test reaches it, and the figures are unchanged there).
  `scripts/maintenance/delete_merged_branches.py` takes the default branch
  from its tests' stand-in for GitHub (`CONVOLVER_PULLS_JSON`) too, which
  `tests/maintenance_tests.py` now checks.

## Done

- [x] **ROBUST-12 — Three small defensive checks.** 1 December 2026,
  PR #479 ([maintenance scripts](../scripts/maintenance/README.md)).
