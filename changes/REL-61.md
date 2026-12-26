<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-61

## Fixed

- Windows installers (REL-61): a silent installation (`/S`) on a computer
  without the Microsoft Visual C++ runtime ends with exit code 1. It showed
  a message and waited for an answer, which an unattended installation never
  gets. A silent x64 installation on 32-bit Windows did the same. See
  [Windows](../docs/use/install.md#windows).

## Done

- [x] **REL-61 — Silent Windows installs that never wait.** 25 December
  2026 ([Windows](../docs/use/install.md#windows)).
