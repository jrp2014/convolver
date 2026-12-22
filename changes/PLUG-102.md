<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-102

## Changed

- Documentation (PLUG-102): the README's and guides' pictures of the
  plug-in window, and of the macOS installer, show 1.4.53's rearranged
  window, taken in its release smoke test. See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).

## For contributors

- Host testing (PLUG-102): steps for the rearranged window in a host, on
  macOS with VoiceOver, the keyboard order and Dark, on Windows with
  Narrator and a second host, and a newcomer's walkthrough without
  coaching; the release smoke test also takes the guides' Mismatch
  picture. See [the window in a host](../docs/develop/host-testing.md#the-window-in-a-host).

## Decisions: Plug-in behaviour

- **21 December 2026.** PLUG-102's walkthrough with a listener new to
  Convolver runs once step 7 of the filter banks plan has made Response the
  window's default view, not on today's window: a tester is new only once,
  and should meet the window most users will get. The host checks go ahead
  now. See [the window in a host](../docs/develop/host-testing.md#a-newcomers-walkthrough-of-the-window).
