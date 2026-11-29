<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT-9

## For contributors

- FFT (FFT-9): fresh PFFFT builds select the maintained fork's newest stable
  release at configure time. Release candidates record the exact source used.

## Decisions: Licences and dependencies

- **29 November 2026.** Resolve PFFFT's newest stable release when configuring
  a fresh build, so new builds can pick up an upstream release without a
  Convolver commit (FFT-9).
