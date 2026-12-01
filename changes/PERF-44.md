<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-44

## Changed

- Command line and plug-ins (PERF-44): a file that is not a list and
  plays by a default routing (a mono IR file on each channel, a
  four-channel one as true stereo), or is refused, is read once rather than
  twice by the command line, `--inspect` and `convolver-preset`, and once
  fewer by a plug-in; a list is read a second time only when one of its
  entries could play by a default routing. The same entry is chosen and
  `--inspect` reports the same.

## For contributors

- Tests (PERF-44): `native.io` counts the sound files opened when a single
  IR file plays by a default routing or is refused, and for lists with and
  without an entry a default routing fits.

## Done

- [x] **PERF-44 — Skip the second pass for a layout that cannot match.**
  1 December 2026, PR #474
  ([configuration](../docs/use/configuration.md)).
