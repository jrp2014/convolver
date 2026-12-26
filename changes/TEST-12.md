<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-12

## Fixed

- Version source changes (TEST-12): a run that found `main` moved on by a
  newer merge, before or as it pushed, failed and left a red run on `main`,
  although the newer merge's run versioned both changes. It now ends
  without a version and says which run versions them. 26 of its 27 failed
  runs from 22 November to 24 December 2026 were this (the 27th left no
  log). A manual run from a `main` behind `origin` still fails, as no run
  follows it.
- The LV2 job's newest lv2lint (TEST-12): lv2lint's own host has served no
  release archive since at least 18 November 2026, so every run takes
  FreeBSD's copy, accepted only with the checksum from FreeBSD's ports on
  raw.githubusercontent.com. When that file could not be read, the job
  failed with "there is no published checksum" (twice on 25 December
  2026). It is now read through GitHub's API when that address does not
  answer, and a failure says why the checksum was not read.

## For contributors

- `native.stream` (TEST-12): `stream_player.py` blocks Ctrl-C in its
  browser controller's threads, so the main thread always takes it. A
  SIGINT sent to the script alone had gone to the controller's thread on
  macOS, and the script kept waiting for `convolver-stream` (26 December
  2026). From a terminal, Ctrl-C also reaches `convolver-stream`, which
  ends, so it was seen only in the test.
- `plugins.presets` (TEST-12) prints each section as it passes and, if it
  runs 100 seconds, every thread's stack: one run on macOS stopped at
  CTest's limit with nothing to say where.
- The Windows candidate's installer sources (TEST-12): the copy of the
  programs the installer carries is retried for up to 7.5 seconds, as
  Windows once refused to create `install-probe.exe` (Errno 22).

- CI's intermittent failures (TEST-12):
  [`scripts/maintenance/ci_flakes.py`](../scripts/maintenance/README.md#intermittent-failures-in-ci)
  lists every job that failed and passed on the same commit, with what its
  log says failed (for a job stopped at its time limit, the step it was
  in), and each workflow that failed on a commit of `main` or a tag and
  never passed on it, however often it ran. Every such failure from 1 November to 25 December 2026, and what
  became of it, is [archived](../docs/archive/reviews/2026-12-25-flake-hunt.md).
- `native.load_timing_harness` (TEST-12) checks each condition of its quick
  adapter run apart and names a callback whose times are out of order; one
  failure on the Intel Mac candidate said only that one of six conditions
  failed. The x86 and x64 VSTHost checks name VSTHost's visible windows and
  whether it wrote a log when Convolver does not start in 45 seconds, as
  v1.4.71's tag run once saw (TEST-9).
- The signed Mac installer check (TEST-12) waits up to 10 seconds for the
  tidy step's last line in the installation log: once the account's tools
  were already removed but the line was not yet there.
- The Ardour checks' reopening script (TEST-12) releases Ardour's track
  and plug-in before closing the session: held to the end, they were
  freed after it, and Valgrind showed Ardour reading freed memory as the
  script ended.

## Done

- [x] **TEST-12 — Find and fix the root causes of CI's intermittent
  failures.** 25 December 2026
  ([record](../docs/archive/reviews/2026-12-25-flake-hunt.md)).

## Decisions: Licences and dependencies

- **25 December 2026.** The Intel Mac jobs stay on GitHub's newest Intel
  image, `macos-26-intel`, although its runners sometimes lose contact
  during long builds
  ([actions/runner-images#13882](https://github.com/actions/runner-images/issues/13882)):
  such a job is run again, rather than moved to the older `macos-15-intel`
  (decision card: "Stay on newest, re-run stalls"). See
  [intermittent failures](../docs/develop/ci.md#intermittent-failures).
