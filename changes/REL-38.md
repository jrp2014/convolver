<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-38

## Changed

- Release notes (REL-38): beside the download picker, a preview's notes
  now say to install the Visual C++ runtime for the Windows installer's
  architecture first, `vc_redist.x64.exe` or, for the 32-bit files,
  `vc_redist.x86.exe`; the known limitations no longer repeat it for the
  x64 package alone ([releasing](../docs/develop/releasing.md#candidates)).

## Done

- [x] **REL-38 — Name the Windows runtime beside the download picker.**
  4 December 2026, from an external review of 0.22.41 to 0.22.75.
