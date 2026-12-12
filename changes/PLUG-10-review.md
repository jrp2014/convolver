<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-10

## Fixed

- Plug-ins (PLUG-10): Reset Peaks pressed while audio plays no longer
  leaves meters that contradict themselves (samples over full scale with no
  peak, or counts without any audio), and one pressed while the host is
  stopped shows at once. In the Audio Unit's window, a Reset Peaks pressed
  while a filter loads now takes effect once the load finishes instead of
  being lost. The audio is unchanged. See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).
- Plug-ins (PLUG-10): on Windows, screen readers read every output's meter
  line, not only the name "Output levels", and the window's first size
  includes the Output section's line.
- Plug-ins (PLUG-10): the LV2 meter ports `output_peak` and `overs` are
  optional, as LV2 requires of ports added to an existing plug-in, so a
  host may leave them unconnected; Copy Diagnostics no longer shows an
  empty "( of audio)" without a sample rate; the LV2 `overs` description
  names Gain mode Clip-safe (Static) and says what to do when the
  unfiltered input is over full scale. See
  [LV2 ports](../docs/use/plugin-lv2.md#lv2-ports).

## For contributors

- Plug-ins (PLUG-10, Codex reviews of 12 December 2026): only the audio
  thread writes the meters, inside a sequence lock, and `reset_meters()`
  asks it to start them afresh; `native.host` `meters_reset_while_playing`
  resets and reads against a playing thread (17,047 of 3.9 million
  readings contradicted themselves before the change, none after).
  `HostMeters::loudest()`, `total_overs()`, `overs_words()` and
  `loudest_words()` give the window and Copy Diagnostics one calculation.
  `OutputMeterRow::over`, which nothing showed, is gone.

## Decisions: Releases

- **12 December 2026.** The next release is 1.3.0, not another 1.2.x: the
  LV2 meter ports added in PLUG-10 are new ports under the existing URIs,
  which LV2 allows only with a higher `lv2:minorVersion`, and Convolver's
  LV2 version moves its minor version only with VERSION's minor version
  (LV2-5). The pull request carries `version:minor`.
