<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-119 (Gain)

## Added

- Plug-in windows (PLUG-119): a filter file that would play more than 12 dB
  too loud at the default Gain now starts in Gain mode Auto (Estimated), and
  the window says so. It happens only when you choose the file in
  Convolver's window with Gain at 0 dB and Gain mode Manual. Reopened
  projects, presets that hold settings, Reload and the host's own controls
  keep the level they had. See [Gain mode](../docs/use/plugin-settings.md#gain-mode).

## Changed

- Plug-in windows (PLUG-119): choosing Manual in Convolver's window now keeps
  the level you were hearing: Gain takes the gain that Auto (Estimated) or
  Clip-safe (Static) worked out, and a note gives your earlier Manual gain.
  Before, the level jumped to the Gain set earlier. Where Manual cannot go as
  low as the gain that was playing, Gain mode stays as it was and the window
  says why. The host's own controls still change only what you set. See
  [Gain mode](../docs/use/plugin-settings.md#gain-mode).
