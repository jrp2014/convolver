<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-35

## For contributors

- Tests (TEST-35): `native.engine_stress` judges an error against the peak of
  the largest part one route gave the output, where that is higher than the
  output's own peak. The overnight soak of 28 December 2026 failed on a random
  filter whose path reached one output at 0.176 and again at -0.175: the
  error, one 32-bit rounding step of what was added up, was 1.4e-5 of the
  little that was left. The limit is still 1e-5, and three fixed cases of
  routes that nearly cancel run every time. The engine is unchanged
  ([native production tests](../docs/develop/testing.md#native-production-tests)).

## Done

- [x] **TEST-35 — Judge the engine soak's error before routes cancel.**
  28 December 2026
  ([native production tests](../docs/develop/testing.md#native-production-tests)).

## Decisions: Configuration and sound

- **28 December 2026.** jrp keeps the engine as it is for routes that nearly
  cancel, whose rounding error is one 32-bit step of the signal added up, and
  has the tests judge the error against that signal instead. Adding repeated
  routes to one output together first would not cover two paths that cancel.
  See [native production tests](../docs/develop/testing.md#native-production-tests).
