<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-4

## For contributors

- Tests (TEST-4): a failed case of `native.host`, `vst3.adapter`, `au.adapter`,
  `lv2.adapter` or `native.cli` can be run again alone: name it after the
  program's own arguments, as the other case-based programs allow
  (`select_cases()`), or run the rest with `--except`
  ([running one case](../docs/develop/testing.md#native-production-tests)).
  `run_selected()` in `tests/native/cases.hpp` selects and runs in one call.
  `lv2.adapter`'s checks are now named cases (one for each example filter
  where they repeat, such as `lifecycle/stereo`), so a case that throws
  fails alone and the rest still run. `native.cli`'s checks are named
  cases too, each writing the files it reads, and it also reports every
  failed case instead of stopping at the first. `vst3.adapter` now takes
  its preset as `--preset PRESET FILTER_NAME`.

## Done

- [x] **TEST-4 — Run one named case of the big test programs.** 21
  December 2026, PR #759: `native.host`, `vst3.adapter`, `au.adapter`,
  `lv2.adapter` and `native.cli` take case names; every case of the four
  that build on Linux passed when run alone
  ([test cases](../tests/native/cases.hpp)).
