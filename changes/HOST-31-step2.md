<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Host testing (HOST-31, step 2): the release smoke test has a script
  answer in REAPER what a script can. In parts B, E and H of
  `scripts/mac_smoke.sh`, `scripts/smoke/reaper_part.py` starts REAPER with
  settings of its own, saves a project with the previous release, opens
  it in the new one, plays Auto (Estimated) and Bypass, and loads the
  Intel VST3 and Audio Unit under Rosetta. It compares each render with
  the command-line tool's and reads the version, sample rate and
  processor from the Convolver log, and it uses no macOS permission to
  control other programs. A question is asked only when the script could
  not answer it in that run, and a finding that failed stays a failed
  check. `scripts/release/evidence.py` takes a passed finding under a
  question's key as that question's answer and lists such answers in the
  report. The window run gains part N, one step by hand for each feature
  merged since the previous release that nobody has tried in a real
  host, and a preset of two filters to compare is checked by the script
  through a save and a reopening. See
  [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release)
  and the [plan](../docs/project/plans/2026-12-28-unattended-smoke-test.md).
