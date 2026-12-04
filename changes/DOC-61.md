<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-61

## Changed

- Documentation (DOC-61): the README opens with a three-step quick start
  (which file to download, including how to tell an Apple silicon Mac from
  an Intel one, installing, and playing an example in a host) and the
  "Start here" table, ahead of the measurements; its download links name
  0.22.68, the latest preview, and the Windows column names the 32-bit
  package and links Microsoft's Visual C++ runtime page. Your first sound
  in a host says where the installers put the examples on macOS and
  Windows, and the user guides share a "Using Convolver" breadcrumb. See
  the [README](../README.md#quick-start) and
  [where the examples are](../docs/use/first-sound-in-a-host.md#where-the-examples-are).

## Done

- [x] **DOC-61 — Put the quick start first for new users.** 3 December
  2026 ([README](../README.md#quick-start)).

## Decisions: Documentation

- **3 December 2026.** Turn on GitHub Discussions with a Q&A category, so
  new users can ask setup questions without filing a bug; the guides point
  there once it is on.
- **3 December 2026.** Plan a website for the user guides for 1.0, built
  from `docs/use/` itself so that the pages keep one source (DOC-64). See
  [TODO](../TODO.md).
