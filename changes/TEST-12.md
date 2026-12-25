<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-12

## Fixed

- Version source changes (TEST-12): a run that found `main` moved on by a
  newer merge, before or as it pushed, failed and left a red run on `main`,
  although the newer merge's run versioned both changes. It now ends
  without a version and says which run versions them. Seen on 26 November
  and on 19, 21 and 24 December 2026.

## For contributors

- CI's intermittent failures (TEST-12):
  [`scripts/maintenance/ci_flakes.py`](../scripts/maintenance/README.md#intermittent-failures-in-ci)
  lists every job that failed and passed on the same commit, with what its
  log says failed, and the failed runs on `main` and tags that nobody ran
  again. Every such failure from 1 November to 25 December 2026, and what
  became of it, is [archived](../docs/archive/reviews/2026-12-25-flake-hunt.md).
- `native.load_timing_harness` (TEST-12) checks each condition of its quick
  adapter run apart and names a callback whose times are out of order; one
  failure on the Intel Mac candidate said only that one of six conditions
  failed. The x86 and x64 VSTHost checks name VSTHost's visible windows and
  whether it wrote a log when Convolver does not start in 45 seconds, as
  v1.4.71's tag run once saw (TEST-9).
- The Ardour checks' reopening script (TEST-12) releases Ardour's track
  and plug-in before closing the session: held to the end, they were
  freed after it, and Valgrind showed Ardour reading freed memory as the
  script ended.

## Done

- [x] **TEST-12 — Find and fix the root causes of CI's intermittent
  failures.** 25 December 2026
  ([record](../docs/archive/reviews/2026-12-25-flake-hunt.md)).
