<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-72

## Fixed

- Plug-ins (ROBUST-72). At the minimum Gain,
  [Match loudness](../docs/use/plugin-settings.md#match-loudness) can be
  cleared for a filter that already plays as loud as its input. In a blind
  test with Match levels off, the note under Gain says how far the level
  dropped when Gain stops at +24 dB. The help for Match loudness says when a
  `.cfg` is matched.
- Guide (ROBUST-72). [Taking an aligned copy](../docs/use/line-up-speakers.md#4-take-the-alignment-to-another-program)
  says to leave Width at 100% while you use the copy, as does the message
  when Convolver refuses one.

## Done

- [x] **ROBUST-72 — Close four gaps left by ROBUST-71.** 1 January 2027, PR
  #984 ([settings](../docs/use/plugin-settings.md#match-loudness)).

## Host look

- ROBUST-72: In REAPER, with the echo playing, click Reverb in the Show bar
  and rest the pointer on Match loudness. Does the help end by saying when a
  configuration is matched, with all of its text on the screen?
