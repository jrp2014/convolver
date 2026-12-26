<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-24

## For contributors

- The Python tests share one copy of helpers they wrote several times
  (TEST-24): `tests/plugins/fixtures.py` walks a WAV file's chunks for every
  test that reads one, the compatibility corpus uses its WAV reader and
  writer, and the command-line, branch-tidying and release tests each have
  one helper for what they repeated. Two checks are stricter: the auto gain
  mode's and the delayed 2-to-3 crossover's rendered samples are now
  compared, and a T20 refusal must give the reason `end`.

## Done

- [x] **TEST-24 — Share the Python tests' repeated helpers.** 26 December
  2026, from the codebase audit of v1.4.82
  ([change and test map](../docs/develop/architecture.md#change-and-test-map)).
