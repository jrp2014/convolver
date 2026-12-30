<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-14

## Added

- **Match loudness** (EDGE-14) plays a reverb as loud as the sound going in, whatever
  level its file was made at, with Gain on top. It acts on sound files used
  directly; a `.cfg` plays as it was designed. A project or preset saved with
  it, or with Width or Report filter delay, does not open in the VST3 plug-in
  of 1.6 or earlier, and in the Audio Unit and LV2 plug-ins of those versions
  the reverb plays at its full level.

## Done

- [x] **EDGE-14 — Match the loudness of a reverb response, as an option.** 28
  December 2026, PR #936
  ([Match loudness](../docs/use/plugin-settings.md#match-loudness)).

## Host look

- EDGE-14: In REAPER, with the echo playing, choose a reverb WAV file in
  Convolver's window, click Reverb in the Show bar and tick Match loudness, then
  untick it. While it is ticked, does the reverb play about as loud as the sound
  going in? Does unticking it keep the level you heard and say what Gain is now,
  and does one Undo bring each change back?
- EDGE-14: Deeper check voiceover: the Show bar has a fourth view, Reverb, with
  Match loudness and Width in it. Does VoiceOver name both, and say when one
  cannot be used and why?
- EDGE-14: Deeper check keyboard: the Reverb view and the box beside Latency are
  on the keyboard's path. Do Tab and Shift-Tab reach both and leave them?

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
