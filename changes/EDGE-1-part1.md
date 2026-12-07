<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-1 part 1

## Added

- Plug-ins (EDGE-1): a configuration list is kept whole. Choosing one, or
  loading a project or preset holding one, keeps every entry that some
  sample rate the list names and 1 to 8 inputs and outputs would play, and
  each time the host starts the plug-in it plays the entry for the host's
  rate and channels, with that entry's own Clip-safe and Estimated gain. So
  a project switched between 44.1, 48 and 96 kHz, or given other channels,
  plays the matching filter without choosing the list again, also when
  reopened on a computer without the list's files. The Convolver log and
  the window's List entry line say which entry plays. See
  [configuration lists](../docs/use/plugins.md#configuration-lists).

## Changed

- Plug-ins (EDGE-1): when no entry of a list suits the host, the list is
  kept, plays silence and shows Mismatch, as a single filter that does not
  suit is kept; the message lists the entries and says which rate or
  channels would play one. Before, such a list was refused when chosen, and
  a list chosen before the host had played was refused with "Play audio
  once…" and read again once the window saw the host playing (PLUG-40);
  both are gone, as the entry is now chosen at each start. A plug-in now
  reads the whole list when it is chosen, so a list is refused if any
  `.cfg` or IR file it names is missing or unreadable, even one after the
  entry the host plays (before, a plug-in stopped at that entry, as the
  command line still does), and if an entry some host would play has a
  missing or unreadable IR file; the IRs named by a `.cfg` no host would
  play (after one for the same rate and channels) still need not be
  there. A list keeping more than 256 entries,
  or none with 1 to 8 channels, is refused, saying why.
- Plug-in state (EDGE-1): a project or preset holding a list of two or
  more entries is saved as state version 6, which Convolver 1.0 and earlier
  refuse as saved by a newer version; a list keeping one entry is saved as
  that filter, as before. `convolver-preset` converts a `.vstpreset` holding
  a list to an `.aupreset`, and refuses to make an LV2 preset from it. See
  [plug-in presets](../docs/use/presets.md).

## For contributors

- Host layer (EDGE-1): `HostState::list` holds the entries kept
  (`HostListEntry`: position, kind, label, filter), saved as CNVS version 6
  ([state format](../docs/develop/plugin-state-format.md#host-state)).
  `detail::pick_entry()` in `portable/list_selection.hpp` is the one rule
  the import and `HostFilter` share (the loader shares its default
  routings);
  `detail::import_configuration_list()` walks a list twice, reading every
  entry's counts and then decoding only the entries kept. `HostFilter`
  finds every entry's figures at load, keeps each estimate with its entry,
  chooses at `load()` and `activation()`, and adapters call
  `choose_entry()` before `finish_estimate()`. Removed with PLUG-40's
  retry: `HostFailureKind::settings_unknown`, `HostRequest::wider_entry`,
  `take_unsettled_list()`, `list_waits()`, `played_with()`,
  `settings_now_known()`, `shown_failure_message()`, `retaken_list()`,
  VST3's `Processor::unchanged_state()` and the argument of `confirm()`.
  A version 6 entry marked as an IR file must be shaped as one read as it
  is (`detail::read_as_is()`), or the state is refused, and `HostFilter`
  lays out no entry that is not, so damaged state cannot reach a default
  routing (the independent review; `native.state`, `native.filter_file`
  `list_import`, and the fuzz seed `list`). Before the host's settings are
  known, Status and the window name no entry and show no entry's tail,
  gain figure or dry signal (`native.host_report` `kept_list`).
  The resolver's chosen sources now include the IRs of every entry a
  visitor chooses, so a list's watched files leave out IRs of entries it
  never uses. See [configuration lists](../docs/develop/plugin-contract.md#configuration-lists).
- Tests (EDGE-1): `native.filter_file` `list_import` (entries kept and
  passed over, nested positions, true stereo for a four-channel IR file,
  each host's entry with its own figures and estimate, a list imported
  again playing on, no usable entry, the 256 cap); `native.state` (a literal
  version 6 fixture, its refusals word by word, streaming, and the exact
  size boundary); `lv2.adapter` `restored_list`; `native.presets` (no LV2
  preset from a list). Retired, with their survivors, as the behaviour
  they pinned is gone: `vst3.adapter` and `au.editor` `list_read_again`
  (a list read again once the host plays) by `list_follows_host` in each,
  which chooses a list before the host plays and checks the entry for each
  start; `native.host_report` `unsettled_list` by `kept_list`; the
  lifecycle model's `settings_unknown` refusal, whose case, a list chosen
  before the host settles, `native.filter_file` `before_host_settles` now
  checks is kept whole; and `native.journeys` `list_after_rate_change`
  now plays each entry at its rate, before and after reopening without
  the files.

## Decisions: Identities and file formats

- **7 December 2026.** Saved configuration lists use host state version 6,
  as proposed: written only for a list of two or more entries kept (a list
  that keeps one is saved as versions 1 to 5, which 1.0 reads), at most 256
  entries, and each entry labelled with its file name, at most 255 bytes,
  without folders. Which entry plays is never saved. See the
  [state format](../docs/develop/plugin-state-format.md#host-state).
