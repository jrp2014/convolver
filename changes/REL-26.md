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
  staged package whose file does not suit its channel; `release.artifact`
  tests both channels. See
  [what a package holds](../docs/develop/releasing.md#what-a-package-holds).

## Done

- [x] **REL-26 — The packages' VERSION.txt names their release channel.**
  1 December 2026, PR #480
  ([what a package holds](../docs/develop/releasing.md#what-a-package-holds)).
