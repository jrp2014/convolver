<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-31

## Changed

- Plug-ins (DIAG-31): Clip-safe now says when it plays a filter far quieter
  than music needs, as it does a long reverb. The note under the window's
  Gain row reads "Plays far quieter than music needs: try Auto (Estimated).", or
  gives Estimated's figure once it is known; the log line for choosing
  Clip-safe adds the same advice; and the Theoretical peak note in Clip-safe
  says the bound is rarely reached by music. Nothing that plays changes. A
  user who chose Clip-safe to tame occasional overloads on a 7 s cathedral
  reverb heard silence: its bound of +37.9 dB turned the reverb down by
  37.9 dB, about 35 dB below Estimated, and only the figure in the Gain box
  hinted why. See [settings](../docs/use/plugins.md#settings).

## For contributors

- DIAG-31: `FilterGains::bound_far_above_music`, found with the bound from
  `bound_far_above_music()` (the PLUG-52 test, now shared with the report's
  Theoretical peak note), feeds `gain_note()` and `gain_mode_line()`.
  `vst3.adapter`'s `gain_modes()` adds a filter with a +54.2 dB bound:
  Clip-safe plays the same output as Manual at that gain, so a large cut is
  checked directly, not only a 0 dB one. Measured before the change, with a
  stand-in 7.13 s stereo reverb whose bound is +37.9 dB driven through the
  VST3 processor and controller (0.22.87 on x86-64 and 32-bit x86, and
  1.1.0): Clip-safe matched Manual at −37.9 dB within 3.8e-7 of the peak,
  and a unity impulse played bit-identically in Clip-safe and Manual at 0 dB.

## Done

- [x] **DIAG-31 — Say when Clip-safe plays a filter far too quietly.**
  7 December 2026, [PR #582](https://github.com/jrp2014/convolver/pull/582):
  the Gain row note, the log line and the Theoretical peak
  note in Clip-safe name Estimated when the bound is far above what music
  makes through the filter
  ([settings](../docs/use/plugins.md#settings)).

## Decisions: Diagnostics

- **7 December 2026.** After a user's report that Clip-safe made a long
  reverb inaudible, which measurement showed was the correct −37.9 dB cut,
  jrp chose to explain the cut in the plug-in (a note under the Gain row)
  rather than only reply to the user or wait for more diagnostics. See
  [settings](../docs/use/plugins.md#settings).
