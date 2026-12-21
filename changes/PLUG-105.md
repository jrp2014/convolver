<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-105

## Fixed

- Plug-in windows (PLUG-105): on macOS, the Speakers button's tooltip
  while samples are over full scale names the workspace as it is now
  (Speakers or Outputs), also when the outputs gain or lose speaker names
  meanwhile, as on Windows. See [Convolver's window](../docs/use/plugin-window.md).

## For contributors

- Plug-in windows (PLUG-105): what the macOS and Windows windows both decide
  as a report or the meters change has one home in the window model,
  tested without a window: when Speakers lays out its rows, holds back
  levels while its rows are selected and announces samples over full
  scale (never what a window opens with, as both windows already did), the
  bar's tooltip then, when a problem is announced, the problem's kind in
  words, the fix's button and the workspace the next window opens on. How
  each window orders and styles the text of Speakers' rows and of a
  problem stays with the window. The Windows window's screen-reader
  annotations (`editor_win_access.cpp`) and its calls to the Windows shell
  (`editor_win_shell.cpp`) moved out of `editor_win.cpp`, so only those
  files include oleacc and UI Automation, or the shell's COM interfaces.
  Audio, saved state and diagnostic text are unchanged. See the
  [architecture](../docs/develop/architecture.md#the-shared-macos-window).

## Done

- [x] **PLUG-105 — Shared editor behaviour after Option E.** 21 December
  2026, PR #758, before the Windows window's first check in a host, at
  jrp's request ([architecture](../docs/develop/architecture.md#the-shared-macos-window)).
