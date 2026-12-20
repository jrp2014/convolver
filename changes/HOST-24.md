<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-24

## Fixed

- VST3 selects the correct filter when a host supplies the track rate
  after activation, as in foobar2000. Changing the largest block during
  continuous playback keeps the filter tail, including in Pedalboard.
  Opening the plug-in in Qtractor no longer requests a restart during
  activation (HOST-24).

## Done

- [x] **HOST-24 — VST3 host setup and activation.**
  19 December 2026, PR #724 ([adapter contract](../docs/develop/plugin-contract.md#vst3-setup-and-transport-host-24)).
