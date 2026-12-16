<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-23

## Changed

- Plug-in guide (HOST-23): Jalv 1.8 and 1.10 crash when given a filter file
  for Convolver (1 in, 2 out), a fault in Jalv; the guide says to start Jalv
  with a preset for that layout, and that Jalv 1.8.0, Ubuntu 26.04's
  package, plays. See [Jalv](../docs/use/plugin-lv2.md).
- Plug-in hosts (HOST-23): a Carla section. Carla 2.5.10 runs the VST3
  plug-in with 2 inputs and 2 outputs, so a crossover needs the LV2
  plug-in there, and it tells JACK no latency. See
  [Carla](../docs/use/plugin-hosts.md#carla).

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
- Tests (HOST-23): the LV2 job and a new job of the VST3 workflow load the
  first-use examples in headless Carla, Ubuntu's 2.5.10, check Status and
  Latency, play them against the oracle, save the project with Carla,
  reopen it and play again; on the same runs as the Jalv test. See
  [Carla, headless](../docs/develop/plugin-testing.md#carla-headless).

## Done

- [x] **HOST-23 — Play every LV2 layout in headless Jalv, and the LV2 and
  VST3 plug-ins in headless Carla, in the overnight CI.** 15 December 2026,
  PR #677 ([Jalv, headless](../docs/develop/plugin-testing.md#jalv-headless),
  [Carla, headless](../docs/develop/plugin-testing.md#carla-headless)).

## Decisions: Direction

- **15 December 2026.** jrp agreed to add Jalv, the LV2 reference host, as
  a standing headless CI check, then Carla, and chose to run such host checks in the
  overnight CI rather than for every pull request ("This sounds like the
  sort of thing to run on the overnight tests"). See
  [Jalv, headless](../docs/develop/plugin-testing.md#jalv-headless).
