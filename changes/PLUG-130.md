<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-130

## Fixed

- Plug-ins and `convolver-stream` (PLUG-130): Bypass and a Mix below 100% no
  longer send full-range sound to a tweeter when a crossover has as many
  inputs as outputs, such as a stereo two-way laid out as 4 in, 4 out. They
  now pass the input only through a filter that feeds every output from the
  input of the same number; with any other filter Bypass is silent and Mix
  stays at 100%. Projects saved with one follow this when they reopen, and so
  do filters that protect nothing but swap channels, copy one input to several
  outputs or leave an output unfed. **Convolver still cannot recognise** a
  crossover that sums several inputs into every output, or one driver's filter
  by itself: leave Bypass off and Mix at 100% with those. See
  [bypass](../docs/use/plugin-settings.md#bypass).

## Done

- [x] **PLUG-130 — No unfiltered sound from an equal-count crossover.** 26
  December 2026, PR #883 ([bypass](../docs/use/plugin-settings.md#bypass)).

## Decisions: Plug-in behaviour

- **26 December 2026.** Crossover Bypass and Mix: "Silent Bypass and no dry
  contribution from Mix. Ship this protection separately and first." A filter
  has a dry signal only with as many inputs as outputs and every output fed
  from the input of the same number, so channel swaps and some upmixes are
  bypassed to silence too. This extends the decisions of 22 October and
  6 November 2026, which looked at the counts alone. The routes cannot show
  whether a filter whose outputs all use their own inputs protects a driver,
  so jrp chose, over guessing from the frequency response, a tick box the user
  sets, "Never play unfiltered sound", saved with the project and shipped with
  the Outputs panel (EDGE-20); until then the guide and the window warn. See
  [bypass](../docs/use/plugin-settings.md#bypass).
