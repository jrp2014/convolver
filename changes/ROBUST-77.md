<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-77

## Fixed

- Plug-ins and command line (ROBUST-77). When several routes from the same
  input to the same output nearly cancelled, Clip-safe and
  [`--gain-db no-clip`](../docs/use/command-line.md#gain-and-attenuation)
  could amplify the rounding error enough to clip a full-scale signal.
  Convolver now combines cancelling paths before processing where they
  fit. When they must stay separate, both automatic gain modes allow
  for their full levels. A shared multichannel filter may play quieter.

## Done

- [x] **ROBUST-77 — Preserve cancellation at Clip-safe gain.**
  1 January 2027, PR #994
  ([gain](../docs/use/command-line.md#gain-and-attenuation)).
