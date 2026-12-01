<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-12

## Changed

- Library (ROBUST-12): `estimate_attenuation()` no longer fails with an
  overflow for a filter whose worst-case peak is finite because one of its
  paths has no input gain but taps whose transform overflows; such a path
  is left out, as its output is. Only the library can build one: a `.cfg`
  route of zero gain reads as ±1.

## For contributors

- Robustness (ROBUST-12): three defensive checks from the second release
  audit of 0.22.0. The Windows window moves the keyboard focus to itself
  for a click on a label only when the command came from a control, which
  `vst3.editor_win` now checks. The noise estimate zeroes a silent path's
  taps: they may all be subnormal, which a CPU that does not flush them
  would still play, and the engine's plan counts them, so a filter with
  such a path longer than its others now has the noise figure of the same
  filter with that path zeroed (on x86-64 a float rounding of the figure,
  about 1e-6 dB, changes); `native.engine` checks both.
  `scripts/maintenance/delete_merged_branches.py` takes the default branch
  from its tests' stand-in for GitHub (`CONVOLVER_PULLS_JSON`) too, which
  `tests/maintenance_tests.py` now checks.

## Done

- [x] **ROBUST-12 — Three small defensive checks.** 1 December 2026,
  PR #479 ([maintenance scripts](../scripts/maintenance/README.md)).
