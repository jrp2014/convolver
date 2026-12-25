<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Test audit, 25 December 2026

## CI baseline

For TEST-11, the measurement window starts at 00:20 UTC on 25 November
and ends just before 00:20 UTC on 25 December. GitHub Actions recorded
17,762 distinct pull request workflow runs on 518 pull requests. At collection
14,394 had passed, 190 had failed, 3,175 were cancelled and three were
still running. A cancelled run gives no verdict on the tests.

To estimate the wait for a green commit, group runs on the same head
branch and SHA starting within ten seconds of the first workflow, starting
a fresh group if a workflow name repeats. Measure from the first creation
to the last update, including the queue. Across 1,496 groups where every
workflow passed on its first attempt, the median was 9 min 16 s. This
includes documentation changes. Native and historical tests finished last
in 550 groups, more than any other workflow.

The PR's opening commit leaves all tests and jobs as they were at
`5552adf`, so its draft run measures Linux before the changes.
