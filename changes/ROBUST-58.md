<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-58

## For contributors

- The engine soak and long-reverb benchmark reject durations too short to
  measure or too large to count, and a soak that ends before any output is
  compared with the reference fails. The long-reverb and overlap checks reject
  non-finite samples. The many-instance benchmark times at least one callback even
  for a very short run (ROBUST-58).

## Done

- [x] **ROBUST-58 — Keep empty measurements and non-finite output out of
  benchmark results.** 27 December 2026, #891, from the codebase audit of v1.4.82
  ([native tests](../docs/develop/testing.md#native-production-tests)).
