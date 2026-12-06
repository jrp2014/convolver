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
  on the exact files as 1.0's host evidence. On macOS an installer's host
  test also counts for its ZIP where the ZIP has none of its own
  (`counted_host_tests()`), so 1.0 needs four Mac host tests rather than
  eight.

## Decisions: Releases

- **5 December 2026.** 1.0 is treated as a beta: CI, signing, clean
  installations and one short scripted Mac smoke test on the 1.0 files gate
  it. The hosts (REAPER for VST3, GarageBand for the Audio Unit) and the
  Intel package under Rosetta stay as the release policy and host guide
  already had them. The independent walkthrough (REL-3), the
  responsiveness qualification and the remaining checks left follow after
  1.0, and its notes list them as not verified. jrp chose "One short Mac
  smoke on 1.0" ("This is effectively a Beta so it's more important to get
  it out there and the tyres kicked than to spend a lot of time beforehand
  identifying corner cases that may never arise"). This replaces REL-15's
  44.1, 48 and 96 kHz, mono and stereo for each host test, for later
  releases too until jrp decides otherwise. See
  [production gates](../docs/develop/releasing.md#production-gates).

- **6 December 2026.** For 1.0, a host test of each Mac installer also
  counts for that platform's ZIP, since the installer installs the ZIP's
  files byte for byte and `macos_installer.py` checks that on every
  candidate. 1.0 then needs four Mac host results, VST3 and the Audio Unit
  on Apple silicon and under Rosetta, rather than eight. A failed test of
  the ZIP's own is never replaced. jrp chose "Installer test covers the
  ZIP". See [production gates](../docs/develop/releasing.md#production-gates).
