<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-68

## For contributors

- Records (DOC-68): the status page names the newest named-host results
  (the signed 0.22.68 in REAPER and GarageBand), the current oracle error,
  idle after the tail measured on the M5 Max as well, and Ardour 9 for the
  automated Flexible-I/O check. TODO is brought up to date with `main` at
  0.22.76, parks features and optimisation until after 1.0, and gains
  REL-39 (renaming `InspectionOptions::block_frames`), REL-40 (macOS 15 as
  the minimum and the Intel Mac's test under Rosetta) and COMPAT-2 (which
  released builds' files are captured from 1.0). See
  [status](../docs/project/status.md) and
  [TODO](../TODO.md#execution-priorities).

## Done

- [x] **DOC-68 — Bring the status page and TODO up to date for the path to
  1.0.** 4 December 2026, PR #510 ([status](../docs/project/status.md)).

## Decisions: Releases

- **4 December 2026.** Until 1.0, only fixes, the independent
  walkthrough's findings (REL-3) and the work 1.0 needs (REL-32, REL-39,
  REL-40, VST3-35, DIAG-22) go ahead; PLUG-10, PLUG-45, PERF-50, PERF-55,
  VST3-33, IO-2 and the EDGE items wait until after 1.0 (jrp, accepting
  the recommendations of the review of 4 December 2026). See
  [TODO](../TODO.md#execution-priorities).
- **4 December 2026.** The installed C++ interface at 1.0: only
  `InspectionOptions::block_frames` is renamed, to `latency_frames`, since
  it has meant the latency since PERF-2. `Dither::rectangular`,
  `NoiseShaping::second_order` and `NoiseShaping::sony_sbm` stay, and
  `Diagnostic::code`, `InspectedConfiguration::layout` and
  `SelectionStep::outcome` stay strings, as the JSON report's schema.
  `Quantizer`'s private members stay inline, since the packages are static
  libraries without a stable ABI (jrp, REL-39). See
  [package guide](../docs/develop/library.md).
- **4 December 2026.** 1.0's minimum systems are the oldest the
  clean-machine jobs run: macOS 15, with the Mac deployment target raised
  from 14 to match, and Windows 11, with the Windows Server 2025 and
  Windows 11 on Arm jobs as its evidence (jrp, REL-40). See
  [candidates](../docs/develop/releasing.md#candidates).
- **4 December 2026.** 1.0's Intel Mac host test may be the `macos-x86_64`
  plug-in in a host running under Rosetta on Apple silicon, recorded as a
  test under Rosetta; the Intel CI runners keep testing the AVX2 kernels,
  which the Intel build did not choose under Rosetta on jrp's Mac
  ([measurement](../docs/develop/fft-measurements.md#compiler-flags-on-apple-silicon))
  (jrp, REL-40). This settles what the 4
  December decision on previews left open for 1.0. See
  [production gates](../docs/develop/releasing.md#production-gates).
- **4 December 2026.** Every folder of released builds' files in
  `tests/upgrade/` stays; from 1.0, only formal releases and the previews
  that change the saved state are captured (jrp, COMPAT-2). See
  [files from released builds](../tests/upgrade/README.md).
