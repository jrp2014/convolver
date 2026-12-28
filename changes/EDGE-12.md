<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-12

## For contributors

- Records (EDGE-12): the item closes on the compact packing already built.
  A filter above 64 MiB is still refused with the reason, and no storage
  above the limit is planned
  ([when a filter does not fit](../docs/use/plugin-filters.md#when-a-filter-does-not-fit)).

## Done

- [x] **EDGE-12 — Filters larger than the saved-state limit and compact
  packing.** 28 December 2026: the packing is built and the plug-ins use it
  for what would not fit otherwise; the 64 MiB limit and its refusal stay
  ([when a filter does not fit](../docs/use/plugin-filters.md#when-a-filter-does-not-fit)).
