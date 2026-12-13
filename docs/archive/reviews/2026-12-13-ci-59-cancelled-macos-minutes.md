<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Cancelled macOS minutes under the full CI rules, 13 December 2026

CI-59 asked whether the [full CI rules](../../develop/workflow.md#full-ci-runs)
(DOC-32, merged 28 November 2026 at 01:21 UTC, and CI-90's change of
6 December) cut the macOS runner-minutes that pull requests spend on full
runs cancelled part-way. They did: about half as many minutes a day, and a
third fewer for each merged pull request.

| Period (UTC) | Rules | Days | Cancelled macOS minutes | A day | Merged pull requests | A merged pull request |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 21 Nov 00:00 to 23 Nov 23:30 | Before CI-54: drafts ran every platform | 2.98 | 1,340 | 450 | 44 | 30.5 |
| 23 Nov 23:30 to 28 Nov 01:21 | CI-54 (drafts run Lint and Linux) | 4.08 | 383 | 94 | 88 | 4.3 |
| 28 Nov 01:21 to 13 Dec 00:00 | DOC-32's full CI rules | 14.94 | 741 | 50 | 262 | 2.8 |
| of which 28 Nov 01:21 to 6 Dec 22:14 | DOC-32 | 8.87 | 413 | 47 | 200 | 2.1 |
| of which 6 Dec 22:14 to 13 Dec 00:00 | With CI-90 (mark ready when final; no two-PR count) | 6.07 | 328 | 54 | 62 | 5.3 |

Under the full CI rules a day's cancelled macOS minutes fell 47% against
the CI-54 period, and those of each merged pull request 35%. After CI-90
the minutes a day stayed level while pull requests became fewer and larger,
as rule 3 asks, so each merged one carried more; the minutes a day are the
fairer measure. Most of what is still cancelled comes from the native tests
(250 minutes) and the candidates (248), then the Audio Unit (148) and VST3
(92). The rules can stay as they are.

## How it was counted

- Every `pull_request` run created from 21 November to 12 December 2026
  (12,809 runs; the Actions API caps a query at 1,000 runs, so busy days
  were read in shorter windows until each day's count matched), of which
  2,204 ended `cancelled`. Lint's 118 have no macOS job and were left out.
- For each of the other 2,086, every attempt's jobs: the running time
  (`completed_at` minus `started_at`) of each job whose runner label starts
  with `macos`, whatever its own conclusion, since the run's cancellation
  wasted all of it. Queue time is not counted. 302 of those runs had macOS
  time ([each run](../../benchmarks/2026-12-13-ci59-cancelled-macos-runs.csv)).
- Runs are placed in a period by `created_at`; merged pull requests by
  `merged_at`. Jobs cancelled inside a run that ended `failure` or
  `success` are not counted; cancelling the whole run is what the rules
  aim at.
- Runner-minutes are elapsed minutes on GitHub's runners, not billing.
