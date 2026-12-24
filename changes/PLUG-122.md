<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-122

## Fixed

- Plug-in window (PLUG-122): Response's finding reads its levels at the
  smoothing the plot shows and names it, so its figures are the ones on the
  curve and its labels. Up to 1.4.71 the finding always used 1/6-octave
  smoothing, so with Smoothing at None it could give −9.2 dB where the
  plot's Largest cut said −12.9 dB at the same frequency. At another
  smoothing than 1/6 octave, More about this filter adds the 1/6-octave
  reading, which `--inspect --response` keeps.
  See [the plug-in window](../docs/use/plugin-window.md).

## For contributors

- Response (PLUG-122): `response_summaries()` takes a `SummarySmoothing`
  (1/6 octave by default, as the command line uses); the window passes the
  plot's. `native.response_view`'s `finding_follows_smoothing` checks both
  readings.

## Done

- [x] **PLUG-122 — Response's finding agrees with its plot.**
  24 December 2026
  ([the plug-in window](../docs/use/plugin-window.md)).
