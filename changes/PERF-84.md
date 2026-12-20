<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-84

## Changed

- Plug-ins (PERF-84): restoring and saving a configuration list is
  quicker. Each filter is now checked once, when the saved state is read,
  instead of up to five times; a list of six 10 s stereo filters restored
  and saved in 103 ms rather than 133 ms
  ([load timing](../docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
  Messages are unchanged.

## For contributors

- `HostState::validated` (set by `decode_host_state()`) and
  `HostSnapshot::validated` (set by `HostFilter::snapshot()`) mark filters
  already validated, so `HostFilter::load()`, `storable_host_list()` and
  `encode_host_state()` check only the rest; `detail::estimate_attenuation()`
  no longer validates, as every caller has. `native.host`
  `filters_validated_once` counts the taps read to validate
  (`detail::count_validated_taps()`), and
  `convolver_vst3_restore_benchmark` restores a list whole.

## Done

- [x] **PERF-84 — Validate a filter once when loading.** 20 December
  2026, PR #750: each filter of a restored list is validated once, when
  decoded; the restore benchmark shows 133 ms before and 103 ms after
  ([state codec](../portable/state.cpp)).
