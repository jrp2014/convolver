<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Releasing (HOST-31): the upgrade a user of the Linux x86-64 or the
  Windows x64 package makes can now be played in REAPER by script, on a
  run's own packages, when the candidates workflow is started by hand
  with `rehearse_smoke` set to `reaper`.
  `scripts/smoke/package_upgrade.py` installs the newest published
  release as the install guide says (on Linux in a home folder of its
  own, on Windows by its installer), has REAPER save a project with it,
  puts the package's plug-in in its place and has REAPER open the
  project: the version, the sound against the command-line tool's
  render, Gain, the estimated gain, bypass and a preset of two filters
  are checked with the scenarios of the Mac smoke test. On Linux REAPER
  then shows Convolver's window, whose program must run from the
  installed bundle and end with the window, and a picture of the screen
  is kept. No person smoke-tests these packages, and this is a check by
  script, not a test in a named host. See
  [the Linux and Windows packages in REAPER](../docs/develop/host-testing.md#the-linux-and-windows-packages-in-reaper).
- Releasing (HOST-31): the nightly rehearsal of the Mac release smoke
  test now runs without REAPER, as jrp decided: the installers and
  Convolver's window by script. The parts a script plays in REAPER are
  rehearsed when the candidates workflow is started by hand with
  `rehearse_smoke` set to `reaper`, so do that for a branch that changes
  them. See
  [rehearsal on a CI Mac](../docs/develop/host-testing.md#rehearsal-on-a-ci-mac).
- Tests (HOST-31): the smoke scripts no longer report "REAPER had to be
  stopped" for a REAPER that quit when asked. REAPER answers the quit
  and is gone, and on a busy machine both could happen between the
  script's look for the answer and its look at the program, which it
  then took for a REAPER that left without answering; it now looks for
  the answer once more. This failed
  `Run.test_the_whole_run_with_the_mac_tools` in
  `tests/smoke_trial_tests.py` now and then under load. In the release
  smoke test it could only have changed the wording of one line that is
  recorded as information, not a finding.

## Decisions: Licences and dependencies

- **29 December 2026.** REAPER's unlicensed evaluation copy runs on the
  Linux and Windows CI machines only in a rehearsal started by hand, to
  play each package's upgrade in REAPER; it is not fetched there each
  night. jrp chose "By hand only" over every night, as on the Mac, and
  over not at all: "Start with manual rehearsals on Linux and Windows",
  avoiding "nightly evaluation-copy downloads and potential licensing
  concerns", and "Revisit nightly runs once reliability and licensing
  are established." See
  [the Linux and Windows packages in REAPER](../docs/develop/host-testing.md#the-linux-and-windows-packages-in-reaper).
- **29 December 2026.** The nightly rehearsal of the Mac release smoke
  test no longer installs REAPER: it plays the installers and
  Convolver's window alone, and REAPER's evaluation copy runs on the CI
  Mac only in a rehearsal started by hand. This replaces jrp's "REAPER
  every night" of earlier the same day: asked whether the Mac's
  rehearsal should be by hand too, since it uses the same evaluation
  copy, he answered "retain nightly window-only rehearsals on the Mac".
  See
  [rehearsal on a CI Mac](../docs/develop/host-testing.md#rehearsal-on-a-ci-mac).
