<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-69

## For contributors

- Load timing (PERF-69): the macOS load-timing tests qualify on CI. In the
  runs jrp examined (11 December 2026) none had: the audio thread, an
  ordinary thread, woke tens of milliseconds after each callback was due on
  the hosted Macs, so every baseline was late. On macOS it now runs as a host's audio thread does,
  with the time-constraint policy for the callback's period; the limits are
  unchanged. Each timing test first runs a bare scheduler probe, empty
  callbacks with no plug-in for each way the thread can wait, and
  `convolver_scheduler_probe` runs it alone. A qualification summary lists
  the entries passed, failed, not qualified and reported only, and warns,
  on GitHub Actions also on the run's page and in the job's summary, when
  an entry could not be qualified. See
  [the audio thread's scheduling](../docs/develop/load-timing.md#the-audio-threads-scheduling).

## Done

- [x] **PERF-69 — Find why the macOS load timings never qualify, and make
  an unqualified run conspicuous.** 12 December 2026, PR #616
  ([load timing](../docs/develop/load-timing.md#the-audio-threads-scheduling)).
