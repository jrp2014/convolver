<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux split trial, 5 December 2026

Dated evidence. This trial asked whether moving part of the Linux work to a
second runner would shorten how long two full pull requests take. It did
not establish that: the five macOS runners set the pace. The full record,
with the method and the job evidence, is in the description of the
temporary pull request [#546](https://github.com/jrp2014/convolver/pull/546);
its pair was [#545](https://github.com/jrp2014/convolver/pull/545). Both were
closed without merging.

## Method

Two temporary pull requests from a fixed base
(`dc720deba500399d251db93f9942bcc7ec35ae99`) each received one push per round and ran
all seven pull-request workflows on the standard GitHub-hosted runners,
first with the existing workflow (from 22:50 UK) and then with the Linux
Clang Debug Ooura build, CTest suite, FFTW output comparison and adapter
static analysis moved to a second Ubuntu runner (from 23:51 UK). No product
source or test case changed. Other pull requests and pushes to `main`
shared the runners in both rounds.

## Results

Times are minutes:seconds. Rows 1 and 2 run from the first workflow created
in each pair to the last one completed; rows 3 and 4 are the wait and run
time of the macOS job that finished each pair.

| Measured across both pull requests | Existing CI | Linux split |
| --- | ---: | ---: |
| Both green | 57:59 | 45:15 |
| Both Linux Clang configurations green | 25:47 | 13:10 |
| Last macOS job waiting for a runner | 42:21 | 27:59 |
| Last macOS job running | 15:16 | 16:54 |

- The split pair finished 12:44 earlier, but its last macOS job waited
  14:22 less, so the gain came from the macOS queue, not from Linux. In both
  rounds Linux Clang had finished about 32 minutes before the last check.
- During the last macOS job's wait, all five macOS runners were busy 86% of
  the time with the existing workflow and 93% with the split (Convolver's
  own jobs only; jobs in other repositories are not counted).
- The existing pair spent 95:03 of macOS runner time; the native macOS jobs
  and the Intel package builds took 57:26 of it (60%), and CTest about 86%
  of each native macOS job.
- All seven workflows passed in every round, and each pull request ran the
  same 714 native CTest executions.

Runs: [existing workflow](https://github.com/jrp2014/convolver/actions/runs/47579141471),
[split](https://github.com/jrp2014/convolver/actions/runs/47584638992),
[native macOS job](https://github.com/jrp2014/convolver/actions/runs/47579141471/job/145859425535),
[Intel package build](https://github.com/jrp2014/convolver/actions/runs/47579140650/job/145859600529).

## Outcome

jrp kept the free runners: the standard runners allow five macOS jobs at
once on the Pro plan too
([GitHub's limits](https://docs.github.com/en/actions/reference/limits#job-concurrency-limits-for-github-hosted-runners)).
He chose two changes instead: count macOS demand before marking a pull
request ready ([full CI runs](../../develop/workflow.md#full-ci-runs)), and
after 1.0, spend fewer macOS runner-minutes (CI-82 in
[TODO](../../../TODO.md)).
