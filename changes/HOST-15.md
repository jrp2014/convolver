<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-15

## For contributors

- Host testing (HOST-15): the Mac smoke test of a release is one guided
  script in the repository, [`scripts/mac_smoke.sh`](../scripts/mac_smoke.sh),
  run once per release with the candidate run's ID; it takes the previous
  release from GitHub, so it no longer needs a new copy for each release.
  It replaces the per-release smoke scripts and the 0.18 live-session
  helper kept outside the repository, and covers the four installer host
  results a release needs, the previous release's project reopened, a
  configuration list following 48 and 96 kHz and a six-channel track
  (EDGE-1), three REAPER runs from one command, the first while `auval`
  runs in another process (ROBUST-16's load), and last Mismatch and a
  refused file. It now starts an empty
  Convolver log, keeps it with the results and checks it for Audio fault.
  `tests/mac_smoke_tests.py` checks in pre-commit that every example it
  names exists and that the Status and window texts it asks about are
  still the plug-ins' own. See
  [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release).
- Host testing (HOST-15): the host-testing page leads with that smoke test,
  then the steps in each first host, each host's common journey first and
  its corner cases last. The REAPER steps add a list that follows the
  host's format (step 8) and Auto (Estimated); the wrong host rate now comes
  before the refused file, so it shows Mismatch. The Audacity and GarageBand
  steps for a preset at another rate say that the host's preset menu keeps
  it and plays silence (Mismatch, since PLUG-84), and GarageBand's adds a
  file refused in the window. A short section gives the repeat runs for
  ROBUST-16 on their own. The status page's checks left follow the new
  step numbers. See [steps in each first host](../docs/develop/host-testing.md#smoke-test-in-each-first-host).

## Done

- [x] **HOST-15 — The live-session helper in the repository.** 8 December
  2026: as the guided release smoke test, `scripts/mac_smoke.sh`, with
  `tests/mac_smoke_tests.py`
  ([host testing](../docs/develop/host-testing.md#smoke-test-for-a-release)).
