<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-35

## For contributors

- Scripts (REL-35): the release scripts, the LV2 plug-in's Turtle generator
  and the repository checks run on Python 3.8 and 3.9 again, as the build
  guide says they do. Generating the macOS installer's tidy script raised
  `TypeError` on Python 3.9 (macOS's own `python3`), because
  `Path.write_text()` takes `newline=` only from Python 3.10, and the
  repository checks used `str.removesuffix` (3.9). They now write through
  `open(..., newline='\n')`, and the repository checks reject those calls,
  which ruff does not report
  ([automated checks](../docs/develop/workflow.md#automated-checks)).

## Done

- [x] **REL-35 — Run the scripts on Python 3.8 and 3.9 again.** 4 December
  2026, from an external review of 0.22.68 to 0.22.75
  ([compilers and CI machines](../docs/develop/build.md#compilers-and-ci-machines)).
