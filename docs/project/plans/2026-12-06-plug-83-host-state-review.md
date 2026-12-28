<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# PLUG-83 plan: check that each host and plug-in state is needed

For jrp and whoever carries out PLUG-83: a list of every state and
transition between the hosts and the three plug-in adapters, why each
exists, a first verdict on each, and the order in which to check them. It
changes no code. jrp asked for it on 6 December 2026 ("check that the
complexity of the interactions between host and plug-in, the multiple
states are really necessary"). The inventory is of `main` at `72b7d9c`
(1.0.9) with pull request #576 (PLUG-72, PLUG-71, LV2-10) at `829d3f4`, which
merged as `e5ed8b9` while the plan was in review; where #576 changes a
state, its version is the one described. An outside audit, which jrp pasted into the thread the
same evening in two parts, is folded in where its points were confirmed in
the code.

**In short:** most of the states earn their place. Each answers a named host
behaviour, a crossover-safety rule or a real-time rule, and a test pins it.
Three groups look larger than the behaviour they protect, and each is a
candidate rather than a finding until the check below is done:

1. **Judging a filter when it is chosen rather than when the host starts.**
   Convolver keeps the filter it resolved, so it must decide at load time
   whether the host's rate and channels are real or a placeholder.
   KlangFalter, mcfx_convolver and LSP Impulse Responses instead keep the
   request and rebuild what plays when the host's rate changes. EDGE-1 already moves lists to that
   model. Taking single files and restored state with it (PLUG-84) would
   retire PLUG-40's list retry and may retire PLUG-27's awaiting state.
2. **Several numbers for "the newest request wins".** `HostFilter` request
   numbers, LV2's generations, `HostProcessor`'s publication count and
   VST3's generations and stamps each order requests in their own way
   (PLUG-85).
3. **Three derived views of one status.** `failure()`, `shown_failure()`,
   `rejection()`, `failure_shown()`, `waiting()` and the fault report's
   `held` and `waits` all restate parts of the Status precedence (PLUG-86).

Two product choices sit inside PLUG-84 and are jrp's: whether restored
state is always kept and judged at a start, so that only a file chosen
while a suiting filter plays is ever refused, and whether a filter kept
unsuited still passes Mix's dry share and bypass's input. Two larger
questions need jrp before any work: whether VST3 could be a
single component, which would remove the processor and controller pairing
but changes how hosts save it (PLUG-88), and whether Estimated's search
needs a thread per instance as well as a shared claim and slot limit
(PLUG-87, measured first). The [order](#order-and-how-it-fits-edge-1), which jrp chose,
puts PLUG-84 inside EDGE-1 part 1, so EDGE-1 does not build on states it would
then have to remove.

Contents: [what counts](#what-counts-as-necessary) ·
[how other plug-ins do it](#how-other-plug-ins-do-it) ·
[inventory](#inventory) · [follow-up items](#follow-up-items) ·
[order](#order-and-how-it-fits-edge-1) ·
[how to check each candidate](#how-to-check-each-candidate).

## What counts as necessary

The aim, in jrp's words of 6 December 2026: "to increase robustness,
maintainability and performance, while also keeping the user informed of
any issues, rather than just giving empty or generic diagnostics". So a
state that only feeds a specific explanation of what the listener hears
is not removed for that reason alone: a simplification keeps or improves
what the Status, the window and the log say. Beside that aim, the plan
uses the tests jrp has already set:

- **"Does this remove a special case or add a state?"** (13 November 2026,
  [decisions](../decisions.md#direction)). Success is fewer duplicated
  decisions and fewer values kept in step with another record, not fewer
  lines or members, as for the
  [load and restore consolidation](../../archive/plans/2026-11-13-load-restore-consolidation.md#success-criterion)
  (PLUG-39), which already merged duplicate mechanisms. This plan asks the
  next question: whether each remaining state is needed at all.
- **The priorities, in order:** robustness, intuitiveness, accuracy,
  performance, ergonomics, maintainability. Removing a state for
  maintainability never costs one of the first five.
- **Tests protect audio, saved state and host behaviour**, and leave
  internal machinery free to change. Before a test is retired, the case
  that still catches its defect, through the same interface and at the
  same point of failure, is named.
- **What stays fixed:** the crossover-safety rules (a failed first load
  plays silence with no dry signal; an empty instance passes input only
  when the host's counts are equal), the real-time rule (nothing on the
  audio thread allocates, locks or does I/O), a rejected replacement
  leaving the working filter playing, and Convolver's embedded filters.
  Before many more external users, saved-state compatibility is not a
  priority (jrp, 5 December 2026), but any change to a saved format or a
  plug-in identity is still jrp's decision.

## How other plug-ins do it

The [consolidation plan](../../archive/plans/2026-11-13-load-restore-consolidation.md#how-similar-plug-ins-do-it)
compared JUCE's convolution, LSP Impulse Responses, KlangFalter, HISE and
x42's convoLV2 on who decides, how the engine is replaced and freed, and
where status comes from. Its conclusions stand, and Convolver kept its
stricter real-time rule and embedded filters. This plan compares a
different question: when each plug-in decides whether an impulse response
suits the host, and how many states that leaves. These were read on
6 December 2026 at the commits given:

| Plug-in | When suitability is decided | States it keeps | How a newer request wins |
| --- | --- | --- | --- |
| x42 convoLV2 (`0f35dfb`; its README says it is no longer maintained and points to x42's zconvo.lv2) | At load, on the worker. An IR at another rate is resampled to the host's rate (`audiofile_read()` in `convolution.cc`). The rate and channels are fixed per instance | One flag, `flag_reinit_in_progress`; requests that arrive meanwhile are dropped (a comment marks re-queueing them as a TODO). A block size that is not a power of two from 64 to 8192 plays silence | The flag: the second request is not taken |
| lsp-plugins lsp-plugins-impulse-responses (`4245722`) | In its reconfiguration task, which resamples each file to the host's rate. `update_sample_rate()` raises the reconfiguration counter, so a rate change rebuilds from the files | Per file: a three-step path handshake (pending, accepted, committed) and a status port (loading, or the loader's result code) | One request counter and one response counter (`nReconfigReq`, `nReconfigResp`) |
| HiFi-LoFi KlangFalter (`a91da61`) | At every `prepareToPlay()`: `updateConvolvers()` stops any calculation and starts another, which resamples the IRs to the host's rate, fades the old convolvers out, waits, installs and fades in | Stereo only; no failure state shown to the host | The newest calculation replaces the running one |
| kronihias mcfx, its mcfx_convolver (`736eafb`) | At load, and again whenever `prepareToPlay()` brings a new rate or block size (`ReloadConfiguration()`); IRs are resampled as they are added | A load state for the window (none, failed, loaded) and a loaded flag. While reloading it unloads first, so the output is cleared (silent) until the new configuration is ready; a line whose channels do not fit marks the load failed | One loading thread at a time |
| lsp-plugins lsp-plugin-fw, its VST3 wrapper (`2c406f8`) | Not a convolver: shown for how a framework-free VST3 is built | A component (`Wrapper`) and a separate controller connected through `IConnectionPoint`, both marked distributable, with a factory-wide list of objects to synchronise (`IDataSync`) and two host workarounds chosen by matching three host names (`quirks.h`: Bitwig Studio's messages; Audirvana's bus arrangements, also for a host reporting a generic name) | Not compared |
| surge-synthesizer surge, Surge XT (`5bc43b6`) | `setStateInformation()` only stores the state's bytes; the synth applies them at the start of its next block, or at once when audio is not running | The stored bytes until applied | The newest stored state |
| michaelwillis dragonfly-reverb, Dragonfly Hall Reverb (`faf0322`), and airwindows airwindows, Galactic (`b2b3533`) | No file and nothing rate-specific: Dragonfly rebuilds its DSP in `sampleRateChanged()`, and Galactic scales by `getSampleRate()` inside processing | Parameters only | Not needed |

IR.lv2's source was not reachable from the session that wrote this plan,
and JUCE's VST3 wrapper was not read again; PLUG-88 reads the latter.

What this shows:

- **The convolvers resample, so they never hold an unsuited filter for
  its rate.** convoLV2, LSP, KlangFalter and mcfx_convolver all convert the
  impulse response to the host's rate. Convolver does not
  (5 November 2026, VST3-9: "never resampling"; whether IO-2 converts is
  still in Needs a decision), because a room correction or crossover made
  for one rate is the user's measured filter. That choice is what creates
  the rate half of Kept, unsuited, Mismatch and Waiting for host, and the
  plan keeps it. Channel mismatches remain in every design: mcfx_convolver
  marks a line that does not fit as a failed load.
- **Three keep the request and rebuild when the host changes.**
  KlangFalter rebuilds from the saved request at every `prepareToPlay()`,
  mcfx_convolver at a new rate or block size and LSP when the rate
  changes; Surge, though not a convolver, defers even reading the state.
  convoLV2 needs none of this, as its rate is fixed for each instance and
  it resamples. None decides at load time whether the host's current
  settings are a placeholder.
  Convolver keeps only the resolved filter (for a list, the entry chosen
  then), so it must judge at load time, and that judgement is where
  `HostLoadCheck`'s three answers, PLUG-27's awaiting state and PLUG-40's
  list retry come from. EDGE-1 keeps the whole list and chooses its entry
  at each start; PLUG-84 checks whether a single file and restored state
  can follow the same model, judged only at a start.
- **One counter is enough to let the newest request win.** LSP orders
  everything with a request and a response counter. Convolver has four
  orderings (PLUG-85).
- **Their status is simpler, and says less.** convoLV2 writes its
  loading errors to standard error; LSP has a per-file status code; mcfx_convolver has
  three load states. None explains a failure in the host's own status as
  Convolver does, and the diagnostics audit of 4 December 2026 (DIAG-24 to
  DIAG-30, [plug-in diagnostics](../../develop/plugin-diagnostics.md)) asked
  for more explanation, not less. The plan keeps
  the seven Status values and checks only how many views derive them.
- **A framework-free VST3 keeps the two halves too.** LSP's framework
  keeps a separate component and controller, as Convolver does, and
  handles two hosts by name where Convolver handles each quirk by what the
  host does. That is evidence that the split, and the host workarounds,
  are the format's cost rather than Convolver's choice; PLUG-88 weighs it.
- **They hand over without a crossfade.** convoLV2 and LSP swap engines
  in one step, and mcfx_convolver plays silence while it reloads. Convolver's
  crossfade, direct install before the first frame and keeping the playing
  filter for the same state (PLUG-38) are audible quality and stay.

## PLUG-84 outcome

jrp decided both questions on 6 December 2026, and LV2 on 7 December: valid restored state is
always kept and judged at each start (malformed, unreadable or newer state
is still refused at once, and a file chosen in Convolver's window while the
host plays can still be refused), and a kept filter that does not suit the
host (Mismatch) plays silence with no dry share, bypassed or not. The
verdicts below that named PLUG-84 came out as follows:

- Removed: `unplayed_dry()`, `kept_dry` and `dry_before` (no dry share);
  `HostBinding` and VST3's memory of audio from an earlier start
  (`played_`), as no restore is refused any more.
- Kept, now the same in VST3 and the Audio Unit: `committed_`, the last
  start that processed audio, so a JUCE host's layout probe or Audacity's
  brief start does not judge a later restore against placeholder settings;
  `keep_unless_one_plays`, now only for a file chosen while the host plays;
  `keep_until_suited` for restored state, sessions and files chosen while
  it does not; PLUG-27's `awaiting`, which a chosen file still needs in
  Audacity (`vst3.adapter` `chosen_before_host_plays`).
- LV2 keeps restored state too (jrp, 7 December 2026), so saving a session
  opened at another rate never loses its filter; an embedded copy that does
  not suit gives way first to the saved file, whose list may have an entry
  that suits. `refuse_mismatch` stays for LV2's `patch:Set` file choice and
  for the host layer's reference driver.
- PLUG-40's list retry goes with EDGE-1's list code, the next commit in the
  same pull request.

The tests that refused a wrong-rate restore now refuse state with more
channels than the format takes, which every format still refuses through
the same call (harness `failed-replacement`, `vst3.sync` state X,
`vst3.adapter` `status_and_log`, `au.adapter` `status_parameter`), and
check that a wrong-rate restore is kept, saved and silent.

## PLUG-85 outcome

On 7 December 2026: `HostFilter::next_request()`, which no adapter used, is
removed. No other count could go: LV2's generations already are its
request numbers; `HostProcessor`'s publication count orders what reaches
the audio thread, Latency rebuilds included, and is read there;
`SupersededRequest` undoes a request a newer one overtook while it was
prepared; LV2's generation records, `unfiltered` and `refused_mute` say
which request run() answered and what the playing processor holds; and
VST3's generation and stamps order changes between the processor and the
controller. `HostRequest::number`'s comment in `host.hpp` gives each reason.

## PLUG-86 outcome

On 7 December 2026: one precedence, `host_status_value()`, now decides
everything that depends on whether a failure is shown. `failure_shown()`,
the report's `held()` and `waits()` (which choose the log's wording), and
the audio side's held fault signal all derive from it, so a kept filter
that does not suit (Mismatch) and a failed load hold and word the same way
in the status, the log and the audio thread. The `HostFilter` calls that
change a failure (`load()`, `fail_request()`, `fail_activation()` and the
new `confirm()`) hold the playing processor's fault signal themselves, so
the VST3 and AU adapters no longer call `hold_fault_signal()` after them.

Three records stay apart because each answers a different question:
`failure()` is why the instance plays silence, a failure found at a start
coming first; `shown_failure()` is that failure as the status and the
window show it, without one a waiting filter found at a start; and
`rejection()` is why the newest request failed, which the log names even
while a failure found at a start comes first. LV2's status port has no
Mismatch value, so a kept LV2 filter that does not suit still shows Load
failed there while the log says it is kept; whether to add a value is
LV2-12, for jrp (added on 28 December 2026).

## PLUG-89 outcome

On 7 December 2026: VST3's processor no longer keeps its own `active_`;
`HostSettling::active()`, which records the same start and stop, answers
whether a new rate or layout comes while the plug-in is active. LV2's
`closing` is folded into `stopping`, which cleanup() sets at the same
moment under the same lock. The Latency and the Gain mode share one
`WorkerSetting` (the value seen on the port, the value last applied, and
whether a request waits) and one function that asks the worker, in place
of two copies of each.

The rest stay, each with its reason in the code. LV2's `working` counts
work() calls in progress, which cleanup() waits for: file requests can
queue several at a time, so no flag says when they are done. LV2's
`fault_report_queued` is due by a fault total, not by a value seen on a
port, so it is not a `WorkerSetting`. The Audio Unit's `reset_requested_`
carries a Reset the host may call from any thread, even while rendering,
to the next render; VST3 resets in setProcessing, which no render runs
beside. Its `applied_gain_mode_` is the same record as LV2's settled Gain
mode, kept by each adapter because each reads the parameter on the audio
side; VST3's processor is told of each change on the control side and
needs none. The adapter tests are unchanged.

## Inventory

Each table gives the state or transition, why it exists (the host behaviour,
bug or rule, and a test that pins it), and a first verdict: **keep**,
**merge** (one record or decision instead of two), **remove**, or
**candidate** (needs the check in [how to check](#how-to-check-each-candidate)
or jrp's decision). Test names are as CTest runs them, with the case after
them.

### 1. What the instance holds (`HostFilter`)

| State or value | Why it exists | Verdict |
| --- | --- | --- |
| `State::Holds`: nothing, failed first load, filter | The contract's Empty and Failed differ on purpose: an empty instance passes input on equal counts, a failed one plays silence, so a failed crossover never sends full-range audio to a tweeter (jrp, 7 November 2026). `native.host` `filter_contract`, `native.host_lifecycle` (operation `state-failed`) | Keep |
| `State::Start`: plays, unsuited, not started | Unsuited: REAPER starts on stereo buses before giving a track's channels (jrp's crossover retest, 7 November 2026); not started: a processor that cannot be built (ROBUST-8). `vst3.adapter` `restored_while_host_settles`, `native.host` `failure_reasons` | Keep |
| A kept, unsuited filter passing Mix's dry share and bypass's input when its counts and the host's are equal (`unplayed_dry()`, and `kept_dry` and `dry_before` in `HostFilter::load()`) | PLUG-42 and PLUG-44 (jrp, 21 November 2026): a kept filter is waiting, not failed, so the dry share the user set still plays, and restoring the same kept preset again (GarageBand) leaves no gap. `native.host` `kept_unless_one_plays` | Candidate (PLUG-84), jrp's decision as it changes the sound: playing silence with no dry signal, as a failed load does, would remove these paths, and EDGE-1's added rule (no dry signal while any kept list entry has unequal counts) would then follow from it |
| `State::awaiting` and `waiting()` | Audacity 4.0.2 starts its window's copy at 44.1 kHz whatever the project's rate (PLUG-27). `vst3.adapter` `chosen_before_host_plays` | Candidate (PLUG-84): with the choice made at each start, check whether the Waiting text can come from the start alone |
| `load_failure_` and `start_failure_` | A refused request and a failed start are different facts with different lifetimes (contract, Status rule 1) | Keep; their readers are PLUG-86 |
| `heard_` (`played_with()`) and `list_retaken_` | PLUG-40: a list refused before the host's settings were known is read again once the window sees the host playing | Remove with EDGE-1 (PLUG-84): its plan already replaces "the initial window-dependent retry with selection from the accepted list" |
| `offered_name_` | VST3 keeps the file's name in the controller state, which can arrive before or after the component state (PLUG-22). `vst3.adapter` `saved_filter_name` | Keep while VST3 has two components; remove if PLUG-88 makes it one |
| `estimating_`, `later_` | Estimated's search (PLUG-10, PLUG-74); `later_` is off by default, every in-tree adapter turns it on, and it is turned off again for LV2's `work()` and in the in-place fallbacks of `search_estimate()` and `finish_estimate()` when no search can start | Removed by PLUG-87 (closed-form estimate, jrp 8 December 2026) |
| Fault baselines (`faults_`, `cleared_`, `observed_`, `changed_`) | Faults counted before an accepted load belong to the old filter (DIAG-3). `native.host` `processing_faults` | Keep |
| `next_request()` | Lets an adapter number a request before `load()`; the header says the in-tree adapters do not use it, and only tests call it | Remove (PLUG-85) |

### 2. When the host counts as settled

| State or transition | Why it exists | Verdict |
| --- | --- | --- |
| `HostLoadCheck::refuse_mismatch` | LV2's rate and ports are fixed at instantiation, so a mismatch can never be cured. `lv2.adapter` `refused_first_loads` | Candidate (PLUG-84): on a fixed host, keeping it unsuited and refusing it differ only in what is saved and shown (Mismatch against Load failed). jrp's decision |
| `keep_unless_one_plays` | PLUG-42: Ardour 8.4 restarts with the outputs set in Pin Connections a little later (HOST-10); refuse only to protect a filter that plays. `native.host` `kept_unless_one_plays` | Keep |
| `keep_until_suited` | REAPER restores before it sets the track's channels; Audacity's placeholder start. `vst3.adapter` `restored_while_host_settles` | Candidate (PLUG-84): if restored state and sessions are always kept and judged at a start, only a file chosen while a suiting filter plays is ever refused, and `HostBinding`, `committed_` and one played flag go. The cost: a preset of the wrong rate chosen from the host's menu while a filter plays would show Mismatch and play silence, where today it is refused and the playing filter stays. jrp's decision |
| `HostRequestKind`: restore, session, chosen file | A project the host says it is opening (VST3's `kProject`) replaces even the same filter; a chosen file keeps bypass. `vst3.adapter` `same_filter_as_project_starts_clean` | Keep |
| `HostBinding::activation` against `rendering` | jrp's decision of 13 November 2026: a VST3 start binds its configuration; an Audio Unit initialization binds only once it has rendered, because JUCE hosts initialize at 44.1 kHz to try a layout. `au.adapter` `layout_probe_before_restore` | Keep the host facts; candidate (PLUG-84) to re-ask once choosing happens at each start, since the difference is about load-time checks |
| `HostSettling`'s `played_` and `played_now_` | VST3 remembers audio from an earlier start with the same configuration for restored state; a chosen file needs audio in this start (jrp's review, 21 November 2026). `native.host_settling` | Candidate (PLUG-84): one of the two may go with load-time judging |
| `HostSettling::committed_` | The Audio Unit's last initialization that rendered | As above |
| `HostLayout::fractional_rate` | VST3 hosts can report a rate that is not whole hertz (VST3-9). `vst3.adapter` `fractional_rates` | Keep |

### 3. Choosing a file in the window

| State or transition | Why it exists | Verdict |
| --- | --- | --- |
| PLUG-27: a chosen file kept and awaiting validation until `confirm()` | Audacity's placeholder start | Candidate, with section 1's `awaiting` |
| PLUG-40: `take_unsettled_list()`, `list_waits()`, VST3's `Processor::unchanged_state()`, `HostFailureKind::settings_unknown`, `settings_now_known()` | A list cannot choose an entry before the host's settings are known; Audacity restores its own state at each playback start (PLUG-49). `vst3.adapter` `list_read_again` | Remove with EDGE-1 (PLUG-84); name the surviving cases first |
| PLUG-42's `keep_unsuited` in `read_chosen_file()` | As `keep_unless_one_plays` | Keep |
| PLUG-33's `wider_entry` | A list chosen on a wider input bus says which entry plays. `vst3.adapter` `chosen_file_on_wider_bus` | Keep; EDGE-1 moves it into selection |

### 4. Handing a processor to the audio thread

| State or transition | Why it exists | Verdict |
| --- | --- | --- |
| `HostProcessor`: direct install before the first frame, warm-up and 5.33 ms crossfade after, `reset()` ending a transition | No fade on a fresh start; no click on a live change. `native.host` `direct_installation`, `reset_during_transition` | Keep |
| `HostProcessor::keep()` for the same filter | A restore of the filter already playing keeps its tail (PLUG-38). `native.host` `same_filter_kept` | Keep |
| `silence(through)` and `mute()` with the publication count | A failed first load mutes over 1.33 ms; the count stops a mute from silencing a filter published after the decision; LV2's `run()` mutes a first load it refuses itself. `native.host` `muting`, `control_silence` | Candidate (PLUG-85): the count is one of the four orderings |
| `PlayingProcessor<_, Readers>`: VST3 two readers, the Audio Unit and LV2 one | Deferred freeing under jrp's four conditions of 13 November 2026; VST3 hosts may call `process()` and `setProcessing()` on different threads. `native.playing_processor` (8 cases) | Keep. The peers that swap without it share a lock with the audio thread, which Convolver forbids |
| `HostProcessor::serial()` | LV2-10: telling a new processor by pointer had an ABA case | Keep |

### 5. Changing the Latency while active

| State or transition | Why it exists | Verdict |
| --- | --- | --- |
| A new processor built and played before the call returns, in all three formats | REAPER 7.85 reads `getLatencySamples()` inside `restartComponent` without deactivating (VST3-16, [trace](../../archive/reviews/2026-11-07-vst3-16-reaper-trace.md)). `vst3.adapter` `latency_while_playing`, `latency_handover_does_not_wait` | Keep while the Latency control exists. If EDGE-10 ever removes the need for the control, this goes with it |
| VST3's `active_latency_` with its `inactive` value, `tail_` and `host_rate_` | Read by the host without the control lock; one function writes them (PLUG-39 step 6) | Keep |
| The Audio Unit's Latency queue (GCD source) and `latency_requests_` | AU-12 and AU-14: the host's thread must not wait; jrp chose GCD over a thread of Convolver's own (5 November 2026). `au.adapter` `latency_queue_lifetime`, `latency_staged_closing` | Keep; PLUG-71 (in #576) already shares the rebuild |
| LV2's `latency_wanted`, `latency_settled`, `latency_queued` | One worker request at a time, newest value wins | Candidate (PLUG-89): the same pattern as `gain_mode_queued` |

### 6. Estimated's figure

| State or transition | Why it exists | Verdict |
| --- | --- | --- |
| Estimated playing the Clip-safe figure until the search finishes, then ramping in place | A 30 s reverb takes 1.7 s and a 120 s one 19 s on a cloud machine (PLUG-74); a frozen host was the alternative. `native.host` `estimate_searched` | Kept then; removed by PLUG-87, which finds the estimate with the filter |
| `finish_estimate()` waiting at activation, and VST3 waiting on an offline restore | A render must not depend on how long the search took. `vst3.adapter` `estimate_waits` (CI-87's recognised flake is in this case's log reading) | Kept then; removed by PLUG-87, which finds the estimate with the filter |
| One `HostEstimator` thread per instance | Started at the first search, idle after | Removed by PLUG-87 (closed-form estimate, jrp 8 December 2026) |
| PERF-54's slot limit (no more searches at once than processors), the cross-instance claim (`detail::claim_estimate()`), `hurry_`, and their 20 ms waits | A project with many instances of one reverb should cost one search, and not one per core at once. `native.host` `estimates_limited` | Removed by PLUG-87 (closed-form estimate, jrp 8 December 2026) |
| LV2's `EstimatesInPlace` exception | Hosts that run `work()` inside `run()` while free-wheeling must render the same audio cold and warm. `lv2.adapter` `estimate_offline` | Removed by PLUG-87 (closed-form estimate, jrp 8 December 2026) |

### 7. What the status shows

| State or value | Why it exists | Verdict |
| --- | --- | --- |
| Seven `HostStatus` values and their order | DIAG-28's audit (4 December 2026) and PLUG-36's state table; every value says something a user acts on differently. `native.host` `status_lines`, `status_ordering` | Keep |
| `failure()`, `shown_failure()`, `rejection()`, `failure_shown()` | Different readers need the failure found at a start, the one shown, the newest refusal for the log, and whether a failure outranks Fault | Merge (PLUG-86): derive from `host_status_value()` and one failure accessor |
| `HostFaultReport`'s `changed`, `held`, `waits` and `HostProcessor::hold_fault_signal()` | Faults around a filter change belong to neither filter (DIAG-3); a load failure or Mismatch outranks Fault, on the audio side too (DIAG-1, ROBUST-14) | Merge (PLUG-86): `held` and `waits` restate the status value; every call site must pass `failure_shown()` after each load, which is a value kept in step by hand |
| LV2's status port showing Load failed for Mismatch | The port's values predate DIAG-28 | Candidate (PLUG-86): add Mismatch to the port, or record why not |
| `HostDrySignal`'s four answers | Crossover safety and its explanations. `native.host` `unequal_bypass` | Keep |

### 8. VST3's processor and controller

| State or value | Why it exists | Verdict |
| --- | --- | --- |
| `Bridge` and `Bridges`, four messages (`ConvolverPair`, `ConvolverPairRequest`, `ConvolverPairAsk`, `ConvolverChanged`), connection numbers | VST3-26 (25 November 2026): the controller reads the processor directly; `vst3.sync`'s generated sequences, written to compare the designs, found failures on the one before it and none on this one. The factory's flags are 0, so the plug-in is not distributable | Candidate (PLUG-88) |
| `Made`, `Unsent`, the Gain, Mix and Bypass edit stamps, `Paired`, `pairing_unfinished_`, `restored_elsewhere_` | Edits and choices made before pairing, on another thread or across a reconnection (VST3-27 to VST3-32). `vst3.adapter` `pending_choice_follows_connection`, `reconnection_starts_afresh`, `restore_elsewhere_before_pairing` | Candidate (PLUG-88): all exist because there are two objects |
| `restarting_`, `restart_waiting_` | Ardour 8 and 9 read parameters inside `restartComponent` and pass them back; a nested restart looped. `vst3.sync` `float_host` | Keep |
| The controller state (`CVCS`) and `name_`, `identity_` | The file's name beside the component state (PLUG-22, VST3-31) | Candidate (PLUG-88) |
| `shown_bypass_` | Status says Bypassed before the audio thread sees the change (PLUG-22) | Candidate (PLUG-88) |
| `active_` beside `HostSettling` | The processor keeps its own copy of whether it is active | Merge (PLUG-89): `HostSettling` already records it |
| `layout_refusal_logged_` | Declined bus arrangements are logged once per instance, so a host trying many fills no log | Keep |

### 9. The Audio Unit's lifecycle

| State or value | Why it exists | Verdict |
| --- | --- | --- |
| Initialize, Uninitialize and Reset fed to `HostSettling` | The format's own calls; JUCE's 44.1 kHz layout probe. `au.adapter` `layout_probe_before_restore`, `refused_renders_logged` | Keep |
| `reset_requested_` | The host's Reset is passed to the processor by the next render, which owns it | Candidate (PLUG-89): compare with how VST3 resets |
| `applied_gain_mode_` | The Gain mode the queue last applied and logged | Candidate (PLUG-89): the same record as LV2's `gain_mode_settled` |
| `MainNotices` | AU-17: listeners must be told on the main queue. `au.adapter` `listeners_on_main_thread` | Keep |

### 10. LV2's lifecycle

| State or value | Why it exists | Verdict |
| --- | --- | --- |
| A fixed rate and ports from instantiation; `activate()` cannot refuse | The format | Keep |
| Request generations (`requested`, `handled`, `answered`, `dropped`: a generation times two, plus one when the host has no worker) and the records kept by generation (`installed`, `reported`, `refused_here`) | LV2 numbers requests on the audio thread and answers them through the worker. `lv2.adapter` `worker_loads`, `rechosen_files` | Candidate (PLUG-85) |
| `unfiltered` and `refused_mute` | `run()` refusing an empty instance's first load (no worker, or a full queue) must mute at once | Candidate (PLUG-85): check against the publication count |
| `working`, `stopping`, `closing` | JUCE's LV2 host still runs work it queued after `cleanup()` (LV2-9) | Keep `stopping`; candidate (PLUG-89) to fold the other two |
| `latency_queued`, `gain_mode_queued`, `fault_report_queued` and their settled values | One worker request of each kind at a time | Candidate (PLUG-89): one "newest value, one request" helper |

## Follow-up items

Each is a TODO item with its own pull request, a draft titled with its ID,
and a fresh independent review. None changes what anyone hears or saves
unless jrp decides so on a card first.

| ID | What to check | Expected result |
| --- | --- | --- |
| **PLUG-84** | Keep the request and judge it at each start: with EDGE-1 part 1, extend "keep the list, choose at each start" to a single file and restored state, then check `HostLoadCheck`'s three answers, PLUG-27's awaiting state, `played_` against `played_now_`, the `HostBinding` difference and the kept filter's dry share against the new model | PLUG-40's retry removed with EDGE-1; the rest each kept with a reason or removed, with surviving cases named. Always keeping restored state, the kept filter's dry share, Status wording and LV2's refusal are jrp's decisions, asked on cards before code |
| **PLUG-85** | One ordering for the newest request: `HostRequest::number`, `SupersededRequest`, LV2's generations, `unfiltered` and `refused_mute`, `HostProcessor`'s publication count, and VST3's generation and stamps. Remove `next_request()` | One counter, or a written reason for each that stays |
| **PLUG-86** | Derive what the status, log and audio side show from `host_status_value()` and one failure accessor; LV2's port and Mismatch | Fewer accessors and no value passed by hand after each load |
| **PLUG-87** | Measure, then decide: one estimate queue per binary in place of a thread per instance, the claim and the slot limit | Done another way (jrp, 8 December 2026): the estimate in closed form, found with the filter, removed the search and everything around it |
| **PLUG-88** | Whether VST3 can be a single component (`SingleComponentEffect`): which hosts accept it (validator, pluginval, REAPER, Audacity, Ardour), what happens to 1.0 projects that saved a controller class and controller state, what changes in the factory's classes and `moduleinfo.json`, and how JUCE's VST3 wrapper pairs its two halves | A report and a card for jrp. The outside audit judged it too risky for 1.0 without a host check first. No change before he decides; a plug-in identity or saved state changes only by his decision |
| **PLUG-89** | The adapters' own flags against `HostSettling` and `PlayingProcessor`: VST3's `active_`, the Audio Unit's `reset_requested_` and `applied_gain_mode_`, LV2's queued and settled pairs, `working` and `closing` | Duplicates merged; the rest each with its reason in the code |

## Order and how it fits EDGE-1

EDGE-1, filter lists that follow format changes, is next in
[the order after 1.0](../../../TODO.md#order-after-10), and it adds state: a
saved list and a selection at each start. jrp chose this order on
6 December 2026 (option A of three):

1. **This plan** (PLUG-83), merged with no code change.
2. **PLUG-84 inside EDGE-1 part 1.** EDGE-1's
   [saved layout review](../../archive/plans/2026-12-05-edge-1-portable-filter-lists.md#saved-representation)
   comes first anyway. The selection model is decided with it, for a single
   file as well as a list, so EDGE-1 removes PLUG-40's retry as it adds
   selection instead of building on it. This adds no pull request. jrp's
   guardrail: the simplification is the EDGE-1 branch's own first commit,
   so a regression from it can be told apart from one in list selection,
   and the commit can be split off into its own pull request if it
   rewrites many adapter tests.
3. **PLUG-85 and PLUG-86** after EDGE-1 part 1, since EDGE-1 changes both
   the requests and the messages. One pull request for the two if they
   share code (rule 3 of [full CI runs](../../develop/workflow.md#full-ci-runs)).
4. **PLUG-89** after EDGE-1 part 2.
5. **PLUG-87** with the performance step, as it starts with measurements.
6. **PLUG-88** in Needs a decision until jrp has the report.

The alternatives were to simplify first (PLUG-84 to PLUG-86 before EDGE-1,
which delays the main feature by about two pull requests but gives EDGE-1
less to touch), or to finish EDGE-1 first and review afterwards (EDGE-1
would then build on PLUG-40's retry and remove it later).

## How to check each candidate

1. Name the host behaviour, bug or rule that made the state, and the test
   that pins it. Where no test pins it, write one first, against the
   oldest revision that had the defect where practical.
2. Write the state table as it would be without the state, in the
   contract's [states and transitions](../../develop/plugin-contract.md#states-and-transitions)
   form, and compare each row's audio, saved state and Status.
3. Apply jrp's test retirement rule to every test the change would retire
   or rewrite.
4. Run the tests that replay host orders: `vst3.sync`'s generated
   sequences, the lifecycle reference model in `tests/plugins/lifecycle.cpp`,
   the PLUG-2 harness and the adapters' named host replays.
5. Count duplicated decisions and values kept in step before and after.
   A change that adds one of either is not a simplification.
6. Record the verdict in the item's fragment, and move this plan to
   `docs/archive/plans/` once every item is done or decided.
