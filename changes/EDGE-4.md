<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4

## For contributors

- Filter comparison (EDGE-4) has a private processor for preparing
  corrections, matching their wet levels by attenuation and switching
  with a crossfade. Both sides play through the same input continuously
  so the fade between them can start at once. The plug-ins do not offer
  these controls yet.
- Engine delay lines now reset in constant time per channel. A prepared
  bank of more than two limits the buffers cleared for a new partner.

## Decisions: Plug-in behaviour

- **19 December 2026.** For prepared filter comparisons (EDGE-4), keep
  the playing filter at full level while the incoming one builds up its
  history. A deterministic wait is acceptable, a gap in the music is not.
  Set the wait at preparation, independently of callback size and machine
  load, then crossfade over 5.33 ms. Test delayed impulses, linear-phase
  corrections and rapid switches
  ([filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#what-switching-sounds-like)).
- **20 December 2026.** A selection during a prepared switch's warm-up
  replaces that switch, because nothing of the pending filter has been
  heard. Selecting the filter still playing cancels the switch, and
  selecting another starts that filter's warm-up at once. Only a
  crossfade already under way finishes first. The warm-up stays the
  incoming filter's full tail until a shorter rule, such as the remaining
  energy falling below −80 dB, has been compared in renders and by
  listening
  ([filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#what-switching-sounds-like)).
- **20 December 2026.** Run the two filters under comparison continuously,
  including the selected pair in a larger bank. Leave the other prepared
  slots idle. Warm a new partner while the playing filter carries on.
  Keep ordinary single-filter playback at its existing cost
  ([filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#what-switching-sounds-like),
  [measurements](../docs/develop/fft-measurements.md#continuous-ab-comparison)).
