<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-26

## For contributors

- Releases (REL-26): a package's `VERSION.txt` names the release policy's
  channel. The developer previews keep "Developer preview; production
  qualification incomplete."; a package built for any other channel, as
  1.0's production candidates will be, says "Release." instead.
  `candidate.py` passes the channel to CMake
  (`CONVOLVER_RELEASE_CHANNEL`, written by
  `cmake/ConvolverVersionText.cmake`), and `verify_artifact.py` refuses a
  staged package whose file is not exactly its version's and channel's
  text, or one sealed for a channel other than the policy's. `release.artifact` holds the CMake script and the verifier to the
  same text for both channels, and `release.candidate` checks that the
  configure command passes the channel; every candidate's seal step reads
  its staged file, so a production one is first read for real by 1.0's
  first production candidate. See
  [what a package holds](../docs/develop/releasing.md#what-a-package-holds).

## Done

- [x] **REL-26 — The packages' VERSION.txt names their release channel.**
  1 December 2026, PR #480
  ([what a package holds](../docs/develop/releasing.md#what-a-package-holds)).

## Decisions: Releases

- **1 December 2026 (REL-26).** A production package's `VERSION.txt`
  reads `Convolver X.Y.Z` then `Release.`; developer previews keep
  "Developer preview; production qualification incomplete." (jrp chose
  "Release." from three wordings, including "Production release." and the
  version line alone).
