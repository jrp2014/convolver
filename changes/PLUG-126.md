<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-126

## Fixed

- The Response view (PLUG-126), in the macOS window (VST3 and Audio Unit) and
  the Windows window (VST3):
  - Impulse, for an output that stays silent, drew a "First arrival 0.000 ms"
    mark left of the plot. It now draws none;
  - a choice that could not be saved, because another program held the file or
    the disk was full, was forgotten without a word. The Convolver log now
    says so once, and why. Two hosts saving at the same moment can no longer
    leave the file empty, which put every choice back to its default;
  - on macOS, a drag that left the plot stopped the cursor where the pointer
    crossed the edge, or short of it. It now follows to the plot's end, as on
    Windows ([Response](../docs/use/plugin-window.md));
  - on macOS in VST3, closing the window during an analysis left the
    analysis running until it was done. It now stops, as in the other windows.

## For contributors

- The Audio Unit window (PLUG-126) refuses an analysis with too few values for
  its cells instead of reading past them; Convolver itself never sends one.
  Recent Filters and the Response choices are saved by one function,
  `portable/replace_file.hpp`.

## Done

- [x] **PLUG-126 — Correct six faults in the Response view.** 26 December
  2026, from the codebase audit of v1.4.82
  ([Response](../docs/use/plugin-window.md)).
