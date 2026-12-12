<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-10

## Added

- Plug-ins (PLUG-10): the window's new Output section shows what the
  outputs actually played, beside the theoretical peak: the loudest peak in
  dBFS since the filter changed or Reset Peaks was pressed, how many samples
  went over full scale (with what to do about it), and each output's level
  now, so a crossover shows which outputs receive audio. Copy Diagnostics
  lists every output's measurements, and the LV2 plug-in, which has no
  window, gains two output ports, `output_peak` and `overs`. The audio is
  unchanged. See [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows)
  and [LV2 ports](../docs/use/plugin-lv2.md#lv2-ports).

## Done

- [x] **PLUG-10 — Meters.** 12 December 2026, PR #613: the output peak, the
  samples over full scale and each output's level, measured on the audio
  thread without locking or allocating, in both windows (with Reset
  Peaks), Copy Diagnostics and two LV2 output ports
  ([Convolver's window](../docs/use/plugin-window.md#what-the-window-shows)).

## Decisions: Plug-in behaviour

- **11 December 2026.** The LV2 plug-in, which has no window, gets two
  read-only output control ports for the meters, appended after the
  existing ports so none changes number: the output peak in dBFS and the
  samples over full scale. Hosts such as Ardour and Carla show them as
  meters.
