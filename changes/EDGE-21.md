<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-21, a second filter for convolver-stream, and Windows

## Added

- `convolver-stream` (EDGE-21, EDGE-4): its control channel and its browser
  page load a second filter beside the one that plays, switch between the two
  in one short crossfade, match their levels and remove one, with the other
  playing on as loud as it was. The status reply also counts blocks with
  input or output that was not finite. The program is experimental and built
  from source only. See
  [live PCM and local control](../docs/develop/build.md#live-pcm-and-local-control).
- `convolver-stream` (EDGE-21): builds and runs on Windows, with the same
  control channel and page.
