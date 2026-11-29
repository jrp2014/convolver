<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-38

## For contributors

- Documentation (DOC-38): the build guide no longer says that the VST3
  plug-in needs no sound-file library or that a plug-in build can turn I/O
  off: it reads the file chosen in its window with AudioToolbox on macOS and
  libsndfile on Linux and Windows, where `CONVOLVER_BUILD_IO=OFF` stops
  configuration. It says that the Audio Unit and VST3 plug-in can share a
  build tree, as the Mac preview recipe builds them; that the command-line
  tools use PFFFT when a plug-in is built beside them, as in the Linux and
  Windows packages; that pluginval validates all three formats; and which
  formats each package holds. The library guide counts four FFT backends
  ([which libraries each build uses](../docs/develop/build.md#which-libraries-each-build-uses)).

## Done

- [x] **DOC-38 — Wrong statements in the contributor build guide.**
  29 November 2026, PR #414, from john's documentation review of 0.22.16
  ([build from source](../docs/develop/build.md#which-libraries-each-build-uses)).
