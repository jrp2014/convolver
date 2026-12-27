<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-124

## Fixed

- Windows VST3 window (PLUG-124): opening on a monitor scaled differently from
  the primary display now sizes the initial window in the target monitor's
  pixels instead of converting at the primary display's system DPI before
  attachment. See [the plug-in window](../docs/use/plugin-window.md).
