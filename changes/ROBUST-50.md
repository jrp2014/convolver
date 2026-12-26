<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-50

## Fixed

- `convolver --help` (ROBUST-50) no longer shows `--block-size` as if
  `--tune-fft` needed it, and names `--fft-time-limit` beside `--fft-plan`
  there. See [the command line](../docs/use/command-line.md).

## For contributors

- The command-line tools lose repeated steps and checks for cases that cannot
  happen (ROBUST-50): `convolver-preset` reports every usage mistake through
  one function, the inspection's JSON writes a measurement and a file's path
  in one call each, `--compare` uses the shared usage error and pipe check,
  and `convolver-equalizer-apo` no longer guards against filters its
  inspection has already refused. Their output stays the same.

## Done

- [x] **ROBUST-50 — Remove dead and repeated code in the command-line tools.**
  26 December 2026, from the codebase audit of v1.4.82
  ([components](../docs/develop/architecture.md)).
