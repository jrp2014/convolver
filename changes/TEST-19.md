<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-19

## For contributors

- Tests (TEST-19): the upgrade checks (`upgrade.cli`, `vst3.upgrade`,
  `lv2.upgrade`) no longer have a mode that requires identical samples. It
  applied only to a build of the captured release's own version, and a
  release's files are added after the version has moved on, so no CI run used
  it. Every check keeps the 1e-5 bound it already applied. `run_upgrade.py`
  loses `--compiler`, `--configuration`, `--flags`, `--kernels-from`,
  `--vst3-backend` and `--lv2-backend`. See
  [the checks](../tests/upgrade/README.md#the-checks).

## Done

- [x] **TEST-19 — One rule for the upgrade checks.** 25 December 2026
  ([the checks](../tests/upgrade/README.md#the-checks)).

## Decisions: Releases

- **25 December 2026.** The upgrade check's identical-samples mode is removed:
  every retained file is held to the 1e-5 bound, whichever version, compiler
  and machine reproduces it (jrp, answering "No" to keeping the mode in the
  code audit; COMPAT-1, TEST-19). This replaces the 1 December 2026 rule and
  the part of the 9 November 2026 rule that required identical samples. See
  [the checks](../tests/upgrade/README.md#the-checks).
