<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-75

## Changed

- Plug-ins (PLUG-75): in Gain mode Estimated, an estimate stopped when an
  instance closes or its filter is replaced now ends before it copies or
  prepares the filter, rather than after preparing the whole offline engine
  for it. A stopped search had taken 32 to 43 ms and 291 allocations for a
  120 s stereo filter; one stopped in advance now allocates nothing. Figures
  are unchanged.

## For contributors

- Tests (PLUG-75): `native.host` stops a search in advance with no
  allocation allowed, and at each allocation an unstopped search makes, and
  checks that none runs on, caches an estimate or keeps its claim.

## Done

- [x] **PLUG-75 — Stop an estimate before it prepares a long filter.**
  30 November 2026.
  The stop flag is read first in `claim_estimate()`, then before each stage
  of preparation; `portable/attenuation.hpp` names the stages and which run
  to their end ([locks and their order](../docs/develop/architecture.md#locks-and-their-order)).
