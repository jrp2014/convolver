<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in adapter contract

[Documentation index](../README.md) · [Implementation map](architecture.md) ·
[Plug-in identities and layouts](plugin-identities.md) · [Plug-in tests](plugin-testing.md#plug-in-comparisons)

For anyone writing, changing or reviewing a plug-in adapter (VST3, Audio Unit,
LV2), and for host integrators. This page is the reference for what every
adapter must do; [how the plug-ins behave](../use/plugins.md) says how that
looks to a user. The rules were designed in the archived
[plug-in formats plan](../archive/plans/2026-10-21-plugin-formats.md#shared-adapter-contract)
and are maintained here.

**In short:**

- An instance is empty, active, kept but unsuited, or failed; the
  [state table](#states-and-transitions) says what each plays, saves and
  shows. An empty instance passes its input, at the level Gain and Mix
  give it, only when the host's channel counts are equal; otherwise it
  plays silence.
- A filter that cannot be used as an instance's first filter makes it play
  **silence**, never unfiltered audio. A rejected replacement leaves the
  working filter playing.
- State is checked in two stages: the state itself at once, and the host's
  sample rate and channels as soon as the host has settled them.
- Every failure keeps a structured reason on the control side, for the host's
  log, LV2's status port, and the Status parameter in VST3 and the Audio
  Unit and their window on macOS, Windows and Linux
  ([plug-in diagnostics](plugin-diagnostics.md)).
- A filter plays on exactly its outputs and at least its inputs: on a wider
  input bus it reads the first inputs and ignores the rest, and says so.
  Where neither fits, two default routings: a one-input, one-output filter plays on
  each channel of a host with as many outputs as inputs, and a four-channel
  IR file chosen on two inputs and two outputs plays as true stereo
  ([below](#default-routings)), and Convolver says so.
- Bypass ramps over 1.33 ms (64 samples at 48 kHz) to the input delayed by
  the latency, or to silence when there is no dry signal: the filter's
  counts differ or it does not feed every output from its own input, or with
  no filter playing, the host's or a kept filter's
  differ, or a load failed and no filter is kept ([bypass](#bypass)).
- Gain and mix are host parameters whose defaults keep the sound unchanged
  ([settings](#settings)), in every format.
- Nothing on the audio thread allocates, locks or does I/O; filters are
  prepared elsewhere and handed over.
- Each change does only the work it needs: a new gain ramps on the playing
  filter, and only a different filter or Latency prepares new processing
  ([scope of each change](#scope-of-each-change)), and restored state
  holding the filter already playing keeps it.

These rules hold for VST3, LV2 and AU alike. Each adapter's tests check them
through the [PLUG-2 harness](plugin-testing.md#plug-in-comparisons), and a
review of plug-in work checks them ([independent review](workflow.md#independent-review)).
Changing a rule is an owner's decision and goes in its own pull request.
Compatibility and numerical correctness take priority over CPU-specific
optimization in every adapter.

Contents: [loading and failure](#loading-and-failure) ·
[scope of each change](#scope-of-each-change) ·
[initial restoration and live replacement](#initial-restoration-and-live-replacement) ·
[bypass](#bypass) · [settings](#settings) ·
[output settings](#output-settings) · [channel layouts](#channel-layouts) ·
[replacement and threads](#replacement-and-threads) · [format notes](#format-notes).
Failure reasons and what the Status and the log say are in
[plug-in diagnostics](plugin-diagnostics.md); saved state and preset files
in [plug-in state and preset files](plugin-state-format.md).

## Loading and failure

An adapter instance is always in one of four states: **empty**, **active**,
**kept but unsuited** and **failed**. The table in
[states and transitions](#states-and-transitions) is the authoritative
account of what each plays, what is saved and what Status shows, and of what
each request or host event does to each; the user guide, this page's other
sections and the tests' expected answers follow it. Three rules shape it:

- **An empty instance** plays its input, at the level Gain and Mix give it,
  only where the host has as many inputs as outputs. Otherwise it plays
  silence, because an unfiltered 2→6 crossover would send full-range audio
  to whatever is on outputs 1 and 2.
- **A first filter that cannot be used** (a session restore or the first
  preset: a missing file without an embedded copy, the wrong rate or channel
  counts, corrupt state) plays silence, never a silent fallback to identity:
  a room correction or crossover that quietly plays unfiltered audio is worse
  than an obvious failure. In VST3 and the Audio Unit, whose host may still
  change its rate or channels — and on restore in LV2 (LV2-12) — a first
  filter whose only fault is that it does not suit the host's rate or channel
  counts is kept instead: it plays silence, with no dry share and silent in
  bypass too, until a start that suits it (PLUG-27, PLUG-42, PLUG-84, below).
- **A rejected replacement** leaves the working filter playing, unchanged,
  and saved.

A refusal is returned to the host where the format allows it (VST3's
`setState` returns `kResultFalse`; [format notes](#format-notes)), Status
shows Load failed and the Convolver log explains
([status and log](plugin-diagnostics.md#status-and-log)). The rest of this section says when a
request is checked against the host, and so whether it is refused or kept.

The control side of these rules is shared code in the host layer, so every
adapter gets the same decisions and messages: `HostFilter` (which filter a load
replaces, which is saved and what plays) and `unfiltered_configuration` in
[`host.hpp`](../../include/convolver/host.hpp). `HostProcessor` installs a
filter directly when nothing has been processed since construction or reset.

**Saving after a failed initial load** saves the failure: the host state
records "load failed" (flag 4, state version 2) and no filter, so reopening the project plays silence again instead of
an empty instance's identity. Only this state is written as version 2.
Restoring it is a successful load of what was saved, not a rejected
replacement, so it replaces a working filter with silence.

A replacement is accepted only after it has been fully validated and prepared,
so rejection never disturbs the running filter. The rejected request is not
retried automatically.

**State that arrives before the host is configured.** Hosts can restore state
before they set the sample rate and channel layout (VST3 `setState` before
`setupProcessing`/`setBusArrangements`; AU `RestoreState` before
`Initialize`). Two kinds of check are therefore kept apart:

- **Checks on the state itself** run immediately: decoding, the version, the
  resource limits and the channel bound (1–16 in every format). Malformed state is rejected at once, leaving the
  previously accepted state unchanged.
- **Checks against the host's configuration** (sample rate, channel counts,
  layout) run as soon as that configuration is known.
- **Every format keeps well-formed restored state whatever the host's
  settings** (PLUG-84, jrp, 6 December 2026: "always keep valid restored
  state and judge it against the host's live format"; LV2 too, jrp,
  7 December 2026): restored
  state and a project the host opens replace the accepted state straight
  away, are judged against the host's configuration at once if it is known
  (Kept, unsuited when they do not suit it: Mismatch, silent) and again at
  every start, and play at the first start that suits them. Hosts restore
  before they settle their audio settings (REAPER, JUCE hosts, Audacity;
  below), and the plug-in cannot tell a host's own order from a user's
  choice, so no restore is refused for not suiting the host. The cost jrp
  accepted: a wrong-rate preset chosen from the host's preset menu while a
  filter plays shows Mismatch and plays silence, where before PLUG-84 it
  was refused and the playing filter stayed. Only a file chosen in
  Convolver's own window can still be refused for not suiting the host
  (PLUG-27 and PLUG-42, below; LV2's `patch:Set` always, as its
  configuration never changes). LV2 keeps such state for the session, as
  its rate and ports are fixed for the instance: it plays silence, the
  status port shows Mismatch (LV2-12), log:log says
  why, and saving keeps the filter, so a 48 kHz session opened and saved
  at 44.1 kHz still plays when reopened at 48 kHz. An embedded copy that
  does not suit first gives way to the saved file, whose list may have an
  entry that does; only if the file gives none is the copy kept
  (`lv2.adapter` `path_state`).
- **When the configuration is not known yet,** well-formed state replaces the
  previously accepted state straight away: the host is restoring what it saved.
  The configuration check then happens at activation. If it fails there, that is
  a failed initial load (silence and an error), but the restored state is kept
  as the saved state, so opening a project at the wrong sample rate and then
  correcting the rate brings the filter back, and saving the project does not
  lose it.
- VST3 keeps a host rate that is not a whole number of hertz exactly
  (`HostLayout::fractional_rate`, set by `set_host_rate()`; VST3-9). No
  filter suits it, so activation plays silence and records a sample-rate
  failure naming both rates (`host_rate_text()`), keeping the filter for
  when the host returns to its rate; a file chosen meanwhile is refused the
  same way. Only a rate within 1e-12 of whole hertz, relative to the rate,
  counts as whole: rounding, not a different rate.
- LV2 knows the sample rate at instantiation and its ports are fixed, so its
  configuration is always known and both kinds of check run in `restore()`:
  a mismatch is kept unsuited at once, as above.
- The Audio Unit counts its formats as known while it is initialized, and,
  uninitialized, while they still match the last initialization that
  rendered audio. JUCE hosts initialize it at AUBase's default 44.1 kHz to
  try a channel layout, then restore the project before preparing to play,
  so counting that probe would judge a 48 kHz project's filter against it
  and show Mismatch until the real start (`au.adapter`
  `layout_probe_before_restore`). Once the formats are known, restored
  state is judged against them at once and kept either way (PLUG-84); a
  chosen file follows the rule below.
- **A file chosen in the window** (PLUG-27, jrp, 20 November 2026), in VST3
  and the Audio Unit alike: it is refused for not suiting the host only
  while the host plays audio through the plug-in (started, and audio with
  samples processed in this start: `HostSettling::playing()`, for which
  `HostSettling::check()` answers `keep_unless_one_plays`, so PLUG-42 below
  refuses it only while a suiting filter plays; audio from an earlier
  start does not count, nor does a render or `process` call of zero frames,
  jrp's review of 21 November 2026, so a file chosen just after a restart
  waits in VST3 as in the Audio Unit, and a render of zero frames neither
  refuses a later choice nor makes the host's settings known), and is
  then read for the host's configuration, so a
  list chooses its entry for it. Otherwise the host's rate and channels may
  be a placeholder: Audacity 4.0.2 sets up its window's copy at 44.1 kHz
  until it first plays, whatever the project's rate, and starts it only for
  a moment, with one block of silence, to pass on a parameter edit
  (`InitializeComponents` and `FlushParameters` in Audacity 4.0.2's
  [`VST3Wrapper.cpp`](https://github.com/audacity/audacity/blob/Audacity-4.0.2/au3/libraries/au3-vst3/VST3Wrapper.cpp)), so in jrp's Audacity run of 0.14.0 a 48 kHz `.cfg`
  chosen before playback was refused and the failure was what the project
  saved. So a single IR file or `.cfg` is read as it is
  (`read_filter_file()` with `settled` false) and kept
  (`keep_until_suited`): checked at once against a configuration the host
  is known to have, kept silent if it does not suit, and checked again at
  the next start. Until the host plays it, it awaits validation
  (`HostFilter::awaiting()`, cleared by `confirm()`, which the adapters
  call only when a control call finds the host running the plug-in with
  audio processed in that start, `HostSettling::playing()`: in VST3
  `Processor::status()` and `Processor::view()`, so the window's timed
  report read or any other time the controller reads the processor, as
  the controller's Status parameter never asks it; in the Audio Unit `update_status()` and
  `confirm_rendered()`, so also the host's Status and report reads; never at the stop, so Audacity's start, one
  block and stop with no call between confirms nothing, without guessing
  which starts are brief; jrp, 21 November 2026): a start
  that found it unsuited is too little evidence, so the status and the
  window treat the host's configuration as not known and say "Filter
  selected. Waiting for the host's audio settings." (jrp, 20 November 2026;
  `HostFilter::waiting()`, `shown_failure()`); the log still says what each
  start found. Once played, a mismatch shows as Mismatch (`Silent, waiting
  for …`) with both rates; the window keeps Waiting for host during a
  placeholder start even after a later refusal (DIAG-28). A configuration list needs no configuration: it is kept
  whole and chooses its entry at each start
  ([configuration lists](#configuration-lists)), so it is neither refused
  nor read again for want of one (EDGE-1 removed PLUG-40's second read).
- One shared record holds both formats' rules: `HostSettling` in
  [`host_settling.hpp`](../../portable/host_settling.hpp) (PLUG-39 step 2,
  `native.host_settling`), which each adapter tells when the host starts
  it, plays audio with it and stops it, and asks what the host's
  configuration is and whether a request that does not suit it is refused
  or kept. Both formats follow the same rules (PLUG-84, 6 December 2026):
  the configuration is known while the host has the plug-in started, and,
  stopped, while it still matches the last start that processed audio;
  restored state is always kept (`keep_until_suited`); and a chosen file is
  refused only while the host plays audio through the plug-in
  (`keep_unless_one_plays`, then PLUG-42 below). PLUG-84 removed
  `HostBinding` and with it the differences jrp decided on 13 November
  2026: VST3 knowing the configuration of a stopped start that never
  played, and the Audio Unit refusing restored state once its formats were
  known, where VST3 kept it until audio had played. PLUG-27 had already
  given chosen files one rule in both.
- **Refused only to protect a working filter** (PLUG-42, jrp, 21 November
  2026), in VST3 and the Audio Unit: where the rules above refuse a
  request for not suiting the host (`HostSettling::check()` answers
  `keep_unless_one_plays`; since PLUG-84 only for a file chosen in the
  window while the host plays audio through the plug-in), it is refused
  only while an accepted filter
  that suits the host plays (`HostFilter::plays_suiting()`: no failure
  found at its activation; also while bypassed or stopped). The refusal's
  note then says "The filter Convolver has now stays selected when the
  host restarts the plug-in, even with settings that suit this one", and
  it does: the refused filter is not held for a later start. With nothing
  suiting playing (an empty instance, a failed load, or a kept filter that
  does not suit the host either), a refusal would protect nothing, so the
  request is kept as `keep_until_suited` keeps one: Kept, unsuited
  (`HostFilter::kept_unsuited()`), saved as the filter rather than as a
  failed load, and played at the next start that suits it. Meanwhile it
  plays as any kept filter does: silence, with no dry share and silent in
  bypass too (PLUG-84; the [state table](#states-and-transitions)). What
  played before it, if it could be heard (a filter that suited the host,
  or an empty instance's input), mutes over 1.33 ms, as for a failed first
  load, not after the new playback's warm-up
  (`HostProcessor::silence(through)`; jrp's review of #258 measured
  90.6 ms at Latency 4096 before), and so does a filter it was still
  fading out. A filter kept before, or a failure, already plays silence,
  so a host restoring the same preset again (GarageBand) changes nothing
  that is heard. A chosen IR
  file or `.cfg` is kept the same way: `read_chosen_file()`'s
  `keep_unsuited` reads a single filter that does not suit as it is,
  rather than refusing it, and a configuration list with no entry for the
  host's configuration is kept whole the same way. The
  log adds "No other filter was playing, so it was not refused: it waits
  for audio settings that suit it, ..." and the window's report "The
  filter is kept and waits until the host next starts the plug-in with
  matching settings". The latest
  request is the one kept. Found by HOST-10: Ardour 8.4 restarts the
  plug-in with the outputs set in its Pin Connections a little after they
  are set, and a preset loaded in between was refused, never tried at the
  outputs that suited it, and saved as a failure. Holding a refused filter
  beside a playing one, to replace it at a start that suits it, was left
  until a user asks for it (TODO PLUG-43). A file LV2 is given through
  `patch:Set` is refused as before (`refuse_mismatch`): its configuration
  never changes. `native.host`
  `kept_unless_one_plays` (jrp's two tests: a waiting filter starts when
  the settings fit, and a refused replacement leaves the working filter
  selected across a restart; the mute, and none between kept filters),
  `native.host_settling`,
  `vst3.adapter` `kept_until_channels_fit` and
  `chosen_file_kept_until_it_fits`, `au.adapter` `chosen_file_kept` and
  `au.editor` `files` (a three-channel file chosen on an empty stereo unit).
- VST3 counts its configuration as known while the plug-in is active, and,
  inactive, while the rate and buses still match the last activation that
  processed audio (a `process` call with samples). `setupProcessing` alone
  says nothing: JUCE-based hosts, pluginval among them, call it with
  placeholder values (44.1 kHz) before restoring state made for another
  rate (found by `vst3.pluginval.acceptance` in VST3-7). Activation alone is
  no promise either: on reopening a project, and on FX Offline then Online,
  REAPER activates the plug-in on stereo buses, restores the saved state,
  then deactivates it and gives it the track's channels (jrp's crossover
  retest, 7 November 2026). REAPER 7.85 does not mark its state as a
  project (`IStreamAttributes`, `PresetAttributes::kStateType` "Project";
  jrp's second retest, 7 November 2026), so the plug-in cannot tell that
  order from a preset the user picks. These are why restored state is
  always kept (PLUG-84, above): while the host's configuration is known it
  is judged at once, recorded as a failure found at activation when it does
  not suit, and plays silence with the reason; the next activation checks
  it again, and an unknown configuration waits for it. State marked as a
  project differs only in its log sentence. A filter file chosen in the
  window follows the rule for chosen files above. `HostSettling::check()`
  holds the rule (each load names its kind, `HostRequestKind`: a chosen
  file, restored state or a session the host is opening), and
  `vst3.adapter`'s `restored_while_host_settles` replays REAPER's order.

### VST3 setup and transport (HOST-24)

[Steinberg's processor contract](https://steinbergmedia.github.io/vst3_doc/vstinterfaces/classSteinberg_1_1Vst_1_1IAudioProcessor.html)
puts `setupProcessing` on the UI thread while disabled. The adapter also
accepts setup on the control thread between audio calls while active.
Overlapping setup and processing is outside this contract. The adapter
separates three responsibilities.

- **Activation** prepares the processor and selects the saved filter for
  the rate and buses. A repeated activation keeps it. While active, the
  host can repeat the same bus arrangements. A different layout requires
  deactivation. A new rate starts a new stream. Preparation follows the
  same path as activation, and each audio call holds one processor
  throughout. If preparation fails, the old rate cannot play on.
- **The block limit** bounds each callback. It can change between blocks.
  The processor works in chunks that fit its existing buffers. A new limit
  changes the callback budget and the guard against oversized blocks,
  leaving the filter, its history and its ramps alone. A limit the
  processor playing cannot hold (its wider side's channels times the frames
  past `HostProcessor::max_block_samples`) is refused and logged with the
  reason, and the old limit stays in force. VST3's 16 channels and largest
  block cannot reach it today; `refused_resize_logged` forces it.
- **Transport** determines continuity. Setup for the same stream keeps the
  tail whether the host repeats either start call or neither. A stop ends
  continuity. A new start requests a reset on the audio thread, as does a
  standalone `setProcessing(true)`.

The adapter tests `active_track_rate`, `growing_blocks`,
`refused_resize_logged`, `activation_callbacks` and `status_copy_told`
(VST3-42) check these rules and the [controller notifications](plugin-diagnostics.md);
`rate_changed_while_active` and `larger_blocks_while_active` replay
foobar2000's and JUCE's orders, and `vst3.pedalboard` plays the bundle in
[Pedalboard](plugin-testing.md#pedalboard). The Audio Unit binds
its formats at initialization. LV2 gets the rate when instantiated and
already divides large callbacks into smaller ones.

### Configuration lists

EDGE-1 (part 1; [plan](../archive/plans/2026-12-05-edge-1-portable-filter-lists.md),
jrp's decisions of 6 and 7 December 2026): a configuration list, chosen in
the window, given through LV2's file parameter or restored, is kept whole
(`HostState::list`), and each start plays the entry that suits the host's
rate and channels, so a list made for several formats follows the host's
format changes without being chosen again.

- **Import** (`read_filter_file()`, `detail::import_configuration_list()`).
  A first walk reads every entry's rate and channel counts from the lists,
  the `.cfg` text and the IR files' headers. For each rate the list names,
  import keeps the winner of the rule below for each input and output count
  from 1 to the format's limit. VST3 and AU use 16. LV2 and
  `--pipewire-config` use the largest count on either side of any fixed
  layout (16), independent of the current instance. A second walk
  decodes only the winners. Before skipping or decoding each entry it checks
  the path, file kind (IR file or configuration), B-format marking, rate and
  channel counts against the first walk. A difference in any of these or in
  the number of entries refuses the list. So every entry file must be there and
  readable (the first walk reads each `.cfg` and each IR file used
  directly), but the IRs a `.cfg` names are opened only for an entry some
  host would play: those of a `.cfg` after another with the same rate and
  counts need not be there, while a missing or unreadable one in an entry
  some host would play refuses the list. Before EDGE-1 a plug-in, like the
  command line, stopped at the chosen entry, so a missing entry file after
  it stopped nothing. If no entry fits the format's channel limits, the
  refusal names the entries. The saved state can hold at most 256 entries.
  The plug-in refuses lists that would keep more. A list
  that keeps one entry is that filter, saved as a single filter; a
  four-channel IR file kept alone is laid out as true stereo when the
  host is known to give two inputs and two outputs, as a file chosen alone.
- **Choosing the entry** (`detail::pick_entry()` in
  [`list_selection.hpp`](../../portable/list_selection.hpp), the one rule the
  import and `HostFilter` share; the loader that the command line,
  `--inspect` and a single file chosen in a plug-in use shares its default
  routings, `candidate_layout()` and `default_layout()`): an exact rate and channel
  match; otherwise (PLUG-33) the entry at the host's rate and outputs with
  the most inputs below the host's; otherwise a default routing (EDGE-3:
  one channel on each channel, a four-channel IR file as true stereo unless
  marked B-format); the first entry wins ties, and nothing plays at a rate
  that is not whole hertz. `HostFilter::load()` chooses for a known
  configuration and `activation()` at each start. Every entry's figures
  are found when the list is accepted and kept with it, so returning to an
  entry finds none again. A
  list accepted again whose chosen entry is the filter playing, compared
  in full, plays on with its history (PLUG-38).
- **No entry fits.** The list is kept or refused as a single filter that
  does not suit (PLUG-84 and PLUG-42 above): kept, it plays silence with no
  dry share, Mismatch. The message names the list's entries, up to eight,
  as "label (rate, counts)", and its fix offers the first entry at the
  host's rate ("Give the plug-in 2 inputs and 2 outputs to play …"),
  otherwise the first whose channels fit ("Set the host to 48000 Hz to play
  …"), otherwise the first entry (`HostFailure::list`; the short status
  reason says "no list entry is for the host's …" or "no list entry fits
  the host's …").
- **What is shown and saved.** The log's loaded line says how many entries
  the list keeps and which plays ("… (the list's entry 2, as true
  stereo)"); the window's "List entry" reference line names the entry, its
  place and the number kept, and whether none fits. An entry is named by its
  file name, with as many of its folders as tell it from another entry's
  file of the same name (PLUG-91: `stereo/filter.cfg`), or by its file name
  alone where that would pass the 255-byte limit; that label is saved with
  the list. Before the host's
  settings are known no entry is chosen, so Status says "Configuration list
  loaded (2 entries); waiting for audio settings from the host to choose
  one.", the List entry line says none is chosen yet, the facts under the
  filter's name give the entries' rates and channels and the longest
  length, and no entry's routing, tail, headroom or gain figure is shown;
  Mix's note says there is no dry signal only when no entry can give one (`native.host` `own_input_rule`,
  `native.host_report` `kept_list`).
  Saving writes the
  whole list, state version 6 ([state format](plugin-state-format.md#host-state)),
  never which entry played. `filter_identity` and name offers use the
  list's identity (`list_identity()`). An LV2 preset cannot hold a list,
  so `convolver-preset` refuses to make one from such a state.
- **Reloading.** The files a chosen list was read from
  (`HostRequest::files`) are every list and configuration it visits and
  the IRs of every entry it keeps, so Auto-Reload reads the whole list
  again when any of them changes, and a reload is a chosen file like any
  other: the host is told the project changed, and a refused reload, as any refused file, keeps
  the last complete list. An entry that plays and has not changed keeps
  its figures and plays on with its history (`figures_for()` takes the
  playing filter's, then PLUG-38); an edited entry that does not play is
  saved and plays at the next start that chooses it.
- Tests: `native.filter_file` `list_import` (which entries are kept,
  which plays for each host, per-entry figures and estimates, the 256 cap),
  `list_changes` (a different B-format marking, file kind or path between walks)
  and `before_host_settles`; `native.journeys` `list_after_rate_change`
  (48, 44.1, 96 and 48 kHz, then reopened without the files, with the
  window's List entry after each) and `list_reload` (what Auto-Reload
  watches, an inactive entry's edit kept and saved, the playing entry's
  history kept, a list with a kept entry's IR missing refused); `vst3.adapter` `list_window_entry`
  (the window's name and List entry at the choice, after a rate change and
  reopened on six outputs, in REAPER's order);
  `native.state` (the version 6 layout and its refusals);
  `vst3.adapter` and `au.editor` `list_follows_host`; `lv2.adapter`
  `restored_list`; `native.presets` (no LV2 preset from a list).

### Pairs and folders

EDGE-19 (jrp, 28 December 2026): a window can load a left and a right IR file
as one filter, and a folder of sample rates as one list. Both are read
through the loader every file takes, so what is kept, played and saved is
what the same channels in one file, or a list of the same files, gives, and
the state format has nothing new. LV2 and the command line take one file.

- **One path each.** A pair's path is the left file's, ` + ` and the right
  file's name (`/irs/Hall L.wav + Hall R.wav`; its whole path where the two
  are in different folders), and a folder's is its own. The request, the
  log, Reload and Recent Filters carry it as any file's. A file that really
  has a pair's path is that file. Versions before this one leave such an
  entry out of Recent Filters, as they do any file that is not there.
- **A pair** (`chosen_reader()`): the left file's channels, then the right
  file's, with silence after the shorter one. Two mono files are a stereo IR.
  Two stereo files are a four-channel one in the order of true stereo: what
  the left input sends to left and right, then what the right input sends.
  Different sample rates or channel counts, more than two channels each, or
  a file with no samples are refused. A `.cfg` or a list cannot name a pair.
- **A folder**: its configuration list where it has one, otherwise its
  `.cfg` files, otherwise its IR files, pairs included, in order of sample
  rate, which is read from the files. A `.txt` or `.cfg` file is a list or a
  configuration by its text, as when it is chosen. Folders inside the folder,
  hidden files and a `.txt` file that is no list are passed over: one that
  names no file that is there, or that cannot be read as a list or a
  configuration. The names must be alike but for the sample rate in them (a sample's
  size, such as `32bit`, is not one). Different names, two files for
  the same rate and channels, a file that cannot be read and a mono side
  without its other side each refuse the folder, naming the files.
- **Reloading.** `HostRequest::files` has the files themselves, both of a
  pair, and never the folder, so Auto-Reload watches the files already
  taken; Reload reads the folder again and finds a new one.
- **Stepping** (`step_in_folder()`) goes through the files of the same kind
  in the order of their names, and round at the end; a pair is one. For a
  host whose settings are known it passes over the files that do not suit
  them, and a mono side without its other side on a track with more channels,
  and says which and why. It never passes over a file that cannot be read, so
  that its load says what is wrong.
- **Asking first** (`choose_filter_files()`): whether to use both files when
  one side was chosen and the other matches it on a stereo track, which of two
  files is the left one when their names do not say, and before one mono
  side plays on every channel, only when its name says that it is a side.
- **In the windows.** Previous and Next are `FileLoad::previous` and
  `FileLoad::next`, sent the way a chosen file is: in VST3 through the
  controller's `load_file()`, in the Audio Unit through properties 64017 and
  64016. Both adapters read the step with `read_step()` and refuse it by
  `step_refusal()`, the same words that dim the buttons
  (`HostReport::step_refused`), so a window and its adapter never disagree.
  A step with nowhere to go changes nothing; the note under the name
  (`HostReport::step`) says what was passed over. A run of steps keeps one
  Recent Filters entry. What a folder of several filters offers,
  `WindowAction::step_through`, is a step into that folder's path.
- **The table of rates** (`HostReport::list`) is the kept list's entries, for a
  hand-written list too.
- **Questions** are the window's own sheet or dialog. "Which file is the left
  side?" has no likely answer (`FilterChoice::preset`), so Return takes
  neither: on macOS no button is the default; Windows' task dialogs always
  have one, so there it is Cancel.
- Tests: `native.filter_set`; `bringing_filters_in` in `vst3.editor` goes
  through both windows as a user does, and `window_steps` in `au.adapter`
  through the Audio Unit's properties.

### States and transitions

PLUG-36 (20 November 2026) defines the four states and what each request
or host event does to each; these are the authoritative tables
([above](#loading-and-failure)). What plays (channel
safety) is decided first and alone; which message Status shows is decided
after it, from the same state, and never changes what plays. The expected
results in the tests named here are written from these tables, not from
production decision functions: the reference model in
[`tests/plugins/lifecycle.cpp`](../../tests/plugins/lifecycle.cpp) cites the
rules it follows.

| State | What plays (active, Bypass off) | What is saved | Status |
| --- | --- | --- | --- |
| **Empty:** nothing accepted, or an empty state accepted | Equal host counts: identity, at the level Gain and Mix give it. Unequal: silence | No filter | No filter |
| **Active:** an accepted filter that suits the host | The filter at Gain, with Mix's dry share when the filter has a [dry signal](#bypass) | The filter (VST3: with the settings and bypass) | Active; Waiting for host while the host's configuration is not known, as the filter is not checked yet; Silent when its outputs are silent and no dry share plays (DIAG-40) |
| **Kept, unsuited:** an accepted filter that does not suit the host's rate or counts: found at activation, restored into VST3, the Audio Unit or LV2 (PLUG-84, LV2-12), chosen in VST3 or the Audio Unit while the host was not playing audio through the plug-in (PLUG-27), or chosen while the host played but with no filter that suits it playing (PLUG-42) | Silence, with no dry share whatever Mix and the counts (PLUG-84, jrp, 6 December 2026: "make Mismatch play pure silence (same as Load failed)") | The filter, so correcting the host brings it back | Mismatch (DIAG-28) with what it waits for: "Silent, waiting for 44100 Hz: the host runs at 48000 Hz.", or "Silent, bypass too, waiting for …" while bypassed (PLUG-44, `HostFilter::waits_for_settings()`); while a refused request is still shown, Load failed with the same reason ("Silent: …") |
| **Failed:** a first load failed, or a saved failure was restored | Silence, with no dry signal whatever the counts or Mix | The failure (flag 4), no filter | Load failed: "Silent:" with the reason, or "an earlier load failed" |

The events are in three tables, each of one kind: requests, which change
the accepted filter and what is saved; host starts, which check the
accepted filter against the host; and settings and faults, which change
what plays but never the state. In the first two, each row gives the
state after the event, the same from every starting state unless it says
otherwise; the third gives what each state plays. Tests are
named as CTest runs them: lifecycle operations (`vst3.lifecycle`,
`au.lifecycle`, `lv2.lifecycle`, `native.host_lifecycle`), PLUG-2 harness
cases ([testing](plugin-testing.md#plug-in-format-tests)) and the adapters' and the
host layer's own tests.

#### Requests: the accepted filter and what is saved

An accepted request replaces the state whatever it was. A refused one
records its reason and changes nothing else, except that an instance with
no accepted filter fails: Empty becomes Failed, and Failed stays Failed
with the new reason.

| Event | State after it | Tests |
| --- | --- | --- |
| State or preset that suits the host, or arrives while its configuration is not known | Active. From Active: replaced, or kept playing when the same filter and settings arrive | Lifecycle `state-A`, `state-B`; harness `initial`, `restore-after-activation`, `restore-before-setup`, `live-replacement`, `same-filter-restore`; `native.host` `same_filter_kept`, `request_changes` |
| State that does not suit, while the configuration is not known | Waiting for host, then Kept at activation | Lifecycle `state-other-rate` before `setup`; harness `restore-before-setup-mismatch` |
| State that does not suit, configuration known (PLUG-84; LV2's is always known) | Kept. From Active: the new filter replaces the playing one, which mutes. From Kept: Kept with the new filter | Lifecycle `state-other-rate`; harness `failed-replacement`, `failed-replacement-inactive`, `failed-initial-load`; `vst3.adapter` `edge_cases`, `speaker_arrangements`, `kept_until_channels_fit`, `restored_while_host_settles`; `au.adapter` `layout_probe_before_restore`, `status_parameter`; `lv2.adapter` `status_and_log`, `path_state`; `native.host` `status_lines` ("kept, unsuited") |
| Empty state; LV2's empty state map | Empty | Lifecycle `state-empty`, `empty-map`; `lv2.adapter` `empty_state_resets` |
| Saved failed state | Failed. From Active: silence replaces the filter | Lifecycle `state-failed`; `native.host` `processing_faults` (the saved failure holds the fault signal) |
| Chosen filter file accepted (VST3 and the Audio Unit while the host is not playing: checked at once against a configuration the host is known to have, and again when it starts; PLUG-27) | Active; Kept if it does not suit a configuration the host is known to have | Lifecycle `file-A` then `work` (LV2); `vst3.adapter` `chosen_preset`, `chosen_preset_before_activation`, `chosen_before_host_plays`, `chosen_file_on_wider_bus`; `au.adapter` `chosen_preset`; `lv2.adapter` `worker_loads`, `rechosen_files` |
| Refused: malformed or newer state, or a filter with more channels than the format takes (checked at once, in every format) | Refused: Empty becomes Failed; Active plays its previous filter on; Kept and Failed stay | Lifecycle `state-malformed`; harness `failed-replacement` ("too wide"); `vst3.sync` (state X); `vst3.adapter` `failed_first_loads`, `failure_records`; `au.adapter` `rejected_presets`; `native.host` `failure_reasons` |
| Refused: chosen filter file missing, unreadable, or not suiting a host that is playing (in VST3 and the Audio Unit only while a suiting filter plays: PLUG-42; and an Ambisonic B-format file once the host's two inputs and two outputs are known: [default routings](#default-routings)) | Refused, as above | Lifecycle `file-missing`, `file-refused`; `lv2.adapter` `refused_first_loads`; `vst3.adapter` `report_and_files`, `chosen_preset` |
| Reopening the project (the saved state restored into a new instance) | The saved instance's state, except that Kept is Waiting for host, then Kept at activation (LV2: Kept at once; a list kept whole plays its entry for the new rate) | Lifecycle `reopen`; `lv2.adapter` `path_state` |

#### Host starts: activation and suitability

Empty and Failed have no filter to check, so a start leaves them as they
are. Active and Kept both hold an accepted filter, which each start checks
against the host.

| Event | State after it | Tests |
| --- | --- | --- |
| Activation after a rate or bus change | Active if the filter suits the new settings, otherwise Kept. Empty stays Empty, with identity or silence by the new counts; Failed stays Failed | Lifecycle `rate`, `layout`, `start`; harness `restore-before-setup-mismatch`; `native.host` `status_lines` ("kept, then suited"), `processing_faults` |
| A start whose processor cannot be built (`fail_activation()`, ROBUST-8) | The state and what is saved are unchanged, but whatever the state it plays silence with no dry share and shows Load failed ("Silent:"); the next start that builds a processor returns to the state's own behaviour | `native.host` `failure_reasons`, `status_lines` |

VST3 and the Audio Unit refuse a start whose processor cannot be built;
LV2's `activate()` cannot refuse, so it plays a silent processor. This
holds when memory runs out while the failure is recorded too (ROBUST-9):
`fail_activation()` never throws, and records the failure (silent, with
the accepted request's source and number) before it allocates its
message, so the status never reads Active with no processor playing
(`native.host` `unrecorded_failures`).

#### Settings and faults: what plays, state unchanged

| Event | Empty | Active | Kept | Failed | Tests |
| --- | --- | --- | --- | --- | --- |
| Bypass | The untouched input where the host's counts are equal, else silence | The input where the filter has a dry signal ([bypass](#bypass)), else silence | Silence (PLUG-84) | Silence | Lifecycle `bypass`; harness `bypass`; `native.host` `unequal_bypass`, `own_input_rule`, `equal_count_crossover`, `status_lines`; `native.host_report` `cases` |
| Mix below 100% | The input at the level Gain and Mix give it, where the counts are equal | The filter with the dry share, where it has a dry signal | Silence (PLUG-84) | Silence | `native.host_settings` `unequal_mix`, `diagnostics_follow_settings`; `native.host_report` `cases` ("wrong rate, Mix 50%", "failed first load, Mix 50%") |
| Processing fault (rejected input, output overflow, a failed engine call, an invalid call) | The affected samples or call play silence | The same, and an overflow restarts the filter | Silence | Silence | `native.host` `processing_faults`; harness `nonfinite-input` |

Only an accepted filter or empty state moves an instance out of Failed;
a refused request or another saved failure leaves it there. Bypass, Mix
and faults never change the state, so they never change the filter or
failure that is saved (VST3 saves its bypass and settings beside it, as
[host state](plugin-state-format.md#host-state) says).

**Which message Status shows** (`host_status_value()` in
[`host.cpp`](../../portable/host.cpp), which `host_status()`, the window's
report and LV2's status port all follow; `native.host` `status_lines`),
first match wins:

1. A load failure: the failure found at activation while it lasts, otherwise
   the newest refused request's. A kept filter that does not suit therefore
   keeps showing why it is silent while a later refusal is logged. With no
   refused request since the last accepted load, that kept filter only
   waits for settings that suit it (`waits_for_settings()`), and the value
   is Mismatch instead, with the same reason (jrp, 21 November 2026,
   PLUG-44; its own value since DIAG-28, 4 December 2026, where it shared
   Waiting before; LV2's port has its own value for it since LV2-12).
2. A fault, unless a failed load left no filter. Faults stay until an
   accepted load or an activation; while a load failure is shown the report
   adds them as a note.
3. Bypassed, when a filter is loaded.
4. Active, or Waiting for host before the host's configuration is known.
   Active becomes Silent when the filter's outputs are silent and no dry
   signal plays (DIAG-40, jrp, 13 December 2026): every value in its IR
   files is zero or too small to play (`filter_plays_silence()`), so it has no
   dry signal either (PLUG-130), or the Gain mode has no gain for it, and Mix
   is 100% or the filter has no dry signal. With Mix's dry share audible it stays Active, and the report
   says only the dry signal plays. `host_status_value()` with the settings
   gives it; LV2's port shows running for it, as for Active.
5. Load failed after a failed load.
6. No filter.

What the line says when no filter is heard, Mix's dry share and bypass
included, is in [status and log](plugin-diagnostics.md#status-and-log).

## Scope of each change

jrp's rule (12 November 2026): each kind of change does only the work it
needs, in a narrow function of its own, so that changing one number never
replaces the filter. PLUG-10's first estimate replaced the playing filter to
change its gain, which restarted its history and silenced it for the
filter's delay; `HostProcessor::update_gains()` now changes the figure in
place.

| Change | What it does | What must stay unchanged |
| --- | --- | --- |
| Gain, Mix, Gain mode or a calculated gain; bypass | Updates the value and ramps: `set_gain_db()`, `set_mix()`, `set_gain_mode()`, `update_gains()`, `set_bypass()` | The filter, its history, the latency and the tail |
| An output's trim, polarity, mute, solo or delay; **Never play unfiltered sound** | Gives the processor a new set and ramps, or crossfades a delay: `set_outputs()`, `set_never_unfiltered()` ([output settings](#output-settings)) | The filter, its history, the latency, the settings and every other output |
| Filter name, diagnostics, the window | Updates what is shown only | Everything the audio thread uses |
| Another filter held, by the host's Filter Slot (EDGE-4) | [Switches to it](#the-hosts-filter-slot) at the frame the format gives, after a wait if it did not run | Every filter, the latency, the settings, the meters and the tail reported |
| The other filter of the pair that is held, in restored state or a preset (EDGE-4) | Switches to it, a 5.33 ms crossfade: `keep()` without a slot | Both filters, their histories, the latency and the settings |
| A different filter | Prepares it off the audio thread, lets it hear the music while the old one plays on, and crossfades (`HostProcessor::replace`, [replacement and threads](#replacement-and-threads)) | The settings and the latency |
| The filter already playing, in restored state or a preset | Keeps the processor (`HostProcessor::keep()`, below); the state's settings take their rows | The filter, its history, the latency and the tail |
| Latency, or the host's rate or channels | Builds a new `HostProcessor`, only when the value differs (Latency) or at activation (the host's) | The filter and the settings |
| Saving | Encodes the state | Playback |

A request can hold several changes (restored state holds a filter and the
settings), and each part takes its own row. A different filter and a
different Latency together, while a processor plays, take both rows in one
step (PERF-72): VST3 and the Audio Unit pass `HostInstance::install()` a
`Restart`, so the new Latency's processor is built with the new filter and
the filter is prepared once, not for the old processor and then again. The
new processor is offered only once the load is accepted, and the Latency
line is logged then. The adapter stores the accepted Gain, Gain mode, Mix
and, in VST3, bypass (the Audio Unit's host owns it) where its audio
callback reads them before it offers the
processor, so the new filter's first block never plays the old settings
(jrp's review of PR 696; `restored_settings_before_handover` in both
adapters' tests plays a block on another thread at the moment of the
offer). If it cannot be built, the processor playing prepares
the filter as before, and the Latency row then fails as a Latency choice
that cannot be built does. `native.host_instance`,
`vst3.adapter`'s `restore_latency_prepared_once` and `au.adapter`'s case of
the same name count the preparations.

The rows are the specification of `HostChange` (PLUG-39 step 1b): one
decision for each accepted request, made in `HostFilter::load()` inside its
transaction from the request's kind (`HostRequestKind`: restored state, a
session the host is opening, or a file chosen in the plug-in) and the
state, so that no adapter makes it again. The install callback receives
what plays (`HostPlayback`, with `playing` set when the filter is the one
already playing) and passes it to `HostProcessor::play()`, which keeps the
processor or replaces it; `load()` then returns the rest: the settings to
apply (the request's own, none to leave them; VST3 fills in its defaults
for restored state without them, VST3-4, and the Audio Unit lays its saved
parameters over the present values; the Audio Unit and LV2 ignore settings
a Convolver state carries, such as a VST3 state's, because their settings
are parameters and ports), the bypass (restored state's, never a
chosen file's; only VST3 applies it). The tail an adapter reports while
no processor plays is the accepted filter's (`HostFilter::filter_tail()`,
found when the filter was accepted, PLUG-39 step 6), in the filter's own
frames at its own rate: the Audio Unit's seconds, VST3's host samples and
the report's Tail convert it at that rate, not the host's (PLUG-46). The Latency in those settings goes through each format's
own Latency path, which builds a new processor only when it differs. A
refused request returns nothing and changes none of it; every adapter then
calls `HostFilter::fail_request()` with the processor that plays, which
silences it after a failed first load.

Where the table leaves a case
open, the deciding rule is not to surprise the user (jrp, 12 November
2026); the leading reverbs that play impulse responses have usually been
tuned on such cases already, so compare with them before choosing. Tests of a change check what
must stay unchanged as well as the new value: that the output after a gain
ramp is still the filter's whole response to the uninterrupted input, and
that the latency and tail are the same, as `estimate_keeps_history` and
`settings_keep_history` in `native.host_settings` do.

Keeping history is for changes made while audio plays. Restoring a session
after the host has reset or reactivated the plug-in starts from empty
history, as [initial restoration](#initial-restoration-and-live-replacement)
says, and keeping stale history there would be wrong (jrp, 12 November
2026).

During playback, restored state or a chosen preset whose filter is the one
already playing keeps it (PLUG-38, 13 November 2026), so a preset change or
undo that alters only Gain ramps the Gain and the tail rings on.
`HostFilter::load()` sets `HostPlayback::playing` when the filter is the
accepted one, suits the host (no failure found at activation keeps it
silent) and is equal in every stored value: the filter's identity picks the
candidate, a full comparison of every value (floats by their bits) proves
it, and a file name proves nothing. The adapters (VST3 `setState`, a file
or `.vstpreset` chosen in the window, AU `RestoreState` and a chosen file,
LV2 `restore` and a file chosen through `patch:Set`) then call
`HostProcessor::keep()`, which passes the
filter's gains to `update_gains()` and keeps the processor, unless the
processor met a fault since the last accepted load, which replaces it as
before. Saved state, the filter's name, the log and the notifications
update as for any accepted load. VST3 state that the host marks as a
project being opened (`kProject`) is a session (`HostRequestKind::session`),
which `HostFilter::load()` never counts as playing, so it still replaces the
filter and reopening a project keeps nothing from the session before; a reset or reactivation
clears history as always. LV2 files chosen through `patch:Set` go through
the worker, which keeps the filter only if no newer request has arrived by
then; until PLUG-39 step 1b they always replaced it (jrp aligned LV2 with
the other formats on 13 November 2026). `lv2.adapter`'s `rechosen_files`
checks that the tail of a file chosen again rings on exactly as without it,
and that a file of the same name whose contents changed loads. The PLUG-2 harness's `same-filter-restore`
case checks this in every format, with a reset before the same filter
arrives still giving silence; in `vst3.adapter`,
`same_filter_keeps_history` checks a Gain change against the uninterrupted
tail and `same_filter_as_project_starts_clean` checks that project state
replaces the filter without a reset; `restore_keeps_history_with_estimate`
in `native.host_settings` checks that a kept filter plays the estimate its
restored Gain mode needs. A different Latency in the state still builds a
new processor, as its row says, which the harness's
`same-filter-new-latency` case checks in VST3 (PLUG-39 step 0). Not yet
tried in a host.

## Initial restoration and live replacement

- **Initial restoration** installs the filter directly: when no audio has been
  processed since activation, the adapter constructs the `HostProcessor` with
  the restored configuration. There is no warm-up or crossfade, so output
  matches the filter from the first block (after the reported latency).
- **Live replacement** uses `HostProcessor::replace`: the new filter starts with
  fresh history, hears the input silently for the Latency and its own tail
  (at most 3 seconds of it) while the old one plays on, and crossfades for
  5.33 ms, as described under
  [replacement and threads](#replacement-and-threads).
- Pending replacements coalesce to the newest, also while one waits.

## Bypass

Bypass ramps over 1.33 ms to the dry signal and back, with the dry path
delayed by the reported latency so wet and dry line up. Wet processing carries
on during bypass, so switching back does not lose history.

What decides is what plays (`dry_signal_rule()` in `host.hpp`):

- **A filter plays:** its own counts, not the host's, and its routes
  (PLUG-130). It has a dry signal only with as many inputs as outputs, and
  when every output is fed by the input of its own number: that input's
  combined response, route gains included, holds more than 1/10,000 (−40 dB)
  of the output's sum of squared taps (`own_input_share`; `own_dry()`, found
  once per accepted filter with its other figures). 24-bit dither in an unused
  cell of a crossover's matrix is therefore not a feed; 16-bit dither can add
  up to one over 65,536 taps or more. A 2→6 crossover on a 6-in, 6-out bus
  has no dry signal, nor has a stereo two-way with 4 inputs and 4 outputs; a stereo correction on a
  6-in, 2-out bus has one. The routes cannot tell every crossover from room
  correction: one that sums its inputs into every output, or one driver's own
  filter, has a dry signal
  ([what users are told](../use/crossovers-and-bypass.md#what-convolver-cannot-recognise)).
- **No filter plays, none loaded:** the host's counts.
- **A kept filter does not suit the host** (another rate, say): no dry
  signal, whatever the counts (PLUG-84, jrp, 6 December 2026, replacing
  his rule of 7 November 2026 that both counts be equal), so Mismatch is
  silent in bypass and at any Mix, as Load failed is. A crossover is then
  safe without looking at which filter would play, and a user with Mix
  below 100% cannot miss a mismatch behind the dry share. The host's own
  bypass still passes the input.
- **A load failed and no filter is kept** (`HostFilter::failed()`): no dry
  signal, whatever the counts, one input and one output included (jrp,
  7 November 2026: "After a failed load with no retained filter, Convolver
  should remain silent, including its own bypass and Mix controls. Apply
  this to mono too"). A missing or unreadable file, unreadable state and a
  saved failure record no counts, and nothing shows that the failed filter
  was not a crossover. An untouched instance passes its input, and a failed
  replacement keeps the previous filter with its own rule.

- **Never play unfiltered sound is ticked** (EDGE-20): no dry signal,
  whatever plays (`HostDrySignal::chosen`), so an empty instance is silent
  too. Where a reason above holds as well, Status and the log give that one.

Each prepared filter carries the answer: `HostPlayback` holds the
configuration and whether it has a dry signal, and `HostFilter::activation()`,
the `HostFilter::load()` install callback and `HostProcessor` take it.
`filter_playback()` gives a playing filter its own answer and
`unfiltered_playback()` the answer for no filter; processing, bypass, Mix and
the diagnostics all follow that flag, never the shape of the silent
configuration. A failed first load while the instance plays mutes the
processor (`silence()`), and a muted filter's dry signal ramps out with it.
Status (`Silent: ...`), the log's `Settings:` and the window report's
`mix_note` use the same rule and give its reason. Each filter applies Mix by its own rule (a filter with no dry signal is
fully wet), so when a replacement changes whether there is a dry signal,
each filter's output, dry share included, crossfades with that filter (the
replacement's wait, then the crossfade), and neither bypass nor Mix
jumps. A filter that gains a dry signal is heard only after at least one
block, by which time the delay line holds only fresh input.

Bypass here is the plug-in's own bypass parameter. A host that removes the
effect from its signal path (off, offline, or its own pass-through) routes
around the plug-in, and no adapter can stop that.

- **With a dry signal:** it is input *c* on output *c*.
- **Unequal counts:** every output ramps to silence. No output has an unfiltered counterpart: bypassing a 2→6
  crossover must not send full-range audio to a tweeter, and a 1→2 filter that
  forks a mono input to two outputs cannot tell which output the input belongs
  on. This matches the contract for an empty instance with unequal counts.
- **Equal counts, but some output not fed by its own input:** every output
  ramps to silence, as with unequal counts (PLUG-130).

`HostProcessor` implements this, so every adapter that drives it through
`set_bypass` follows the rule; the PLUG-2 `bypass` case checks it. An adapter
must not use its format's own pass-through bypass (see the AU design in the archived
[plug-in formats plan](../archive/plans/2026-10-21-plugin-formats.md#au-adapter-design)).

Whether saved state records bypass follows each format's convention. VST3 saves its bypass parameter with the
component state, as the SDK's examples do. In LV2 (the `enabled` port) and
Audio Units (`kAudioUnitProperty_BypassEffect`) the host saves and restores
bypass itself, so those adapters do not record it and ignore the flag in a
state from another format.

## Settings

PLUG-10, from the archived [editor plan](../archive/plans/2026-10-24-plugin-editor.md#settings),
whose choices jrp made on 24 and 25 October 2026
([decisions](../project/decisions.md#identities-and-file-formats)). Every
adapter offers the same settings as host parameters, so they work in generic
host controls, automation and host presets without a window. The defaults
(gain 0 dB, mix 100%, latency 0 frames since PERF-2) leave every output
sample exactly as a processor built without settings at that latency plays it, which `native.host_settings` checks
bit for bit. The first version had Gain and Mix only (jrp asked to keep it
simple, 25 October 2026); Latency followed (PLUG-10, 31 October 2026), then
the plan's Gain modes (12 November 2026), output meters (PLUG-10) and
Processing time figures (EDGE-23).

- **The shared code.** `HostSettings` in
  [`host.hpp`](../../include/convolver/host.hpp), and `settings_words()` for
  the log. `HostProcessor` takes the settings at construction; `set_gain_db()` and
  `set_mix()` are audio-thread calls like `set_bypass()`, and each change
  ramps linearly over 1.33 ms. `set_gain_mode()` is one too, and the gain
  it changes ramps the same way. The ramps (also bypass and mute) and the
  replacement crossfade last a fixed time at every sample rate (PLUG-17):
  64 and 256 frames at 48 kHz, to the nearest frame elsewhere, so 128 and
  512 at 96 kHz and 59 and 235 at 44.1 kHz. A ramp must not click, must
  finish promptly and must end exactly at its target (silence, the dry
  signal, or the new gain or mix), also when it is reversed midway; the end
  may come one frame after the ramp's last (PLUG-19, jrp, 5 November 2026:
  one frame is about 5.7 µs at 176.4 kHz and inaudible), and
  `native.host_settings` allows that. Bypass and mute count whole frames, so
  today they end on the last frame itself (PLUG-18). The allowance is for
  setting transitions only: the reported latency and the alignment between
  channels are exact to the sample. The latency is fixed for a processor's life.
  Gain, Mix and Width share a linear ramp (`Impl::Ramp`). Repeating a target
  leaves the ramp running. Changing it starts from the last value played.
  For a ramp from `a` to `b` over `N` frames, frame `i` (1 to `N`) uses
  `b − (N − i) × (b − a) / N`. The step is computed once in double
  precision. Rounding each new value to float only when it is used keeps
  small changes from accumulating error and reversing at the last frame.
  Each side of a crossfade has its own set of ramps. The old filter drops
  out of the sum as soon as its share is zero, even if it overflowed on
  that frame (`finished_filter` in `native.replacement`).
- **Gain** applies to the filtered signal, after convolution and before the
  mix; the dry path stays the untouched input. Range −100 to +24 dB, linear
  in decibels (jrp) for the host and its automation; the window's slider
  alone has a taper, most of its travel between −30 and +12 dB
  (`gain_position()`, PLUG-52). In Manual mode both filters of a replacement play at the
  same gain once any ramp running at the switch ends: the new filter starts
  at the Gain setting itself and fades in from silence, while the outgoing
  one finishes its ramp (ROBUST-24).
- **Gain mode** (PLUG-10, jrp, 12 November 2026) chooses which gain plays:
  *Manual* plays Gain; *Estimated* and *Clip-safe* play the filter's own
  figure from `estimate_attenuation()`, its noise estimate and its
  no-clipping bound, the figures `convolver --gain-db auto` and `no-clip`
  apply. Both leave room for rounding where paths cancel (GAIN-7). The bound
  holds for input within full scale; Clip-safe is not a
  limiter, so floating-point input above full scale can still clip. Gain keeps
  its value meanwhile and plays again in Manual mode; only Manual chosen in
  Convolver's own window sets it
  ([Gain from the window](#gain-from-the-window)). The
  figures are applied as they are, never clamped to Gain's range, and each
  filter carries its own (`FilterGains` in `HostPlayback`). In a
  replacement the new filter starts at its own gain in every mode, without
  a ramp, and the crossfade covers the change (ROBUST-24): a ramp still
  running belongs to the outgoing filter. Until the crossfade ends each filter
  has its own gain, and the outgoing one keeps the settings it had when the
  new ones came with its replacement
  ([settings during a wait](#settings-during-a-wait)). `HostFilter::load` finds both figures for every accepted
  filter, whichever mode is chosen, so choosing a mode plays its figure at
  once and every render is the same however soon it starts. The bound only
  sums taps. PLUG-87 (jrp, 8 December 2026): the noise estimate is found in
  closed form from the taps and their spectrum
  ([`attenuation.cpp`](../../portable/attenuation.cpp)), not by filtering
  noise, in about 6 ms for a half-second true-stereo filter, 60 ms for a
  10-second one, 0.17 s for a 30-second one and 0.8 s for a 120-second one
  (Ooura, cloud machine, `convolver_estimate_benchmark`); the noise run it
  replaced took 1.7 s for a 30-second reverb, so the adapters searched on
  a thread of their own and played the bound until the search ended. Its
  figure is within 0.4 dB of the median of seven noise runs for the
  test's filters (`native.engine`'s `estimate_against_noise`), 0.96 dB
  above it (a quieter gain) for its sharp resonance, and more for sharper
  ones (about 2 dB for a pure tone), where the seed alone moved a single
  run by up to 1.8 dB. The figures are kept with
  the filter and with each entry of a list (`AcceptedFilter`), and the
  figure cache (PERF-47) keeps the last 64 filters' figures, so a filter
  loaded again, or a restore that changes only the settings, finds none
  again (PLUG-39 step 1a). A filter
  whose noise peaks beyond the largest float has no estimate
  (`estimate_failed`); the noise peak is never above the bound, so such a
  filter has no bound either (FFT-5), and a filter with no finite bound
  plays silence in both modes, which the log and the window say. Without a filter both figures are 0 dB.
  The log line `gain_mode_line()` and `settings_words()` give the mode and
  the gain it plays (`gain_words()`). In the macOS and Windows windows the
  Gain mode menu leads the Gain row (PLUG-50). Outside Manual the slider
  is disabled. While the menu and the report's `reported_gain_mode` disagree,
  the box shows an ellipsis and the previous note is hidden. Once they agree,
  the box shows `gain_played` (`gain_played()`) as read-only text at normal
  contrast. On Windows the read-only box takes focus, and its number can be
  selected and copied; on macOS the field is neither selectable nor
  focusable, so no focus ring or selection appears on a field the user
  cannot edit. The slider sits at its number, `gain_played_db`
  (PLUG-55: never parsed back from the text), and `gain_note` (`gain_note()`) says under the row
  what the box cannot (no filter, no figure, or DIAG-31: Clip-safe for a
  filter whose bound is far above
  what music makes through it, `FilterGains::bound_far_above_music`).
  Not automatable, like Latency.
- **Mix** is the filtered share, 0 to 1, of the output before bypass; the
  rest is the latency-aligned dry signal that bypass uses. Without a dry
  signal ([bypass](#bypass): unequal counts, an output its own input does not
  feed, a load failed and no filter
  is kept, or a kept filter does not suit the host) the mix is always 1, and
  the window report's `mix_note` field says why; the macOS and Windows windows
  show it under Mix and dim the Mix slider (PLUG-22).
- **Latency** is the latency `HostProcessor` and its engine are built with
  (the CLI's `--block-size`): one of `host_latencies`, 0 or 64 to 4096 frames
  in powers of two (jrp, 25 October 2026), with 0 first and the default (jrp,
  8 November 2026, PERF-2). A larger value can use somewhat less processor
  time. The settings constructor refuses any other value. Adding 0 first
  left saved projects' latencies unchanged, except some at the old
  default, 256. The VST3 state stores frames, and until PLUG-35 did so
  only when a setting differed from its default: a project saved then with
  every setting at the default has none and opens at the new default, 0,
  while one whose Gain or Mix differed stored 256 and keeps it. Since
  PLUG-35 every VST3 state records its settings, so a later change of
  default leaves saved projects as they were. The Audio Unit saves its
  Latency parameter, which is the menu position, so it now also saves the
  frames under `convolver-latency-frames`; state without them is read
  through the earlier menu, whose 256 always opens at 0 (jrp, 8 November
  2026), even when chosen on purpose. A VST3 test and an AU test restore
  state saved at each earlier choice. At zero latency the first frames after a
  reset are heard, so a bypass, gain or mix change made before them applies
  at once, without the ramp a latency used to hide. It
  cannot change while a processor runs, so a new choice needs a new
  processor, built off the audio thread. It starts with no history, so the
  sound has a gap of the new latency plus the filter's own delay (its peak's
  position: long for a linear-phase filter), and the audio still inside the
  old processor, including a sounding tail, is dropped.
  The host is told the new latency when the new processor is handed over.
  Not automatable. Processing time figures beside it are shown in Details
  (EDGE-23).
- **Match loudness, Width and Report filter delay** have
  [their own section](#match-loudness-width-and-report-filter-delay).
- **Saved form:** each format's own way. The Audio Unit's parameters are
  saved by `AUBase::SaveState` in `ClassInfo` ("data"); VST3 saves them in
  host state versions 3 to 7, defaults included since PLUG-35 (VST3-4,
  [host state](plugin-state-format.md#host-state)), using the oldest version
  that holds everything recorded;
  LV2 has control ports, which the host saves (LV2-7). A preset
  `convolver-preset` makes from a filter carries the filter only (one it
  converts from a host's `.vstpreset` keeps that preset's settings), and a
  state moved between
  formats carries the filter but not the settings, as
  [plug-in settings](../use/plugin-settings.md#settings) tells users.
- **Audio Unit (AU-7).** Global parameters Gain (0, decibels), Gain mode
  (1002, an index of `GainMode` with value names Manual, Auto (Estimated)
  and Clip-safe (Static), from `gain_mode_label()`, flagged `kAudioUnitParameterFlag_NonRealTime`), Mix (1003,
  percent) and Latency (1004, an index into `host_latencies` with value names
  such as "256 frames" and "0 frames", from `latency_value_text()`;
  once initialized, `kAudioUnitProperty_ParameterStringFromValue` adds the
  time at the output rate, "256 frames (5.3 ms)", PLUG-44; also
  non-real-time), listed before Status. Render
  plays the Gain mode parameter's value; a new one wakes the Latency queue
  with its own bit, and the run logs the mode; Render plays the figure the
  filter brought (PLUG-87). A Mix that crosses 100% wakes the queue with
  the bypass's bit, so that the Status shows Silent or Active at once
  (DIAG-40). `RestoreState` restores the mode with the other
  parameters, and state saved before the mode existed restores Manual. Values a host writes are stored within their ranges
  (Latency rounded to a whole index), and Render hands Gain and Mix to the
  processor on every call. `Initialize` builds the processor with the chosen
  Latency and posts the latency and tail notifications. A new choice plays
  at once ([decisions](../project/decisions.md#plug-in-behaviour): GarageBand
  starts the unit before it restores a project, so waiting for the next
  `Initialize` would leave a saved Latency unused). Only the unit's own
  serial dispatch queue applies a choice: `SetParameter` may arrive on any
  thread, including an audio thread, a pre-render notification or the input
  callback inside Render, so it stores the value and wakes the queue
  through a `DISPATCH_SOURCE_TYPE_DATA_OR` source (AU-12).
  `dispatch_source_merge_data` is an atomic OR, then a wake-up that may
  make a system call to ask for a thread; the open-source libdispatch
  neither allocates nor takes a user-space lock there, but Apple does not
  document it as real-time safe. Wakes that arrive before the work runs
  coalesce into one run.
  `RestoreState` wakes it too. The work reads the settings once, builds a
  processor with the new block size and hands it to Render through an
  atomic pointer, and the reported latency is the installed processor's.
  Render marks the processor it uses for the length of each call, and the
  work frees the replaced one, without holding the control lock, as soon as
  Render no longer marks it, waiting at most for the rest of one render
  call. Destroying the unit cancels the source and waits for work already
  running. Uninitialized, `kAudioUnitProperty_Latency` simply follows the
  choice. The host is told of the new latency and tail, and the
  log says what changed; the log line is best effort, so running out of
  memory while writing it does not undo or misreport a change. The new
  processor starts the fault count again, so the window's fault totals
  restart, and faults the old one counts in its last moments are not
  reported. If the new processor cannot be built, the old one keeps
  playing, the log says why, the window says the chosen Latency is not in
  use, the status and fault count stay as they were (ROBUST-8), and it is
  not tried again until chosen again.
  `RestoreState` reads the parameter values from "data" itself, with bounds
  checks (AUBase's reader has none), and applies them only when the filter is
  accepted; it ignores Status and unknown IDs, keeps settings the state does
  not hold (a `convolver-preset` preset has an empty "data"), and keeps both
  when "data" is malformed (and logs it). The start line in the log lists the
  settings (`started_line()` with `settings_words()`), Latency included.
- **VST3 (VST3-4).** Parameters Gain (0, a `RangeParameter` in dB, normalized
  linearly over −100 to +24), Mix (1003, 0 to 100 %, tagged `kDryWetMix`
  through `IParameterFunctionName`), Latency (1004, a `StringListParameter`
  "0 frames" to "4096 frames", not automatable; once the processor
  has reported the host's rate, `getParamStringByValue` adds the time,
  "256 frames (5.3 ms)", and `getParamValueByString` takes text starting
  with one of the listed frame counts and refuses any other, PLUG-44) and, after Gain, Gain mode
  (1002, a `StringListParameter` Manual, Auto (Estimated), Clip-safe
  (Static), from `gain_mode_label()`, not automatable), listed before Bypass and Status, with the same IDs as the
  Audio Unit. Each has a short title for narrow host controls: Gain, GainMode,
  Mix, Latency, Bypass and Status (PLUG-44; DIAG-28 spelled out the two
  that read as abbreviations). A new Gain mode goes from the controller to the processor
  as a call (`chosen_gain_mode()`); the processor plays the new mode at
  once, with the figure the filter brought (PLUG-87), and logs it. A Mix
  the controller receives goes to the processor too (`show_mix()`), as
  Bypass does (`show_bypass()`), so the Status and the report show it before
  the processor's next block; when it moves between 0, in between and 100%,
  the controller rebuilds the Status, which then reads Silent or Active
  without the window (DIAG-40). A Mix or Bypass the host set while the
  halves were unpaired, and that the pairing keeps, goes to the processor
  the same way when the pairing finishes. The processor reads the last
  point of each parameter queue in `process()`, as the SDK examples do, and
  hands Gain and Mix to the processor on every call. A Gain within 1e-5 dB
  of 0 counts as 0 dB, because hosts that keep normalized values as float
  cannot send 0 dB exactly. A normalized value that is not a number counts as
  the parameter's default, as on the Audio Unit, in the processor's
  conversions and in the controller's `getParamStringByValue`,
  `normalizedParamToPlain` and `plainParamToNormalized` (the SDK's list
  parameters would cast it to an index), and the controller's
  `setParamNormalized` refuses it with `kInvalidArgument`, so no parameter
  holds one (VST3-34). A new Latency also goes to the processor as a
  call (`chosen_latency()`), and the controller then asks the host to
  restart the component (`restartComponent(kLatencyChanged)`). While
  active, the processor builds a processor with the new Latency and plays
  it before the call returns (VST3-16), as the Audio Unit does: REAPER 7.85
  reads `getLatencySamples()` inside `restartComponent` and does not
  deactivate and activate the component, as the SDK describes
  ([trace](../archive/reviews/2026-11-07-vst3-16-reaper-trace.md)), so the
  latency must already be the one that plays. `getLatencySamples()` always
  reports the latency the running processor has (the choice while
  inactive), never a choice that does not play yet. `process()` switches to
  the new processor at its next block, and the control side frees the old
  one only once `process()` has left it. If the new processor cannot be
  built, the old Latency keeps playing, the log says why, the window says the
  choice is not in use yet, the host is not asked to read a latency that
  did not change, and the next activation builds it; while the processor
  is active, a restored state that holds the same Latency builds it at
  once (VST3-32; the Audio Unit already retried it). A host that
  does restart the component builds the processor a second time, at the
  same Latency. A restored state sets all three (a version 1 or 2 state
  resets them to their defaults).
  VST3-26: Latency and Gain mode belong to the processor, so the controller
  always shows the processor's. Gain, Mix and Bypass belong to the host,
  which passes them to the processor in `process()`; the controller takes
  the processor's only when something other than `process()` set them (an
  accepted restore or a chosen preset that holds settings, counted by the
  processor's generation), so reading the processor late never undoes a
  value the host set since. Whenever the latency the processor reports
  differs from the one the controller last told the host, it asks the host
  to read it again. Paired, `setComponentState` shows what the processor
  plays rather than the stream: a state the processor refused (PLUG-48:
  REAPER's preset menu offering a 44.1 kHz preset at 48 kHz while a filter
  plays, jrp's live session of 22 November 2026) leaves the processor's
  settings and Bypass as they were, and the window and host show those, not
  the refused state's; a host that restores the controller first brings
  the processor's own restore after it, which says it changed. The
  controller then shows the earlier values until the host rereads the
  parameters at `kParamValuesChanged`, which hosts do (a host that ignores
  it shows them until its next read). A Latency or Gain mode chosen before
  the halves pair (a proxy that delivers later) goes to the processor when
  they pair, unless the host restored either half after the choice (a
  process-wide count, `Bridges::stamp()`, orders the choice and the
  processor's last accepted restore), and only if the controller made it on
  the connection it pairs through, or while connected to nothing (before its
  first connection or between two) (VST3-28). A choice made on an earlier
  connection whose processor had not answered is dropped: the controller
  cannot tell which processor that was, and a host that moved it to another
  instance must not pass the choice on. Reconnecting to the same processor
  drops it too; the controller then shows that processor's own setting. Likewise Gain, Mix or Bypass the
  host set before they pair stays if it is newer than that restore and
  than any state the host restored to the controller since, and if it was
  set on the same connection or on none (VST3-29), and
  the filter name a restored controller state gives reaches the processor
  when they pair. The host's
  order and when it delivers messages do not matter: `convolver_vst3_sync`
  checks every sequence of one and two host actions, window choices and
  deliveries in every order, 300 longer ones and the sequences jrp's
  earlier reviews found, with an Ardour-like and an Audacity-like host
  too, against the same expectations (VST3-25), and `vst3.adapter` keeps the earlier cases
  (`edits_survive_late_answer`, `edits_before_controller_first_restore`,
  `accepted_restore_beats_queued_edit`,
  `accepted_restore_follows_its_own_request`).
- **VST3 gain reduction (VST3-45).** The controller also implements
  PreSonus's `IGainReductionInfo`
  ([`presonus.hpp`](../../plugins/vst3/presonus.hpp), declared from
  PreSonus's public-domain header), which Studio One reads for its gain
  reduction meter; a host that does not know it never asks. Each call asks
  the processor for the cut the gain that plays makes to the filtered
  signal: Manual's Gain, or Estimated's or Clip-safe's figure
  (`applied_gain_db()`), as a negative number of decibels
  (`gain_reduction_db()`). It is 0 for a boost, while the plug-in is
  inactive (`setActive(false)`; a transport stop still reports it) or
  bypassed, without an accepted filter that suits the host, when the mode
  has no figure for the filter, and while unpaired. It is 0 during a blind
  comparison, whose filters it would tell apart. It is 0 too at Mix 0
  where there is a dry signal (`dry_signal_rule()`), since only that plays,
  as under bypass; any other Mix keeps the cut, which applies to the
  filtered share. Mix is read as the Status reads it (`show_mix()`).
  `vst3.adapter`'s `gain_reduction_meter` checks each of these but a failed
  first load and Mix 0 without a dry signal; Studio One has not shown it yet
  (VST3-46). The processor only tries its control lock, as the host polls
  from its own thread and a load preparing a filter must not hold it up;
  while another call holds the lock, it returns the value it last read
  ([calls that do not wait](#calls-that-do-not-wait-for-the-control-lock)).

### Match loudness, Width and Report filter delay

EDGE-14, EDGE-26 and EDGE-13 (jrp, 28 December 2026;
[design](../project/plans/2026-12-28-loudness-width-and-delay.md)). Off, 100%
and off are the defaults, at which every output sample is as it was before they
existed. `native.reverb_settings` checks what follows on the shared code.

**Match loudness** adds the filter's own figure to Gain in Manual:
`match_loudness_db()`, which plays pink noise through the filter as loud as
the same inputs unfiltered (`FilterGains::level_db`, from `pink_level_db()`),
turning a filter up by 24 dB at most. The other Gain modes are left alone. It
has a figure only for a sound file used directly: `plays_a_sound_file()` tells
one by its routes, as a saved filter does not say where it came from, and a
list's entry by its kind. A directly loaded `.cfg` with the same routing
qualifies, as does one kept alone when a list collapses to one filter.
A retained list preserves the distinction. The figure is
found once for an accepted filter and kept with its others. The gain that plays
(`applied_gain_db()`) includes it, and so do the log, the report, the predicted
peak and the gain reduction a host is given; the settings, and a level kept
from a comparison (`into_gain()`), hold Gain without it. A file is not
[turned to Auto](#gain-from-the-window) for being too loud when it is matched.

**Width** acts on the filtered signal after Gain and before Mix. With the middle
M = (L + R) / 2 and the side S = (L − R) / 2, below 100% S is multiplied by the
width, and above it M is divided by it, so that no width raises an output's
bound and Clip-safe holds. It needs two inputs, two outputs and a
[dry signal](#bypass), which is how Convolver tells a stereo filter from a
crossover, and is 100% for any other filter, for No filter and while **Never
play unfiltered sound** is on. The processor, the window, the log and the check for choosing an
aligned copy use `detail::width_rule()` on the layout as played. A mono filter
copied to two channels counts as stereo. The processor ramps protection
towards 100% Width without losing the user's Width setting.

#### Report filter delay

`filter_delay()` looks for one delay that every route of the filter has at every
frequency: one middle about which each response, with its channels' delays,
mirrors. What does not mirror may hold −40 dB of a route's energy, which a
dithered 16-bit file meets and a minimum-phase filter does not by far. A route
with at most −40 dB of its output's energy, such as the dither in an unused
cell of a matrix, does not count towards the delay.

The [dry signal](#bypass) and the delay use the same test
(`OutputFeeds::significant()`). For each output, add the route energies
from smallest to largest, keeping the rounding correction. If the sum is
`S` with correction `C`, a route with energy `E` counts when
`10000 × E − S > C`. A fused multiply-add takes the difference without
first rounding the product. This keeps the decision independent of the
order of the inputs, even at the cutoff.

A response that changes slowly mirrors about several middles nearly as well, so
the best of each route are not compared. Of the middles that suit every route,
the one whose worst route mirrors best is taken, and the earliest of several as
good. Every possible middle is measured, without a limit on the search. So the
answer depends neither on the order of the channels and paths nor on how the
same filter is written. `uneven` means that some route mirrors about no middle,
and `routes_differ` that each does, but none suits them all.

Half a sample is left out, and a delay beyond 2 seconds
is not reported. Where several filters are held, to compare or for the host to
choose among, all that suit the host must have the same delay once **Match
timing** has delayed them (`HostFilter::delay()`), as switching among them gives
the host no new latency. A silent one plays nothing that could be late, so it is
left out. While the one chosen does not suit the host, the others still decide,
as the host may switch to one of them.
`no_filter_delay_reason()` says why there is none.

During a [blind comparison](#comparing-from-the-window) the three go on acting,
and the report says of them only what is the same whichever filter plays
(`blind_notes()`): the delay the two share, and neither what Match loudness adds
nor why Width does nothing or there is no delay.

What the window's box does to Gain is worked out from every filter held
(`match_gain()`), as choosing Manual is: cleared, all are heard as before, or in
a blind comparison without Match levels neither gets louder. Below the Manual
minimum the window refuses to clear the box, but for a shortfall below 0.05 dB,
which nobody hears. At the maximum it reports what Gain could not take over,
even if Gain already reads +24 dB. In a blind comparison without Match levels,
a file beside a filter that is not matched can get quieter without a note.
Ticked during a blind comparison, or while a filter
it does not match plays beside one it does, it only lowers a Manual Gain above
0 dB to 0 dB (`MatchGain::lowers`): so no filter gets up to 24 dB louder than
its input, and the change is the same whichever plays.

While it is on, `HostProcessor` delays the dry signal by that much beside the
Latency, for Mix and Bypass, and an adapter tells its host
`reported_latency_frames()`, the two together. `latency_frames()` stays the
Latency chosen. As the length of the dry signal's delay cannot change while a
processor plays, a filter with another delay, or the setting itself when there is
a delay to add or take away, needs a new processor, with the same pause as a new
Latency: `HostProcessor::same_filter_delay()` says when,
`HostInstance::install()` and `edit_comparison()` build it with the filter they
accept, and `HostInstance::change_latency()` builds it for the setting. A filter
with the same delay crossfades in as any other. The speakers' delays
([output settings](#output-settings)) are not reported.

#### Their controls in each format

**VST3** has Match loudness (1006), Width (1007) and Report filter delay (1008)
after Filter Slot. Width is automatable and arrives in `process()` as Mix does.
The other two are not, and go from the controller to the processor at once, as
Gain mode and Latency do (`Controller::chosen_ids`). `getLatencySamples()`
includes the filter's delay while the setting is on; before the first start, and
after a stop, that is the accepted filter's own (`HostFilter::delay()`). The
window ticks and clears Match loudness with `manual_from_window()`, one step for
the host, as [choosing Manual](#gain-from-the-window) is.

**LV2** has them as its last three control inputs, `match_loudness`, `width` (in
percent) and `report_filter_delay`, all optional to connect. `run()` plays Match
loudness and Width as it plays Gain; the worker logs a new Match loudness with
the Gain mode (`apply_level()`) and builds a processor for a new Report filter
delay as for a new Latency (`apply_timing()`). The `latency` port adds the delay
of the processor that plays. A file, a session or a preset with another delay is
prepared in a processor of its own (`built_for_delay()`), which is offered once
the load is accepted; a refused or overtaken one leaves what plays alone.

The **Audio Unit** has them under VST3's IDs, Match loudness and Report filter
delay as Boolean parameters flagged `kAudioUnitParameterFlag_NonRealTime`. Its
Latency queue logs a new Match loudness with the Gain mode and applies a new
Report filter delay as a new Latency. `kAudioUnitProperty_Latency` includes the
delay (`publish_timing()`), uninitialized too. A project saved without the three
restores their defaults. The window changes Gain, Match loudness and Gain mode
together through `manual_level_property`.

### Gain from the window

PLUG-119 (jrp, 26 December 2026,
[plan](../project/plans/2026-12-26-simpler-first-use.md)). Two rules apply to
what a user does in Convolver's own window, and to nothing else: not to the
host's controls, automation, a restored project, a preset with settings, or
LV2. Both are shared code in
[`gain_rules.hpp`](../../portable/gain_rules.hpp), so every window behaves
and words its notes alike.

- **A file that is far too loud.** A chosen file whose estimate is below −12
  dB (`loud_file_db`) changes Gain mode to Estimated when the mode is Manual
  and Gain is 0 dB (`too_loud_db()`; within 0.005 dB, as a host may hand 0
  back a little off). The adapter passes `HostInstance::install()` a
  `LoudFile`: how to read its settings, and how to store the new mode. The
  mode changes after the filter is prepared and before it is offered, and the
  processor takes the two as one (`HostProcessor::bring_gain_mode()`): the
  file plays at the estimate from its first frame (unless Gain mode is chosen
  or restored again before that: `drop_brought_gain_mode()`), also in a block
  whose callback had already read Manual, and what plays until then keeps its
  gain, while an earlier crossfade ends and through its own fade-out, since
  its own estimate could be louder. A load refused later in the transaction
  changes nothing.
  - It applies to a file the window chose, a bundled example and a preset
    without settings. `HostRequest::reloaded` marks Reload and Auto-Reload,
    which never change the mode. A configuration list with no entry for the
    host yet uses the entry it suggests.
  - The report's `gain_note` says so until another request is accepted or
    the mode changes (`HostInstance::turned_down_db()`), and one line goes to
    the log. The host is told of the mode as of any other edit. The Linux
    window loads files the same way and shows the note beside Gain mode
    (VST3-13).
- **Choosing Manual.** The window sets Gain to the gain that plays
  (`gain_played_db`), then the mode (`manual_gain()`). The value is the
  nearest float not above the figure, so that Clip-safe's bound still holds.
  Above +24 dB it stops there. Below −100 dB the choice is refused with a
  note, since the range's end would be louder. The window keeps the note
  (`ManualGainNote`): it goes when Gain, the mode or the filter changes, or
  with the window, and is never saved.
- **No block may play Manual chosen in the window at the old Gain.** Gain
  reaches a VST3 processor through the host's parameter queue, a block or more
  after the mode, which the controller hands over directly. So the controller
  gives the host the Gain edit, then calls
  `ProcessorLink::chosen_manual_gain()`, which stores Gain, the mode and Match
  loudness as one change (`change_level()`): a block that reads them while they
  change plays on as the one before. Then the host gets the mode edit, in one group with Gain's, and the queue brings the same Gain
  later. A host's redo of that group is the host's own change: its mode can
  arrive a block before its Gain. The Audio Unit sets its Gain parameter, then
  its mode parameter, and `Render` reads them the other way round.
- **What the host does during the Gain edit wins.** A host that refuses the
  edit still has the earlier Gain, so Gain and Gain mode both stay as they
  were. A project restored, or the two halves paired, before the edit returns
  ends the choice. A Gain the host plays by then stays, under Manual.
- **Tests.** `native.window_model` (`manual_gain_tests`: ranges, rounding,
  notes and when they go), `native.host_instance` (`loud_file_rule`, and
  `loud_file_turned_down`, which plays the replacement), `vst3.sync`
  (`manual_from_window`, sample by sample with a host that delays its queue,
  and `loud_file_from_window`), `au.adapter` (`chosen_loud_file`) and both
  systems' window tests. The Linux view:
  `manual-from-window` in `vst3.editor`, and a step of the window journey in
  both window programs (`tests/window/faces_test.py`).

## Output settings

EDGE-20 ([design](../archive/plans/2026-12-26-outputs-panel.md)). Each instance
holds its outputs' settings (name, trim, delay, polarity, mute), the outputs
soloed and **Never play unfiltered sound** in `HostFilter` (`HostOutputs`,
`outputs()`), because LV2 has no `HostInstance`. They arrive with a project or a preset;
the VST3 plug-in and the Audio Unit also take their window's edits
([what the window shows](architecture.md#the-shared-macos-window)).

- **They belong to the output number,** not to the filter, as they describe
  the speaker wired to each. A filter with fewer outputs keeps the rest for
  the next one.
- **Every processor has them before it plays.** `HostFilter::start()` and
  `load()` give them, so no adapter does, but for a processor that it builds
  itself: `HostInstance` calls `give_outputs()` for one built for a new
  Latency, and LV2 for the silent one it plays after a failed start.
- **What comes with a filter waits for the filter before to go.** Through the
  new one's [wait](#replacement-and-threads) and until the crossfade ends, no
  output gets louder or changes its delay or polarity, and
  **Never play unfiltered sound** stays on, so a crossover on its way out
  never loses a mute it needs. An output with a delay, before or after, waits
  for that many frames more, as its delay still holds the old filter's sound.
  What gets quieter does so at once. The same
  holds for a change the user makes meanwhile; with no filter on its way in,
  or when a state holds the filter already playing, all of it starts at once.
  `load()` gives the settings before the filter, with the publication they
  belong to (`HostProcessor::set_outputs()`), because the audio thread may
  take the filter before `load()` returns. At Latency 0 a mute that arrives
  with its filter ramps down over 1.33 ms while that filter fades in, so the
  filter is heard at up to −24 dB for about a millisecond. In the same way, a
  state that ticks the box and lifts a mute on the filter already playing can
  let the unfiltered signal through at up to −12 dB while the two ramps cross.
- **A state without them leaves the instance's alone,** as jrp decided on
  26 December 2026: a protective mute comes before an exact undo. The same
  holds for **Never play unfiltered sound** by itself. Only a session that a
  VST3 host opens (`HostRequestKind::session`) starts afresh.
- **What a state records is obeyed,** a lifted mute or the box unticked
  included, because the Audio Unit and LV2 cannot tell a preset from a project
  that must reopen as saved. `outputs_note()` then names what it lifted, and
  says when settings were kept for a filter that feeds its outputs
  differently. It stays until the window's reader dismisses it, joined by
  what later loads lift and without what they undo. The log's line for the
  request says only what that request did (`outputs_load_note()`).
- **Solo is never saved.** It lasts until it is cleared, through every other
  request, or until a session is opened.
- **A change that could not be saved is refused.** `set_outputs()` and
  `set_never_unfiltered()` return why, changing nothing: a value out of range,
  or a filter so large that the project would pass 64 MiB with them. A
  restored state is refused in the same way when the settings the instance
  keeps would not fit beside it.
- **A window sends what the user did,** not every setting (`OutputEdit`), and
  `HostInstance::edit_outputs()` applies it to the settings held when it
  arrives. So an edit made from an older report, or two made close together,
  never undo each other. It goes through `Controller::edit_outputs()` in
  VST3 and `edit_outputs_property` in the Audio Unit, and waits while a load
  prepares a filter, so that a mute is never lost. The host then hears that
  the project changed, as after a file is chosen, but not for a solo or for
  an edit that changed nothing. The report carries the settings back
  (`HostWindowFacts::speaker_settings`).
- **An alignment never applies twice.** A file or preset whose filter is one
  held here with the present trims, delays and polarities written in
  (`is_aligned_copy()`: delays equal, gains within the rounding of a route
  number) is an aligned copy. `take_alignment()` then puts those settings back
  to neutral and has the processor play the two apart: the old filter fades to
  silence with its settings, the outputs' delays run empty, and the copy fades
  in with neutral ones (`HostPlayback::apart`). Nothing else takes over in
  between: a set given meanwhile waits until the copy has its own, and the copy
  does not start once a newer request's set has come. For a chosen file the
  Gain mode also becomes Manual at the gain that plays, unless a preset brings
  its own settings. A state that records output settings is obeyed instead.
- **A chosen copy is refused,** and what plays stays, beside or with a second
  filter, inside a list or a preset of two filters (whose others may need the
  settings), where unfiltered sound is heard, where non-neutral Width would
  mix differently aligned channels, where the copy would receive its own
  loudness correction on top of the retained gain, where the gain is out of Gain's
  range, and in LV2, whose host cannot be given a new Gain
  (`HostRequest::before` is empty). A preset from the host is never refused for
  this, so one that holds the copy in a list or beside another filter leaves
  the settings as they are.
- **Save Aligned Copy…**
  (`save_aligned_copy()` in [`aligned_copy.hpp`](../../portable/aligned_copy.hpp))
  writes one: `Controller::save_aligned_copy()` in VST3 and
  `save_aligned_copy_property` in the Audio Unit. It reads the original again,
  changes only its output delays and output routes, compares the result with
  the filter that plays before writing anything, and creates the file only
  where none is.
- **LV2 saves no file path beside them**, because an earlier LV2 plug-in
  would play that file without its mutes
  ([version 7](plugin-state-format.md#version-7)).

`native.output_settings` checks these rules on the shared code, and the
`output_settings_state` case of `vst3.adapter`, `lv2.adapter` and `au.adapter`
checks that each format saves, restores and plays them. `window_output_edits`
in `vst3.adapter` and `au.adapter` checks a window's edits, and
`native.outputs_view` what a window shows of them and sends. `vst3.editor` on
macOS and Windows works the panel itself (`outputs_panel()`) and saves and
uses an aligned copy (`aligned_copy()`), and `au.editor`
checks that an edit in the window reaches the unit. On Linux the `speakers`
cases of `vst3.editor` check the questions and notices that the plug-in keeps
for its window programs, and `window.face.*` works them in each program.

## Channel layouts

What a channel means (discrete or a named speaker layout), how presets with no
recorded layout are treated, and the per-format details are in
[plug-in identities and channel layouts](plugin-identities.md#channel-layouts).
In short: version-1 presets load on any arrangement with matching channel
counts, and a recorded output speaker mask only ever gives a notice.

**A wider input bus (PLUG-23).** A filter is accepted when the host gives it
exactly its outputs and at least its inputs (`HostFilter::mismatch()`); fewer
inputs, or other outputs, are refused as before. Some hosts give a plug-in as
many inputs as outputs (REAPER does for VST3, found in HOST-1), so a 2→6
crossover would otherwise never load there. The filter reads the first
inputs and the rest are ignored: `HostProcessor` takes the host's input count
and keeps each prepared engine at its filter's inputs, giving it the host's
first inputs for each chunk (PERF-56: no widened copy of the filter), so
filters with different input counts can crossfade in one processor, each
keeping its own dry rule ([bypass](#bypass) for the fade when that changes). The user is told: Status ends "plug-in inputs 3-6 ignored.",
the loaded, playing and started log lines add "Inputs 3–6 are ignored: the
filter reads inputs 1–2.", and the window report's Channels fact says the
same (`ignored_inputs()`). Outputs stay exact: a filter is never cut to
other outputs, and only a one-channel filter is spread over them (below).

A file chosen in a window or through LV2's file parameter follows the same
rule (PLUG-33, `read_filter_file()`): it is read for the host's exact
counts first and, when nothing matches, for the most inputs below the
host's among the single filter or list entries for the host's rate and
outputs, so a list's exact entry always wins
([decision](../project/decisions.md#plug-in-behaviour)). A list kept whole
makes that choice at each start ([configuration lists](#configuration-lists)),
and the window's reference lines ("List entry") and the log say which entry
plays. The command line still selects
exactly, apart from the default routings below. With no filter, Status names choosing a filter before a
preset where the plug-in has a window (`host_status()`'s `chooses_files`).

<a id="default-routings"></a>**Default routings (EDGE-3).** A filter with
one input and one output (a mono IR file, a `.cfg` or a preset) suits a
host with two or more inputs and as many outputs, and plays on each
channel: `plays_on_each_channel()` answers `mismatch()`, and `played_on()`
hands the accepted filter, shared, with `HostPlayback::each_channel` set to
the host's channel count when it is installed and at each activation. Only
a processor built or replaced from that playback lays it out with
`on_each_channel()`, for as long as it builds the engine, so a filter that
plays on with its history (`keep()`) is never copied (PLUG-57). The
accepted filter, the saved state and a preset keep its own 1/1 and the
layout follows the host's channels at every start. A
four-channel IR file is read as true stereo (paths LL, LR, RL, RR) only
when it is read for a host known to give two inputs and two outputs
(`read_filter_file()` tries the known counts first, then the file as it
is), because that is decided in `load_configuration()`'s
`default_layout()`; the state then holds the 2→2 configuration. A
four-channel file read before any start and started on two channels is
refused with a note to choose it again. A list's four-channel IR file is
kept as read and played as true stereo at each start on two channels
(below). A WAV, RF64, BW64 or Wave64 file
marked as Ambisonic B-format is never taken for true stereo (each reader
reads the marking once as it opens the file, `SoundFile::ambisonic()`;
libsndfile does not open BW64): chosen while the host's two
channels are known, it is refused with that reason, never kept as four
channels by PLUG-42 or while the host is stopped (`read_for()`; jrp's
review of `a404df0`). In a list, an entry that matches
exactly wins over the whole list, then the wider-input rule above, and
only then a default routing. Status ends `on each of 2 channels` or `true
stereo`, the log's loaded line adds a sentence (`routing_sentence()`), and
the report's Routing fact a note
([configuration](../use/configuration.md#mono-and-true-stereo-ir-files),
[decision](../project/decisions.md#configuration-and-sound)). Tests:
`native.io` (the reading rule), `native.filter_file` `default_layouts`,
`vst3.adapter` `kept_until_channels_fit`, `au.editor` `files`.

## Replacement and threads

The host owns the audio device, clock and scheduling. Each callback supplies
the next section of one continuous stream; convolution history persists
between callbacks, and processing produces one output frame per input frame
after the reported latency (the Latency setting, none by default,
independent of the callback length). Instances playing at the same time
spread their costliest callbacks apart (PERF-55), so two of them playing one
filter agree only to float rounding. An instance started while no other is
playing plays as the command line renders with `--block-size 0`, sample
for sample, and keeps
doing so when its filter is replaced; after a Latency change, whose new
processor is built while the old one still plays, it agrees only to float
rounding
([data flow](architecture.md#processing-data-flow), step 8).

Filters are prepared outside processing and transferred through a bounded
single-producer/single-consumer pointer handoff. A filter that arrives before
any audio has been processed since activation or reset is installed directly.
A reset (the host stopping and restarting processing) also ends a crossfade in
progress, so the newer filter plays at once, and a filter published before
audio resumes is installed directly.

Later, **a replacement waits until it has heard what it depends on** (EDGE-4;
jrp, 26 December 2026), since it starts with fresh input history and cannot
reconstruct audio that preceded loading. Both engines get the input, the old
filter plays on at full level, and the new one is silent for the Latency and
then its declared tail, or 3 seconds of it, whichever is shorter. Then they
crossfade for 5.33 ms. From its first frame a filter with a tail of up to 3
seconds plays as if it had always played, so replacing a filter by itself
changes nothing; a longer one fills in the rest as it plays on. Before EDGE-4
it waited for the Latency only, which left a hole: a linear-phase filter of
65,536 taps was silent for about 740 ms. The wait is counted in samples and
shortened by the silent input immediately before the change. Silence starts
after the last nonzero sample on any input, even inside a callback. The
filter has missed nothing in those frames. It waits for the Latency alone:

- while nothing plays that could go on: muted (a failed first load), without
  a gain in this mode, or no filter while **Never play unfiltered sound** is on;
- for a project the host says it is opening (`HostPlayback::at_once`, from
  `HostRequestKind::session`), so that nothing of one project is heard in the
  next, and for a filter that replaces that project's own before it is heard.

A filter published during the wait takes the place of the one waiting, which
is never heard, and waits in turn. A load pending during a crossfade starts
its wait on the first eligible frame after the fade, even inside a callback.
A muted filter or bypass acts on what is heard at once. A waiting filter
whose output overflows does not disturb what plays, and counts as a fault
once it is heard. `HostProcessor::waiting_frames()` says how long is left
(`HostMeters::waiting`, "plays in 1.4 s" in Copy diagnostics and the log),
and the peaks an accepted load resets start again when its filter is heard.
Both engines take processor time meanwhile, about twice that of one filter:
0.8 to 1.7% of one core instead of 0.4 to 0.8% for a stereo filter of 65,536
or 262,144 taps at 48 kHz (FFTW, cloud machine, 27 December 2026; the largest
blocks in 1,000 at most 13% instead of 10%).

Old engines
are retired off the audio thread: for a replacement published while audio
plays, a thread shared by the library's processors frees the old engine
within about 25 ms of its crossfade's end, in every format and with the
window closed, unless the host stops the plug-in first (PERF-50); adapters'
control calls (`collect()`) free them too. Pending changes coalesce to the newest; at
most one transition and one pending replacement are retained.
Collection does not hold up pending changes. The tail is available before
activation and includes routed delays; it can grow conservatively during a
session, and once the host stops the plug-in it is the accepted filter's
again (PLUG-39 step 6).

### Two filters in one processor

A comparison (EDGE-4) keeps two to eight filters in one `HostProcessor`, each
in a slot. These are the rules for the two that run, and
[the next section](#a-bank-of-up-to-eight) has those for the others. Both engines hear every sample all the
time and one is heard, so `select()` crossfades between them in 5.33 ms from
the frame it is taken, with each filter's own gain, dry signal and history.
One filter alone runs one engine, and its output is unchanged.

- **Filling, replacing or removing the slot that does not play** never touches
  the one that does. A filter that is heard for the first time beside another
  waits for its whole tail, however long, so that the comparison is fair;
  only what replaces the filter that plays, or a restored pair
  (`publish()` with two), stops waiting after 3 seconds.
- **The newest request wins.** Asking for the filter that plays cancels a
  switch still waiting. A request during a crossfade starts at the frame after
  it, whatever the callback size.
  An empty slot cannot be asked for. Removing the slot asked for asks for the
  other one, and what a filter brought waits no longer once it is removed.
- **Match levels** (`set_match_levels()`) compares the loudness each filter
  brings (`HostPlayback::level_db`) at the gain it plays with, and turns the
  louder one down. The audio thread works it out, so it follows Gain and Gain
  mode at the same frame. `offset_db` is part of a filter's own gain.
- **No filter** (`HostPlayback::plain`) passes the input untouched by Gain,
  Gain mode and Mix, and is silent while unfiltered sound may not play.
- **Match timing** (`HostPlayback::delay_frames`) is a delay of the filter's
  outputs, so changing it replaces that filter.
- **The second slot's schedule of large blocks** is half a period from slot 0's, so
  the pair's largest work is not in one callback (PERF-55). Its output
  differs from the same filter's in slot 0 by float rounding only.

### A bank of up to eight

EDGE-4. A bank's filters beyond the two that run (`HostPlayback::idle`) are
prepared with the load, so a render started at once finds them ready, and
are given no input until one is asked for.

- **An idle filter catches up.** `HostProcessor` keeps the last input, as long
  as the longest tail held. The old filter plays until the new one has heard
  all the input its next output depends on. Each filter has a budget of
  65,536 operations per frame (PERF-87). `EngineAccess::work_per_frame()`
  counts one inverse per [output group](architecture.md#processing-data-flow)
  and the additions of completed spectra. For replay it reserves the cost
  of a separate inverse for each active path instead (PERF-89). This keeps
  the saved time as headroom and preserves the wait. `catch_up_of()` divides
  the budget by that allowance, rounding down and limiting the rate to 1–16 frames
  for each frame of playback. A rate of one means no replay. The engine runs
  at normal speed even when that exceeds the budget
  ([measurements](../archive/reviews/2027-01-01-catching-up.md)).
  With a full history, a filter needing `w` frames of tail and Latency at
  rate `r` waits `ceil(w / r)` frames. Incoming frames count towards the
  total, so it replays only the last `w − ceil(w / r)` stored frames.
  If it can replay all the input since playback began, it need only clear
  that backlog at `r − 1` frames per frame of playback. Otherwise any
  omitted input must have left the tail before the switch.
- **Two idle filters take turns** (PERF-88). The one asked for plays first.
  Its partner starts from the input kept when the crossfade ends. Choosing
  the partner while it catches up keeps its progress. Choosing a third
  filter gives that filter the turn. A partner that yields starts again
  from the input kept when its turn comes. A newly loaded filter running
  at normal speed keeps hearing the input, even during a switch. Only one
  filter at a time replays stored input.
- **A longer history** takes over just after the last reader finishes or
  its request is cancelled. A partner waiting for its turn still needs the
  old history. The change can fall inside a callback.
- **The input kept goes** when fewer than three filters that can play are left.
- **The one that played becomes the partner,** so going back is immediate.
  A request during a wait replaces the one waiting, and the wait starts
  again (jrp, 26 December 2026).
- **Only filters that suit the host are prepared.** One that does not is kept
  and saved, and cannot be asked for.
- **Which banks the host may switch** follows from their size
  (`HostFilter::host_switching()`): at most `max_switched_bytes`, 256 MiB an
  instance, for every filter prepared and the kept input, worked out at no
  Latency, so that a change of Latency never turns it off. It is the only
  limit, on neither length nor what a switch resets, and it bounds that
  prepared memory, not all that the instance uses. In a larger bank only the two that
  run are prepared, and a choice in the window prepares the one chosen, as a
  load does.
- **Lags** ([Match timing](#comparing-from-the-window)) are measured for the
  two that run, and for a new pair by the control side after a switch
  (`HostFilter::measure_lags()`), as measuring every filter took most of the
  time a saved bank needed to open. Match timing itself measures them all.
  A filter that does not suit the host is not measured or delayed, and the
  delays are then saved as not worked out, so that a host it suits works them
  all out again.

### The host's Filter Slot

EDGE-4, VST3-2. The host chooses what plays by a parameter whose values stand
for the letters A to H, always all eight, so automation keeps its meaning when
filters come and go.

- **There is one record of what was asked for:** the host's parameter, kept in
  `HostInstance` (`asked_slot()`). A restored project's own slot decides what
  plays, and the parameter then follows it, as it does after a load or an edit
  in the window that is accepted. Only a later change by the host switches,
  and choosing the slot it was at before the load is such a change: requests
  are counted.
- **A choice made while a load is prepared stands** if the new bank has that
  slot and the host may choose it. Otherwise the slot the load says plays, and
  the choice is refused as below. The load's settings are for whichever of its
  filters is heard, so what plays keeps its own Gain until then. Where what
  plays goes with the load, the slot chosen waits as long as the load's own
  would: [3 seconds at most](#settings-during-a-wait), or not at all in a
  project the host opens.
- **The audio thread chooses** (`HostProcessor::host_select()`), and the
  control side follows at the next control call (`HostFilter::follow()`),
  which moves the names, the report, the log and what is saved. A project
  saved in between holds the new filter, as saving is a control call.
- **When it takes effect:** in VST3 at the sample of the parameter's point, in
  the Audio Unit from the next render call, and in LV2 from the next `run()`.
- **A slot that cannot play is refused**: an empty one, one that does not suit
  the host, or any other in a bank too large. What plays goes on and stays
  what is saved. The report's note and the log say so once
  (`slot_refusal()`), and the parameter stays where the host put it.
- **No filter while Never play unfiltered sound is ticked is refused too**, as
  in the window (`withheld()`). The box that counts is the one accepted: a load
  brings its own with its filters (`HostPlayback::never_unfiltered`), and
  `withhold_unfiltered()` follows the user's, without preparing anything again.
  Ticked while No filter plays, it silences that, and the host can switch away
  from it. Unticked, it starts no sound by itself: a control left at the No
  filter it was refused goes back to what plays. LV2's port stays a level. A
  blind comparison that has begun goes on, its No filter silent.
- **VST3** makes the parameter the program change of one program list,
  **Filter Bank**, in the root unit, whose programs are named after the
  filters. The Audio Unit gives the names as the parameter's value strings.
  Both tell the host when the names change.
- **LV2's `filter_slot`** has 0, **As saved**, as its default, because a host
  hands over every port's value whether or not anyone chose it. Any other
  value is a level: it holds as long as the port has it, after a restore too.
- **The slot the host knows is not always the filter's letter.** `slot_number()`
  turns one into the other, and the processor holds the host's.
  - The [two versions](#comparing-from-the-window) that Auto-Reload keeps are one
    slot to the host, the one the file was chosen for (`shown_slot()`,
    `shown_number()`). Repeating it chooses neither version over the other, and
    choosing it from elsewhere plays the one that played last.
  - In a blind comparison the filter called 1 has the first of the two slots,
    and the names say `Blind 1` and `Blind 2` (`Blind comparison` for two versions
    of a file), so the host's control tells no more than the window. No other slot may be chosen until Reveal
    (`host_may_choose()`), which gives the letters back.
  - One atomic word (`Impl::slot_map`) holds the slot at each place and which
    places the host may choose. `Impl::SlotMap` swaps slots, including empty
    ones, so the mapping always works both ways. A load that changes it then makes a request of its own, and a choice of
    the host's counts only if nothing was asked for since it read the word, so the
    load decides or the choice is looked up again (`Impl::select()`).
- A switch by the host keeps the meters and the count of faults.

Tests: `native.bank`, `in_a_bank` in `native.blind_comparison`,
`one_filter_slot` in `native.file_versions`, `filter_slot*` in `vst3.adapter`, `lv2.adapter` and
`au.adapter`, and `fuzz_host_transitions`.

### Restoring and saving a pair

`HostFilter` holds the filter that plays and, beside it, its **partner**
(`partner()`), and any others of a [bank](#a-bank-of-up-to-eight), each with the letter of its slot, its name, its own offset and
its timing delay (`HostSlotHead`), and what is matched (`HostBankHead`). A
state from a project, preset or `convolver-preset` brings both, and
[the window](#comparing-from-the-window) adds, chooses and removes one
(EDGE-4). The rules are the same in all three formats:

- **Nothing is heard before it is matched.** The load measures the loudness a
  state does not hold, and works the delays out where the state says they are
  not known or a list plays another entry than the one they were for. The
  start of a host does the same for its rate and channels.
- **The pair reaches the processor in one step.** `HostPlayback::partner`
  carries the second filter, and `play()`, `prepare()` and `keep()` without a
  slot take the whole. A filter equal in every stored value to one that is
  held already, whichever of the two it was, keeps its engine and its
  history; a restore of the running pair publishes nothing and at most
  switches (`select()`). It switches only when nothing else changes: a
  restore that chooses the other filter and brings other settings, output
  settings or levels, or settings nobody can compare (LV2), prepares both
  again, because the engine that plays would take them at once; so does any
  that changes something while a filter waits already. That filter
  then plays on unchanged for [the usual wait](#settings-during-a-wait).
- **A filter that does not suit the track** is kept and saved. It is silence
  if it is the one that plays, and the other still plays at the level it
  would have beside it (`partner_unsuited()` says why). It silences all that
  was published before it, so its partner is prepared again even if it is
  held. A bank never gives way to the file LV2 saves beside a state, so LV2
  saves no path beside one.
- **A file chosen** while there are two takes the place of the one that
  plays, in its slot; its partner stays, and what is matched is worked out
  again. The same file reloaded also keeps the slot's name, offset and
  reference mark. A preset of one filter gives that slot its name, and the
  preset name the instance shows stays the comparison's; one saved after a
  comparison ended (a bank of one) gives its offset and mark too, unless the
  other filter is the marked one. A preset of two
  replaces both, as any state restored by the host replaces everything.
- **A state of one filter that was compared** keeps its letter, offset and
  delay, and plays with them. Removing the other in the window leaves less:
  no delay, and an offset only where Gain cannot take it over
  ([below](#comparing-from-the-window)).
- **The whole state is measured** (`host_state_size_error()`) before any part
  of it is accepted: a file that fits alone may be refused beside a large
  partner.

- **Two versions of one file are never saved** (jrp, 26 December 2026).
  `snapshot()` writes the version that played last, in the slot both stand
  for, alone or with the bank's other filters, each as loud as it is heard
  (`saved_with()`), with what Match levels takes off it as its own offset, so an adapter
  gives it the settings and the host's inputs. A host that restores either of
  them while they are compared, as an undo of something else does, gets the
  comparison back with that one playing (`restored_version()`), unless the state
  has a level that Match levels never gave it, such as one from before the save:
  it then plays alone, and Match levels is not turned off to fit. Each version
  must fit in the state by itself (`size_error()`).

`snapshot()` writes a bank only for a pair, or for a filter alone whose slot
says something. The log and Copy Diagnostics say which slot plays, what it is
compared with and what is matched (`comparison_words()`).

### Comparing from the window

EDGE-4. What a window shows and what an action there means are shared
(`portable/comparison_view.*`, `portable/comparison_edit.*`); each window only
draws it.

- **A window sends what the user did** (`ComparisonEdit`: play, compare with,
  match, rename, mark, remove, compare with No filter, put back, and the steps of a blind
  comparison), as it does for
  [the outputs](#output-settings), and `HostInstance::edit_comparison()` works
  the new state out from the filters held when it arrives (`edited()`). It goes
  through `Controller::edit_comparison()` in VST3 and
  `edit_comparison_property` in the Audio Unit. An edit that changes nothing
  loads nothing; a refusal changes nothing and comes back in words.
- **An edit is about the filters shown.** A menu, the box for a name or a
  question can stay open while the host restores a project or a file finishes
  loading. So each edit carries the number of the report it was made from
  (`HostComparison::filters`), and is refused once other filters have come
  (`HostFilter::filters_number()`). The user's own edits and a file read again
  do not count.
- **A file to compare with is a load of its own** (`HostRequest::beside`,
  `Controller::load_file()`'s third argument, `compare_property` in the Audio
  Unit). It takes the first free letter and becomes the partner, and the partner
  before it stays held. A ninth is refused. Without a
  filter it is an ordinary load. Unlike a file that replaces the one that
  plays, one that does not suit the track is refused, once the host has given its
  layout. A preset brings its filter and name, and what it records of the
  outputs, but none of its settings, Latency included, and no offset. One saved
  after a comparison ended holds a bank of one, which
  [is taken as its filter](#restoring-and-saving-a-pair); one of two filters is
  refused.
- **Which side a filter is on** is the control side's to keep, since letters no
  longer say it once more than two are held: `HostFilter` remembers whether the
  one that plays is on the second side (`plays_second()`), so neither a switch nor
  a new partner moves the filter that plays under the pointer. It is in no state;
  a restored bank puts the lower letter first.
- **Compare with…** (`Kind::compare`) puts another held filter beside the one that
  plays. It is not heard until Play, and catches up then, as
  [any idle filter](#a-bank-of-up-to-eight). When a side empties, by a removal,
  the reference takes it, else the next letter (`next_slot()`).
- **Auto-Reload keeps the version before** (`HostRequest::followed`,
  `FileLoad::follow`, `follow_property` in the Audio Unit). The accepted filter
  becomes the partner, `HostBankHead::before` names its slot, and the new
  version plays. Each later save or Reload replaces the version now, silently
  when the one before plays. `keeps_versions()` holds the conditions: the same
  path, a filter whose taps or routes have changed, and
  nothing in the request but the filter. Otherwise the file is reloaded as
  before.
  - **In a bank** the two stand in one of its slots, the letter the file had
    (`HostBankHead::before`, `is_version()`), and the version now takes a free
    slot nobody is shown (`HostBankHead::now`). `HostFilter::shown_number()`, `slot_number()` and
    `numbered_slot()` turn between the letters held and those shown, for the
    host's Filter Slot and the window alike, so the host sees one filter there:
    the version that played last (`HostBankHead::before_chosen`), which is also
    the one a project holds. The reference mark of either is both's.
    One file at a time has a version before. None is kept with eight held, or
    where the bank would grow past what the
    [host may switch](#a-bank-of-up-to-eight).
  - **Before is on the first side and Now on the second,** while they are
    compared. The one kept stays on that side, beside another filter.
  - The window follows the version now, whichever plays
    (`HostReport::filter_watched`), so listening to Before does not hide a
    save. A switch, Match levels or a Keep reads nothing again
    (`HostRequest::read_as`), and leaves the reason a save was refused in place.
    Another file refused after it gives its own reason instead.
  - **Keep Now** and **Keep Before** are the removal of the other. The one kept
    takes the slot both stood for. After Keep Before the file holds a version
    that was set aside: `HostRequest::newer` keeps its time and
    `HostRequest::stamps` its files' state, so Auto-Reload takes it as seen, and
    Reload compares it again.
  - The two are named by when their files were changed (`version_names()`), and
    carry no letters unless others are held. A third filter to compare with is refused while there
    are two versions, and the menu offers no name or reference mark.
- **An edit is a load too,** of a state with the kind
  `HostRequestKind::edited`, so it reaches the processor, the project, the log
  and the host's undo as any other does. A switch alone publishes no filter.
- **The end of a comparison changes no level.** The filter left alone plays as
  loud as it did: Gain takes over its offset and becomes Manual
  (`into_gain()`), in the same request. The adapter gives the processor the new
  settings a moment later, so the filter plays at them from its first frame
  (`HostPlayback::left_alone`) and the one that goes keeps its own until it has
  gone, whatever is done meanwhile, but for a Gain the user turns down. If other settings come instead, as when
  the user moves Gain at that moment, the filter that stays follows them after
  a twentieth of a second. A removal that changes no setting holds none, so
  automation goes on through it. The delay of Match timing ends at once,
  with a small skip. Where Gain cannot go so low, the slot keeps the offset and **Clear
  Matching** ends it. The window says what Gain was (`ManualGainNote`).
- **No filter** has no gain: Gain, its mode and Mix leave it alone, so
  Response, Details and the note under Mix do not count them while it plays.
  Kept alone it is an empty instance, which has both, so Gain takes the level
  over and Mix goes to 100%. It is never left alone where it could not play,
  after a crossover or with Never play unfiltered sound on: such a removal is
  refused.
- **Choosing Manual while two filters play** takes over the Gain at which both
  play as they do now (`manual_takeover_db()`), as
  [for one filter](#gain-from-the-window).
- **A filter removed from a bank that keeps two or more** leaves Gain as it
  is. If it was the quietest that the others were matched to, each of them
  takes the difference into its own offset, so none gets louder.
- **Put Back** restores the filters, Gain, Gain mode and Match loudness from before the last
  removal, until any other filter is accepted. It is never saved.
- **A blind comparison** (`portable/blind_comparison.cpp`) is kept with the
  filters held (`HostFilter::blind()`) and is in no saved state. The two slots
  are called 1 and 2 by a draw for each round, independent of the last.
  - **The report hides, not the window.** `host_report()` puts neutral words in
    every field that a window shows, so the two reports differ in nothing that
    names a filter. `filter_identity` and `filter_saved_name` stay true, because
    the saved state needs them, and no window shows them. The report also names
    no file to watch, so a file saved again is read after Reveal.
  - **Response is always hidden** until Reveal (`ResponseSource::hidden`), and so
    are the levels: `HostInstance::meters()` gives none (`HostMeters::hidden`).
  - **Every round begins alike.** Again loads the pair whether or not the side
    changes, so the host is told each time, and the meters, the processing time
    and the faults start afresh (`HostFilter::count_afresh()`).
  - `HostProcessor::BlindPause` asks for at least half a second of silence
    at the start of each round and holds it through preparation. Playback
    takes the change as soon as the fade reaches silence, even midway
    through a callback. If the processor is replaced, the old one stays
    silent until retirement and the new one starts with a pause.
  - **A host reset during a blind pause** (PLUG-140) clears audio history
    and discards the old catch-up plan. A queued blind pause or the remaining
    silent frames survive, even if preparation has just finished. Playback
    starts in silence and uses the new history to cover both draw orders.
    An ordinary `HostProcessor::pause()` still ends on reset, even if it
    overlaps the blind pause. `pause(0)` withdraws only an ordinary request
    that the audio thread has yet to take. It leaves playback at its current
    level and any blind pause in place.
  - **Either draw reserves the same silence** (PERF-88). Before changing
    either filter, `blind_wait()` works out both orders from the same
    history, including any turns and crossfades. The longer time wins.
    The pause also covers the longest speaker delay, including one taken
    with the draw. A request held back by a fade still needs its own turn
    before sound returns. Both filters wait for their full tails here,
    even past the usual three-second limit for a replacement.
    Choosing **Match** on entry keeps both histories when only the levels
    change. If Match timing changes a delay, only the filters that need
    new histories start afresh. A pause requested while a callback finishes
    a fade takes precedence over a switch requested after it.
  - Every other edit is refused with "Click Reveal first.", and so is a step
    through the folder (`step_refusal()`). Loading another filter ends the test. A file refused before or during it stops nothing
    (`blind_stopped()`), and its reason waits for Reveal. The Convolver log keeps
    the truth.
  - Match timing is on during it, and Match levels if the user chose so. Reveal,
    or a filter in place of one of the two, puts both back
    (`HostBlind::put_back()`), and a state saved meanwhile holds them as they
    were.
  - Reveal keeps its words (`HostRevealed`) until the next edit or load that is
    not a file read again; a version read again carries no "was 1". The line fits the least window's width; the whole
    answer is its tooltip and what a screen reader is told.
- **Response** draws both filters, each with what matches it, in level and
  time (`ResponseSource::playing`, `other`), and says how they differ
  (`portable/response_comparison.*`).
  - `ResponseAnalysis` analyses the one that plays first and the other only once
    that is ready, and keeps both results, so a switch analyses nothing. The
    Audio Unit's window reads the second with `other_response_property`, and
    `read_answer()` swaps the two it holds.
  - The words and the sign of the difference never depend on which filter plays
    (`ResponseSource::about_playing`). Whether curves are solid and the
    difference strip has its place depends on the comparison alone, so nothing
    moves when the second analysis arrives.
  - With the strip, the plot keeps at least `least_difference_plot`, 160
    points.

Tests: `native.comparison_edit` (each edit through `HostInstance`, by the
sound it leaves), `native.file_versions` (a file saved again: keeping, undo,
saving and the refusals), `native.blind_comparison` (that nothing reported
tells the two apart, the draws, the silence and what ends a test), `native.comparison_view` (the words, the menu and when
the note goes), `native.response_view` (the plot) and `native.response_worker`
(the order of the analyses and what the Audio Unit's window reads), and
`comparison()`, `file_versions()` and `blind_comparison()` in the macOS and Windows windows' tests and
the Audio Unit's and VST3's own. On Linux the `compared` cases of `vst3.editor`
check what the plug-in tells its window programs of the two filters and does
with their answers, and `window.face.*` works the rows and the menu in each
program.

### Settings during a wait

A project or preset often brings Gain, Gain mode and Mix with its filter, and
the filter that plays must not take them for the seconds it plays on.
`HostFilter::load()` passes them on as `HostPlayback::settings`, and
`HostProcessor` leaves the outgoing filter's gain and mix as they were while
the settings the adapter gives are the old ones or those, so it does not
matter in which callback they arrive, nor that a host hands them back in
single precision (within 0.001 dB and 0.00001 of Mix). Those of a filter that
follows a crossfade are held until it is adopted, and a filter restored
again while it waits starts its wait again. The Gain mode that a file far too loud
brings (PLUG-119) is treated alike. Any other value is a change of the
user's, or the host's automation, and applies to both filters at once, with
the usual ramp. Once Gain mode has changed, the outgoing filter never plays
louder than it did: its own figure in that mode, or a Gain worked out for the
new filter, may be far higher. Settings restored apart from the
filter (`HostPlayback::unknown_settings`: LV2's host sets the ports itself)
reach what plays only as a lower gain: it keeps its Mix, and a higher gain
waits for the new filter. The same holds when a file with no
settings of its own replaces such a filter before the audio thread has taken
it. Bypass acts on what is heard, at once, in every format; each output's own
settings follow [their own rule](#output-settings).

A new Latency while active (the Audio Unit, VST3 since VST3-16, and LV2
with a worker) replaces the whole `HostProcessor`, since the block size
changes. The adapter builds it on the control side and offers it to the
audio side. Who may use a processor, and when a replaced one is freed
(PLUG-39 step 3, under jrp's conditions of 13 November 2026), as every
format does it with `PlayingProcessor` (LV2 since LV2-10;
[implementation map](architecture.md)):

- **Every reader is protected.** The one call in each format that uses the
  processor (VST3's `process()`, the Audio Unit's `Render`, LV2's `run()`)
  adopts the newest offer when it starts and holds it, in a mark of its
  own, until it returns. Nothing a mark holds is freed. A reset the host
  asks for on another thread (a VST3 [transport start](#vst3-setup-and-transport-host-24), which hosts may
  call while `process()` runs; the Audio Unit's `Reset`) only stores a
  request, which the reader carries out before its next block (ROBUST-18),
  so nothing else uses the processor at the same time.
- **The host reads the new latency at once.** The offered processor's
  latency is what `getLatencySamples()` and `GetLatency()` report from the
  moment it is offered, and the host is told in the same control call
  for a settings edit (VST3's restart request, the Audio Unit's property listeners), without
  waiting for a callback, which may never come while playback is stopped
  (VST3-16). The latency and tail the host reads without the control lock
  are atomics that one function in each adapter writes
  (`publish_timing()`, PLUG-39 step 6), after every change to the newest
  processor or the accepted filter: the newest processor's, or with none
  the accepted filter's tail and, for the latency, the chosen Latency.
- **The control side never waits for audio.** A replaced processor is freed
  by a later control call once no reader holds it; at most one replaced
  processor per reader stays alive, an offer no reader adopted is freed by
  the next control call, and deactivation and destruction, when no audio
  runs, free them all. No thread of its own does this. The number kept is
  bounded, not the time: a replaced processor and its buffers stay
  allocated until the next control call after its reader lets go, however
  long the host makes none. The Audio Unit's uninitialization offers no
  processor rather than wait under its control lock, since a render's
  input callback may call into the unit.

In LV2, `run()` adopts the new processor at the start of its next call,
and the latency port follows from that call, since only `run()` writes
ports. LV2 forbids `run()` during `deactivate()` and `cleanup()`; a host
that overlaps them anyway has the call it is in waited for before its
processor is freed.

The new processor starts with empty history, so the sound pauses for the
new latency and a sounding tail is cut.

`Convolver::host`, a target of the source build that is not installed
(REL-19), gives the adapters `HostProcessor`, `HostFilter` and the state codec
without SDK or file I/O dependencies ([`host.hpp`](../../include/convolver/host.hpp)).
Prepare, replace, collect and destruct calls must be serialized on the control
side. `replace()` is `prepare()` then `publish()`; an adapter that must check
for a newer request between the two (LV2's worker) calls them itself, and an
install callback that throws `SupersededRequest` abandons the request without
changing the filter or its failure record. `HostFilter::load` builds
everything it keeps (messages, the speaker notice) before calling the install
callback, and nothing after the callback publishes can throw, so running out
of memory never leaves one filter playing while another is saved. One audio
thread calls process, reset, set_bypass and mute, and reads publications.
`mute()` is for a failure found on the audio thread itself: the current
filter ramps to silence over 1.33 ms, 64 frames at 48 kHz (or is silent from
the first sample, when nothing has been processed since construction or reset) and stays silent until a filter published after
the mute takes over and fades in from silence; one published before it but
not yet picked up by the audio thread is silenced too. The muted filter's dry
signal (bypass, Mix's dry share) ramps out and stays silent with it, with
one output too: a failed first load has no dry signal ([bypass](#bypass)).
`silence()` is the same mute requested from the control side, for
a failed first load (ROBUST-3): it only stores the number of publications so
far, so it cannot allocate or fail, and the audio thread mutes at the start of
its next `process()`, before adopting a pending filter. Destruction and
reconfiguration require audio to have stopped. Reset invalidates history
without allocation; its work scales with the block buffers and delay lines,
not the filter length, and until the history refills the callbacks after it
cost less than warmed ones (PERF-5). Filter preparation can
be expensive; neither FFT planning nor file access belongs in a callback.

Finite input outside float range, and nonfinite input, become silence.
Nonfinite output is contained and history reset. The processing boundary does
not throw; invalid dimensions return failure without advancing audio.

### Calls that do not wait for the control lock

PLUG-30 (finished with PLUG-39 step 4a, 20 November 2026): a call that must
not wait and finds the control lock taken must not skip an update and leave
what the host sees stale. These are every such call; the audio threads
(`process()`, `Render`, `run()`) never take the lock at all.

| Adapter | Call | When the lock is taken | Why nothing stays stale | Held-lock test |
| --- | --- | --- | --- | --- |
| Audio Unit | The window's report (`Effect::report()`) | Builds the report from the diagnostics snapshot (`Effect::Diagnostics`) and the Gain, Mix, bypass, latency and tail set now | Every control change publishes a new snapshot (`update_status()`) before it lets the lock go, and then notifies the window, so the snapshot describes what plays until the holder finishes. Faults `Render` counted since, and a chosen filter the host now renders (PLUG-27's confirmation), are taken in at the next read that gets the lock | `au.adapter` `report_while_latency_work_holds_lock`; `au.editor` (a restore held open) |
| Audio Unit | Bypass (`SetProperty`, `kAudioUnitProperty_BypassEffect`) | Stores the bypass and wakes the Latency work's serial queue (AU-16) | The queue may wait for the lock, then updates the Status and tells the host and the window, even when the Status value is the same both ways (no filter, a failed load, a filter waiting for the host's settings), since the text and the report still change (AU-20); a run woken for something else updates it only when its value is still the one for the other bypass setting (`host_status_value()`), and a Fault that Render wrote stays until the host reads the Status text, which explains it | `au.adapter` `bypass_while_latency_work_holds_lock`, `bypass_without_filter_while_latency_work_holds_lock` |
| Audio Unit | The Status notification after a change (`Effect::notify_status()`), from every caller but the Latency work, among them the window's report and the bypass right after a lock they only tried (AU-23) | Wakes the Latency work's serial queue (`request_status()`), when writing the log lines has changed whether the log can be written and the Status must say so; otherwise it needs no lock | The queue may wait for the lock; a run woken this way always reads whether the log was written, updates the Status and tells the host and the window, as for the bypass | `au.adapter` `bypass_while_lock_taken_before_notifying` (the log stops being writable while a held run has the lock) |
| LV2 | `deactivate()` | Waits for it: it only tries first, to signal the tests (`WorkerPoint::deactivate_waits`) | It does not skip | `lv2.adapter` `held_while_deactivating` |
| VST3 | The host's gain reduction poll (`Controller::getGainReductionValueInDb()`, VST3-45) | Reads the playing filter's figures, the settings and bypass, and keeps the value it returns | While another call holds the lock it returns the value kept, the cut in force before that call; the next poll after the holder finishes reads the new one | `vst3.adapter` `gain_reduction_meter` (a Latency prepared while active) |

The Audio Unit's snapshot holds a copy of the `HostFilter`, which shares the
accepted filter rather than copying it (`HostFilter::filter()`, immutable,
jrp, 20 November 2026), with the host's configuration and whether the log
can be written. It is built whole and published under its own lock, which
guards only the pointer, so a reader never mixes two generations; `Render`
never touches it, so its allocation, its lock and the release of an old
filter stay off the audio thread (`native.host` `shared_filter`: an old
copy stays whole after a replacement, and a refused replacement keeps the
accepted filter).

## Format notes

How each adapter meets the contract where its format differs:

- **VST3:** reports a rejected `setState` as `kResultFalse`; the Status
  parameter and the Convolver log ([status and log](plugin-diagnostics.md#status-and-log)) say why,
  including for a mismatch found at activation, and the log carries the
  [speaker check](../use/plugins.md#channels) notice (`HostFilter::notice()`). The adapter handles
  variable block sizes, in-place host buffers, calls with no audio and inactive
  channels; it reads input buffers even when the host flags them silent, and
  flags an output channel silent exactly when a call left it all zero (VST3-10):
  a tail that is still sounding is never flagged, while the latency, an output
  no path feeds and drained output are. `getTailSamples()` is the filter's
  tail plus the latency (`getLatencySamples()`), measured at the output as Steinberg's tail
  test does. 32- and 64-bit host buffers both use the float engine. The text it
  formats itself (the Latency value, the list entries and the Status line)
  is the UTF-8 text converted to UTF-16 by the SDK's `StringConvert`, cut after
  the last whole character that fits a `String128`'s 127 units (VST3-35,
  `vst3.adapter` `string128_text`); the SDK formats Gain, Mix and Bypass.
  It converts only on the UI thread (`initialize`, `getParamStringByValue`),
  because the SDK's converter is one object for the whole module. The
  Status wording itself stays ASCII.
- **Audio Unit:** latency and tail are reported in seconds, with a property
  change notification when either changes, except while the host
  uninitializes the unit, which reads them again when it next asks; the
  tail stays at the longest filter used until the host uninitializes the
  unit, and is then the accepted filter's; the latency uninitialized is the
  chosen Latency, read from its parameter, and whichever call publishes a
  new one (the Latency queue, a chosen file or a restore) notifies. Bypass is
  `kAudioUnitProperty_BypassEffect` driving `HostProcessor::set_bypass`, not
  `AUEffectBase`'s pass-through, and is saved in `ClassInfo`. The output is
  marked silent only once the tail has decayed. Rejections are returned to the
  host as errors, shown by the Status parameter and written to the Convolver
  log and the unified log.
- **Accessibility names on macOS (PLUG-138, PLUG-139).** AppKit's
  accessibility tree holds a control's cell. A program outside, such as
  VoiceOver, is given the view's label too, but the tree the window's own process
  reads is not, and a view left out of the tree leaves its cell in it. So
  `name_control()` and `leave_out_picture()` in
  `plugins/editor/mac/view_layout.h` tell both.
- **VST3 window on macOS (VST3-11).** Reached as the SDK documents an
  editor without VSTGUI: `Controller::createView(ViewType::kEditor)` returns
  the SDK's `EditorView` for `kPlatformTypeNSView` only, sized to the
  shared view's opening size (`getSize`), which `attached()` adds to the
  host's view and `removed()` takes away. PLUG-110 (the stable frame): the
  view opens at the size the user last gave a window, or 560 by 640 points,
  within the screen less room for the host's frame (`host_frame`,
  PLUG-120) and no shorter than its least height
  (`opening_size()` in `portable/window_model.hpp`), and never asks the
  host for another size after that (no `IPlugFrame::resizeView`): what it
  shows never changes its size. It lays itself out for the size it has
  (`frame_layout()`): the top line keeps the top edge and playback the
  bottom edge, the notes under Gain and Mix and beside Latency in slots as
  tall as their longest texts at the window's width (`gain_note_texts()`,
  `mix_note_texts()`, `latency_note_texts()`), so every note shows whole
  and none moves a control; under the top line come the filter's
  description (one line, its room kept with no filter), the workspace bar,
  then the problem with a separator under it, so neither a filter nor a
  problem coming or going moves the bar; the status has a slot as wide as
  its widest ordinary word (`status_slot_words()`, PLUG-116), its symbol
  before the word, so a change of status moves neither it nor the name
  and leaves what of the line fits as it was; which
  parts of the top line give way, the least height and what of a message
  stays in view come from `top_line_fit()`, `least_height()` and
  `kept_message()`; the problem's explanation gives up height
  down to what it keeps (what still plays, why, the Fix, at least three
  lines; a reason too long to leave the shortest workspace keeps only
  the three lines, so content never forces the window), then the plot down to its least, then the workspace scrolls as
  one; a plot that the workspace's edge or its fade would then cut gives up
  more height, down to `shortest_plot_height()`, or starts under the edge with
  `words::plot_below` over it (`FrameNeeds::plot_whole`, PLUG-134, PLUG-136),
  low enough to stand whole between the fades at both edges once scrolled to
  (they are lower where there is no room for both, `FrameLayout::fade`),
  and its level labels are thinned where they would touch (`level_labels()`);
  there is no scroll view inside the workspace, and its scroller is in sight (PLUG-109);
  the height is shared out so when the size, the problem or the workspace
  shown changes, or Response gets its first filter or first draws an
  analysis, and any other change
  inside the workspace keeps those heights and scrolls it
  (`FrameNeeds::held`; `frame_change()` names the kind of change,
  PLUG-117), so a disclosure never moves, except that another
  View or Input, chosen above the plot, or the words under the plot coming
  or going (PLUG-119), lets the plot fill its room again, as does Show
  Difference where the plot has too little height for it or stands under the
  workspace's edge (PLUG-134);
  the cursor's readout keeps its line under the plot while it is hidden, so
  neither Show Cursor nor the focus on the plot moves anything;
  below the least height the body under the top line scrolls, and
  narrower than the least width it scrolls sideways, a control the keyboard
  moves the focus to scrolling into view (AppKit does not do it, so the view
  follows its window's `firstResponder`; a click scrolls nothing), the top line keeping
  Bypass in the window (the name gives way first, then Previous and Next, then the
  status, then Choose Filter: never widening the window the host set). Each workspace keeps its scroll position and the
  control it had focused. EDGE-2: the user can resize it where the host
  allows (`canResize` is true): `checkSizeConstraint` keeps a size to 560
  points wide or more (no widest, jrp's rule of 21 December 2026; the plot,
  tables and file names take the width while prose and the settings' rows
  keep to `reading_width()`) and at least the least height, which comes from the
  controls' measured sizes, never from what they show (`least_height()`);
  REAPER 7.86 on Windows gives the view that least size when its FX window is
  dragged smaller, and scrolls the view in it, so the window's own scrolling
  below the least size never runs there (PLUG-133);
  a size `onSize` gives after that check is the user's, which the view
  remembers for the next window (`ResponsePreferences` in
  `portable/response_view.hpp`); any other size is the host's, taken but
  never remembered. Plot options is a pull-down menu at the end of Plot
  shows' line at every width (PLUG-111), its items and which are greyed
  from `plot_menu()`, so it opens over the window and moves nothing. The
  Windows view does the same in units of 1/96 inch, and the Audio Unit's
  view resizes with its host's window (`autoresizingMask`), taking every
  frame the host sets and remembering only one set during a live resize
  (the user dragging the window's edge); since the view never sets its own
  frame, a host whose window follows the view gets nothing fed back. Where
  Auto Layout sizes it instead (AU-26: Apple's view hosting, which runs
  the view in another process for GarageBand, fits its window to the
  view), constraints ask for its opening size, at a priority below a
  window's own size and above fitting's, so the window opens at that size.
  In the host's own process such a window then keeps any size the host or
  the user gives it, the top line's width giving way to the window's too.
  Out of process, Apple's remote view controller
  (`RemoteAUv2ContainerViewController`) takes the opening size as its
  preferred size and stays at it when its window is given another, so
  there the window cannot be resized (`tests/au/remote_view.swift`,
  macOS 26 on CI, 23 December 2026). So in AUHostingService, the process
  that view hosting runs such a view in (`host_keeps_window_size()`), the
  window opens at 560 by 640 whatever size is remembered: a size the user
  gave a window in another host could run off the screen there, where it
  cannot be made smaller (AU-28).
  Everything goes through the edit controller on
  the host's main thread: settings as `beginEdit`, `performEdit` and
  `endEdit` (a drag is one edit; a click, a typed value, a menu choice or a
  reset is one each), with `setParamNormalized` for the controller's own
  copy; the Bypass checkbox edits the bypass parameter (1000) the same way,
  one edit per click; the report as `Controller::report()`, which reads the
  processor; a chosen or dropped file as `Controller::load_file()`. A bypass
  change through the controller's `setParamNormalized` also tells the
  processor (`show_bypass()`), so its status and report say Bypassed before
  the audio thread sees the change (PLUG-22). The controller state (`getState`, `setState`) holds
  the accepted file's name and its filter's identity (`"CVCS"`, version 1,
  each string as a little-endian 32-bit length and UTF-8); an empty or
  unknown stream reads as no name, so projects saved before PLUG-22, whose
  controller state is empty, still open. `setState` passes the name and
  identity to the processor (`offer_name()`), and the processor offers
  them to its `HostFilter` (`HostFilter::offer_name()`); `getState` saves the report's
  `filter saved name` for the playing filter; when that filter has none,
  the pair `setState` brought only if its identity is the playing
  filter's (VST3-31), and with no filter playing, that pair. The view's blocks hold a
  shared link that the editor clears in its destructor, so nothing the view
  does afterwards (a timer, a closing file dialog) reaches a controller the
  host has released. The view does not touch the processor or the audio
  thread.
- **VST3 window on Windows (VST3-12).** `createView(ViewType::kEditor)`
  returns an `EditorView` for `kPlatformTypeHWND` only (`editor_win.cpp`):
  `attached()` makes a child window of the host's window with Windows'
  standard controls, and `removed()` destroys it. The view stays alive
  between the two, and a second `attached()` makes every control afresh. It
  talks to the edit controller on the host's main thread exactly as the
  macOS window does (the same edits, one per click, key, typed value or
  Latency choice, a trackbar drag as one edit; the same report, load and
  bypass messages), and does not touch the processor or the audio thread.
  It opens as the macOS view does (`opening_size()`), within the work area
  of the host window's monitor: the foreground window's when it is the
  plug-in's process's, otherwise the monitor under the pointer, as a
  bridged host's window is another process's, in units at that monitor's
  own DPI (PLUG-120). Sizes follow the window's DPI (`WM_DPICHANGED_AFTERPARENT`); before
  attachment, `IPlugViewContentScaleSupport` gives the host's scale, and
  `attached()` asks the host once (`IPlugFrame::resizeView`) for the
  opening size at the window's own DPI if that scale gave another; after
  that, as on macOS, the window keeps the size the host gives it, except
  that a later change of DPI asks once for the same size in units at the
  new scale (the SDK's `IPlugViewContentScaleSupport` contract; never a
  size the user gave). The
  layout is the macOS view's (`frame_layout()`): the top line in the
  window, everything under it in a body pane, and the workspace in a pane
  in the body that scrolls as one. Each pane holds a sheet with its
  controls, laid out once for what they show; scrolling moves the sheet,
  as an `NSScrollView` moves its document, and lays nothing out.
  `Editor::arrange()` is the frame: `measure_layout()` measures, then each
  pass lays out the top line, the top of the body, the four workspaces
  and playback, each from its top (PLUG-121). A control that takes the focus from the
  keyboard is scrolled into view, never one clicked (nothing moves under
  the pointer); in Technical details and Speakers' rows the pane follows
  the caret, and Page Up and Page Down scroll it. The wheel over a list or
  a trackbar not in use scrolls the pane instead of changing the setting.
  Unlike the macOS sheet, the file dialog (`IFileOpenDialog`) and the
  Choose Filter menu (`TrackPopupMenu`) are Windows' own modal loops, owned by the
  host's top-level window, as Windows applications expect. During either
  loop the host may remove and release the view, so the view holds a
  reference to itself until the loop returns, `removed()` closes an open
  dialog, and a file chosen for a window that has gone is not loaded. If
  the host destroys its own window before calling `removed()`, the view
  notices the window has gone and `removed()` only forgets it. The window
  polls the report twice a second while it is on screen and the filter's
  files once a second while it is open, with window timers on the host's
  thread, each allowed a tenth of its interval so Windows can wake for it
  with other timers. On both systems a worker checks each file's size,
  modification time and identity (volume and file number) for
  Auto-Reload, from one `stat` or one attribute-only handle per file
  (`detail::file_stamp`). The identity catches a replacement at equal
  size and time. The change time is left out: permissions, tags, other
  extended attributes and hard links move it, and each would reload the
  same filter and mark the project changed. Each tick collects any completed check and
  requests another if the worker is free. The loader records the same
  observation of each file before its first read. The accepted request
  passes these observations to the window in the private report, so the
  first scan can detect a change. Even a new load of the same path
  supersedes an unfinished scan: an idle worker takes over the new files,
  and one still in a filesystem call, which may be stalled, is left to end
  while a new worker starts. Enabling Auto-Reload without a new load
  starts a fresh baseline in the background. Disabling the watch, clearing
  the filter or detaching the view stops the worker after its current
  call without waiting in the window. The worker owns only copied paths
  and results. The Microsoft runtime holds the DLL during thread exit.
  Other builds join any outstanding workers at module unload. A report equal to the last one is not made into text
  again, and only the settings and Bypass are read (PERF-33). The
  processor builds the report only when its count (`HostReportCount`,
  raised by any change to the filter's state or to what the report says
  of the host and the settings) moved since the report the controller
  holds, so an unchanged report is not built either (PERF-64).
- **Keys in the VST3 windows (VST3-47).** A host may offer a key to the
  view before using it as its own shortcut (`IPlugView::onKeyDown`, as
  REAPER does). The view keeps it only when the focused control in its
  window uses it, and passes it to that control: on macOS the key being
  dispatched (`NSApp.currentEvent`) goes up the responder chain from the
  focus, and is kept unless it reaches the view unused (Space on a
  focused button presses it, also where AppKit's button leaves the key
  unused, as it does in `vst3.editor`'s window, and Return opens Plot
  options' menu as Space does) or the focus is in text
  no one types in, which takes every key; on Windows Space on a button,
  Return on Plot options (which presses it as Space does), Return in a
  setting's box, and Escape there while something is typed
  in it, so that a second Escape is the host's. The release of a
  key it kept goes to the same control (`onKeyUp`): a button acts on
  Space's release. Every other key, and any with Command, Control or Alt,
  stays the host's. A press or release the view passed on is not acted on
  again if the host sends it to the control as well. On Windows a setting's box asks for every key (`WM_GETDLGCODE`,
  `DLGC_WANTALLKEYS`, as VSTGUI's text boxes do) and a button for Space (Plot options for Return too),
  for a host that routes keys as a dialog does (Escape only while
  something is typed). Leaving a box sets what was typed, wherever the
  focus goes, as before; Escape puts the setting back. A host that
  removes the view while the box still has the focus drops what was
  typed, as on macOS; one that takes the focus from the box first (as
  REAPER appears to, from 1.4.53's record) sets it as the focus leaves.
  On macOS both formats intercept plain Escape in the field editor
  (PLUG-115), leaving input method composition alone. Cancelling restores
  the current host value without an edit. With nothing to cancel, VST3
  returns Escape to the host before AppKit can use it for completion; the
  Audio Unit has no such offer to answer, so there AppKit keeps it.
  REAPER offers no keys to the Audio Unit (AU-25). Tested by `vst3.editor`
  (`host_keys()`, and `plot_options()` on Windows) and `au.editor`.
- **Plot options for screen readers (PLUG-111).** The button is a menu
  button named Plot options, whatever its text shows: on macOS the
  pull-down button's own role, on Windows an element of its own
  (`ScreenReaders::menu_button()`), which also says whether the menu is
  open and lets a screen reader open and close it, since a push button's
  says neither. Copy Data's answer is announced on both. On Windows a
  closed menu gives the focus back without an event from an element of our
  own, so `ScreenReaders::menu_closed()` raises one after every menu
  (VST3-53). Narrator still drops Copy Data's answer, and can drop a refusal
  of a file chosen from the menu, in the second or so after a menu closes, as
  it did in a program without Convolver's code: recorded as its limitation,
  without a delay to work round it (jrp, [measured](../archive/reviews/2026-12-28-reaper-size-and-narrator-after-menus.md)).
- **Audio Unit window in a host** (the evidence is in TODO AU-6); the VST3
  window (VST3-11) follows these too:
  - The host may run the plug-in in a process of its own (GarageBand:
    `AUHostingServiceXPC_arrow`). The view's window is then an
    `NSServiceViewControllerWindow` of that process, shown at a floating
    level, while the host keeps the keyboard. A host that runs the
    plug-in in its own process puts the view in one of its own windows
    instead, and the sheet then attaches there.
  - A file dialog is a sheet on the window that holds the view, begun
    asynchronously with `beginSheetModalForWindow:completionHandler:` as
    Apple's
    [file panel guide](https://developer.apple.com/library/archive/documentation/FileManagement/Conceptual/FileSystemProgrammingGuide/UsingtheOpenandSavePanels/UsingtheOpenandSavePanels.html)
    describes. There is no separate dialog window: in an out-of-process
    host it cannot become key. Never `runModal`.
  - An accepted file changes the saved state without a parameter change,
    and a `ClassInfo` notification alone does not make GarageBand mark
    the project changed. The file therefore also becomes the present
    preset (a user preset, number -1, named after the file), with a
    `PresentPreset` notification. A refused file keeps the filter, so it
    sends only `ClassInfo`.
  - Each change from the window is bracketed by the parameter's change
    gestures (`kAudioUnitEvent_BeginParameterChangeGesture` and `End…`,
    sent with `AUEventListenerNotify`), as Apple's generic view does: a
    slider drag from mouse down to mouse up, and a typed value, a menu
    choice or a reset as one each (PLUG-52). The host decides whether
    to record an Undo entry for that gesture. GarageBand's project Undo
    can remove the insert instead.
  - Choose Filter stays a pull-down (`NSPopUpButton`), not an
    `NSComboButton` with Choose File… as its main part: the window
    highlights the button that carries out a fix with `bezelColor`, which
    `NSComboButton` does not have (PLUG-52; the Windows split button can be
    drawn as the default button, so it has both).
  - The view reads the report twice a second while its window is on
    screen, on a timer allowed a tenth of that interval so macOS can wake
    for it with other timers. The Audio Unit's view first reads the
    report's count (property 64003, PERF-64) and gets the report only when
    the count moved, so an unchanged report is neither built, sent across
    processes nor decoded; reading the count does what reading the report
    does first. A report equal to the last one is not made
    into text and sets none of the controls it fills; only the settings and
    Bypass, which the host changes without changing the report, are read
    every time
    (PERF-33).
- **LV2:** ports are fixed, so each channel layout is its own plug-in
  ([identities](plugin-identities.md#channel-layouts)). Bypass is the `enabled`
  port, which the host saves, so the adapter's state does not record bypass and
  ignores a bypass flag in another format's preset. Activation is LV2's reset:
  it starts a fresh processor with the current filter, no history and its exact
  tail. `run()` and the worker's answers (`work_response()`) do not allocate,
  lock or do I/O; a file choice on the `filter` parameter reaches the worker as
  a request numbered by generation, which is also its failure record's request
  number. When `run()` itself refuses a file (the host has no worker, or
  cannot queue the request), an instance with no accepted filter mutes at
  once (`HostProcessor::mute()`), so a failed first load is silent without
  waiting for a control call; an accepted filter keeps playing. The worker's
  `work()`, state restore and save, activation and
  cleanup share a lock that `run()` never takes, and the plug-in does not
  declare `state:threadSafeRestore`. `work()` stops before recording anything
  for a request a newer one has overtaken: after reading the file, and again
  after `HostProcessor::prepare()`, just before `publish()`. Restoring a map
  with neither of the adapter's properties resets it to an empty instance, as
  the LV2 state specification requires ("This allows the host to reset the
  plugin state with an empty map"): no filter, no failure, no path, and loads
  still outstanding are superseded. The status port
  follows the newest request (3, Loading, while it is outstanding), and
  otherwise the record's status in the order Status gives it in the other
  formats: the control side maps `host_status_value()` to the port's values
  (`port_status()` in `plugin.hpp`; Active, Waiting for host and Bypassed are
  all 0, running, as is Silent (DIAG-40), and Mismatch is 5 (LV2-12); PLUG-39 step 4), and `run()` lays its own Audio fault and a refusal it
  made itself over that, Load failed and Mismatch first; the path
  it reports and saves follows the installed filter. If the host refuses
  `respond()` after working a file request, the worker keeps the newest
  refused answer in a fixed buffer. Each `run()` takes at most one such
  answer without waiting and applies the same generation checks as
  `work_response()` (ROBUST-30). The design, with the full lifecycle, is in
  the archived formats plan's
  [worker and state lifecycle](../archive/plans/2026-10-21-plugin-formats.md#lv2-adapter-design).
  Settings (LV2-7) are the control inputs `gain` (dB), `mix` (percent) and
  `latency_frames` (an enumeration of `host_latencies`, `pprops:notAutomatic`
  and `pprops:expensive`; another value counts as the nearest), after the
  atom ports so the earlier ports keep their numbers, then `gain_mode`
  (PLUG-10, an enumeration of the three modes, also not automatic, but not
  expensive, since a new mode plays at once). `run()` hands Gain, Mix and the Gain mode to the processor on
  every call, and `run()` plays the new mode at once with the figure the
  filter brought (PLUG-87). A new Gain mode is also a worker request, one
  queued at a time as for Latency, whose `work()` logs it; `activate()`
  logs a mode chosen while inactive. A new Latency while active is a worker
  request: `work()` builds a processor with it under the lock, as activation
  does, and offers it through an atomic pointer that `run()` takes at the
  start of its next call; the control side keeps the processor `run()` may
  still play until then, and frees it at its next call after. The `latency`
  output always reports the processor that plays. If the new one cannot be
  built, the old one keeps playing and the log says why; without a worker,
  the next activation builds it. The audio inside the old processor,
  including a sounding tail, is dropped, as in the other formats. One
  Latency request is queued at a time; `work()` builds the newest Latency,
  and one chosen after it read the control is asked for once it finishes.
  A processor taken after `run()` refused a first load (the worker queue
  full) is muted as the one it replaces was.
  A narrow fix for one host family: JUCE's LV2 host (pluginval, and hosts
  built on it) ignores `pprops:notAutomatic`, destroys the instance at every
  `prepareToPlay`, and still runs work it queued after `cleanup()`, on the
  freed instance. `cleanup()` therefore waits, up to 100 ms, for every
  request that `run()` queues one at a time by itself to be worked: a
  Latency, a Gain mode and a fault report (`wait_for_queued_requests` in
  `plugins/lv2/plugin.cpp`). It is narrow because file requests are not
  waited for: they follow a person's choice, several can be queued, and
  waiting for them would slow every host that drops queued work on
  closing, as the specification lets it; a file request JUCE works after
  `cleanup()`, or its answer delivered late, still reaches the freed
  instance. It is not a guarantee either: JUCE runs one worker thread for
  every LV2 instance in the process, so another plug-in's work lasting
  over 100 ms can still leave a queued request to run after the instance
  is freed, and a request queued before a deactivation and activation of
  the same instance is no longer waited for, because `activate()` clears
  the flags for hosts that dropped their queue.
  It needs `urid:map`, uses `work:schedule` to load files, logs through
  `log:log` (otherwise standard error), and reads `bufsz:maxBlockLength` from
  `options` when given; without it, or for longer `run()` calls, it processes in
  pieces of at most 4096 frames with the same output. It reads filter files
  with libsndfile, whose error reporting is shared by the whole process, so
  Convolver opens one file at a time; that lock does not cover the host or
  other plug-ins using libsndfile at the same moment, which at worst report
  each other's error message.

## Moved sections

These sections moved to their own pages on 30 November 2026;
the anchors below keep older links working.

- <a id="failure-reasons"></a>[Failure reasons](plugin-diagnostics.md#failure-reasons), in plug-in diagnostics
- <a id="status-and-log"></a>[Status and log](plugin-diagnostics.md#status-and-log), in plug-in diagnostics
- <a id="host-state"></a>[Host state](plugin-state-format.md#host-state), in plug-in state and preset files
- <a id="preset-files"></a>[Preset files](plugin-state-format.md#preset-files), in plug-in state and preset files
