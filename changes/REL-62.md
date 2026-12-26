<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-62

## Removed

- C++ library (REL-62): the explanation for asking CMake for the `host`
  component, which only the previews up to 0.19 installed. `find_package`
  still refuses it, with the message any unknown component gets. See
  [the installed package](../docs/develop/library.md).

## For contributors

- Releases (REL-62): the check of the kept debugging symbols
  (`symbols.py`) reads one architecture from each Mac file, as every Mac
  package has, and refuses a universal one. See
  [candidates](../docs/develop/releasing.md#candidates).

## Done

- [x] **REL-62 — No support for the `host` component or universal Mac
  files.** 25 December 2026 ([library](../docs/develop/library.md),
  [candidates](../docs/develop/releasing.md#candidates)).

## Decisions: Releases

- **25 December 2026.** No universal Mac package is planned: the Intel and
  Apple silicon packages stay separate, and the symbol check reads one
  architecture from each file (jrp, answering "No" when the code audit asked
  whether one was still planned; REL-62). See
  [candidates](../docs/develop/releasing.md#candidates).
- **25 December 2026.** CMake no longer explains what became of the `host`
  component, which previews up to 0.19 installed (REL-19); asking for it
  gives the message for any unknown component (jrp, answering "No" to keeping
  the explanation in the code audit; REL-62). See
  [package guide](../docs/develop/library.md).
