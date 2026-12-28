<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4 and VST3-2, banks of up to eight filters

## Added

- Plug-ins (EDGE-4, VST3-2): the host switches between the filters an
  instance holds, by a new control named **Filter Slot**, which can be
  automated. In VST3 it is also the program list **Filter Bank**, and in LV2
  the control `filter_slot`. A letter with no filter, or whose filter does not
  suit the track, changes nothing, and Convolver says why. See
  [switch from the host](../docs/use/compare-two-filters.md#switch-from-the-host-or-among-more-than-two).
- Plug-ins and `convolver-preset` (EDGE-4): a preset or project holds up to
  eight filters to compare, not two. `convolver-preset --bank` takes two to
  eight `--slot` options. Convolver's window shows two of them, and Filter
  Slot reaches them all. Two run at a time, so more take memory but no
  processor time. Convolver 1.6 and earlier refuse a preset of more than two.
  See [presets](../docs/use/presets.md#two-or-more-filters-in-one-preset).

## Changed

- LV2 (EDGE-4): a new control input, `filter_slot`, follows `overs`. Its
  first value, **As saved**, leaves saved sessions playing as they did.

## For contributors

- Tests (EDGE-4): `native.bank`, `filter_slot` cases in the three plug-in
  adapters' tests, and banks of any size in `fuzz_host_transitions`.
- Benchmarks (EDGE-4): `convolver_banks_benchmark`, and the **banks** choice
  of the Workload measurements workflow, time opening a bank and switching in
  it ([measurements](../docs/archive/reviews/2026-12-28-banks-of-filters.md)).

## Done

- [x] **VST3-2 — Switch filters from the host without an editor.** 28 December
  2026 ([the host's Filter Slot](../docs/develop/plugin-contract.md#the-hosts-filter-slot)).
