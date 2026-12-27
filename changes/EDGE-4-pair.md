<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, two filters side by side

## For contributors

- `HostProcessor` (EDGE-4): holds a second filter beside the one that plays,
  for comparing the two. Both hear everything, so `select()` switches between
  them with a 5.33 ms crossfade and no gap; `set_match_levels()` turns the
  louder one down. No plug-in uses it yet
  ([two filters](../docs/develop/plugin-contract.md#two-filters-in-one-processor)).
