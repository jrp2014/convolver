<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-53

## Fixed

- Messages (DIAG-53), in every plug-in format and the command-line tools on
  every platform unless one is named:
  - a folder chosen, dropped or named as a filter is now called a folder.
    The message said that reading had failed part way and to copy the file to
    a local disk (macOS and Linux), or suggested a permission problem
    (Windows);
  - after a mono filter was refused, and the track then became one it suits,
    Status in the plug-ins gave channel counts that no longer conflicted. It
    now says that the channels have changed since;
  - `convolver-equalizer-apo` gives the column of a mistake in a `.cfg`, as
    `convolver --validate` does; it gave only the line;
  - `convolver --validate --profile portable-paths` warns about a colon in a
    file's name, which Windows cannot store; it called the name valid
    ([publishing filters](../docs/use/publish-filters.md));
  - `convolver --tune-fft` with `--fft-plan estimate` ends with status 2, as
    other options that contradict each other do; it ended with 1. Only builds
    with FFTW have it, which the packages are not.

## For contributors

- A sentence no host could show is gone from the plug-ins' report (DIAG-53).

## Done

- [x] **DIAG-53 — Correct five messages the codebase audit found.**
  26 December 2026 ([messages](../docs/use/troubleshooting.md)).
