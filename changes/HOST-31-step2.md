<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Host testing (HOST-31, step 2): the release smoke test has a script
  answer in REAPER what a script can. In parts B, E and H of
  `scripts/mac_smoke.sh`, `scripts/smoke/reaper_part.py` starts REAPER with
  settings of its own, saves a project with the previous release, opens
  it in the new one, plays Auto (Estimated), bypasses it, and loads the
  Intel VST3 and Audio Unit under Rosetta. It compares each render with
  the command-line tool's and each bypassed render with the clip itself,
  reads the version, sample rate and processor from the Convolver log,
  and uses no macOS permission to control other programs. For now every
  question is asked as well and the results hold the script's finding
  beside the person's answer: its answers stand for a person's
  (`SCRIPT_STANDS` in `mac_smoke.sh`) only after its first run on jrp's
  Mac has agreed with him, by a change he agrees. A finding that failed
  is a failed check either way. `scripts/release/evidence.py` lists the
  findings beside the answers, and once they stand takes a passed one
  under a question's key as that question's answer and leaves out a
  host test whose finding failed. The window run gains part N, one step by hand for each feature
  merged since the previous release that nobody has tried in a real
  host, and a preset of two filters to compare is checked by the script
  through a save and a reopening. See
  [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release)
  and the [plan](../docs/project/plans/2026-12-28-unattended-smoke-test.md).
