<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-84

## Changed

- Plug-ins (PLUG-84): VST3 and the Audio Unit keep every well-formed
  project or preset the host restores, whatever the host's sample rate and
  channels, and check it each time the host starts the plug-in. Before,
  one that arrived after audio had played was refused. So a project
  reopened at another rate, or a preset from the host's own menu, is kept
  and saved, shows Mismatch and plays when the host's settings suit it.
  Damaged, unreadable or newer state, and a filter with more channels than
  the plug-in takes, are still refused at once, and so is a file chosen in
  Convolver's window that does not suit the host while it plays another
  filter. See [when a filter does not fit](../docs/use/plugins.md#when-a-filter-does-not-fit).
- Plug-ins (PLUG-84): Mismatch, a kept filter that does not suit the host,
  now plays silence at any Mix and with Convolver's own bypass on, as Load
  failed does. Before, Mix's dry share and bypass passed the input where
  the host and the filter each had as many inputs as outputs. Status reads
  `Silent, waiting for …`, or `Silent, bypass too, waiting for …` while
  bypassed; the host's own effect bypass still passes the track. See
  [bypass](../docs/use/plugins.md#bypass).

## For contributors

- Host layer (PLUG-84): `HostSettling` follows one rule in VST3 and the
  Audio Unit: `HostBinding` and VST3's memory of audio from an earlier
  start are gone, the configuration is known while started and, stopped,
  while it matches the last start that processed audio, and `check()`
  answers `keep_unless_one_plays` only for a file chosen while the host
  plays. `HostDrySignal::mismatch` gives a kept unsuited filter no dry
  signal, which removed `unplayed_dry()` and the load's `kept_dry` and
  `dry_before`. LV2 keeps `refuse_mismatch`. The log's restore sentence is
  `kept_restored_sentence`. See the
  [adapter contract](../docs/develop/plugin-contract.md#loading-and-failure).
- Tests (PLUG-84): the cases that refused a wrong-rate restore now refuse a
  filter with more inputs than the format takes, which every format still
  refuses through the same call, and check that a wrong-rate restore is
  kept, saved and silent: harness `failed-replacement` and
  `failed-replacement-inactive` (whose adapter capability is now
  `keeps_restored_state()`), `vst3.sync` state X, and the `vst3.adapter`
  and `au.adapter` status and refusal cases. The lifecycle model treats
  VST3 as the Audio Unit (`Known::rendering`; `Known::played` is gone) and
  gives a kept unsuited filter no dry signal. Retired, with their
  survivors: `au.adapter` `layout_probe_before_restore`'s zero-frame probe
  (no restore depends on what rendered; the probe case before it still
  checks that a JUCE probe does not turn the project's filter into a
  failure), and Codex's "same bytes accepted at 44.1 kHz" in `vst3.adapter`
  `refused_state_keeps_parameters` (the 9-input refusal keeps the
  parameters through the same `setState` call).

## Done

- [x] **PLUG-84 — Keep the request and judge it at each start.** 7 December
  2026, PR #580: restored state is always kept and judged at each start,
  Mismatch plays silence, `HostBinding` and one played flag removed,
  awaiting and LV2's refusal kept for the reasons the
  [plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-84-outcome)
  gives; PLUG-40's list retry goes with EDGE-1's list code.

## Decisions: Plug-in behaviour

- **6 December 2026.** Restored state: "always keep valid restored state
  and judge it against the host's live format", in VST3 and the Audio
  Unit. Malformed, unreadable or newer state is still refused at once, and
  a file chosen in Convolver's own window while the host plays can still be
  refused. The cost jrp accepted: a wrong-rate preset from the host's
  preset menu while a filter plays switches to Mismatch (silent) instead of
  being refused. Replaces the rule of 13 November 2026 that refused
  restored state once the host's settings counted as known. See the
  [adapter contract](../docs/develop/plugin-contract.md#loading-and-failure).
- **6 December 2026.** "Make Mismatch play pure silence (same as Load
  failed)": a kept filter that does not suit the host has no dry share,
  and Convolver's own bypass is silent too, with the reason shown; the
  user can use the host's own effect bypass. This generalises the EDGE-1
  crossover rule of 5 December 2026 to every kept filter, and replaces
  PLUG-42 and PLUG-44's dry share for a kept filter (21 November 2026) and
  the rule of 7 November 2026 that both counts be equal. See
  [bypass](../docs/develop/plugin-contract.md#bypass).
- **7 December 2026.** LV2 is unchanged: its rate and ports never change,
  so a restore that does not suit is still refused and the working filter
  plays on (Claude's reading, to confirm with jrp).
