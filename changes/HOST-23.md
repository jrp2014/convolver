<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-23

## Changed

- Plug-in guide (HOST-23): Jalv 1.8 and 1.10 crash when given a filter file
  for Convolver (1 in, 2 out), a fault in Jalv; the guide says to start Jalv
  with a preset for that layout, and that Jalv 1.8.0, Ubuntu 26.04's
  package, plays. See [Jalv](../docs/use/plugin-lv2.md).

## For contributors

- Tests (HOST-23): the LV2 workflow plays every LV2 layout in headless
  Jalv, the LV2 reference host, on JACK's dummy driver, the filter given by
  path and as a preset, against the oracle; on Jalv's newest release, built
  from source with the newest lilv, and on Ubuntu's package. Jalv's known
  bugs are named and accepted only in the form seen. It runs on the
  overnight, release tag, weekly and manual runs, never for pull requests
  or pushes to `main`. `resolve.py checkout --releases` takes releases only,
  for a formal test. See
  [Jalv, headless](../docs/develop/plugin-testing.md#jalv-headless).

## Done

- [x] **HOST-23 — Play every LV2 layout in headless Jalv in CI.** 15
  December 2026, PR #NNN ([Jalv, headless](../docs/develop/plugin-testing.md#jalv-headless)).

## Decisions: Direction

- **15 December 2026.** jrp agreed to add Jalv, the LV2 reference host, as
  a standing headless CI check, and chose to run such host checks in the
  overnight CI rather than for every pull request ("This sounds like the
  sort of thing to run on the overnight tests"). See
  [Jalv, headless](../docs/develop/plugin-testing.md#jalv-headless).
