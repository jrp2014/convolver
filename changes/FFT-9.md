<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# FFT-9

## For contributors

- FFT (FFT-9): fresh PFFFT builds select the maintained fork's newest stable
  release at configure time. Candidates build the exact source in their
  archive. PFFFT 1.3.2 includes the setup allocation fix previously carried
  locally. The allocation-failure test runs against the selected upstream
  sources.

## Done

- [x] **FFT-9 — Resolve the newest stable PFFFT in fresh builds.** Build
  pristine upstream C, report the resolved release, and retain offline
  candidate builds, notices and allocation-failure coverage. See the
  [build guide](../docs/develop/build.md#fft-backend).

## Decisions: Licences and dependencies

- **29 November 2026.** Resolve PFFFT's newest stable release when configuring
  a fresh build, so new builds can pick up an upstream release without a
  Convolver commit (FFT-9).
