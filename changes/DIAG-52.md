<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-52

## Fixed

- Convolver Doctor (DIAG-52): with a second `Convolver.vst3` in a folder
  below the shared VST3 folder, the report could compare the entry in
  Installed apps with that copy. It then said an upgrade had not finished, or
  that nothing needed attention though the installed plug-in was missing. It
  now checks the plug-in where the installer puts it. See
  [Convolver Doctor](../docs/use/report-a-problem.md#convolver-doctor).

## Done

- [x] **DIAG-52 — Check the installed plug-in, not a copy below it.** 25
  December 2026
  ([Convolver Doctor](../docs/use/report-a-problem.md#convolver-doctor)).
