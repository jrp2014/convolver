<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-21

## Changed

- Command line (DIAG-21): `--speaker-map config` is now `--speaker-map cfg`,
  naming the `.cfg` whose channel mask labels the output; `config` is
  refused with the new spelling as its fix. See
  [speaker labels](../docs/use/command-line.md#speaker-labels).
- Messages (DIAG-21): messages and labels use the
  [words Convolver uses](../docs/use/concepts.md#words-convolver-uses). An
  IR file a `.cfg` names is called an IR file, not a filter
  (`room.cfg:4:1: IR file 'irs/left.wav' not found`), and the gain advice
  says "Check how the IR files are scaled". The window's software line
  says "sound files read with", the log says a kept filter does not suit
  the host's present audio settings, and the stereo refusal suggests "a
  mono, stereo or true-stereo IR file". The LV2 Filter parameter's
  description names an IR file, a `.cfg` or a configuration list.

## Done

- [x] **DIAG-21 — The glossary's words in the remaining messages.** 3
  December 2026, PR #501
  ([words Convolver uses](../docs/use/concepts.md#words-convolver-uses)).

## Decisions: Identities and file formats

- **3 December 2026.** The command line's speaker-label option is spelled
  `--speaker-map cfg`, which "points directly to the `.cfg` file that
  supplies the speaker map" (jrp), replacing `--speaker-map config`; before
  1.0 the old spelling is not kept. See
  [speaker labels](../docs/use/command-line.md#speaker-labels).
