<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-103

## For contributors

- Plug-ins (PLUG-103): `HostFilter` keeps each part of its state once.
  Whether it holds a filter is the accepted filter itself, and how the last
  start left it is the start's failure record, whose kind tells a kept,
  unsuited filter from a processor that could not be built; only the
  failed-first-load and awaiting flags remain as members of their own. The
  `State` value of PLUG-72, which repeated those records beside them, is
  gone. No change to audio, saved state or diagnostic text. See
  [states and transitions](../docs/develop/plugin-contract.md#states-and-transitions).

## Done

- [x] **PLUG-103 — Keep `HostFilter`'s state once.** 19 December 2026,
  PR #716 ([states and transitions](../docs/develop/plugin-contract.md#states-and-transitions)).
