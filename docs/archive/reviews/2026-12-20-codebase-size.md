<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Codebase size, 20 December 2026

> **Dated record.** jrp asked how the code could lose thousands, or tens of
> thousands, of lines with no change in what it does. This is the answer,
> measured on `main` at `127ed82` (1.4.39), and what he chose. TEST-5
> carried out the one option he took.

## Summary

The product's code cannot lose thousands of lines without losing features,
tests or explanation: it has almost no copied or unused code. Tens of
thousands of lines could only leave the working tree by moving code and
records that never run, and each of those moves would reverse a standing
rule. jrp chose to remove the repeated setup in the VST3 adapter tests
(TEST-5) and left the other options unanswered.

## Lines by area

Lines of the files Git tracks, comments and blank lines included; the
product's code and comment counts are from `cloc` 2.12.

| Area | Lines | Notes |
| --- | ---: | --- |
| Product: core, command line and plug-ins | about 45,000 | About 34,000 of code and 9,000 of comments |
| Vendored Ooura FFT (`portable/third_party/`) | 3,300 | Kept as released |
| Tests | about 93,000 | 57,000 C++, 33,000 Python |
| Build, release and maintenance scripts, CMake, packaging | about 23,000 | |
| CI workflows (`.github/`) | about 5,000 | |
| Current documentation | about 34,000 | Plus 9,600 in `CHANGELOG.md` |
| Dated records | about 72,000 | `docs/archive/` 27,000, raw data in `docs/benchmarks/` 28,000, `docs/review-2026-10/` 9,000, `docs/historical/` 8,000 |
| `historical/` | 105,000 | The 2005–2006 Windows code |
| Files from released builds (`tests/upgrade/`) | 1.7 million | Saved state; 4,178 files, 315 of them distinct |

## Why the code itself does not shrink

- **Copied code.** `jscpd` 4 (with `--max-size 5mb`, or the largest files
  are skipped) found 34 copied lines in the product, in 4 places, and 918
  in the tests, in 101 places: 0.1% and 1%.
- **Unused code.** Every function `ctags` lists in `portable/`, `include/`
  and `plugins/` was searched for outside its definition. Fewer than 300
  lines were never named elsewhere, nearly all of them SDK functions that
  hosts call (such as the Audio Unit's `GetParameterInfo`) or hooks the
  tests use.
- **Tests.** The tooling tests are already tables of cases. Only 47 long
  assertion strings appear in more than one area's tests, so the format
  suites do not repeat each other's checks, and no group of tests could be
  retired with another catching the same defects at the same point.
- **Scripts.** Every script in `scripts/` is used by a workflow, a test,
  CMake or a page.

## The options

| Option | Lines | What stands in the way |
| --- | ---: | --- |
| Move the parts of `historical/` no test reads to a permanent tag. The regression, identity and `.cfg` checks read only `convolution/`, `convolverPipe/`, `convolverCMD/`, `convolverVST/` and `configs/`, about 15,000 lines; the rest is the DirectX sample framework (33,000), `makeIR/` (23,500, of which one IR description is 22,000), the WMP and DirectShow front ends, installers and media | about 75,000 | `AGENTS.md` keeps `historical/` as preserved |
| Move `docs/archive/`, `docs/review-2026-10/` and the raw CSV files behind `docs/benchmarks/` to a tag or release asset, keeping the summaries | about 60,000 | The [documentation guide](../../develop/documentation.md) keeps dated evidence in `docs/archive/`, and measurement claims would cite a tag |
| Remove the repeated setup in `tests/vst3/adapter_tests.cpp` | hundreds | None: jrp chose this (TEST-5) |
| Remove history from test comments ("Before, …"), which the changelog also holds | 1,000 to 2,000 | Trades explanation for lines; not recommended |

Not offered: sharing the identical files of `tests/upgrade/` (every
folder stays whole, decided 4 December 2026) and splitting `host.hpp`
(only around a real dependency boundary, decided 11 December 2026). Too
small to offer: trimming the vendored Ooura FFT's unused routines (about
350 lines, and vendored code stays as released) and the repeated CI steps
(about 200 lines).
