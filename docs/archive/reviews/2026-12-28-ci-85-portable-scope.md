<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Three weeks of the portable pull request scope, 28 December 2026

Since CI-84 (merged 6 December 2026 at 02:22 UTC) a ready pull request that
changes only [portable code](../../develop/ci.md#portable-code-on-a-ready-pull-request)
runs the Linux jobs and one or two Macs, and `main` runs every platform
after the merge. CI-85 asked what that saves and what it lets through.

It saves about 36 macOS runner-minutes on each such pull request, and no
macOS or Windows fault reached `main` through one of the 47 merged since.

## macOS minutes

| Pull requests merged | Period | Merged | Mean for each | Median |
| --- | --- | ---: | ---: | ---: |
| Portable code only | 24 November to CI-84 | 60 | 41.6 | 34.5 |
| Portable code only | CI-84 to 28 December | 47 | 5.8 | 4.8 |
| Other changes that build | 24 November to CI-84 | 122 | 48.5 | 40.2 |
| Other changes that build | CI-84 to 28 December | 199 | 67.0 | 48.7 |

The other pull requests did not become cheaper, so the fall is not a change
in the workflows. At the earlier mean the 47 would have used about 1,680
minutes more, 76 a day. That is a small part of the whole:

| macOS minutes a day | Before CI-84 | Since |
| --- | ---: | ---: |
| Pull requests with portable code only | 206 | 12 |
| Other pull requests | 493 | 603 |
| Merges to `main` | 972 | 654 |
| Runs started by hand, the overnight run included | 127 | 429 |
| Scheduled runs | 2 | 6 |

## Failures found on `main`

A push to `main` whose merged pull request was portable ran 158 macOS and
252 Windows jobs that passed, and three macOS jobs that failed. The three:

| Merge | Job | Cause |
| --- | --- | --- |
| #671 | Intel Mac candidate | The runner lost its connection to GitHub |
| #748 | `native.stream`, `test_stop_controller` | A race in the stream player's Ctrl-C handling from #722, which had run on every platform (fixed by ROBUST-25) |
| #894 | Intel Mac candidate | The runner lost its connection to GitHub |

None came from the pull request that was merged. With none in 47, the true
rate could still be as high as about one in sixteen (95% confidence).

One portable merge did break `main`, on Linux: #859's test helper drew a
false warning from GCC 12.3, which only the Linux candidate uses, for 67
minutes until #871 (CI-141). The rule that skips the candidates let it
through (CI-101), not this scope, and more Mac or Windows jobs would not
have seen it.

Before CI-84 the macOS and Windows jobs found a fault that Linux missed in
one of the 60 portable pull requests: #308's own test asked for a file name
longer than Windows allows. The 32-bit Windows job also failed #466, for a
slow load that was already on `main` (PERF-59, fixed by #464). No macOS job
found anything Linux had missed.

## How it was counted

- Every `pull_request`, `push`, scheduled and manual run of the native, VST3,
  Audio Unit and candidate workflows created from 24 November to 28 December
  2026 at 03:00 UTC, read from the Actions API in windows small enough for
  its limit of 1,000 results, with the jobs of every attempt (9,189 runs). A
  job's minutes run from `started_at` to `completed_at` when its runner's
  label starts with `macos`; waiting for a runner is not counted.
- A pull request counts as portable when `light()` in
  [`ci_scope.py`](../../../scripts/ci_scope.py), as it stood on 28 December,
  says so of its files. The same rule sorted the pull requests from before
  CI-84, so both periods compare the same kind of change. Pull requests that
  build nothing are left out.
- Other changes fall in the same weeks: CI-86 (6 December) made the native
  macOS job shorter, CI-101 (19 December) skips the candidates on `main` for
  plain code, CI-115 (20 December) added a second Mac to FFT and convolution
  changes, and the overnight run started on 12 December. They explain the
  other rows of the second table, not the portable one.
- Failures are the failed macOS and Windows jobs of `main`'s push runs,
  matched to the merged pull request by its merge commit. Each log was read.
