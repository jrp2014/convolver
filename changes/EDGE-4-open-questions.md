<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4

## Decisions: Identities and file formats

- **13 December 2026.** Speakers get names the user gives them, saved in
  CNVS 7, up to 64 bytes of UTF-8 each: "Left tweeter" is far more useful
  than "Output 5", above all for crossovers. Version 7's positional layout,
  consistent with versions 5 and 6, is accepted in principle; its
  byte-level specification and compatibility tests are confirmed before it
  is built. jrp accepted these, with the rest of an outside review's
  recommendations, on 13 December 2026. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).

## Decisions: Plug-in behaviour

- **13 December 2026.** The bass advisory appears for a boost of more than
  +6 dB below 100 Hz, as a starting point; it stays informational and
  separate from the clipping exceptions, which come from the effective peak
  bound. `convolver-preset` writes a bank with `--bank` and a repeatable
  `--slot LETTER=FILE` (`convolver-preset --bank --slot A=reference.cfg
  --slot B=corrected.cfg --name "Living room" comparison.vstpreset`),
  leaving every single-filter command unchanged. Host switching's memory
  budget starts at 256 MiB; the final limits are set by measuring
  preparation time, memory and the worst-case switching cost, and larger
  banks keep switching from the window. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).
