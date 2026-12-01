<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-62

## For contributors

- Tests (PERF-62): the load-timing tests judge callbacks on Windows too.
  Their audio thread now sleeps on a high-resolution waitable timer there,
  instead of waking at the scheduler's 15.6 ms tick, as much as 12–15 ms
  after a callback was due, which had left every Windows entry not qualified. Both
  Windows VST3 jobs then passed all 6 entries, with no late callback
  ([load timing](../docs/develop/load-timing.md)).

## Done

- [x] **PERF-62 — Judge load-timing callbacks on Windows.** 1 December
  2026. From PERF-59
  ([load timing](../docs/develop/load-timing.md)).
