<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Host testing (HOST-31): a trial of an unattended release smoke test.
  `scripts/smoke_trial.sh` runs once on a Mac, asks nothing and needs no
  macOS permission to control other programs: REAPER does a script's
  commands one at a time (`scripts/reaper/serve.lua`), so renders at 48 and
  96 kHz, a reopened project, six outputs and Undo are measured instead
  of asked about, and its window with Convolver is pictured; and
  `scripts/smoke/trial_host.m`, a host of the trial's own for the installed
  Audio Unit, works Convolver's window from inside its own process (the
  views, a dropped filter, the Gain box's keys, a list at three sample
  rates). jrp's run on macOS 27.3.1 passed 66 checks and failed none
  with no permission given; three pictures were skipped. The smoke test itself is unchanged. See
  the [plan](../docs/project/plans/2026-12-28-unattended-smoke-test.md) and
  [trial of an unattended run](../docs/develop/host-testing.md#trial-of-an-unattended-run).

## Decisions: Releases

- **28 December 2026.** The release smoke test is to run unattended where
  a script can measure what a question asks, with a person looking only
  at what a release changed. jrp chose "Trial on the Mac, then build it":
  one short trial run on his Mac, then the unattended run built in steps,
  each its own pull request. `scripts/mac_smoke.sh` stays the script he
  runs, and his Mac smoke of every release stays. See the
  [plan](../docs/project/plans/2026-12-28-unattended-smoke-test.md).
- **28 December 2026.** The unattended run uses no macOS permission to
  control other programs (Accessibility; from macOS 27.3 System & App
  Protection Override). jrp asked for that when the trial first ran on
  macOS 27.3.1: Convolver's window is worked in a host of the run's own,
  from inside that program, and a click on the window in REAPER or
  GarageBand stays with the person.
