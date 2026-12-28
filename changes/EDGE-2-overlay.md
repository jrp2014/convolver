<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-2, two filters in Response

## Added

- Response in the plug-in window on macOS and Windows (EDGE-2): while two
  filters are compared, every view draws both, the one that plays solid and the
  other dashed. Under Frequency a strip shows the difference, which **Show
  Difference** in Plot options turns off, and the finding says how the two
  differ at the selected speaker, such as `Now is 1.8 dB quieter than Before at
  63 Hz`. See
  [two filters in Response](../docs/use/plugin-window.md#two-filters-in-response).

## For contributors

- EDGE-2: `portable/response_comparison.*` holds the figures and words of a
  difference. `ResponseAnalysis` keeps the results of the filter that plays and
  of the one compared with it, so a switch analyses nothing. The Audio Unit's
  window reads the second with `other_response_property`, and the encoding of
  an analysis is 3.
