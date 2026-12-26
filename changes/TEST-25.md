<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-25

## For contributors

- The LV2 tests keep one runner of lifecycle sequences instead of two
  (TEST-25). `lv2.lifecycle` now also runs its sequences with 1 in, 1 out and
  2 in, 6 out, and checks that the log explains a saved failure when a
  session is reopened, and only then. `lv2.adapter`'s own runner, whose cases
  were named `lifecycle/mono`, `lifecycle/stereo` and `lifecycle/crossover`,
  is gone. The steps the LV2 tests repeated, such as opening an instance with
  a filter file and holding a load part-way, are shared helpers.

## Done

- [x] **TEST-25 — Remove the LV2 tests' second lifecycle runner and repeated
  steps.** 26 December 2026, from the codebase audit of v1.4.82
  ([LV2 tests](../docs/develop/plugin-testing.md#lv2-tests)).
