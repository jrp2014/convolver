<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-21

## For contributors

- [Stream PCM and control it locally](../docs/develop/build.md#live-pcm-and-local-control)
  from Python or a browser with the experimental Unix source build
  (EDGE-21).

## Decisions: Direction

- **19 December 2026.** jrp chose a standalone C++ engine streaming raw
  PCM with a separate local NDJSON control channel and a thin Python
  and browser client. Use the existing host controls and apply changes
  together at a block boundary. Leave audio devices to other programs,
  prepared slots to EDGE-4 and per-output controls to EDGE-20.
