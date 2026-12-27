<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-55

## For contributors

- Overnight CI and the workflow scope checks now read GitHub's commit
  comparisons in one place (ROBUST-55). The release evidence script uses
  the same paging loop for the latest jobs and for every attempt of the
  responsiveness job. The rules for running CI and recording evidence stay
  the same.

## Done

- [x] **ROBUST-55 — Share GitHub response handling in CI and release
  scripts.** 26 December 2026, from the codebase audit of v1.4.82
  ([overnight CI](../docs/develop/ci.md#overnight-full-ci),
  [release evidence](../docs/develop/releasing.md#drafting-the-release-evidence)).
