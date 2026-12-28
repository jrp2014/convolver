<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-14

## Decisions: Configuration and sound

- **28 December 2026.** Match loudness, Width and Report filter delay
  (EDGE-14, EDGE-26, EDGE-13) are built as designed, each off by default ("Agree
  all three"). Match loudness is a tick box, not a fourth Gain mode, and
  takes the place of the 12 dB warning proposed on 7 November 2026. Width is
  0 to 200%, for filters with two inputs, two outputs and a dry signal. The
  delay is reported for linear-phase filters only, with no typed delay. See
  the [design](../docs/project/plans/2026-12-28-loudness-width-and-delay.md).

## Decisions: Identities and file formats

- **28 December 2026.** VST3 and Audio Unit parameters 1006 Match loudness,
  1007 Width and 1008 Report filter delay; LV2 ports `match_loudness`, `width`
  and `report_filter_delay`, after `filter_slot`; host state version 8, written
  only when one of the three is not at its default. See the
  [design](../docs/project/plans/2026-12-28-loudness-width-and-delay.md#saving).
