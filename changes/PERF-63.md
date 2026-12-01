<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-63

## Changed

- Plug-ins (PERF-63): a single filter file chosen while the host plays is
  read once rather than twice when it plays by a default routing (a mono IR
  file on a stereo track, a four-channel one as true stereo), plays with
  fewer inputs than the host's (a mono IR file on a 2-in, 1-out bus, a
  1-in, 2-out `.cfg` on a stereo track) or is refused; the same layout
  plays and a refusal explains the same. A configuration
  list still tries its entries in the same order, so an entry for fewer
  inputs than the host's still plays before a mono entry on each channel.

## For contributors

- Tests (PERF-63): `native.filter_file` counts the sound files opened when
  a single filter is chosen on a playing host (once for each of six cases
  that opened twice before, plus a stereo IR, and a 1-in, 2-out `.cfg`
  visited once) and when a list is, which plays the same entry and opens
  no more than before.

## Done

- [x] **PERF-63 — Read a single filter file once in a playing plug-in.** 1
  December 2026, PR #484
  ([native production tests](../docs/develop/testing.md#native-production-tests)).
