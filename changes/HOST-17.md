<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-17

## For contributors

- Tests (HOST-17): `native.journeys` checks five journeys reverb users
  report going wrong through the layer every plug-in format shares, with
  filters whose output is known at every frame: a 30 s filter's whole tail
  at 64 and 128-frame callbacks, also after a replacement; which entry of a
  configuration list plays after a rate change and after reopening;
  Estimated on a long diffuse reverb before and after its estimate, beside
  Clip-safe; a moved IR library; and routing (a mono file on each channel,
  true stereo and a general matrix). No defect was found. The load-timing
  tests take `--small-blocks` to time callbacks at 64 and 128 frames while
  the 30 s filter loads. What the shared layer cannot show stays in HOST-17.
  See [native production tests](../docs/develop/testing.md#native-production-tests).
