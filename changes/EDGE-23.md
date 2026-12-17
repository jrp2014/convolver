<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-23

## Added

- Plug-ins (EDGE-23): the VST3 and Audio Unit windows show a **Processing
  time** line under Technical details, and Copy Diagnostics includes it:
  the host's largest block and its time, Convolver's average and longest
  time per block, the longest as a share of the largest block's time, and
  how many blocks took longer. It measures Convolver's own processing
  only, and not offline renders. The Audio Unit now takes the host's
  offline render property. See [the plug-in window](../docs/use/plugin-window.md#what-the-window-shows).

## Done

- [x] **EDGE-23 — Show whether the computer keeps up.** 17 December 2026
  ([the plug-in window](../docs/use/plugin-window.md#what-the-window-shows)).
