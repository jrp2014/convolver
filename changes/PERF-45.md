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
  Listing a whole folder once makes many references into a large folder
  much quicker, but one reference found early in it a little slower: with
  18,000 names, 25 references to a late one took 19.3 ms instead of 275,
  and one early exact match 12.5 ms instead of 6.7 (jrp's warm Release
  runs on a Mac, 1 December 2026).

## For contributors

- Tests (PERF-45): `native.inspection` checks that the filters inspection
  hands back beside its entries are those loading each entry gives, and
  that a list that will be refused keeps none of them.

## Done

- [x] **PERF-45 — Quicker command-line tools.** 1 December 2026, PR #476
  ([command line](../docs/use/command-line.md)).
