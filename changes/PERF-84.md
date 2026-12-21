<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-84

## Changed

- Plug-ins (PERF-84): restoring and saving a configuration list is
  quicker. Each filter is now checked once, when the saved state is read,
  instead of up to five times (preparing the filter that plays still
  reads it); on a Linux cloud machine a list of six 10 s
  stereo filters restored and saved in a median of 103 ms rather than
  133 ms
  ([load timing](../docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
  Messages are unchanged.

## For contributors

- `HostState::validated_list` (set by `decode_host_state()`) and
  `HostSnapshot::validated` (set by `HostFilter::snapshot()`) name the
  list or filter already validated, through a weak pointer, so
  `HostFilter::load()`, `storable_host_list()` and `encode_host_state()`
  check only the rest while it is still the one held; one put in its
  place is validated in full; `detail::estimate_attenuation()`
  no longer validates, as every caller has. `native.host`
  `filters_validated_once` counts the taps read to validate
  (`detail::count_validated_taps()`), `native.filter_file` refuses as
  damaged a list that was not decoded and has an invalid entry, and
  `convolver_vst3_restore_benchmark` restores a list whole.

## Done

- [x] **PERF-84 — Validate a filter once when loading.** 20 December
  2026, PR #750: each filter of a restored list is validated once, when
  decoded (preparing the entry that plays still reads its taps); the
  restore benchmark shows 133 ms before and 103 ms after
  ([state codec](../portable/state.cpp)).
