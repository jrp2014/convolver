<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-31

## For contributors

- Host testing (HOST-31, step 3): the release smoke test works Convolver's
  window by script and keeps pictures of it. After the new release is
  installed, `scripts/mac_smoke.sh` runs `scripts/smoke/window_part.py`,
  which loads the installed Audio Unit in a host of the smoke test's own
  (`scripts/smoke/trial_host.m`), in that program's own process, so that
  no macOS permission is needed. The host now plays a clip through the
  unit, so the window shows what it shows in a host that plays, and
  renders the clip for comparison with the command-line tool's. The
  script drops the echo on the window, types a Gain, drops a filter for
  another sample rate and a list of filters, and draws each view in light
  and in dark, Technical details, the refusal and two sizes into
  `window-look.zip` beside the results, with what accessibility says of
  each. The unit there is given a Convolver log of its own, so none of
  the tester's lists, settings or log is read or written. A finding that
  failed is a failed check; no question leaves the smoke test.
  `scripts/smoke/window_compare.py` compares that text with
  what `tests/smoke/window-text.txt` keeps from the last release, and the
  releasing guide says how the pictures and the differences are
  [reviewed](../docs/develop/releasing.md#the-window-by-script). See
  [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release)
  and the [plan](../docs/project/plans/2026-12-28-unattended-smoke-test.md).
