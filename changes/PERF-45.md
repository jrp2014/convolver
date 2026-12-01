<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-45

## Changed

- Command line (PERF-45): quicker tools, with the same output.
  `convolver-equalizer-apo` exports the filters its check decoded rather
  than decoding every IR again, so a file cannot change between the two;
  `--inspect` and `--validate` look for text that is not UTF-8 without
  writing a JSON report they will not print, and write the report once when
  they do; and `--profile portable-paths` lists each folder once for each way a
  reference spells it, and opens each raw filter once to check its header.

## For contributors

- Tests (PERF-45): `native.inspection` checks that the filters inspection
  hands back beside its entries are those loading each entry gives, and
  that a list that will be refused keeps none of them.

## Done

- [x] **PERF-45 — Quicker command-line tools.** 1 December 2026, PR #476
  ([command line](../docs/use/command-line.md)).
