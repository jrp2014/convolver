<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-119

## For contributors

- Plans (PLUG-119): a plan for a simpler first use of the plug-in window,
  with measurements of how loud a reverb plays at the default settings and
  of the plot's height at 560 × 640. See
  [simpler first use](../docs/project/plans/2026-12-26-simpler-first-use.md).

## Decisions: Plug-in behaviour

- **26 December 2026.** Response's first view at 560 × 640 (PLUG-119) keeps
  the plot, its main controls and one finding: **Plot shows** moves into
  **Plot options**, the caption shows only when it adds something, and the
  **Speaker** row goes, which reverses the decision of 13 December 2026 to
  keep a speaker row there. See
  [Response's first view](../docs/project/plans/2026-12-26-simpler-first-use.md#responses-first-view).
- **26 December 2026.** Choosing Manual in Convolver's window always takes
  over the calculated gain, and the note under Gain names the earlier Manual
  gain (PLUG-119). A calculated gain above +24 dB stops there. For one below
  −100 dB, which Manual could only play louder, Gain mode stays as it is
  and the window says why. See
  [choosing Manual](../docs/project/plans/2026-12-26-simpler-first-use.md#choosing-manual).
- **26 December 2026.** Latency becomes a small grey line at the foot of the
  window, still visible, keyboard-accessible and easy to click (PLUG-119).
  See [Latency](../docs/project/plans/2026-12-26-simpler-first-use.md#latency).
- **26 December 2026.** The Windows window stays light and keeps its native
  controls; a Dark appearance is to be looked at separately. See
  [jrp's decisions](../docs/project/plans/2026-12-26-simpler-first-use.md#jrps-decisions).
- **26 December 2026.** Response's first finding for a reverb is one plain
  sentence, "Fades by 60 dB in …", with the technical figures one click
  away; it says "Estimated decay time" when extended from a shorter fade,
  and explains when no reliable estimate can be made (PLUG-119). See
  [a reverb's first finding](../docs/project/plans/2026-12-26-simpler-first-use.md#a-reverbs-first-finding).

## Decisions: Configuration and sound

- **26 December 2026.** Manual at 0 dB stays the default Gain mode, with one
  safety rule (PLUG-119): if Gain is still at 0 dB and a file chosen in the
  window needs more than 12 dB of reduction, Convolver switches to Auto
  (Estimated) and says so. See
  [a filter too loud for the defaults](../docs/project/plans/2026-12-26-simpler-first-use.md#a-filter-too-loud-for-the-defaults).
