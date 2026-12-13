<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-42

## Changed

- Plug-ins (DIAG-42): the Status text for a filter the Gain mode has no
  gain for says so in the window's words: `Silent: the Gain mode has no
  gain for this filter.`, or `The Gain mode has no gain for this filter:
  only the dry signal plays.` when Mix lets the dry signal through. It
  said "no gain figure", a word DIAG-39 removed from the window. The Gain
  mode and Mix rows of the settings page speak of gains too. See
  [status and the Convolver log](../docs/use/plugin-status.md).

## Done

- [x] **DIAG-42 — Say "gain", not "figure", in the Status text.** Found
  by an outside review of 13 December 2026. 13 December 2026, PR #662
  ([status and the Convolver log](../docs/use/plugin-status.md)).
