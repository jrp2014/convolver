<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-11

## For contributors

- Tests (TEST-11) run each distinct FFT planning case once and avoid
  repeating engine cases on baseline-only builds. Native CI starts long
  tests earlier and skips duplicate response analysis across FFT backends.
  VST3 and candidate builds each avoid one Linux runner wait by preparing
  their shared inputs in the job that decides whether to build.

## Done

- [x] **TEST-11 — Audit regression coverage and remove duplicate test work.** 25 December 2026, PR #811 ([test audit](../docs/archive/reviews/2026-12-25-test-audit.md)).
