<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-129

## Fixed

- On Windows, Recent Filters and the Response view's choices (PLUG-129) are
  saved when another program, such as a second host or a virus scan, has
  their file open for a moment. That one change was lost. The save is now
  tried for about a tenth of a second.

## Done

- [x] **PLUG-129 — Save Recent Filters and Response choices held for a
  moment.** 26 December 2026, from an outside audit of v1.4.98
  ([Response](../docs/use/plugin-window.md)).
