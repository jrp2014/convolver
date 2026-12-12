<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-35

## Changed

- Command-line tools (DIAG-35): `convolver`, `convolver-preset` and
  `convolver-equalizer-apo` now all exit with status 0 on success, 1 for
  an operational failure (a file that cannot be read or written, an
  invalid filter configuration, a render error) and 2 for incorrect
  command-line usage (a missing argument, an unknown option, an option
  value it does not take). These used to exit with 1 and now exit with 2:
  every usage mistake when rendering with `convolver` or running
  `--tune-fft`, including a `--dither` or `--noise-shaping` value it does
  not take and `--fft-plan measure`, `patient` or `exhaustive` in a build
  without FFTW; and in `convolver-preset`, a `--name` or a preset name
  taken from an output's file name that it cannot store, an output name of
  no known preset format, and `--sample-rate`, `--input-channels` or
  `--output-channels` with a `.vstpreset` input. **A script that tests for
  1 after one of these mistakes must now expect 2.** Each tool's `--help` lists the
  statuses. See [exit status](../docs/use/command-line.md#exit-status).

## Fixed

- Configuration files (DIAG-35): a `.cfg` whose sample rate has a
  fraction, such as `48000.5 2 2 3`, is refused with a message that the
  sample rate must be a whole number, instead of being read as a
  configuration list whose first entry is the header line. It is told
  apart from a list only when its first line cannot be anything else: a
  number with a fraction, two whole channel counts and a hexadecimal mask,
  followed by a line of delays. See
  [fields and their checks](../docs/use/configuration.md#fields-and-their-checks).

## Done

- [x] **DIAG-35 — The same exit statuses from every command-line tool, and a
  message for a fractional sample rate.** 12 December 2026, PR #643
  ([exit status](../docs/use/command-line.md#exit-status)).

## Decisions: Diagnostics

- **12 December 2026.** Every Convolver command-line tool uses the same
  exit statuses: 0 success; 1 operational failure, including unreadable
  files, invalid filter configurations or rendering errors; 2 incorrect
  command-line usage, including missing arguments, unknown options and
  invalid option values. jrp: "This makes scripting more predictable and
  distinguishes an incorrectly invoked command from one that encountered a
  processing problem." The change is recorded in the changelog, because
  existing scripts may test for 1. A `.cfg` with a decimal sample rate
  gets its own diagnostic, that the rate must be a whole number, where it
  can be identified unambiguously. See
  [exit status](../docs/use/command-line.md#exit-status).
