<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-1-beta-gate

## For contributors

- Release (REL-1): a production host test needs to name at least one sample
  rate and one channel count it covered, rather than 44.1, 48 and 96 kHz,
  mono and stereo (REL-15), and a full release's notes give each host
  test's own rates and layouts (`host_covered()` and
  `host_rates_and_channels()` in `scripts/release/promotion_gate.py`,
  `coverage()` in `scripts/release/prepare_release.py`). The
  [production gates](../docs/develop/releasing.md#production-gates) take
  the short [smoke test](../docs/develop/host-testing.md#smoke-test-for-a-preview)
  on the exact files as 1.0's host evidence.

## Decisions: Releases

- **5 December 2026.** 1.0 is treated as a beta: CI, signing, clean
  installations and one short scripted Mac smoke test on the 1.0 files gate
  it, in REAPER (VST3) and GarageBand (the Audio Unit), with the Intel
  package under Rosetta. The independent walkthrough (REL-3), the
  responsiveness qualification and the remaining checks left follow after
  1.0, and its notes list them as not verified. jrp chose "One short Mac
  smoke on 1.0" ("This is effectively a Beta so it's more important to get
  it out there and the tyres kicked than to spend a lot of time beforehand
  identifying corner cases that may never arise"). This replaces REL-15's
  44.1, 48 and 96 kHz, mono and stereo for each host test. See
  [production gates](../docs/develop/releasing.md#production-gates).
