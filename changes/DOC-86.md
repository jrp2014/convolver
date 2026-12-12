<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-86

## For contributors

- Build guide (DOC-86): the dependency policy now says that a release is a
  tag upstream publishes as stable, never a branch head, an untagged commit
  or a beta; lists PFFFT, its 1.3.2 lower bound and where its version is
  recorded; names what is not taken from a newest release, and why (Ooura's
  copy, pinned actions and hooks, benchmark kits, `historical/`); and says
  that a published release's `Convolver-source.tar.gz` manifest is the
  lasting record of what it was built from. Configuration downloads PFFFT
  in a fresh PFFFT build, which the build guide's summary had denied. The
  FFT pages now say that PFFFT `237ffa283b17` is the commit the November
  review and Mac trial read, not what a build uses. See
  [supporting libraries](../docs/develop/build.md#supporting-libraries).

## Done

- [x] **DOC-86 — Document the latest-release dependency policy.**
  12 December 2026
  ([supporting libraries](../docs/develop/build.md#supporting-libraries)).

## Decisions: Licences and dependencies

- **12 December 2026.** Builds pick up each dependency's newest tagged
  release, never an upstream head (jrp: "Document our policy (picking up
  latest tagged releases)"). PFFFT, adopted after the 24 October 2026
  decision, follows the same rule; its 1.3.2 minimum (FFT-2) is a lower
  bound, not a pin. See
  [supporting libraries](../docs/develop/build.md#supporting-libraries).
