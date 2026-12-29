<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Releasing (HOST-31, step 5): the release evidence that
  `scripts/release/evidence.py` drafts now reads what the smoke test's
  scripts wrote. It sets every finding of the script in REAPER beside the
  tester's answer to the same question and names the ones that differ,
  reports Convolver's window by script with the review of its pictures
  left to write, and lists the look list's answers with the entries that
  leave the page once the release is published. A window part that left
  no pictures, and a look list not asked in a run that should have asked
  it, are listed as missing evidence. See
  [drafting the release evidence](../docs/develop/releasing.md#drafting-the-release-evidence).
- CI (HOST-31, step 5): the Mac release smoke test is rehearsed on a CI
  Mac. `scripts/smoke/rehearsal.py` runs `scripts/mac_smoke.sh` itself,
  unchanged, on a run's own unsigned Mac packages, with stand-ins for the
  tester and for signing, over the newest published release older than
  the packages, and fails when a check that a runner can
  pass did not. The candidates workflow's new `smoke-rehearsal` job runs it in
  the overnight full CI, with REAPER installed on the runner, and when the
  workflow is started by hand with `rehearse_smoke`. A change to the smoke test or its scripts
  is rehearsed on its branch before it is marked ready, and a
  release-notes pull request names the rehearsal that passed on what the
  tag will hold. See
  [rehearsal on a CI Mac](../docs/develop/host-testing.md#rehearsal-on-a-ci-mac)
  and the
  [plan](../docs/project/plans/2026-12-28-unattended-smoke-test.md#what-step-5-adds).

## Decisions: Licences and dependencies

- **29 December 2026.** The nightly rehearsal of the Mac release smoke
  test installs REAPER on its CI Mac and works the parts a script plays
  in REAPER, with REAPER's unlicensed evaluation copy. jrp chose "REAPER
  every night" over REAPER only in runs started by hand, no REAPER in CI,
  and asking Cockos first, after being told that REAPER's licence gives
  an unlicensed copy to evaluation. See
  [rehearsal on a CI Mac](../docs/develop/host-testing.md#rehearsal-on-a-ci-mac).
