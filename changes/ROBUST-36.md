<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-36

## For contributors

- Running a VST3 or Audio Unit editor test by hand now keeps Recent Filters and
  Response preferences in a fresh temporary folder. The Audio Unit window
  probe stops if it cannot read existing preferences and reports a failed
  restore with the path of the saved file.

## Done

- [x] **ROBUST-36 — Protect personal preferences in the VST3 and Audio
  Unit window tests.** 25 December 2026.
