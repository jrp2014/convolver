<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-41

## Added

- Packages (REL-41): the listening clip for checks by ear in a host,
  `examples/host-audio/transients-48000-stereo.wav`, with a 44.1 kHz copy,
  `transients-44100-stereo.wav`, for projects at that rate such as
  GarageBand's. Until now it was only in the source archive. See
  [what a preview package contains](../docs/use/install.md#what-a-preview-package-contains).

## For contributors

- Release (REL-41): the build makes the 44.1 kHz clip with
  `examples/host-audio/generate.py --rate 44100`, the package checks require
  both clips, and the [smoke test](../docs/develop/host-testing.md#smoke-test-for-a-preview)
  takes them from the package.

## Done

- [x] **REL-41 — Ship the listening clip in the binary packages.** 5 December
  2026, PR #525 ([smoke test](../docs/develop/host-testing.md#smoke-test-for-a-preview)).
