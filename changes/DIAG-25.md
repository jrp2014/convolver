<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-25

## Fixed

- Plug-ins (DIAG-25): messages inside a host no longer name command-line
  options, files in the source repository or a libsndfile version. A raw
  (`.pcm` or `.raw`) filter that cannot be read says that plug-ins read raw
  filters as mono 32-bit float and suggests converting it to WAV, in place
  of `--raw-filter-format`; `convolver-preset` and
  `convolver-equalizer-apo`, which have no such option either, say the same
  of themselves. The command line's advice for a raw
  filter no longer mentions a channel count (raw filters are always mono)
  or `--raw-format`, which is for `--input`, and a sample that is not a
  number is no longer put down to a file cut short. The Gain mode tooltip explains
  Estimated and Clip-safe without `convolver --gain-db`. A file of no bytes,
  a `.wav` included, is called empty, not "the configuration is empty ...
  see docs/use/configuration.md". A Wave64 file with A-law or µ-law samples
  is refused without naming libsndfile 1.2.2, which the Mac plug-ins do not
  use, and a FLAC or Ogg file in a package without those codecs no longer
  suggests rebuilding Convolver. See
  [IR file formats](../docs/use/configuration.md#ir-file-formats).

## For contributors

- Tests (DIAG-25): `native.cli` checks the empty file and the raw filter's
  advice; `native.filter_file` checks a short and a NaN raw filter's
  message from a plug-in, `convolver-preset` and the command line;
  `export.equalizer_apo` runs the exporter on a short and a NaN raw filter.

## Done

- [x] **DIAG-25 — No command-line options or repository paths in the
  plug-ins' messages.** 4 December 2026, PR #517
  ([IR file formats](../docs/use/configuration.md#ir-file-formats)).
