<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-28

## Added

- Packages (REL-28): a 32-bit Windows package for 32-bit hosts,
  `Convolver-VERSION-windows-x86.zip` and its unsigned installer, with the
  same VST3 plug-in, tools, examples and guides as the x64 one. It needs the
  x86 Visual C++ runtime, installs to the 32-bit Program Files and Common
  Files folders beside an x64 installation, and uses more processor time
  than the x64 plug-in. See
  [32-bit Windows hosts](../docs/use/install.md#32-bit-windows-hosts).

## For contributors

- Releases (REL-28): `windows-x86` in the release policy; the candidate
  workflow builds it on Windows Server 2022 with `-A Win32` (its libraries
  too), `verify_artifact.py` requires x86 (14C) binaries for it, the NSIS
  script takes the architecture from the generated `architecture.nsh`, and
  a clean-machine job installs it with a 32-bit Python. The installer no
  longer has `InstallDirRegKey`, which NSIS read in the 32-bit registry view
  and which the x64 installer never wrote there, and refuses to install into
  the folder the other architecture's installation records. See
  [candidates](../docs/develop/releasing.md#candidates) and
  [32-bit Windows](../docs/develop/build.md#32-bit-windows).

## Done

- [x] **REL-28 — Publish a 32-bit Windows package.** 30 November 2026,
  PR #454 ([32-bit Windows hosts](../docs/use/install.md#32-bit-windows-hosts),
  [32-bit Windows build](../docs/develop/build.md#32-bit-windows),
  [FFT on 32-bit x86](../docs/develop/fft-backends.md#32-bit-x86)).

## Decisions: Releases

- **30 November 2026.** john: publish a 32-bit Windows VST3 package, with its
  own line in the release notes, as a niche selling point; no 32-bit Linux
  package. The documentation says where to get it, how to build it and what
  it lacks against x64. See
  [32-bit Windows hosts](../docs/use/install.md#32-bit-windows-hosts).
