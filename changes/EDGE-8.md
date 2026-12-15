<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-8

## Added

- Plug-ins (EDGE-8): the VST3 and Audio Unit plug-ins take up to 16 inputs
  and 16 outputs on a single bus each way. Channels follow the host's order.
  In these two formats, reloading a list from disk can now bring in entries
  with 9 to 16 channels, which count towards the same 64 MiB limit.
  LV2 and PipeWire keep their eight-channel limit.
  See [channels](../docs/use/plugins.md#channels).

## Decisions: Plug-in behaviour

- **15 December 2026.** jrp requested a 16-channel trial for VST3 and AU
  (EDGE-8), keeping the existing routing and saved-state size limit.
