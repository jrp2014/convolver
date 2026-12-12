<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-44

## For contributors

- Releases (REL-44): the release's macOS CI job qualifies loading
  responsiveness. A manual candidate run on a `vX.Y.Z` tag runs the new
  `responsiveness` job, which builds the candidate's own source with its
  recorded SDKs and runs all 24 cold and warm VST3 and Audio Unit timing
  cases on a hosted Mac. It enforces every entry's verdict, so a skipped,
  failed or unqualified timing test is never a pass, and it writes the
  release notes' sentence. "Draft preview release" takes that sentence, and
  needs a named reference machine's result only when the job, in any
  attempt of the run, did not qualify the candidate. The limits are
  unchanged. See
  [responsiveness qualification](../docs/develop/releasing.md#responsiveness-qualification).

## Done

- [x] **REL-44 — Qualify release responsiveness in the release's macOS CI
  job.** 12 December 2026, PR #621
  ([releasing](../docs/develop/releasing.md#responsiveness-qualification)).

## Decisions: Releases

- **12 December 2026.** Release responsiveness is qualified by the
  dedicated macOS CI job on the candidate source, including cold and
  full-history tests. If CI cannot establish qualification, a named
  reference machine may provide the missing evidence. All timing limits and
  individual results remain recorded. Pull request and overnight CI keep
  the cold timing tests; the verdicts are enforced, as a green workflow with
  a skipped or unqualified timing test is not enough. jrp's Mac is the
  fallback and the reference machine for regressions and inconclusive
  results, and occasional reference measurements continue after substantial
  engine, FFT, scheduling or loading changes; a genuine failure is
  investigated, not overridden by a local pass. The real-host smoke test
  stays separate (jrp, after PERF-69 made the macOS CI timings qualify).
  A case that passes only on a retry counts, keeping the harness's three
  attempts: one complete attempt must meet both limits, functional failures
  stay immediate failures, every attempt is kept and the notes give the
  cases that needed a retry, a case with no qualifying attempt falls back to
  the reference machine, and first-attempt failures that recur for the same
  workload are investigated (jrp, choosing this on 12 December 2026).
  This replaces the 5 November 2026 rule that a named machine qualifies
  each release. See
  [responsiveness qualification](../docs/develop/releasing.md#responsiveness-qualification).
