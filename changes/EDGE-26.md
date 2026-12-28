<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-26

## Added

- **Width** makes a stereo reverb narrower, down to mono at 0%, or wider, up to
  200%, without touching the dry sound. It acts on filters with two inputs and
  two outputs whose outputs are each fed by their own input, and can be
  automated.

## Fixed

- In the Linux window, a number selected in the box of **Gain** or **Mix** to
  type over stays selected when the host changes a setting at that moment.
  What was typed could be added to the old number.

## Done

- [x] **EDGE-26 — Optional stereo width for reverb.** 28 December 2026, PR #936
  ([Width](../docs/use/plugin-settings.md#width)).
