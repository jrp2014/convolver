<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, two filters side by side

## For contributors

- `HostProcessor` (EDGE-4): holds a second filter beside the one that plays,
  for comparing the two. Both hear everything, so `select()` switches between
  them with a 5.33 ms crossfade and no gap; `set_match_levels()` turns the
  louder one down, from each filter's loudness (`pink_level_db()`, now found
  about four times faster), and `lag_frames()` finds how much later one
  arrives than the other. The private comparison prototype is gone. No
  plug-in uses any of it yet
  ([two filters](../docs/develop/plugin-contract.md#two-filters-in-one-processor)).
