<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-29

## For contributors

- The `versioning` test (TEST-29) may take 300 seconds, not 120, and prints
  a line for each test it finishes, which CTest shows if it stops it. On 27
  December 2026 file writes stalled for about 100 seconds on a Windows
  runner and the test, which starts Git over 400 times and takes 40 to 55
  seconds there, met its limit on `main` with nothing to say where. See
  [intermittent failures](../docs/develop/ci.md#intermittent-failures).

## Done

- [x] **TEST-29 — Let `versioning` outlast a stalled Windows runner.** 27
  December 2026
  ([intermittent failures](../docs/develop/ci.md#intermittent-failures)).
