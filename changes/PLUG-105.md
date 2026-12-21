<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-105

## Changed

- Plug-in windows (PLUG-105): on macOS, VoiceOver no longer announces
  samples over full scale that had already gone over when the window
  opened, as Narrator and NVDA already did not and as a problem the window
  opens with is not announced; samples going over while it is open are
  still announced once. See [Convolver's window](../docs/use/plugin-window.md).

## For contributors

- Plug-in windows (PLUG-105): what the macOS and Windows windows both decide
  as a report or the meters change has one home in the window model,
  tested without a window: when Speakers lays out its rows, holds back
  levels while its rows are selected and announces samples over full
  scale, the bar's tooltip then, when a problem is announced, the
  problem's kind in words, the fix's button and the workspace the next
  window opens on. The Windows window's screen-reader annotations
  (`editor_win_access.cpp`) and its calls to the Windows shell
  (`editor_win_shell.cpp`) moved out of `editor_win.cpp`, so only those
  files include oleacc and UI Automation, or the shell's interfaces. Audio,
  saved state and diagnostic text are unchanged. See the
  [architecture](../docs/develop/architecture.md#the-shared-macos-window).

## Done

- [x] **PLUG-105 — Shared editor behaviour after Option E.** 21 December
  2026, PR #758 ([architecture](../docs/develop/architecture.md#the-shared-macos-window)).
