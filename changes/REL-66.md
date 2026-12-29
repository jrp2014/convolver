<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-66

## For contributors

- Release checks (REL-66): the package checks in `tests/release/` that use
  `assert` now refuse to run under Python's `-O` option or `PYTHONOPTIMIZE`,
  which leave every assertion out: `lv2_bundle.py` then reported a library
  with none of the 15 plug-ins as matching. No workflow or script turns that
  option on, so no release was checked that way. `lv2_bundle.py` also checks
  the version of each LV2 plug-in instead of counting the declarations in the
  whole file, which passed a bundle where one plug-in declared its version
  twice and another not at all; 1.6.15's plug-ins each declare it once
  ([candidate checks](../docs/develop/testing.md#plug-in-candidate-checks)).

## Done

- [x] **REL-66 — Package checks that cannot pass without checking.**
  29 December 2026
  ([candidate checks](../docs/develop/testing.md#plug-in-candidate-checks)).
