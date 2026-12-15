<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-8

## Added

- Plug-ins (EDGE-8): the VST3 and Audio Unit plug-ins take up to 16 inputs
  and 16 outputs on a single bus each way. Channels follow the host's order.
  See [channels](../docs/use/plugins.md#channels).

## Decisions: Plug-in behaviour

- **15 December 2026.** jrp chose a 16-channel limit for the plug-ins
  (EDGE-8), keeping the existing routing and saved-state size limit.
