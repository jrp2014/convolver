<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-75

## Changed

- Plug-ins (PLUG-75): in Gain mode Estimated, an estimate's search reads
  its stop flag (set when the instance closes or its filter is replaced)
  before it claims the estimate and before each stage of preparing it:
  validating the filter, scaling a copy of it, and preparing the offline
  engine. A search stopped before it starts now ends at once, allocating
  nothing, where it had validated, scaled and prepared the whole filter
  first (32 to 43 ms and 291 allocations for a 120 s stereo filter); one
  stopped while validating or scaling ends before the engine is prepared.
  One stopped while the engine is being prepared still finishes that
  stage. Figures are unchanged.

## For contributors

- Tests (PLUG-75): `native.host` stops a search in advance (with an
  estimate cached, and with no allocation allowed), and at each allocation
  an unstopped search makes, and checks that each stoppage ends at the next
  stage, caches no estimate and keeps no claim.
  `detail::estimate_claimed()` tells the tests whether a claim is held.

## Done

- [x] **PLUG-75 — Stop an estimate before it prepares a long filter.**
  30 November 2026.
  The stop flag is read first in `claim_estimate()`, then before each stage
  of preparation; `portable/attenuation.hpp` names the stages and which run
  to their end ([locks and their order](../docs/develop/architecture.md#locks-and-their-order)).
