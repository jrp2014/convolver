<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-40

## Changed

- Plug-ins (DIAG-40): a new status, **Silent**, replaces Active when the
  filter suits the host but nothing is heard: every value in its IR files
  is zero or too small to play, or the Gain mode cannot work out a gain
  for it, and Mix lets no dry signal through (Mix at 100%, or a filter
  whose inputs and outputs differ). The window's badge reads Silent with
  the orange warning symbol (a filled orange dot on Windows), and the
  host's Status parameter shows Silent with the same text as before, which
  says why. Where Mix still lets the dry signal through, the status stays
  Active, in orange, and both the Status text ("The filter plays as
  silence: only the dry signal plays") and the window's message ("Only the
  dry signal plays, as Mix lets it through.") say so.
  Silent is the last Status value, so saved automation of other parameters
  is unaffected. LV2's status port shows it as running, as it does Active.
  See [status and the Convolver log](../docs/use/plugin-status.md).
- Plug-ins (DIAG-40): the last places that called a Gain mode's gain a
  "figure" now speak of a gain worked out from the filter's IR values: the
  log's Gain mode line ("gain by Estimated: no filtered sound, as this
  mode cannot work out a gain from this filter's IR values", and "each
  filter gets its own gain when it loads" with no filter), the LV2 Gain
  mode port's description, and the Gain row of the settings page.

## For contributors

- Plug-ins (DIAG-40): `HostStatus::silent` (7) and a
  `host_status_value()` overload that takes the settings, since Silent
  depends on the Gain mode and Mix. The VST3 controller passes each Mix to
  the processor (`show_mix()`, as `show_bypass()` does) and rebuilds the
  Status when Mix moves between 0, in between and 100%, and passes a Mix
  or Bypass the host set before the halves paired when the pairing
  finishes (an outside review found Silent shown while Mix 50% played the
  dry signal), so hosts that show
  the Status without the window see Silent or Active at once; the Audio
  Unit refreshes its Status when Mix crosses 100%, as it already did for a
  Gain mode change. Tests: `status_lines` in
  `native.host`, `window_warnings` in `native.host_report` (Silent at Mix
  100%, Active with an orange box at 50%, Bypassed, a refusal while the
  silent filter is kept, and both Gain modes for a filter with no gain),
  `native.window_model`, `silent_follows_mix` in `vst3.adapter` (fails
  without the controller's Mix refresh), `silent_mix_set_before_pairing`
  (fails without the pairing step), and the Status value counts in the VST3 and Audio
  Unit adapter tests.

## Done

- [x] **DIAG-40 — A Silent status for a filter whose outputs are
  silent.** jrp asked what the badge should say instead of Active for a
  filter that plays as silence (after DIAG-39). 13 December 2026
  ([status and the Convolver log](../docs/use/plugin-status.md)).

## Decisions: Diagnostics

- **13 December 2026.** A filter that suits the host but whose outputs are
  silent shows the status Silent, not Active, but only when the outputs
  really are silent: every IR value zero or too small to play, or no gain
  in the Gain mode, with no dry signal from Mix. With the dry signal
  audible, or when only the speaker labels differ, it stays Active in
  orange, so Status still never names silence that is not happening (4
  December 2026). LV2's status port keeps its values. jrp chose "Add
  Silent status" when asked what the window should say instead of Active.
  See [status and the Convolver log](../docs/use/plugin-status.md).
