<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Superseded decisions

> **Archived 20 November 2026.** Entries of the [decisions log](../../project/decisions.md)
> that later decisions wholly replaced, moved here unchanged when the log was
> rewritten as short dated entries; only relative links are adjusted. Each
> replacement is in the log. The earlier baselines for the checks left
> (0.13.2 to 0.14.0, and 0.18.29) gave way to the published 0.19.21 on
> 28 November 2026, and 0.19.21 to the signed 0.22.33 on 30 November 2026;
> their entries moved here then. 0.22.33 gave way to the signed 0.22.87 on
> 5 December 2026, and 0.22.87 to the published 1.0.0 on 6 December 2026;
> both entries moved here on 6 December 2026. The 19 December 2026 entry
> that accepted a lagging VST3 Status moved here on 20 December 2026, when
> VST3-42 replaced it, and the 20 December 2026 entry that withheld decay
> times on 21 December 2026, when EDGE-27 replaced it.
>
> On 8 December 2026 (DOC-80), after 1.0, the log lost the entries that had
> been carried out and no longer guide any work, as well as those wholly
> replaced: the version steps and preview cuts before 1.0, the runtime
> freeze and its lifting, the first preview's scope and gates, the PLUG-39
> step decisions and the order of work leading to 1.0. They are under
> [carried out or replaced by 1.0](#carried-out-or-replaced-by-10), moved
> unchanged apart from relative links.

## Direction

| Date | Decision | Explained in |
| --- | --- | --- |
| 22 October 2026 | REAPER and Carla are the suggested first named hosts; jrp will try them (replaced 23 October 2026) | [Host testing](../../develop/host-testing.md#first-hosts) |

## Releases

| Date | Decision | Explained in |
| --- | --- | --- |
| 5 December 2026 | jrp approved moving the outstanding host checks' baseline from the signed 0.22.33 to the signed 0.22.87, run in one combined Mac session | [checks left](../../project/status.md#checks-left-before-publication) |
| 30 November 2026 | The signed 0.22.33 replaces the published 0.19.21 as the baseline for the checks left and COMPAT-1's REAPER project: they run on its exact files (jrp: "yes"). Results recorded on earlier builds stay as records of those builds, and 0.13.2's to 0.22.10's kept files stay in COMPAT-1; this supersedes the 28 November choice of 0.19.21, which moved to the [superseded decisions](2026-11-20-superseded-decisions.md). REL-3's walkthrough already starts with the newest published package | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |
| 28 November 2026 | The published 0.19.21 replaces 0.18.29 as the baseline for the checks left, REL-3's independent walkthrough and COMPAT-1's REAPER project: they run on its exact files, which hold the fix for a host's first read of the settings after it restores a project or preset (VST3-31), the macOS and Windows window fixes (PLUG-67) and the pipe and Wave64 fixes (IO-12, IO-16, IO-17) (jrp: "Yes, bring the baseline forward"). Results recorded on earlier builds stay as records of those builds, and 0.13.2's to 0.18.29's kept files stay in COMPAT-1; this supersedes the 26 November choice of 0.18.29 | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |
| 26 November 2026 | The published 0.18.29 replaces 0.14.0 as the baseline for the checks left, REL-3's independent walkthrough and COMPAT-1's REAPER project: they run on its exact files, which hold the fixes for the refused preset that reset Latency (PLUG-48), the list that exported silence in Audacity (PLUG-49) and the VST3 window pairing with another instance (VST3-27, VST3-29). It is the first step on the path to a 1.0 release (jrp: "yes, move the baseline forward"). Results recorded on earlier builds stay as records of those builds, and 0.13.2's to 0.14.0's kept files stay in COMPAT-1; this supersedes the 19 November choice of 0.14.0 | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |
| 19 November 2026 | The published 0.14.0 replaces 0.13.24 as the baseline for the checks left, REL-3's independent walkthrough and COMPAT-1's REAPER project: they run on its exact files, which hold the quicker restore of the playing filter (PLUG-39 step 1a) and the idle after the tail (EDGE-11), both new in the restore and processing paths those checks exercise. Results recorded on earlier builds stay as records of those builds; 0.13.2's to 0.13.24's kept presets and audio stay in COMPAT-1 (jrp chose "Move to 0.14.0" on a decision card after publishing 0.14.0); this supersedes the sixth-preview row's "the checks left stay on 0.13.24" | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |
| 16 November 2026 | The published 0.13.24 replaces 0.13.20 as the baseline for the checks left, REL-3's independent walkthrough and COMPAT-1's REAPER project: they run on its exact files. It differs from 0.13.20 only in the LV2 plug-in, which none of the checks left involves, so no result is lost. 0.13.20's kept presets and audio stay in COMPAT-1 beside 0.13.24's; this supersedes the patch-preview row's "the checks left stay on 0.13.20" (jrp: "Wait and get my Mac session to 13.24", before 0.13.24 was published) | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |
| 16 November 2026 | The published 0.13.20 replaces 0.13.12 as the baseline for the checks left, REL-3's independent walkthrough and COMPAT-1's REAPER project: they run on its exact files, which hold the PLUG-33 and PLUG-38 fixes and the Gain mode, and no check had yet been run on 0.13.12. Results recorded on earlier builds stay as records of those builds; 0.13.2's and 0.13.12's kept presets and audio stay in COMPAT-1 (jrp chose "Move to 0.13.20" on a decision card after publishing 0.13.20) | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |
| 11 November 2026 | The published 0.13.12 replaces 0.13.2 as the baseline for the checks left and REL-3's independent walkthrough: they run on its exact files, since VST3-17's Audacity fix, the Windows window and LV2 exist only from 0.13.12. Results recorded on 0.13.2 or earlier stay as records of those builds. 0.13.2's kept presets and audio stay in COMPAT-1 as a reference for later builds (jrp chose "Move to 0.13.12" on a decision card after publishing 0.13.12) | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |
| 9 November 2026 | The published 0.13 preview (0.13.2) is the baseline for the checks left and REL-3's independent walkthrough: they run on its exact files, and results recorded on 0.12.x builds (v0.12.5, v0.12.8, 0.12.12) stay as records of those builds rather than standing for 0.13, since PERF-2 changed the engine (jrp: "Use 0.13 as the baseline"). This replaces, from 0.13, the 8 November rule that let the v0.12.8 results stand while no engine, loading or plug-in code changed | [Status: checks left](../../project/status.md#checks-left-before-publication), [TODO](../../../TODO.md#execution-priorities) |

## Configuration and sound

| Date | Decision | Explained in |
| --- | --- | --- |
| 18 October 2026 | Dither is off unless requested. Replaced on 25 October 2026 | [Command-line reference](../../use/command-line.md#integer-formats-dither-and-noise-shaping) |

## Plug-in behaviour

Moved 20 December 2026, when VST3-42 replaced it:

- **19 December 2026.** A VST3 host's own display of Status may lag after
  the host starts the plug-in or changes its settings, because Convolver
  does not ask a host that is setting it up to read its parameters again;
  this is a documented limitation (jrp, choosing HOST-24's approach).
  Replaced 20 December 2026 (VST3-42).

## Diagnostics

Moved 21 December 2026, when EDGE-27 replaced it:

- **20 December 2026.** `--inspect --response` shows each band's energy
  decay curve but no decay times (EDT, T20, T30) until EDGE-27 settles when
  a curve supports one, amending EDGE-2's acceptance of 12 December 2026.
  Five review rounds of #735 each found a curve that the latest acceptance
  rule misjudged, and jrp's own study found that 2d6476e's rule accepted an
  isolated energy step at 17 of 19 positions. jrp chose to
  split the times out and research them against measured responses,
  keeping the frequency response, FFT, command line and curves. See
  [what a filter does](../../use/command-line-checks.md#what-a-filter-does).
  Replaced 21 December 2026 (EDGE-27).

## Carried out or replaced by 1.0

### Direction

- **24 October 2026.** jrp asked for a plug-in editor window ("helpful, not
  least for debugging"), the request the 21 October direction waited for. Its
  framework, order and contents were open choices in the plan (all answered by
  25 October 2026). See [Plug-in editor
  plan](../plans/2026-10-24-plugin-editor.md#decisions-for-jrp).
- **24 October 2026.** The plug-in editor also configures the plug-in as the
  old Convolver's windows did, using them "as inspiration for the new setup"
  rather than copying them; better, more ergonomic ideas are welcome. Which
  settings and their saved form were open choices in the plan (answered 25
  October 2026). See [Plug-in editor
  plan](../plans/2026-10-24-plugin-editor.md#what-the-old-convolver-configured).
- **7 November 2026.** A working release comes before any revision of the core
  algorithm ("I want to get to a working release before revising the core
  algorithm"): the long-reverb experiment, the review of other convolvers and
  the automatic-gain findings stay in a draft pull request, and the engine is
  to adopt the new design (non-uniform partitions, a direct head for zero
  latency, the work spread over callbacks) after the release, "but not yet".
  See [Edges plan, rank
  3](../../project/plans/2026-11-06-edges-over-other-convolvers.md#3-long-reverbs-at-low-cpu-and-latency),
  [TODO](../../../TODO.md) PERF-2.
- **13 November 2026.** PLUG-39's step 3, deferred reclamation of the playing
  processor, is approved in principle ("approve deferred reclamation in
  principle, revise these contracts, and implement it as a separately
  reviewable change after the preview"): the control side offers a replacement
  and returns, the audio side adopts it at a callback boundary and a later
  control call frees the old processor. Four conditions: every reader of the
  processor is protected (VST3's `setProcessing()` too); the host reads at
  once the latency the next callback uses, notified without waiting for a
  callback, and the tail follows replacements inside a processor; retirement
  is bounded, with superseded never-played processors discarded and
  deactivation and destruction reclaiming the last one, with no new thread;
  and `latency_handover_waits()` changes deliberately to the safety
  requirement. Success is simpler ownership with unchanged audio and host
  behaviour, measured by duplicated decisions and independently maintained
  values rather than member counts. See [Consolidation
  plan](../plans/2026-11-13-load-restore-consolidation.md#steps).
- **13 November 2026.** PLUG-39's plan and order are approved; approving the
  plan is not approving its implementation, and each step's pull request is
  reviewed and tested on its own. Step 0's protection tests wait until after
  the next preview (host sessions and publication first). One TODO item with
  numbered step pull requests, each independently reviewable and revertible,
  with substeps where the plan calls for several. LV2 keeps the playing filter
  and its history when a re-chosen file's decoded configuration is unchanged,
  compared in full and not by file name, with accompanying settings applied by
  the change-scope rule, as VST3 and the Audio Unit do (an audible change in
  its own commit); the VST3 and Audio Unit difference in when host settings
  count as settled is kept. See [Consolidation
  plan](../plans/2026-11-13-load-restore-consolidation.md#decisions).
- **18 November 2026.** PLUG-39's step 1 starts with the redundant analysis on
  a restore: once `HostFilter::load()` has established that the request holds
  the accepted filter, equal in full, it reuses that filter's peak and gain
  figures and finds an estimate only when newly needed, as part of step 1's
  single decision rather than a separate cache (jrp's review of 0.13.28). See
  [Consolidation plan](../plans/2026-11-13-load-restore-consolidation.md#steps).
- **6 December 2026.** The host and plug-in state review fits inside the
  work on filter lists that follow the host's format: PLUG-84 is decided
  with EDGE-1's saved layout review and is the EDGE-1 branch's own first
  commit, so a regression from the simplification can be told apart from
  one in list selection, and split off if it rewrites many adapter tests;
  PLUG-85 and PLUG-86 follow EDGE-1 part 1 (jrp chose this over
  simplifying first or reviewing after EDGE-1). See the
  [plan](../../project/plans/2026-12-06-plug-83-host-state-review.md#order-and-how-it-fits-edge-1).
- **6 December 2026.** PERF-35, then PERF-55, run beside EDGE-1 part 1
  instead of after EDGE-1, because they are the engine savings users notice
  and touch only the engine: PERF-35 first, as it is bit-identical, then
  PERF-55's measurements and design for jrp, since smoothing callback peaks
  across instances is not bit-identical. PERF-7, PERF-8 and PERF-34 save
  fractions of a percent of a core on workloads already at 0.3 to 2% and
  follow later. See [order after 1.0](../../../TODO.md#order-after-10).

### Releases

- **4 December 2026.** Until 1.0, only fixes, the independent
  walkthrough's findings (REL-3) and the work 1.0 needs (REL-32, REL-39,
  REL-40, VST3-35, DIAG-22) go ahead; PLUG-10, PLUG-45, PERF-50, PERF-55,
  VST3-33, IO-2 and the EDGE items wait until after 1.0 (jrp, accepting
  the recommendations of the review of 4 December 2026). See
  [TODO](../../../TODO.md#execution-priorities).
- **4 December 2026.** The preview after 0.22.68 ships its Intel Mac
  package (`macos-x86_64`) without a named-host test of its own, signed and
  notarized like the Apple silicon package and checked automatically on
  macOS CI machines. jrp, asked whether to find an Intel Mac tester or ship
  it with its host tests not verified: "yes, ship". This covers previews
  only; whether 1.0 needs a named-host test on an Intel Mac stays open (see
  [production gates](../../develop/releasing.md#production-gates)).
- **27 November 2026.** A tenth unsigned developer preview, cut from
  `main` once the restore fix (VST3-31) and the window fixes (PLUG-67) from
  jrp's first-pass review of 0.18.27 to 0.18.34 had merged (jrp: "When
  they're in, cut another preview"), with the pipe fixes (IO-17) that jrp
  approved meanwhile ("Merge 349"). See
  [Releasing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **25 November 2026.** The ninth preview is not cut from v0.18.20: jrp's
  review of `main` at `33971caf` found that a delayed pairing message can
  reconnect the VST3 window to another instance's processor ("fix one
  pairing bug before cutting the preview"), so the preview waits for that
  fix (VST3-27) and is cut from a tag that has it and these notes. It is
  measured against the load budget only if PERF-21 is a release step by
  then. See
  [Releasing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **25 November 2026.** A ninth unsigned developer preview, cut from
  `main` once the VST3 sequence test (VST3-25) and the redesigned sync
  between the VST3 plug-in's halves (VST3-26) had merged (jrp: "issue a
  new preview on the basis of the current state of play"). It was cut
  before the everyday load budget of 23 November became a release step:
  jrp chose "Cut now, budget from next one", since nothing after 0.18.12
  changed the engine. See
  [Releasing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **22 November 2026.** An eighth unsigned developer preview, cut as soon
  as PLUG-49 and PLUG-48 merged, because 0.18.10 was already published
  when jrp's live session on it found them (jrp chose "Yes, right after
  #271", then "Merge them all and cut new preview", which also brought in
  PLUG-50's window changes). See [Releasing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **21 November 2026.** Version 0.18.0, after 0.17.x, for PLUG-39 step 6's
  library change (`HostChange::inactive_tail` is removed;
  `HostFilter::filter_tail()` gives the accepted filter's tail), following
  the rule that an incompatible API change before 1.0 needs a minor step
  (jrp chose "A — close PLUG-39 when #256 merges and take 0.18.0"). LV2's
  minor version 36 is even, which LV2 accepts. See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **20 November 2026.** Version 0.17.0, after 0.16.x, for PLUG-39 step 4a's
  library change (`HostFilter::filter()` returns a
  `std::shared_ptr<const Configuration>` instead of a
  `std::optional<Configuration>`, and `HostPlayback::filter` holds the same
  shared filter), following the rule that an incompatible API change before
  1.0 needs a minor step (jrp chose "A, share the accepted filter" and asked
  for the API change to go in 0.17.0). LV2's minor version 34 is even, which
  LV2 accepts. See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **20 November 2026.** Version 0.16.0, after 0.15.0, for PLUG-39 step 1b's
  library change (`HostFilter::load()` returns a `HostChange` decided from
  `HostRequest::kind`, and `set_estimating()` is removed because a load
  follows its state's settings' Gain mode), following the rule that an
  incompatible API change before 1.0 needs a minor step (jrp chose "0.16.0 in
  this PR" on a decision card). LV2's minor version 32 is even, which LV2
  accepts. See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **20 November 2026.** Version 0.15.0, after 0.14.6, for ROBUST-8's library
  change (`HostFilter::activate(const HostLayout&)` split into `activation()`,
  which changes nothing, and `activate(HostActivation&&)`, which records it),
  following the rule that an incompatible API change before 1.0 needs a minor
  step (jrp chose "0.15.0 in this PR" on a decision card). LV2's minor version
  30 is even, which LV2 accepts. See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **19 November 2026.** A sixth preview, version 0.14.0, a minor step for the
  milestone of quicker restores of the playing filter, less CPU once the sound
  has stopped and clearer diagnostics, from the tag made by its release-notes
  change, is published for macOS, Windows and Linux on the earlier previews'
  terms: without the checks left or REL-3's walkthrough, which stay open as
  follow-up work. Its notes list what changed since 0.13.24 and say that the
  quicker restores and the saving once the sound has stopped are checked only
  by automated tests, the saving measured on Linux only. The checks left stay
  on 0.13.24, the baseline chosen on 16 November, unless jrp moves it (jrp:
  "yes", to bumping to 0.14 and building a candidate for him to publish; then
  "complete the outstanding PRs before pushing a new preview release", so the
  release-notes change merges after PRs #213 to #216). See [Status: checks
  left](../../project/status.md#checks-left-before-publication),
  [publishing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **19 November 2026.** PLUG-39 continues with step 3, the shared ownership of
  the playing processor for VST3 and the Audio Unit, before steps 1b and 2,
  which it does not depend on; ROBUST-8 (after steps 3b and 3c), PLUG-30 (with
  step 4), PLUG-36 (after step 1b) and PLUG-24 (its own pull request) leave
  the parked list and are folded into PLUG-39's sequence (jrp's "yes" to
  continuing it unattended with those four folded in). See [Consolidation
  plan](../plans/2026-11-13-load-restore-consolidation.md#steps).
- **18 November 2026.** Five parked items come back because they can be done
  unattended, with no host session, Mac or further decision from jrp: DIAG-5,
  PLUG-25's agreed Fix line, CFG-3's report of a `.cfg` that is not UTF-8,
  CI-34's fuzz triggers and EDGE-11's exact idle once silent input has
  outlasted the tail, for jrp's aim of a low system load with complex setups
  and with the output kept bit-identical, which for EDGE-11 replaces the 12
  November row's wait for a measured limitation. The rest of PLUG-25, CFG-3
  and EDGE-11, and the other parked items, stay parked (jrp: "prioritise todos
  that can be dealt with unattended", then chose "All five unattended items"
  on a decision card). See [TODO](../../../TODO.md#execution-priorities).
- **16 November 2026.** A patch preview, from the 0.13.x tag made by its
  release-notes change (PR #199), is published for macOS, Windows and Linux on
  the earlier previews' terms, so that 0.13.20's Linux LV2 users get LV2-9's
  fix (PR #198) for a host crash after a Gain mode change. Its notes list that
  fix alone since 0.13.20, say that the other plug-ins and tools are unchanged
  apart from the version number, and say which earlier previews lack the Gain
  mode. The checks left stay on 0.13.20, the baseline chosen on 16 November,
  unless jrp moves it; none of them involves the LV2 plug-in (jrp: "yes", to a
  patch preview with the LV2 fix). See [Status: checks
  left](../../project/status.md#checks-left-before-publication),
  [publishing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **14 November 2026.** A fourth preview, from the 0.13.x tag made by the
  release-notes change (PR #192), is published for macOS, Windows and Linux on
  the earlier previews' terms: without the checks left or REL-3's walkthrough,
  which stay open as follow-up work, and without jrp's Mac session on 0.13.12.
  Its notes list what changed since 0.13.12 and say that the new features (the
  Gain mode, a preset chosen in the window, **Choose…** on wider input buses,
  a preset or undo that keeps the playing filter) are checked only by
  automated tests. The checks left stay on 0.13.12, the baseline chosen on 11
  November, unless jrp moves it (jrp: "Create a new pre release, please"). See
  [Status: checks left](../../project/status.md#checks-left-before-publication),
  [publishing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **10 November 2026.** A third preview, from the 0.13.x tag made by the
  release-notes change (PR #178), is published for macOS, Windows and Linux
  like the second: without the checks left or REL-3's walkthrough, which stay
  open as follow-up work. It waits for the changes in flight ("wait until all
  the other changes in flight are in"): VST3-17's Audacity fix (PR #177),
  merged without a check in Audacity, so the notes say it is checked only by
  automated tests and that Audacity's preset menu is the checked route; the
  Windows window (PR #181); and LV2 in the Linux package with its controls
  (LV2-5, LV2-7). Its notes list what changed since 0.13.2 (jrp: "Then get
  ready for a further pre-release", after PR #175; then "go ahead without any
  new audacity test for now" and chose "Merge #177 untested, then release" on
  a decision card). See [Status: checks
  left](../../project/status.md#checks-left-before-publication),
  [publishing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **10 November 2026.** The runtime freeze of 9 November is lifted now that
  previews are out, and significant features come before corner and edge cases
  (jrp: "Now that we are on to pre releases, we can unfreeze, but prioritise
  significant features over corner or edge cases"). This lets the Windows
  window (VST3-12) be built, which the 10 November direction held until the
  freeze lifted. See [TODO](../../../TODO.md#execution-priorities).
- **9 November 2026.** After the second preview, runtime changes are frozen
  and further optimisation waits until feedback on the preview arrives;
  crashes, lost state, wrong audio, compatibility failures and dropouts are
  still fixed (jrp: "freeze runtime changes and defer further optimisation
  until preview feedback arrives"). See
  [TODO](../../../TODO.md#execution-priorities).
- **9 November 2026.** The second preview, from the 0.13.x tag that follows
  the release-notes change (PR #167), is published for macOS, Windows and
  Linux like the first: without PERF-2's focused REAPER and GarageBand session
  or the checks left from the first preview, which stay open as follow-up
  work. The release notes say that nobody has listened to the new engine in a
  host yet, that the earlier host results were from 0.12.12, and that some
  0.12.12 projects open at Latency 0; REL-6's qualification of the 0.12.5
  source is quoted as such, not repeated (jrp: "prepare for a multi-platform
  preview release", then chose "Publish without it" on a decision card). This
  replaces, for the second preview, the sentence of 8 November that kept those
  checks as gates for the next preview and the PERF-2 row's session before the
  0.13.0 pre-release. See [Status: checks
  left](../../project/status.md#checks-left-before-publication).
- **8 November 2026.** The first preview is published from the next tag after
  PR #158 (AU-17) without further testing, "so that there is something out
  there for people to play with" (jrp, 21:02). The checks left (listening in
  every host, REAPER's guide steps 10 and 12 and its refusal step on the final
  candidate, Audacity's preset route, GarageBand's listening and AU-17's
  Latency and reopen pass, and REL-3's independent walkthrough) stay open in
  TODO and on the status page as follow-up work, not gates, and the release
  notes say what was not checked. This waives, for the first preview only,
  gates 2, 3 and 7 of the status page and the rerun conditions in the row
  below; later previews keep them. See [Status: checks
  left](../../project/status.md#checks-left-before-publication).
- **8 November 2026.** The final preview candidate is a hand-run of the
  candidates workflow on the first tag after DOC-10 (the shorter first-use
  route) merges, so the independent tester and the release use that guide. The
  remaining host checks run now on a v0.12.8 candidate and stand for the final
  one, and REL-6's qualification of the 0.12.5 source stands too, provided no
  engine, loading or plug-in code changes after v0.12.8 (`git diff v0.12.8
  <final tag> -- portable plugins include`; comment-only changes do not
  count); if it does, the affected checks run again (jrp chose "Tag after
  DOC-10 merges" on a decision card). This is an exception to the plug-in
  behaviour row of 8 November that runs every host step again on the preview
  candidate, and to the acceptance plan's rule against counting an earlier
  result for the final package. The REAPER guide steps that DOC-10 rewrites
  (steps 10 and 12) still run on the final candidate. From 0.13 on, results on
  earlier builds are records of those builds, not passes (see the 19 November
  2026 baseline). See [Status: checks
  left](../../project/status.md#checks-left-before-publication), [what blocks a
  preview](../../develop/releasing.md#what-blocks-a-preview).
- **22 October 2026.** Preview packages ship `convolver-preset` and
  `convolver-equalizer-apo`, not the older `convolver-vst3-preset`. See
  [TODO](../../../TODO.md) PLUG-5.
- **23 October 2026.** The independent walkthrough (REL-3) uses the chosen
  candidate run's exact files before they are uploaded, so the pre-release can
  say what was demonstrated. See
  [Releasing](../../develop/releasing.md#publishing-an-unsigned-preview).
- **23 October 2026.** The first preview holds VST3, the `convolver` CLI and
  the preset tool; LV2 and AU join later previews once their own journeys are
  demonstrated (AU moved into the first preview on 25 October 2026; narrowed
  to macOS on 6 November 2026, below). See
  [first-preview record](2026-11-08-first-preview-gates.md#user-journeys-for-the-first-preview).
- **24 October 2026.** Start the 0.5 series before end-to-end testing, so the
  first preview is cut from a 0.5.x tag (replaced on 25 October 2026 by the
  0.6 series, below). See
  [Status](../../project/status.md#next-milestone-an-independent-user-runs-a-preview),
  [versioning](../../develop/versioning.md#minor-and-major-versions).
- **25 October 2026.** Start the 0.6 series rather than restore 0.5.x API
  compatibility, and keep no bridges to older library interfaces until the API
  is more stable; the project must stay internally consistent. The first
  preview is cut from a 0.6.x tag (replaced on 31 October 2026 by the 0.7
  series, below). See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **31 October 2026.** Start the 0.7 series as a milestone, once the Audio
  Unit's window (AU-6) and the pre-preview fixes (PLUG-12, ROBUST-3) are
  merged, so the first preview is cut from a 0.7.x tag (replaced on 1 November
  2026 by the 0.8 series, below). See
  [Status](../../project/status.md#next-milestone-an-independent-user-runs-a-preview),
  [versioning](../../develop/versioning.md#minor-and-major-versions).
- **1 November 2026.** Version 0.8.0 for PLUG-10's library change
  (`HostProcessor` takes its block size from the settings), following the rule
  that an incompatible API change before 1.0 needs a minor step; the first
  preview is cut from a 0.8.x tag (replaced on 5 November 2026 by the 0.9
  series, below). See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **5 November 2026.** Start the 0.9 series before the host smoke tests
  (HOST-1), so the first preview is cut from a 0.9.x tag ("yes" to the bump
  offered after the review of 0.8.13); LV2's minor version 9 is odd, which LV2
  reads as a development version, acceptable while LV2 is not in the preview
  (replaced the same day by the 0.10 series, below). See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **5 November 2026.** Version 0.10.0, after 0.9.0, for DIAG-3's and DIAG-4's
  library changes (`HostFaultReport`'s fields, `HostFailure::message` as
  `Advice`), following the rule that an incompatible API change before 1.0
  needs a minor step ("0.10.0 after #111's 0.9.0"); the first preview is then
  cut from a 0.10.x tag (replaced on 7 November 2026 by the 0.11 series,
  below). See [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **7 November 2026.** Version 0.11.0, after 0.10.13, for PLUG-23's library
  changes (`HostFilter::activate()` returns a `HostPlayback`, the
  `HostFilter::load()` install callback takes one and its last parameter is a
  `HostLoadCheck`), following the rule that an incompatible API change before
  1.0 needs a minor step ("Go for 11"); the first preview is then cut from a
  0.11.x tag (replaced the same day by the 0.12 series, below). LV2's minor
  version 11 is odd, which LV2 reads as a development version, acceptable
  while LV2 is not in the preview. See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **7 November 2026.** Version 0.12.0, after PLUG-23's 0.11.0, for PLUG-22's
  library change (`HostStatus::playing` renamed `active`, `bypassed` added),
  by the same rule; jrp chose 0.11.0 for PLUG-23, which merges first, so
  PLUG-22 takes the next minor step. The first preview is then cut from a
  0.12.x tag; LV2's minor version 12 is even, which LV2 accepts. See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../../CHANGELOG.md).
- **8 November 2026.** PR #139 (PERF-2, the non-uniform engine with zero added
  processing latency by default) is the next development milestone, compared
  against the published pre-release `v0.12.12`, which stays available for
  comparison and rollback. It merges for the next minor-version pre-release,
  **0.13.0** (the C++ latency defaults change), after main is integrated, the
  existing Mac benchmarks, stress and soak tests, a focused REAPER and
  GarageBand session (long filters, replacement, Latency changes, projects
  saved by the preview) and CI pass; the preview's whole acceptance campaign
  is not repeated (jrp, project chat). LV2's minor version 13 is odd, which
  LV2 reads as a development version, acceptable while LV2 is not in the
  previews. See
  [Versioning](../../develop/versioning.md#minor-and-major-versions),
  [TODO](../../../TODO.md) PERF-2.
- **6 November 2026.** The loading-responsiveness gate for the first preview
  uses a finite set of workloads, the ones its test already runs: a stereo 48
  kHz filter of 1, 10 and 30 s with 512-frame callbacks, loaded, replaced and
  reset through each adapter's entry points. PERF-3's wider workloads (more
  channels, 96 kHz, other block sizes, memory) become stated supported
  workloads after the first preview (jrp's review of 0.10.8: "yes"). See
  [Loading responsiveness](../../../TODO.md#loading-responsiveness).

### Plug-in behaviour

- **25 October 2026.** The first preview waits for the editor's settings
  (gain, mix, latency) and windows: VST3 on macOS, Windows and Linux (PLUG-9,
  PLUG-10, VST3-3, VST3-4, VST3-11 to VST3-13). It also holds the Audio Unit,
  with the same settings and the shared macOS window (AU-3 to AU-7); LV2 still
  joins later (narrowed to macOS on 6 November 2026, below). See [Plug-in
  editor
  plan](../plans/2026-10-24-plugin-editor.md#phases-and-todo-items).
- **31 October 2026.** The first preview keeps the 25 October scope (all three
  desktop platforms' windows), not a macOS-only preview as jrp's review of
  `6920a45` suggested (reversed on 6 November 2026, below); an earlier,
  explicitly limited macOS walkthrough of the stereo journey (REL-5) runs
  first as a usability trial. See
  [TODO](../../../TODO.md#user-experience-and-distribution) (REL-5).
- **1 November 2026.** REL-5 closes as a package and command-line check of a
  macOS candidate, without its host steps; those (install, render, save and
  reopen, presets that do not fit) move to HOST-1's REAPER smoke test and
  REL-3 (jrp chose "Close REL-5 as CLI-only"). See [TODO](../../../TODO.md#done)
  (REL-5); evidence [archived](../todo/2026-11-06-done-entries.md).
- **6 November 2026.** The first preview is macOS-only (from the second,
  Windows and Linux packages are published too: 8 November 2026, under
  [releases](../../project/decisions.md#releases)): the VST3 plug-in and the Audio Unit with the
  existing shared window and their Gain, Mix and Latency settings, the CLI and
  the preset tool, qualified by HOST-1, AU-4 and REL-3. The Windows and Linux
  windows (VST3-12, VST3-13), the other gain modes and the meters (PLUG-9,
  PLUG-10, AU-7) and PERF-3's wider workloads move to later previews. Until
  the first independent walkthrough, optional features and further hardening
  wait (the hold on optional features ended with the freeze on 10 November: 18
  November 2026, under [releases](../../project/decisions.md#releases)); crashes, lost state, wrong
  audio, ordinary compatibility failures and demonstrated dropouts are still
  fixed at once (jrp's review of 0.10.8, and his "yes" to the macOS-first
  preview). See [first-preview record](2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview),
  [TODO](../../../TODO.md#execution-priorities).
- **6 November 2026.** The Audio Unit's ThreadSanitizer build (AU-3) and the
  qualification of the loading gate on a named machine (REL-6) stay
  first-preview gates, although further hardening waits for the first
  walkthrough (jrp: "yes"). See
  [first-preview record](2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview), [responsiveness
  qualification](../../develop/releasing.md#responsiveness-qualification).
- **8 November 2026.** The host smoke tests stay first-preview gates,
  GarageBand's (AU-4) and HOST-1's remaining Audacity steps included, and
  every step, including those that passed on earlier candidates, is run again
  on the preview candidate, so the earlier results hold for the current window
  and code (jrp: "yes, make sure that the older tests still pass!", answering
  DOC-11). See [first-preview record](2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview),
  [TODO](../../../TODO.md) (HOST-1, AU-4).
- **8 November 2026.** An exception to the row above for PLUG-31 ([PR
  #148](https://github.com/jrp2014/convolver/pull/148)): the REAPER part C and
  GarageBand steps that passed on the 0.12.5 candidate (`4117a6d`) stand for
  the final candidate after PLUG-31. On that candidate only what PLUG-31
  touches is retested (loading a packaged preset, and save and reopen), with
  the steps not yet checked (jrp: "today's results can stand", answering
  whether to re-run them). See
  [REAPER](../reviews/2026-11-08-host1-reaper-window.md) and
  [GarageBand](../reviews/2026-11-08-au4-garageband.md) records,
  [first-preview record](2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview).
- **8 November 2026.** For REAPER, the PLUG-31 retest in the row above is
  done: loading packaged presets, and save and reopen, passed with the
  candidate from `f11a3dd` (the merge of PR #148) and stand for the final
  candidate, since later commits change no plug-in code, so REAPER's part C
  there needs only listening and the Status display. GarageBand's preset and
  reopen retest is unchanged (jrp chose "Yes, they count" on a decision card).
  See [PLUG-31 REAPER record](../reviews/2026-11-08-plug31-reaper.md),
  [first-preview record](2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview).
- **9 November 2026.** VST3-17 is fixed now, during the runtime freeze, as
  lost state (one of the freeze's exceptions): in Audacity a filter chosen in
  the window must reach the export and the saved project. This replaces "the
  fix waits until after the preview" in the row above; jrp's terms of 8
  November for the fix still apply (keep any workaround narrow, with no
  manufactured Gain or Mix edits; the regression check is Choose, export, save
  and reopen with no parameter touched) (jrp: "Fix now"). See VST3-17 in
  [TODO](../../../TODO.md), [PR
  #177](https://github.com/jrp2014/convolver/pull/177).
- **10 November 2026.** The VST3-17 fix merges and ships in the next preview
  without an Audacity check ("go ahead without any new audacity test for now";
  decision card: "Merge #177 untested, then release"). The guides and release
  notes say it is checked only by automated tests and keep Audacity's preset
  menu as the checked route until jrp's Audacity check. See VST3-17 in
  [TODO](../../../TODO.md), [PR
  #177](https://github.com/jrp2014/convolver/pull/177).

### Identities and file formats

- **25 October 2026.** Keep the first version of the settings simple: Gain and
  Mix only, Audio Unit first for GarageBand; the gain modes, the Latency
  choice and the meters wait. See [TODO PLUG-10](../../../TODO.md).
- **28 November 2026.** No backward compatibility for presets and saved
  plug-in state is promised before 1.0. jrp: "I don't yet need backward
  compatibility for presets but you could mention the point." The upgrade
  tests still check every kept preview's files, so a break is seen and
  stated in the release notes. See
  [old and new versions](../../use/presets.md#old-and-new-versions).
