<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-24

## Fixed

- Plug-ins (ROBUST-24): a filter that took over while Manual's gain was
  still ramping down from the previous filter's Clip-safe or Estimated
  figure, within 1.3 ms of choosing Manual, could fade in carrying that
  figure's boost. That gave a brief burst louder than the new filter can
  make: in a reproduction, a peak of 9.4 where 1.5 is the most possible,
  about +16 dB, for under 1.3 ms; the excess grew with the outgoing
  filter's figure. This happened whenever the Latency was shorter than
  1.3 ms at the sample rate: at the default zero Latency, with 64 frames
  at 88.2 kHz and above, 128 at 176.4 kHz and above, and so on. The new filter now starts
  at its own gain in every mode, and the crossfade covers the change, as
  it already did in Clip-safe and Estimated
  ([gain mode](../docs/develop/plugin-contract.md)).

## For contributors

- `native.host_settings` `gain_modes` adopts a tap of 3 one frame after
  Clip-safe on a tap of 0.01 (+40 dB) gives way to Manual, at 48 kHz with
  no latency and at 96 kHz with a 64-frame Latency, and requires no sample
  above 3. Before the fix it failed, peaking at 18.8 and 4.9. The overnight soak
  `convolver_transition_stress` found it on 21 December 2026 (seed
  3476600183, block 64, incident #754).

## Done

- [x] **ROBUST-24 — Start a new filter at its own gain in Manual mode.**
  21 December 2026, PR #755: a filter adopted during Manual's gain ramp
  no longer fades in with the outgoing filter's Clip-safe figure; found by
  the overnight soak ([host processor](../portable/host_processor.cpp)).
