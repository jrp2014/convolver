<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Host testing (HOST-31): a trial of an unattended release smoke test.
  `scripts/smoke_trial.sh` runs once on a Mac and asks nothing: REAPER
  does a script's commands one at a time (`scripts/reaper/serve.lua`), so
  renders at 48, 96 and 44.1 kHz, a reopened project, six outputs and Undo
  are measured instead of asked about; `scripts/smoke/window_tool.swift`
  captures Convolver's window alone, reads and works it through
  accessibility and sends it real key presses; and
  `scripts/smoke/au_host.swift` shows the Audio Unit's window out of
  process, as GarageBand hosts it. The smoke test itself is unchanged. See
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
