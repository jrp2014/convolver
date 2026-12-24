<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-120

## Fixed

- Plug-in window (PLUG-120): a window that remembers a large size now
  leaves room for the host's own frame on the screen, in every host, and on
  Windows it measures the monitor the host's window is on instead of the
  main one. Before, a window as large as the screen could push the host's
  title bar or plug-in header off it. See
  [the plug-in window](../docs/use/plugin-window.md).

## For contributors

- Plug-in window (PLUG-120): `opening_size()` keeps `host_frame` (16 by 96
  units) free within the screen; the Windows editor takes the work area of
  the foreground window's monitor when that window is the plug-in's
  process's, otherwise of the monitor under the pointer, in units at that
  monitor's own DPI (`GetDpiForMonitor`).

## Done

- [x] **PLUG-120 — A remembered size leaves room for the host's frame.**
  24 December 2026
  ([plug-in contract](../docs/develop/plugin-contract.md#format-notes)).

## Decisions: Plug-in behaviour

- **24 December 2026.** Besides AU-28's rule for hosts that keep the
  window's size, every window leaves room for the host's frame on the
  monitor the host's window is on, so that no host opens it off the screen,
  named or not (jrp, agreeing the review of 24 December 2026).
