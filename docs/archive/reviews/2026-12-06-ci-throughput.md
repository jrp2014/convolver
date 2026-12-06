<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CI throughput, 6 December 2026

Dated evidence for CI-90, which replaced the rule of two full-CI pull
requests at a time ([full CI runs](../../develop/workflow.md#full-ci-runs)).
It asks what limits how much CI work finishes, and whether counting pull
requests helps.

## Method

The 1,000 most recent workflow runs of `jrp2014/convolver`, the most the
runs API returns for one query
(`actions/runs?created=>=2026-12-02`, run IDs 47582725189 to 47705588224),
were read on 6 December 2026 at 21:55 UTC.
They were created between 23:29 UTC on 5 December and 21:43 UTC on
6 December: 22.4 hours that held 25 merges to `main`, the runs on the
0.23.1, 0.23.2 and 1.0.0 tags, and 757 pull request runs. For the 997
completed runs that were not skipped, the latest attempt of every job
was read. Each job that ran counts from its `created_at` (queued) through
`started_at` to `completed_at`, and is placed on macOS, Windows or Linux by
its runner labels. Jobs in the account's other repositories, which share
the same limits, are not in the data. This is one window, busier than most
because it held the 1.0.0 release; another day's mix may differ.

## Results

Waits are minutes from queued to started. "Active" minutes are those with
at least one job queued or running: 583 of its 1,344 minutes.

| Runners | Jobs | Median wait | 90% waited at most | Longest wait | Runner-minutes |
| --- | --- | --- | --- | --- | --- |
| macOS | 252 | 0.5 | 11.6 | 41.1 | 1,822 |
| Windows | 276 | 0.1 | 1.4 | 5.5 | 1,519 |
| Linux | 2,180 | 0.0 | 2.4 | 13.3 | 2,813 |

- **The five Macs are the only runners that queue for long.** All five
  were busy for 204 of the 583 active minutes (35%), and macOS jobs were
  queued for 220. Windows jobs never waited more than 5.5 minutes. The
  repository's jobs alone reached the account-wide limit of 20 for
  123 minutes, but Linux jobs
  waited 2.4 minutes or less nine times in ten.
- **Most macOS time went to `main`.** Its post-merge runs used 973 macOS
  runner-minutes (53%), pull requests 616 (34%) and runs started by hand,
  mostly on the tags, 233 (13%).
- **Counting pull requests did not stop the macOS queue.** For 181 of the
  220 minutes with macOS jobs queued, two or fewer pull requests had macOS
  or Windows jobs queued or running. More than two did for 39 minutes, and
  only 12 of those had a Mac free.
- **Cancelled pull request runs cost little.** They spent 34 macOS
  runner-minutes, 5.5% of the pull requests' macOS time. Across all runs,
  the largest cancelled share, 86 minutes, was runs on the superseded
  0.23.1 tag.
- **A documentation-only merge can rerun everything on `main`.** Five of
  the 25 merges changed only documentation, yet ran macOS jobs for about
  150 runner-minutes (12 to 49 each). Each landed while the previous
  merge's run was still going. `scripts/ci_scope.py` compares a push to
  `main` with the newest run that has passed in full, which was then a run
  on an older commit, so the earlier merge's code counted as changed
  (CI-91).
- For 61 minutes macOS jobs were queued with fewer than five of this
  repository's jobs on Macs: jobs in other repositories, or the seconds a
  runner takes to pick a job up.

## What it changed

Holding a finished pull request back as a draft leaves runners idle that it
could have used, and GitHub's queue already starts each job as a runner
frees up. CI-90 therefore drops the count of pull requests and asks only
that a pull request needing several Macs wait while a release or tag run's
macOS jobs are queued. Draft-then-ready-once stays, since it likely helped
keep cancelled runs cheap.
