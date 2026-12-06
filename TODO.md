<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver TODO

Open work on the active portable implementation, with a stable ID for each
item. This is the shared backlog, not a promise that every idea will be
implemented. Each item says in a line or two what remains and when it is
done; its pull requests, the plan it links and the [CHANGELOG](CHANGELOG.md)
keep the evidence. The longer text the items had until 20 November 2026 is
[archived](docs/archive/todo/2026-11-20-open-item-history.md), and finished
items are listed under [done](#done).

**In short:** after eighteen developer previews, jrp published
[1.0.0](https://github.com/jrp2014/convolver/releases/tag/v1.0.0)
on 6 December 2026, treated as a beta, with signed and notarized Mac downloads and a 32-bit Windows package. Significant features come before corner and edge cases
([decision](docs/project/decisions.md#releases)). Next come the
independent walkthrough (REL-3) and the checks left, which 1.0 shipped
without (jrp, 5 December 2026); the silent render after reopening that
its smoke test found once (ROBUST-16) is parked unless it is seen again
(jrp, 6 December 2026). The main feature after 1.0 is a
configuration list that follows the host's sample rate and channels
(EDGE-1); the [order after 1.0](#order-after-10) sets the work up to it and
after it.
[Status](docs/project/status.md) shows what users can run now and the checks
left, and [decisions](docs/project/decisions.md) what jrp has decided. The
[limitations table](#documented-limitations) lists current constraints.

Read the [execution priorities](#execution-priorities), then search for your
item's ID. To take an item on, open a draft pull request titled with its ID;
that is the claim, and its description holds the handoff note. Record
progress as the [workflow guide](docs/develop/workflow.md#recording-progress-in-todo)
describes, and confirm the current source first: other work may already
have done part of it. Compatibility takes priority over speed. Do not change
the historical archive to implement a portable feature. External links are
starting points, not endorsements; verify the exact release again when
implementing an item.

## Execution priorities

This is the order for new work, not approval to start every item.
Correctness regressions come first whenever they are found: crashes, lost
state, wrong audio, compatibility failures and dropouts are fixed at once,
with a regression test where practical
([preview acceptance](docs/develop/releasing.md#what-blocks-a-preview)).
Each open item, or part of one, is in one table below, by what it waits for;
within a table the order is the suggested one. Until 1.0, only fixes, the
walkthrough's findings and the work 1.0 needs go ahead; features and
optimisation are parked until after it (jrp, 4 December 2026,
[decision](docs/project/decisions.md#releases)). 1.0 was published on
6 December 2026, and jrp set the [order after 1.0](#order-after-10) the
same day; what it does not name stays where its table puts it. The runtime freeze of
9 November 2026 was lifted on 10 November, but what jrp parked by name stays
parked ([decisions](docs/project/decisions.md#releases)).

**After 1.0** (jrp's [guidance](docs/review-2026-10/release-readiness-guidance-2026-10-22.md),
22 October 2026, which 1.0 no longer waits for since jrp's decision of
5 December 2026): an independent user installs and uses an exact
package, following only the documentation (REL-3). The
[walkthrough](docs/project/status.md#next-milestone-an-independent-user-runs-a-preview)
starts with the newest published package. The outstanding host checks use
the published 1.0.0's files. Finishing a dependable product matters more than
another substantial refactor: move code into shared layers only when two
formats need the same behaviour, and keep libsndfile at the I/O boundary and
C++20 in the core.

Brought up to date with `main` at `4e6b9a2` (1.0.3) on 6 December 2026.

### In progress

Check the open pull requests for an ID before starting anything.

### Ready

| Item | What to do | Note |
| --- | --- | --- |
| **REL-4** | The [steps after publishing](docs/develop/releasing.md#after-publishing-make-it-findable) for the published previews and 1.0.0 | No code |

### Order after 1.0

jrp's order of 6 December 2026 ([decision](docs/project/decisions.md#direction)),
weighed against the project's priorities: robustness, intuitiveness,
accuracy, performance, ergonomics, maintainability. Each step is one pull
request unless it says otherwise, with one commit and fragment for each
item ([full CI runs](docs/develop/workflow.md#full-ci-runs), rule 3).
Steps 1 to 5 each start once the one before is merged; step 6 follows
them, one item at a time, and step 7 fits into free CI slots beside any
step. A correctness regression still goes first whenever one is found.

| Step | Items | What to do | Why here |
| --- | --- | --- | --- |
| 1 | **ROBUST-15**, **PLUG-81**, **PERF-67**, **CI-80** | Codex's pull requests #529, #527, #528 and #526, which Codex finishes; reviewed and merged as each passes CI | ROBUST-15 gives EDGE-1 the one list selector it reuses, and PLUG-81 settles the adapter code EDGE-1 changes |
| 2 | **PLUG-72**, **PLUG-71**, **LV2-10** | `HostFilter`'s state as one value; one helper for the live Latency change and the reload of a chosen file or waiting list; LV2 on the shared handover. Behaviour unchanged | EDGE-1 adds a state (a list kept with no entry that fits) and replaces the reload VST3 and the Audio Unit repeat; doing these first keeps the riskiest pull request smaller |
| 3 | **EDGE-1**, part 1, with **PLUG-84** | First the saved layout for jrp to review ([plan](docs/project/plans/2026-12-05-edge-1-portable-filter-lists.md#saved-representation-still-to-review-with-jrp)), with PLUG-84's two decisions (whether restored state is always kept and judged at a start, and whether a kept unsuited filter keeps its dry share; [plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md#order-and-how-it-fits-edge-1)); PLUG-84's simplification as the branch's first commit (jrp, 6 December 2026); then the plan's steps 1 to 4: import and save the whole list, select at each start in VST3 and the Audio Unit and at restore in LV2, each entry's own gain and tail, crossover-safe silence, the messages and the guides. Full CI and a REAPER check on jrp's Mac | The main feature after 1.0 (jrp, 6 December 2026) and rank 1 of the [edges](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build) |
| 4 | **EDGE-1**, part 2; **HOST-17** (2); **IO-2**'s documented route | The plan's step 5 (Auto-Reload watches the whole list); the window's entry for a list at selection, after a rate change and after reopening, in `reaper_check.py` or the adapter tests; the documented route for an IR at another rate. Whether Convolver resamples stays jrp's decision | Finishes the feature, and the edges plan pairs EDGE-1 with IO-2's route |
| 5 | **PERF-7**, **PERF-8**, **PERF-34**; then **PERF-35**, **PERF-50**, **PERF-55** | Two pull requests: the audio path's checks and kernels, then memory and callback peaks. Each change measured, output bit-identical or within its bound, the oracle tests passing | Performance once the feature is in; the first is the hot path every user runs |
| 6 | **PLUG-10**, then **PLUG-45**, then the edges | A pull request for each: meters; built-in example presets; then the [ranked edges](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build) (EDGE-11 and EDGE-10 when a workload falls short, then EDGE-13, EDGE-12, EDGE-9, EDGE-2, EDGE-4, EDGE-5, EDGE-6, EDGE-7, EDGE-8; EDGE-14 and EDGE-15 by jrp's decision) | Intuitiveness and accuracy features; each edge starts only after the plan's gate and jrp's decision |
| 7 | **CI-79** with **CI-88**; then **CI-82** | Workflow and script steps written once, and Windows packages tested on current and older Windows; then fewer macOS runner-minutes once CI-85 has measured the portable scope | Maintainability, fitted into free CI slots |

### Depends on

| Item | What remains | Waits for |
| --- | --- | --- |
| **REL-3** | The independent walkthrough of the newest published package; an external review of 4 December 2026 suggests a Windows volunteer first, from download to first sound and then saving, reopening and rendering their own filter | A tester, whom jrp chooses; after 1.0, which it no longer holds back (jrp, 5 December 2026) |
| **HOST-1**, **VST3-11**, **AU-4**, **AU-6**, **PERF-2**, **COMPAT-1** | [Checks left](docs/project/status.md#checks-left-before-publication) 1 to 5, 8 and 9; COMPAT-1's REAPER project saved with 0.22.87 | jrp's Mac session; after 1.0, apart from what each preview's short smoke test covers (jrp, 5 December 2026) |
| **PERF-2**, after its session | The CPU indication beside the Latency menu | Check 9 |
| **VST3-12**, **HOST-4** | The Windows window in hosts and a screen reader; Equalizer APO on a real device | A Windows tester or device |
| **LV2-4** | Desktop LV2 hosts and PipeWire on a real sound card | A Linux tester |
| **HOST-8** | Ardour 9.0's abort as `new_session` exits | A fixed Ardour on `ubuntu-latest` |
| **CFG-1**, then **CFG-2** | Other `.cfg` readers, then importing and exporting their formats | Access to Roon, JRiver or Audiolense workflows |
| **VST3-5**, **PLUG-11** | Optimisation | A workload that needs it; PERF-3's [measurements](docs/develop/fft-measurements.md#supported-workloads) showed none, though VST3-5 may for 60 s and large 96 kHz multichannel filters |
| **VST3-13**, **VST3-2**, **VST3-6**, **HOST-2**, **LV2-3**, **LV2-6**, **DIAG-9**, **PLUG-43** | The Linux window, switching filters from the host, replacing the old VST2 plug-in, CLAP, named LV2 layouts, an LV2 window, numbers in the user's locale, holding a refused filter beside the one that plays | A stated user need |
| **IO-1** | Large files | A reproducible defect or a user need |
| **HOST-17** | What `native.journeys` cannot reach of five host checks drawn from what reverb users report: deadlines while a full-history 30 s filter plays at 64 and 128 frames, a host's exported tail, and a boosting impulse against the gain the window recommends | jrp's Mac session, after the checks left, or a machine the load-timing tests qualify |
| **PERF-29** | A quicker start for long filters in Audacity: the restore benchmark on jrp's Mac first, then shared prepared filter data, built on PERF-35's sharing within one engine, before parallel preparation | jrp's Mac; a simple design, sketched for jrp first; lower priority (jrp, 27 November 2026) |
| **PLUG-76**, **PLUG-77** | The new window layout and the gap under Mix, built in PR #421: jrp's checks in REAPER (VST3) and GarageBand (the Audio Unit), screenshots of the gap under Mix, then the Windows VST3 check | jrp's Mac session; the Windows check, a Windows tester (as VST3-12) |
| **HOST-13** | More of the REAPER checks from one command, one addition per run | A REAPER finding from one of them, or a release whose changes touch them; jrp's Mac |
| **HOST-15** | The live-session helper as a script in `scripts/` | The next Mac live session that uses it |
| **CI-59** | Whether the [full CI rules](docs/develop/workflow.md#full-ci-runs) helped | The fortnight to 12 December 2026 |
| **ROBUST-17** | Logging the Audio Unit and LV2 calls that play no filter, as #573 does for VST3 | #573 (CI-87, ROBUST-16) merged |
| **CI-85** | Whether running only Linux and one Mac on ready portable pull requests (CI-84) costs more than it saves | A few weeks of pull requests under it, from 6 December 2026 |
| **PLUG-85**, **PLUG-86** | One ordering for the newest request; the status from one derivation | EDGE-1 part 1 |
| **PLUG-89** | The adapters' own flags against the shared records | EDGE-1 part 2 |
| **PLUG-87** | A simpler search for Estimated's figure | Measurements, with the performance step |
| **PLUG-83** | Its follow-ups, PLUG-84 to PLUG-89 | Each of them done or decided |

### Needs a decision

| Item | What remains | The decision |
| --- | --- | --- |
| **PLUG-20** | The VST logo in the window (optional) | Whether to show it |
| **CFG-4** | A structured configuration format such as YAML, to think about (jrp, 6 December 2026) | Whether to add one, and which |
| **CI-91** | A merge of documentation alone carrying the previous merge's run on `main` while it is still going ([CI throughput](docs/archive/reviews/2026-12-06-ci-throughput.md)) | Whether a commit on `main` may show as passed before the run it relies on has finished |
| The rest of **PLUG-25** | Marking a host rate as not yet confirmed | Whether to mark it |
| **IO-2**'s conversion | Offline resampling of an IR for a rate it was not made for, after step 4's documented route | Whether Convolver resamples |
| **REL-42** | Windows code signing and Linux packaging after 1.0, which ships unsigned Windows installers and a Linux ZIP copied by hand | Whether to sign the Windows files, and how; whether to offer a Linux package, and which |
| **PLUG-88** | Whether VST3 could be a single component ([plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md#8-vst3s-processor-and-controller)) | Whether to change the VST3 plug-in's classes and saved state, once the report shows what hosts and 1.0 projects do |

### Parked

Until REL-3, from jrp, 8 November 2026: "park any non-essential corner or
edge case robustness tests" ([decision](docs/project/decisions.md#releases)).
No existing test is removed, and a reproduced crash, lost state, unsafe
output or wrong audio reopens an item at once. Features and optimisation
not in the [order after 1.0](#order-after-10) stay parked. The FFmpeg and
Media Foundation items are parked by owner decision instead.

| Items | Note |
| --- | --- |
| **ROBUST-1**, **PLUG-29**, **HOST-6** | Robustness and lifecycle corner cases |
| **ROBUST-16** | The silent render after reopening, seen once; parked unless it is seen again (jrp, 6 December 2026) |
| **CI-87** | `vst3.adapter`'s `estimate_waits` reading the activation log on Windows; failed once in CI on 6 December 2026 and stays a recognised flake while parked (jrp, 6 December 2026) |
| **CI-32** | The most extreme numerical cases less often; dormant (jrp, 12 November 2026) |
| **PERF-16** to **PERF-19** | Profiling and measurement-only optimisations |
| **VST3-33** | The Windows window's remaining differences from macOS; what a person must check waits for a Windows tester, as VST3-12 does |
| **FFMPEG-2** to **FFMPEG-5**, **HOST-3** | A C API and FFmpeg filter; a Windows Media Foundation transform. Revisit only by jrp's decision |

## User experience and distribution

- [ ] **REL-3 — Independent walkthrough of an exact preview.** Someone who
  wrote neither the code nor the guides follows the REL-2 journeys on their own
  machine with the newest package published when they start, using only its
  documentation. **Done when** the record gives the tester, release tag,
  package filename and SHA-256, system and host,
  and for each step whether it worked, where they hesitated and what needed
  help; and each finding has fixed the guides or the product, with the
  affected steps repeated.
- [ ] **REL-4 — Make the preview findable.** The
  [steps after publishing](docs/develop/releasing.md#after-publishing-make-it-findable)
  at each preview, and for 0.13.12, which added LV2, the community posts and
  the LV2 list proposal those steps name. Recurs with each preview.
- [ ] **REL-42 — Decide Windows signing and Linux packaging after 1.0.**
  1.0 ships unsigned Windows installers, so Windows shows a SmartScreen
  warning, and a Linux ZIP whose plug-ins are copied by hand; jrp's decision
  of 26 November 2026 covers 1.0 only
  ([decisions](docs/project/decisions.md#releases)). Starting points for
  Windows: Microsoft's Artifact Signing (formerly Trusted Signing), open
  to individuals only in some countries, and the SignPath Foundation's
  free signing for open-source projects; `git show
  f4519022c:scripts/release/sign-windows.ps1` is the historical script.
  For Linux: a `.deb`, a Flatpak extension for plug-in hosts, or the ZIP as
  now. **Done when** jrp has chosen for each platform, recorded as a
  decision, with any build work filed as its own item; or both are recorded
  as out of scope until users ask.
- [ ] **HOST-1 — Named host matrix.** REAPER and Audacity on jrp's Mac
  ([checks left](docs/project/status.md#checks-left-before-publication) 1 to
  4) on the published 1.0.0's files, with REAPER step 11's check that a file
  chosen in the window adds no undo entry (from VST3-17), then Windows hosts. **Done when**
  each check passes or jrp narrows it, recorded as
  [every report](docs/develop/host-testing.md#every-report) asks.
- [ ] **HOST-2 — Additional formats.** CLAP, only on request: every CLAP
  host found also loads VST3. **Done when** a CLAP adapter passes the PLUG-2
  harness and the lifecycle tests.
- [ ] **HOST-3 — Windows Media Foundation transform (parked).** Name the
  target users first; for system-wide correction the Equalizer APO export
  is cheaper ([plan](docs/project/plans/2026-10-21-media-foundation-transform.md)).
- [ ] **HOST-4 — System-wide filtering through Equalizer APO.** The manual
  check on a real Windows device in the
  [guide](docs/develop/testing.md#equalizer-apo-export-tests). **Done when**
  its result is recorded there.
- [ ] **HOST-6 — Explain an Ardour export 16 frames early.** Seen once in
  about 300 local runs on 6 November 2026. **Done when** a kept session
  (`CONVOLVER_ARDOUR_KEEP`) shows whether Ardour or Convolver moved it.
- [ ] **HOST-8 — Ardour 9.0's abort as `new_session` exits.**
  `known_new_session_abort()` in `tests/plugins/ardour_tests.py` accepts it on
  9.0 only; jrp may report it upstream. **Done when** the Ardour on
  `ubuntu-latest` no longer aborts and the test stops accepting it.
- [ ] **HOST-13 — More of the REAPER checks from one command.** What
  HOST-11's [script](docs/develop/host-testing.md#reaper-from-one-command)
  does not cover yet: the other packaged presets, a refused preset with
  Latency and the filter kept, the wrong host rate, a Latency change with
  its render in time, and the Audio Unit in REAPER. **Worth doing when** a
  REAPER finding comes from one of these, as the refused preset that reset
  Latency to 0 in jrp's live session of 22 November 2026 did, or before a
  release whose changes touch them; one addition per run on jrp's Mac.
- [ ] **HOST-15 — The live-session helper in the repository.** The Mac
  live sessions use a shell helper kept outside the repository: it installs
  a build, makes test audio and filters plain on the level meters, compares
  host exports and bundles the evidence. **Worth doing when** the next live
  session uses it and shows which steps still earn their place (jrp,
  28 November 2026). **Done when** those steps are a script in `scripts/`
  with a test, without the installer for the old 0.14.0 baseline, reusing
  the repository's audio generators where they fit; the kit used in earlier
  sessions stays as it was.
- [ ] **HOST-17 — Host checks from what reverb users report.** Five
  difficulties that user reports and vendor guidance repeat (jrp's review of
  0.22.17, 29 November 2026; the sources are in the pull request that added
  this item), the most common journeys first. Since 1 December 2026 `native.journeys`
  ([native production tests](docs/develop/testing.md#native-production-tests))
  checks, through the layer every format shares, the output of all five: a
  30 s filter's whole tail at 64 and 128-frame callbacks and after a
  replacement; which entry of a list plays after a rate change and after
  reopening; Estimated beside Clip-safe either side of its estimate; a
  moved IR library; and routing. The load-timing tests' `--small-blocks`
  time callbacks at those buffers while the 30 s filter loads, outside CI
  ([load timing](docs/develop/load-timing.md)). No defect was found.
  **Remains:** (1) callback deadlines, not average CPU, while a
  full-history 30 s filter plays at 64 and 128 frames, which needs a
  machine the load-timing tests qualify (for example `--small-blocks
  --warm` in the [responsiveness qualification](docs/develop/releasing.md#responsiveness-qualification),
  or [check 9](docs/project/status.md#checks-left-before-publication)), and a
  host's exported tail; (2) the window's entry for a list at selection,
  after a rate change and after reopening; (3) for a boosting impulse, the
  full-scale output against the gain the window recommends. Use the
  command line, HOST-11's REAPER script or the adapter tests wherever they
  reach the same behaviour. **Done when** each is tested automatically or
  recorded from a host as [every report](docs/develop/host-testing.md#every-report)
  asks, and each defect found has its own item.
- [ ] **DIAG-9 — Numbers in the user's locale.** Low priority. **Done when**
  the window shows numbers in the system locale from one formatting path,
  Status and the log stay plain, and a test covers other separators.

## Plug-ins: VST3, LV2 and AU

VST3, LV2 and AU are developed in parallel, each against its own format's
headers over `HostProcessor`, following the
[shared adapter contract](docs/develop/plugin-contract.md). Shared work,
done once for all three formats:

- [ ] **PLUG-10 — Meters.** The output peak and a clipped-sample count,
  kept as audio-thread counters and shown in each window and in Copy
  Diagnostics. **Done when** each format shows them since the last filter
  change, with an oracle-backed test and nothing new allocating or locking.
- [ ] **PLUG-11 — FFT planning in FFTW-built plug-ins (optional).** A Quick
  or Measured planning choice, only in plug-ins built with FFTW, applied
  while preparing. **Worth doing when** a workload needs it: with estimate
  plans FFTW was already cheaper than Ooura where the transforms matter
  ([measurements](docs/develop/fft-measurements.md#supported-workloads)),
  and no release ships FFTW-built plug-ins.
- [ ] **PLUG-20 — The VST logo in the window (optional).** **Done when**
  the macOS window shows the logo and notice without crowding the settings,
  and its tests cover it ([trademarks](packaging/trademarks/README.md)).
- [ ] **PLUG-25 — Say which rate the host plays at.** The rate refusal's
  advice is done (PR #210). **Remains:** whether the window marks a host
  rate as not yet confirmed (since PLUG-27 a chosen file waits instead;
  a placeholder-rate match and restored state are still judged against
  it), waiting for jrp's decision. **Done when** jrp has decided and, if
  he wants it, the marking is shown and its message tests cover it.
- [ ] **PLUG-43 — Hold a refused filter beside the one that plays.** Since
  PLUG-42, VST3 and the Audio Unit refuse a filter that does not suit the
  host only while a filter that suits it plays, and the refusal is final: a
  later start with settings that suit the refused filter keeps the playing
  one (jrp, 21 November 2026: a user who sees the refusal must be able to
  trust that restarting playback will not switch filters). Holding the
  refused filter beside the playing one, to replace it at such a start,
  keeps two filters in memory and adds a state every later change must
  remember. **Needs** a user asking for it; jrp then decides. **Done when**
  he has decided and, if he wants it, the contract and adapter tests cover
  it.
- [ ] **PLUG-45 — Built-in example presets in hosts' preset menus.**
  Identity, Echo and Repeat as Audio Unit factory presets and a VST3
  program list, generated when chosen at the host's rate and channels, so
  they always fit and need no files; Echo with three fading repeats
  0.3 s apart, as the packaged example becomes in PR #266. A chosen preset
  saves as any filter does. jrp, 21 November 2026: after the preview. **Done when** both formats offer them, host
  tests choose each and the guide describes them.
- [ ] **PLUG-29 — Keep the Recent list out of the log folder.** Save it in
  each platform's application-support folder, reading the old file once.
  **Done when** the tests cover both paths and the guide names the folder.
- [ ] **PLUG-83 — Check that each host and plug-in state is needed.** jrp,
  6 December 2026. The [plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md)
  lists every state and transition between the hosts and the adapters,
  why each exists, a first verdict and the follow-up items PLUG-84 to
  PLUG-89 in order. **Done when** each follow-up is done or decided, and
  the plan is archived.
- [ ] **PLUG-84 — Keep the request and judge it at each start.** With
  EDGE-1 part 1: a single file and restored state follow the list's
  model (kept, then judged at each start), PLUG-40's list retry goes, and
  `HostLoadCheck`'s three answers, PLUG-27's awaiting state, `HostSettling`'s
  two played flags and the `HostBinding` difference are each kept with a
  reason or removed ([plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md#2-when-the-host-counts-as-settled)).
  **Done when** the contract's state table says which stayed and why, each
  retired test names its surviving case, and jrp has decided any change
  to Status wording or to LV2's refusal.
- [ ] **PLUG-85 — One ordering for the newest request.** `HostRequest`
  numbers, `SupersededRequest`, LV2's generations, `HostProcessor`'s
  publication count and VST3's generation and stamps; remove the unused
  `HostFilter::next_request()`. **Done when** one counter serves, or the
  code says why each that stays is needed, and the adapter tests pass
  unchanged.
- [ ] **PLUG-86 — The status, log and audio side from one derivation.**
  `failure()`, `shown_failure()`, `rejection()`, `failure_shown()`, the
  fault report's `held` and `waits`, and the value passed to
  `hold_fault_signal()` after every load; LV2's status port for Mismatch.
  **Done when** they derive from `host_status_value()` and one failure
  accessor, and `native.host` `status_lines` passes unchanged.
- [ ] **PLUG-87 — A simpler search for Estimated's figure, if measurements
  allow.** One queue per plug-in binary, keyed by the filter, in place of
  a thread per instance, the cross-instance claim and the slot limit.
  **Done when** measurements show it keeps PLUG-74's and PERF-54's results
  and it is adopted, or they show it does not and the plan records why.
- [ ] **PLUG-88 — Whether VST3 could be a single component.** Which hosts
  accept a single-component VST3, what happens to 1.0 projects that saved
  a controller class and its state, and how JUCE's VST3 wrapper pairs its
  halves. **Done when** jrp has the report and has decided; a plug-in
  identity or saved state changes only by his decision.
- [ ] **PLUG-89 — The adapters' own flags against the shared records.**
  VST3's `active_`, the Audio Unit's `reset_requested_` and
  `applied_gain_mode_`, LV2's queued and settled pairs, `working` and
  `closing`, against `HostSettling` and `PlayingProcessor`. **Done when**
  duplicates are merged, each that stays says why, and the adapter tests
  pass unchanged.

LV2 (Linux first; also PipeWire system audio):

- [ ] **LV2-3 — Named layouts.** **Done when** each PLUG-4 named layout has
  an LV2 URI checked by `lv2lint` and pluginval; only when a host or user
  needs named speakers.
- [ ] **LV2-4 — User guide and host matrix.** Jalv, Carla, REAPER and
  Qtractor, and PipeWire on a desktop with a real sound card. **Done when**
  those are recorded in the [host matrix](docs/develop/host-testing.md#lv2-hosts).
- [ ] **LV2-6 — Editor report and UI (optional).** The report on the notify
  port, then an LV2 UI reusing the macOS and Windows views; only if Linux
  users need it.

AU (AUv2, macOS: Logic, GarageBand, SoundSource):

- [ ] **AU-4 — User guide and host matrix.** GarageBand, checks 5 and 8 in
  [checks left](docs/project/status.md#checks-left-before-publication), on
  1.0.0's files; other hosts on request. **Done when** they pass or jrp
  narrows them.
- [ ] **AU-6 — Editor window.** VoiceOver (check 5); the host's
  responsiveness while a long chosen filter loads; a host that runs the unit
  out of process (REAPER, or Rosetta); and from the 1 November redesign, in
  GarageBand, the typed boxes, a light rendering, a manual Mix drag and
  listening to the Latency gap. **Done when** VoiceOver passes or jrp
  narrows it, and the rest are recorded.
- [ ] **PLUG-71 — One live Latency change for every format.** VST3
  (`Processor`'s latency change in `processor.cpp`), AU (`effect.cpp`) and
  LV2 (`plugin.cpp`) each rebuild the processor for a new Latency and
  format the same log line, about 100 lines in all; one shared helper, as
  PLUG-64 made for the Gain mode, would replace them. VST3 and AU also
  duplicate the published tail and the reload of a chosen file or waiting
  list, and VST3 holds its control lock across the file read in
  `load_file()` where AU releases it. After 1.0 (pre-1.0 review of 0.19.21,
  §3.2). **Done when** one helper serves all three formats, the log line is
  the same in each, and the adapter tests pass unchanged.
- [ ] **PLUG-72 — `HostFilter`'s state as one value.** Its state is read
  from 14 flags and optionals through eight derived predicates
  (`plays_suiting`, `kept_unsuited`, `waits_for_settings`, `awaiting`,
  `waiting`, `failure_shown`, `failure`, `shown_failure`). One explicit
  state (empty, failed first load, or loaded and playing, kept unsuited or
  failed to activate) and a separate fault record would make impossible
  states unrepresentable, and is free to change once `host.hpp` is no
  longer installed (jrp's decision before 1.0). After 1.0 (§3.4). **Done
  when** the predicates read one state value and the host and adapter tests
  pass unchanged.
- [ ] **PLUG-76 — Choose Filter under the filter's facts, messages only when
  there is something to say.** Built in PR #421 as jrp chose on 29 November
  2026 ([decision](docs/project/decisions.md#plug-in-behaviour);
  [Convolver's window](docs/use/plugins.md#convolvers-window)). **Remains:**
  jrp's checks, with the window near the bottom of a laptop display and the
  recovery done from the keyboard. **Done when** in REAPER (VST3),
  GarageBand (the Audio Unit) and the Windows VST3 the sequence (load a valid filter, refuse a
  replacement, load a valid filter again) keeps the name and Choose Filter
  in place, says what is actually audible after the refusal and leaves no
  empty space on recovery; ordinary stereo bypass shows no message; and a
  2-in/6-out crossover's bypass says the outputs are silent; and the host
  makes room for the taller window after a refusal, Choose Filter keeps
  usable focus and the controls below it stay reachable.
- [ ] **PLUG-77 — The gap under Mix in the macOS window.** Built in PR #421:
  12 pt after Mix while its note is hidden, 4 pt above the note when shown.
  **Remains:** jrp's check. **Done when** a screenshot of each on jrp's Mac
  shows it.
- [ ] **LV2-10 — The shared handover in LV2.** LV2 hand-rolls its
  processor handover (`host`, `retiring`, `handover`, `playing` in
  `plugin.cpp`) where VST3 and AU share `PlayingProcessor`; using
  `PlayingProcessor<HostProcessor, 1>` would remove about 40 lines of
  concurrency code and guard against a host that overlaps `deactivate()` or
  `cleanup()` with `run()`. After 1.0 (§3.3). **Done when** LV2 uses it and
  the LV2 lifecycle, adapter and sanitizer tests pass.

## FFmpeg integration

Parked by jrp: a patched FFmpeg tree adds uncomfortable coupling, and the
pipe is tested (FFMPEG-1). If revisited, prefer the pipe, a filter accepted
upstream, or state support in FFmpeg's `lv2` filter
([plan](docs/project/plans/2026-10-21-ffmpeg-filter.md)).

- [ ] **FFMPEG-2 — C API.** A C99 header over `HostProcessor` and the
  configuration loader, with C-only tests matching `Engine`.
- [ ] **FFMPEG-3 — Out-of-tree `convolver` filter.** A patch series against a
  pinned FFmpeg release, with a CI job comparing it with the CLI.
- [ ] **FFMPEG-4 — Reverb support.** A latency-aligned dry/wet mix and filter
  gain in the filter.
- [ ] **FFMPEG-5 — Upstream decision.** Whether to submit the filter, once
  FFMPEG-3 has users.

## Compatibility and robustness

- [ ] **ROBUST-16 — A silent render after reopening, once.** In jrp's
  smoke test of the signed 1.0.0 (6 December 2026,
  [record](docs/archive/reviews/2026-12-06-release-evidence-1.0.0.md)), the first of
  four `reaper_check.py` runs with the Apple silicon VST3 rendered the
  reopened project as exact zeros, though Status read "Filter loaded" on
  reopening and while playing, and Convolver's log and saved state matched
  the passing runs'; the run overlapped `auval` in another process.
  Zeros rather than the dry signal point at the plug-in holding back its
  output, or at REAPER feeding it nothing. **Done when** a cause is found
  and fixed with a regression test, or `reaper_check.py`, recording the
  meter during the reopened playback, has passed repeated runs under the
  same load and jrp closes it. Parked unless it is seen again (jrp,
  6 December 2026).
- [ ] **CFG-1 — Verify other readers.** Run redistributable fixtures in
  Roon, JRiver or Audiolense workflows and record the subsets they accept
  ([compatibility](docs/use/other-programs.md)). The other direction counts
  too (external review, 4 December 2026): one Audiolense or JRiver user's
  own `.cfg`, rendered by Convolver and compared with the channel routing
  its owner expects, shows whether the two programs agree.
- [ ] **CFG-2 — Configurations from and for other programs.** Import
  Equalizer APO, CamillaDSP and BruteFIR configurations, export to
  CamillaDSP, each refusing what it cannot represent; after CFG-1.
- [ ] **CFG-4 — Consider a structured configuration format.** Think
  about YAML or another structured format for configurations, beside or in
  place of the `.cfg` text format (jrp, 6 December 2026). Any choice must
  keep reading existing `.cfg` files and lists unchanged, since Roon,
  JRiver and Audiolense use them
  ([configuration files](docs/use/configuration.md)), stay within the
  UTF-8-only decision for configurations
  ([decisions](docs/project/decisions.md#configuration-and-sound)), and
  needs jrp's decision before any syntax changes. After 1.0. **Done when**
  jrp has chosen whether to add one, and which, from a short comparison of
  the candidates against the current format.
- [ ] **COMPAT-1 — Files from released builds.** Fifteen previews' and
  1.0.0's files are kept and checked, with the LV2 and Audio Unit state of
  0.14.0, 0.18.29, 0.19.21, 0.22.10, 0.22.27, 0.22.33, 0.22.41, 0.22.68,
  0.22.79, 0.22.87, 0.23.2 and 1.0.0
  ([upgrade tests](tests/upgrade/README.md)).
  **Remains:** a REAPER project saved with 0.22.87. **Done when** it is kept
  and checked.
- [ ] **IO-1 — Large files.** **Done when** each container's 4 GiB boundary
  and pipes beyond it have a test; only for a defect or a user need.
- [ ] **IO-2 — The rate-mismatch workflow, and offline IR resampling.** A
  documented route for an IR at one rate and a host at another. **Done
  when** that route is documented and any conversion is an explicit
  operation tested for gain, delay, length and metadata, with a mismatch
  still refused by default; jrp decides whether Convolver resamples
  ([edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#1-a-filter-for-every-sample-rate)).
- [ ] **ROBUST-17 — Name the Audio Unit and LV2 calls that play no
  filter.** The Audio Unit's `Render` returns an error to the host, with no
  log line and no change to Status, when it has no processor
  (`kAudioUnitErr_Uninitialized`), when its input is not connected
  (`kAudioUnitErr_NoConnection`), when pulling the input fails (the
  host's error passed on) and when a buffer list is missing or holds more
  than 8 channels (`kAudio_ParamError`); the Audio Unit SDK's own
  refusals before `Render`, such as more frames than the slice allows
  (`kAudioUnitErr_TooManyFramesToProcess`), are not logged either. The LV2
  plug-in's `run()` never refuses: it writes zeros without a log line when
  no processor exists, because activation could not build even the
  unfiltered one or because the host runs it before activating or after
  deactivating it. A block the processor refuses counts a fault, which
  Status shows, in both formats. These are the counterparts of the calls
  #573 logs for VST3, where a refused call also shows Audio fault (jrp,
  6 December 2026). **Done when** each is counted on the audio thread
  and logged off it, as #573 does, with `au.adapter` and `lv2.adapter`
  cases for each; the SDK's refusals where the adapter can see them; and
  jrp has said whether a refused call shows Audio fault in these formats
  too.
- [ ] **ROBUST-1 — Longer fuzz and transition stress.** Worst callback
  times under repeated filter changes, with found inputs kept as
  regressions.

## VST3 SDK features not yet used

Candidates from the [VST3 API audit](docs/review-2026-10/vst3-api-audit-2026-10-23.md)
(SDK 3.8.1); adopt each only with adapter, validator and pluginval tests.
MIDI, transport, track-information and side-chain interfaces are not
relevant to a convolver unless the product changes.

- [ ] **VST3-2 — Switch filters from the host without an editor.** A
  program list (`IUnitInfo`, `IProgramListData`) over a configuration
  list's entries, switched with the usual crossfade.
- [ ] **VST3-5 — Progress for slow filter preparation.** `IProgress` or a
  worker. **Worth doing when** the load-timing tests, run with 60 s or large
  96 kHz multichannel filters, show `setState` holding a host's thread over
  its limit: preparing those took up to 0.2 s on shared machines
  ([measurements](docs/develop/fft-measurements.md#supported-workloads)).
- [ ] **VST3-6 — Replacing the old VST2 plug-in.** Only with a migration
  requirement: declare `'Conv'` as compatible and convert old state and
  Gain's mapping.
- [ ] **VST3-11 — Editor window on macOS.** The window's steps in REAPER and
  Audacity, keyboard isolation and VoiceOver (checks 1 and 4). **Done
  when** they pass or jrp narrows them.
- [ ] **VST3-12 — Editor window on Windows.** **Done when** a tester has
  used it in REAPER ([steps](docs/develop/host-testing.md#the-windows-window-in-a-host)),
  another Windows host and a screen reader, and the
  release notes drop the limitation.
- [ ] **VST3-33 — The Windows window level with macOS.** The running list
  of its remaining differences, most useful first (parity check of
  28 November 2026): a person has not yet checked its focus, tooltips and
  trackbar click in a real host
  ([steps](docs/develop/host-testing.md#the-windows-window-in-a-host); CI's
  window messages are not evidence for them, jrp, 28 November 2026), nor
  what Narrator and NVDA announce for the Gain and Mix trackbars on focus
  and after an arrow key (step 9 of those steps; CI checks the values UI
  Automation gives them); no
  tooltips on Reload, Reload When the File Changes or the recent files
  (Win32 menus take none); Cause and Fix are plain lines, not in the label
  column with Fix in bold (needs a rich edit control); a dot or ring, not a
  symbol for each status; no document symbol before the name. **Done when**
  each is fixed or jrp accepts it; host testing stays with VST3-12.
- [ ] **VST3-13 — Editor window on Linux.** A VSTGUI window driven by the
  host's `IRunLoop`, when Linux VST3 users ask
  ([windows plan](docs/project/plans/2026-11-10-windows-linux-plugin-windows.md)).

## FFT libraries and performance

- [ ] **PERF-2 — Inverse-transform sharing or nonuniform partitions.** The
  non-uniform engine shipped in 0.13.2. **Remains:** check 9's session and
  the CPU indication beside the Latency menu
  ([measurements](docs/develop/fft-measurements.md#the-non-uniform-engine));
  the block sizes were measured on Apple silicon on 29 November 2026 and on
  the x86-64 runners on 1 December 2026, and the largest block is 16,384
  frames since PERF-49.
- [ ] **PERF-29 — A quicker start for long filters in Audacity.** Audacity 4
  makes a fresh plug-in pair at every Play, so the filter is prepared from
  scratch each time: a 120 s filter adds 0.40 s from Play to first sound on
  jrp's Mac, and on a Linux cloud machine preparing it (the forward
  transforms of every partition) cost more than restoring and saving its
  state together ([PERF-22's
  measurements](docs/develop/load-timing.md#a-hosts-playback-start)).
  First run `convolver_vst3_restore_benchmark` on jrp's Mac, since the split
  there is not known. If preparation dominates there too, investigate
  sharing immutable prepared filter data between instances before spreading
  the transforms over cores (jrp, 27 November 2026): sharing removes the
  repeated work, while parallel preparation still does every transform at
  every Play. The deciding question is whether prepared data can outlive an
  instance under a bounded memory policy while each instance keeps its own
  convolution history. Build on PERF-35's sharing within one engine, or
  build that first step here if PERF-29 comes first, and share PERF-43's FFT
  tables under the same design: key shared data by coefficient content and
  the preparation settings that shape it (FFT backend, rate, partition
  layout), let simultaneous loads of one filter share one preparation, as
  PERF-47's figure cache and PLUG-74's shared search already do for gain
  figures, and bound the memory kept. Channel histories, scratch, overlap,
  smoothers, bypass and old tails stay private to each instance, and lookup,
  allocation and the last release happen off the audio thread. Instances
  share only within one process, so hosts that run each plug-in in its own
  process gain nothing. Measure project-open time, peak memory and callback
  p99 with four identical and four different filters, and compare exports
  after replacing one of the four. jrp's core benchmark of 29 November 2026
  gives the baseline: four stereo engines with the same 10 s filter at 48
  kHz and 128-frame callbacks on an Apple M5 Max held 62.6 MiB of prepared
  buffers, took 15.6 ms to prepare one after another and 5.4 ms at once, and
  finished every callback within the 2,667 µs period of a 128-frame
  callback, each output bit-identical to one instance's. Lower priority, and
  only with a simple design, sketched for jrp first. **Done when** the
  benchmark and jrp's Audacity test show the gain, output is bit-identical,
  and the VST3 adapter and load-timing tests still pass.
- [ ] **PERF-16 — Loading stages timed inside the plug-in.** Split a load's
  hold into its stages outside the audio path, so a failed run names the
  stage, and report the time from choosing a filter until it is fully
  heard (preparation plus the crossfade) beside the host-thread limits.
- [ ] **PERF-17 — Platform audio scheduling in the measurement host.**
  Audio workgroups on macOS and MMCSS on Windows, in the test host only.
- [ ] **PERF-18 — Performance regressions measured apart from CI.**
  Interleaved base and head runs on one machine, with every result kept.
- [ ] **PERF-7 — One input check on the plug-in audio path.** A private
  planar entry point for `HostProcessor` that drops the second scan, two
  transposes and the `try`, with bit-identical output. The pre-1.0 review of
  0.19.21 (§4.3) adds: in the steady state, over 99.9% of callbacks,
  `HostProcessor::process` still runs its per-sample ramp loop, widens
  samples to double to check them and stores the dry signal interleaved,
  and the engine scans the input again for finite and zero samples. The
  resource audit of 29 November 2026 adds two (a third, the fixed-size
  scratch, became PERF-56): when every input pointer is null (the Audio
  Unit's `Render` turns the host's
  `kAudioUnitRenderAction_OutputIsSilence` into null inputs), give the
  engine an empty input span, which it already takes as silence, so neither
  scan runs (VST3 keeps reading input the host flags silent, by VST3-8's
  design); and note while mixing whether each output is silent, so
  the VST3 adapter's scan of every output sample on every callback
  (`mark_silence` in `plugins/vst3/processor.cpp`) can go. After 1.0.
- [ ] **PERF-19 — Copies of whole configurations on the control side.**
  Remove a copy only where a profiler shows it in preparation time or peak
  memory.
- [ ] **PERF-8 — Split spectra straight from the FFT.** Skip the
  interleave and deinterleave kernels where the backend works in split form,
  within the divergence gates. The pre-1.0 review of 0.19.21 (§4.1) found
  both plug-in backends pay for it: Accelerate's `vDSP_fft_zrip` is already
  split, yet `forward()` interleaves and the engine splits again (and the
  reverse on `inverse()`), and Ooura also copies the time block into its
  work buffer on every `forward()`; PFFFT, the Linux and Windows plug-ins'
  FFT since FFT-2, reorders its output inside its ordered transform before
  the engine splits it. Split `forward`/`inverse` entry points on
  the internal `RealFft` would remove two passes per transform. After 1.0.
- [ ] **PERF-34 — Accumulate in cache-sized tiles.** `accumulate()`
  (`portable/kernels.inc`) sweeps every bin of each partition: at a
  16,384-frame block its sums spill a typical L1 data cache, and offline at
  65,536 frames a 30 s filter streams about 22 MiB of accumulator traffic per
  path per block. Tiles of 512 to 1,024 bins keep the sums in cache with
  the same order of additions. The audit of 26 November 2026 found
  register-blocking faster only below about 1,025 bins, so measure first.
  After 1.0 (§4.2). **Done when** a measured gain, bit-identical output and
  the kernel divergence tests. The resource audit of 29 November 2026
  found that at the default Latency 0 every block larger than the first
  size is spread (`portable/partitions.cpp`): since PERF-60, `advance()`
  (`portable/engine.cpp`) calls `accumulate()` once for each run of
  partitions due at a 64-frame boundary, usually a few. Tiling inside
  `accumulate()` reaches those runs too, but each is short, so it helps the
  offline engine and larger Latency settings most; measure the spread
  blocks on their own.
- [ ] **PERF-35 — One spectrum for a mono filter on each channel.** A mono
  filter played on each channel (`on_each_channel`) is copied once per
  channel, so the engine prepares and streams 2 identical spectra in stereo
  and 8 in 7.1. A 30 s mono filter at 48 kHz on 1, 2 and 8 channels took
  5.2, 9.3 and 31.0 ms to prepare and held 22.7, 44.9 and 178.0 MiB of float
  buffers (Apple M5 Max, Release, Accelerate; the engine's buffers only,
  without the configuration's expansion, allocator overhead or FFT plans;
  jrp's review of 0.22.17, 29 November 2026). Prepare the immutable taps and
  partition spectra once and share them, starting with this case: a
  1-in/1-out filter on a track of equal width already says the coefficients
  are identical, unlike per-speaker correction or four-path true stereo.
  Each input keeps its own history, scratch, overlap and convolution work.
  This sharing is the first step of PERF-29's sharing across instances. Also
  skip the delay line where the delay is zero. Benchmark one shared response
  beside genuinely different responses on 1, 2 and 8 channels, recording
  preparation time, prepared memory and callback median and p99, and compare
  every channel's output with today's bit for bit. After 1.0 (§4.4). **Done
  when** preparation time and filter memory for such filters fall by about
  the channel count, output is bit-identical, and the engine and host tests
  pass.
- [ ] **PERF-50 — Free a replaced filter's engine soon after its crossfade.**
  After a live replacement or watched-file reload, the replaced engine
  stays allocated until the host saves state or another filter loads.
  On 29 November 2026, an Apple M5 Max running the 0.22.17 Release libraries
  replaced one 30 s stereo filter with another at 48 kHz, with zero latency
  and 4,096-frame callbacks. After the replacement warmed up,
  `HostProcessor::collect()` reduced live heap from 102.01 to 56.60 MiB
  with PFFFT (45.41 MiB reclaimed) and from 105.60 to 58.39 MiB with
  Accelerate (47.21 MiB reclaimed). The process footprint stayed about
  the same immediately after collection. #424 freed it after the 5.3 ms crossfade,
  but it was reverted before the first signed preview: LV2's collect
  request, queued from `run()`, was often still queued when a host that
  drops its queue closed the plug-in, so `cleanup()` waited its full
  100 ms for it, and `lv2.lifecycle` timed out at 600 s in every Linux
  candidate run. A new design must not make a close wait for a request
  that only frees memory, for example by freeing in `deactivate()` and
  asking the worker only when nothing else will. A delay before asking
  is not enough: a host can stop with the request still queued (jrp, 29
  November 2026). **Done when** two acceptance tests pass: with the window
  closed and playback continuing, the old engine is freed off the audio
  thread and the replacement plays correctly; with the host stopping
  immediately after the swap and dropping queued work, closing completes
  without the 100 ms wait. Also: the engine is freed promptly in all three
  formats, and `lv2.lifecycle` takes about as long as before (9 s on the
  Linux candidate).
- [ ] **PERF-55 — Smoother callbacks at small buffers.** The engine spreads
  each large block's work over the 64-frame boundaries of its slack
  (`Engine::Impl::advance()` in `portable/engine.cpp`), but its units
  cannot be split: a forward transform, one partition's multiply-add, a
  path's inverse transform. A block with few partitions therefore does its
  transforms as lumps, and the last boundary of every spread block size
  falls on the same callback, the one before each largest-block boundary,
  each with an inverse transform, because the last unit of a block runs
  only on its last boundary. Hosts start and reset instances together, so
  their lumps coincide too. On a Linux cloud machine on 28 November 2026
  (Ooura, Latency 0, 64-frame callbacks) the costliest callback position
  was 4.3 times the mean for a 65,536-tap stereo correction and 4.4 times
  for a 30 s stereo reverb, and 32 correction instances on one thread had
  a p99 callback of 2,400 µs against a period of 1,333 µs, or 1,040 µs with
  each instance's schedule shifted. These figures are not yet in the
  [measurements](docs/develop/fft-measurements.md), and Ooura is no longer
  a plug-in FFT, so the item measures again first. Hosts drop out on the
  peak, not the mean. A design sketch for jrp first: choosing the boundary
  for each forward transform and multiply-add is bit-identical, since they
  never touch the output rings, as long as every inverse transform keeps
  its boundary and its place in `boundary()`'s order and each path's
  multiply-adds still follow the previous path's inverse (a block size
  has one accumulator); that cannot move the inverse transforms that share
  the callback, the largest part of the peak. Finishing each block size's
  work a different number of boundaries early, or shifting each instance's
  schedule, can change the order of additions to the output, so output
  can change by float rounding and the PLUG-2 comparison of plug-in and command line needs an
  offset of 0 or a tolerance (jrp decides). Measure with PFFFT and
  Accelerate, the plug-ins' FFTs now. From the resource audit of 29
  November 2026, which confirmed the performance-wins finding of the day
  before. **Done when** the p99 and longest callback of the supported
  workloads at 64-frame callbacks fall by a measured amount, for one
  instance and for many, with output bit-identical or within
  `native.kernel_divergence`'s bound as jrp chose, and the oracle tests
  passing.

### Kernel rounding

Guidance, not an item (jrp, 5 November 2026): when
[`kernels.inc`](portable/kernels.inc) next changes, try whether ordinary
compiler arithmetic can replace its special rounding while staying within
the oracle and `native.kernel_divergence` bounds and the performance
targets. The AVX2 kernels stay; routing, gain, delay and scaling stay exact;
nothing changes before then. The reasoning is in the
[archived text](docs/archive/todo/2026-11-20-open-item-history.md#kernel-rounding).

### Loading responsiveness

The first preview's loading gate, met by REL-6 for the 0.12.5 source; how it
was set and the measurements behind it are in the
[archived text](docs/archive/todo/2026-11-20-open-item-history.md#loading-responsiveness),
the test in [load timing](docs/develop/load-timing.md) and the procedure in
[responsiveness qualification](docs/develop/releasing.md#responsiveness-qualification).

## Edges over other convolvers

jrp's goal: be better than the leading reverbs that play impulse responses
and the room-correction convolvers. The
[edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md)
holds the comparison, ranking, rationale and measurements. Each item starts
only after the plan's
[gate](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#before-an-item-starts)
and the owner's decision its row names, and keeps its
[non-negotiables](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#non-negotiables).

- [ ] **EDGE-1 — Choose a filter list once for the host's rates and channels.**
  Today the plug-in selects and saves one entry. Choose the original list
  again if the track needs another entry. The main feature after 1.0
  (jrp, 6 December 2026), in steps 3 and 4 of the
  [order after 1.0](#order-after-10), for native-rate playlists and tracks
  whose input or output counts change.
  **Done when** one saved project plays the matching entries after rate and
  channel changes and after reopening without the source files, with the
  window closed. A host rate restart begins with the matching entry. A live
  replacement on compatible buses keeps the existing crossfade. The window
  and Copy Diagnostics name what plays. When nothing fits, keep the list
  and say what is audible and which format would work. A refused import
  leaves the previous filter in place. The [plan](docs/project/plans/2026-12-05-edge-1-portable-filter-lists.md)
  covers the current journey test and the saved format still to review.
  With no match and a crossover in the list, even plug-in bypass stays
  silent. Explain why and give a matching rate and channel setup. Effort M.
- [ ] **EDGE-2 — Show what a filter does.** **Done when** `--inspect --json`
  and the library report each path's magnitude, phase, group delay and
  decay, checked independently, and the macOS window plots them. Effort M.
- [ ] **EDGE-4 — Compare two filters, level-matched.** Suggested: prepare
  the second filter only when a comparison starts, so everyday memory stays
  as it is (a 30 s true-stereo filter took 76 MiB playing and 165 MiB while
  being replaced). **Done when** two filters are held and switched with the
  crossfade at matched loudness, within the saved-state limit if both are
  saved; needs jrp's decision on state and the
  loudness measure. Effort M.
- [ ] **EDGE-5 — Publish the workloads and the evidence.** **Done when**
  the guides state PERF-3's workloads beside other convolvers and a
  `docs/use/` page shows a `--compare` null test, with jrp's approval of the
  claims; after PERF-3. Effort S.
- [ ] **EDGE-6 — A reverb's pre-delay, start, length and fades.** **Done
  when** they shape the filter as it loads, match an independent
  computation and leave the output unchanged at their defaults; needs jrp's
  decision on parameter IDs. Effort M.
- [ ] **EDGE-7 — Decay and damping.** Per-band decay reshaping, only after
  EDGE-6 is in use and jrp decides. Effort L.
- [ ] **EDGE-8 — Immersive layouts beyond 8 channels.** **Done when**
  7.1.4, 9.1.6 or up to 16 × 16 load in the plug-ins with existing
  identities and sessions kept. Effort M to L.
- [ ] **EDGE-9 — Delays finer than a sample.** **Done when** an opt-in
  fractional delay is baked into the filter, its cost, bandwidth and error
  stated and tested independently; `.cfg` delays stay whole samples.
  Effort S to M.
- [ ] **EDGE-10 — Sound-aware and platform-aware optimisation.** A
  [catalogue](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#sound-aware-and-platform-aware-optimisation),
  investigated one candidate at a time when a measured limitation points at
  it; PERF-3's [measurements](docs/develop/fft-measurements.md#supported-workloads)
  found none in the supported workloads, only a full 7.1 matrix at 96 kHz
  beyond them. **Done when** no workload users need is out of reach, or
  each one tried is adopted as its own item or stopped with its numbers.
- [ ] **EDGE-11 — Savings in today's engine.** Idling after the tail is in
  (PR #209). **Remains:** the plan's
  [other candidates](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#2-savings-in-todays-engine),
  each only when a workload users need falls short (PERF-3 found only a full
  7.1 matrix at 96 kHz, which the shared-mix candidates target), and Apple
  silicon measurements. **Done when** no workload users need falls short,
  or each one tried is kept or stopped with its numbers, the oracle tests
  passing.
- [ ] **EDGE-12 — Filters larger than the saved-state limit.** **Done
  when** a plug-in saves and restores a filter over 64 MiB through the
  storage jrp chooses, and refuses clearly when it is missing or changed.
  A smaller encoding would also help every saved project and let larger
  filters fit (resource audit of 29 November 2026): saved state holds each
  impulse as 32-bit floats, so a 16- or 24-bit IR saves at twice or four
  thirds of its file's sample data, and an XML property list such as an
  `.aupreset` adds base64's third. Samples stored at the narrowest width
  that holds them exactly, or losslessly compressed, restore bit for bit;
  a state-format change, so jrp's decision. Effort M.
- [ ] **EDGE-13 — Report a filter's own delay, as an option.** **Done
  when** an opt-in delay, given or verified across paths, is added to the
  reported latency with the dry signal delayed to match, tested as the
  [plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#5-report-a-filters-own-delay)
  proposes;
  needs jrp's decision. Effort S to M.
- [ ] **EDGE-14 — Match the loudness of a reverb response, as an option.**
  **Done when** an option, off by default, applies one fixed gain computed
  at load, the same at every rate, and a `.cfg` always plays as designed
  ([plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#automatic-gain));
  needs jrp's decision on its ID and saving. Effort S to M.
- [ ] **EDGE-15 — Optional output safety ceiling.** **Done when** an
  opt-in ceiling lets no sample above it leave, output below it is
  bit-identical and nothing new allocates or locks; needs jrp's decisions
  on the action, per output or global, and saving. Waits for REL-3.
  Effort S to M.

## Developer tooling

- [ ] **CI-32 — Run the most extreme numerical cases less often.** Dormant:
  moving `native.kernel_divergence`'s largest cases would shorten no job
  today. **Worth doing when** one of them sets a job's run time. **Done
  when** they run less often with their evidence kept and the everyday gates
  unchanged.

- [ ] **CI-59 — Check whether the full CI rules helped.** **Done when**
  the macOS runner-minutes spent on cancelled full runs of pull requests in
  the fortnight from 28 November 2026 are compared with those of 21 to
  28 November (since CI-54, before which drafts ran the full matrix too), and
  jrp has the result to keep, change or drop the
  [rules](docs/develop/workflow.md#full-ci-runs). Count minutes, not red
  or cancelled entries: a superseded draft costs little, a nearly finished
  macOS matrix a lot. The [5 December queue and run time baseline](docs/archive/reviews/2026-12-05-ci-queue-and-run-times.md) records feedback time on five release PRs.

- [ ] **CI-85 — Check what the portable pull request scope saves.** Since
  CI-84 (6 December 2026) a ready pull request that changes only portable
  code runs the Linux jobs and the Apple silicon VST3 job, and `main`'s
  post-merge run tests the other platforms
  ([portable code](docs/develop/ci.md#portable-code-on-a-ready-pull-request)).
  The saving of about two thirds of a pull request's macOS runner-minutes
  is an estimate. **Done when**, after a few weeks, the macOS
  runner-minutes of such pull requests are compared with those of full
  runs before CI-84, the platform failures first found on `main` after
  such a merge are counted, and jrp has the result to keep, widen or drop
  the scope.

- [ ] **CI-87 — Read the activation log reliably in `estimate_waits`.**
  `vst3 (windows-latest, AUTO)` failed once on pull request #559
  (6 December 2026, run 47595752476, a change to CI alone) with
  `FAILED estimate_waits: an activation in Estimated does not name the
  estimate it plays (" Settings: gain 10.1 dB (Estimated),"):` and nothing
  after the colon: the log text the case captured was empty, and the re-run
  passed. The case in `tests/vst3/adapter_tests.cpp` reads the plug-in log
  straight after activation with `LogSince::text()`
  (`tests/plugins/test_log.hpp`), which returns an empty string when the
  file cannot be opened at that moment, as Windows can refuse while
  another handle renames or writes it. **Done when** the cause is found
  (a refused open, or a line written later than activation), the case
  waits for or retries the read (`wait_for` in the same header polls for
  a line the plug-in writes from its own thread), the other cases that read
  a log once straight after an action are checked for the same race, and
  `vst3.adapter` passes repeatedly on the Windows runner. Parked for the
  moment (jrp, 6 December 2026).

- [ ] **CI-79 — Workflow and script steps written once.** The audit of
  0.22.80: `vst3.yml` downloads pluginval itself instead of using
  `.github/actions/pluginval`; the test-evidence, compiler-cache and SDK
  steps are repeated across workflows; the scripts repeat their `git`,
  GitHub API, step-output, hashing and version-parsing helpers;
  `reaper_check.py` holds its REAPER Lua as Python strings, out of any
  linter's reach; links into `testing.md`'s moved-sections anchors could
  point at the new pages, so the anchors can go. After 1.0. **Done when** each step has
  one home and lint and CI run as before.

- [ ] **CI-82 — Spend fewer macOS runner-minutes.** The account's five
  macOS runners, not Linux, set how long two full pull requests take: in
  the [Linux split trial](docs/archive/reviews/2026-12-05-linux-split-trial.md)
  of 5 December 2026 all five Macs were busy for most of the last macOS
  job's wait, and the baseline pair spent 95:03 of macOS time, 57:26 (60%)
  of it in the native macOS jobs and the Intel package builds. CTest took
  about 86% of each native macOS job, so profile its numerical stress
  tests first ([CI-32](#developer-tooling) is one way to act on them).
  CI-86 measured the rest on 6 December 2026: the native macOS job's
  Accelerate and FFTW builds (Debug with sanitizers) spend about 3 minutes
  each in CTest, the serial load-timing tests take 1 to 2 minutes in each
  macOS plug-in job, and the Intel candidate's Audio Unit and VST3
  lifecycle tests 5 minutes of processor time (CI-86 itself made the macOS
  PFFFT and Ooura builds Release without sanitizers, so measure from after
  it). After 1.0. **Done when** a full run spends fewer macOS
  runner-minutes, measured before and after with the same test cases, FFT
  backends and sanitizers, and coverage is unchanged.

- [ ] **CI-88 — Test Windows release packages on current and older Windows.**
  After 1.0, test the same x86 and x64 release packages on `windows-latest`
  and a representative older supported image. Choose the older image then
  (Windows Server 2022 is a candidate). **Done when** each package installs
  on both images and its plug-in loads and processes the smoke-test signal
  in a host of matching architecture. Record the exact image, Microsoft C++
  runtime version, package hash and result for each of the four cases.

- [ ] **CI-91 — Stop a documentation-only merge rerunning `main`'s
  workflows.** `scripts/ci_scope.py` compares a push to `main` with the
  newest run that passed in full, so a merge of documentation alone that
  lands while the previous merge's run is still going counts that merge's
  code as changed and runs every workflow again. Five of 25 merges did so
  on 5 and 6 December 2026, for about 150 macOS runner-minutes
  ([CI throughput](docs/archive/reviews/2026-12-06-ci-throughput.md)).
  One way: when everything changed since the first parent is documentation
  and that commit's run of the workflow is still going or passed in full,
  carry it, so that its result stands for both commits and a failure there
  still stops the next carry. That would show a commit on `main` as
  passed before the run it relies on has finished, so the design needs
  jrp's agreement first. **Done when** such a merge runs Lint alone, a
  later failure of the run it carried is visible on the carrying commit,
  a merge after a failed or cancelled run still runs in full, and
  `tests/ci_scope_tests.py` covers them.

## Documented limitations

Constraints the guides state, some deliberate. Each guide linked owns the
detail; change one only for an explicit need, with compatibility tests.

| Limitation | Open item | Owning page |
| --- | --- | --- |
| A preset from `convolver-preset`, or state moved between formats, carries the filter, not the settings | None | [Settings](docs/use/plugins.md#settings) |
| Changing the Audio Unit's or LV2's Latency while playing leaves a gap and cuts a tail | None | [Latency and tail](docs/use/plugins.md#latency-and-tail) |
| Closing LV2 in a JUCE-based host can still let queued work reach the freed instance | Upstream (JUCE) | [Format notes](docs/develop/plugin-contract.md#format-notes) |
| A host rate that is not a whole number of hertz plays silence or is refused | None | [When a filter does not fit](docs/use/plugins.md#when-a-filter-does-not-fit) |
| A WAV with unfilled sizes is read to the end of the file, so one left by an interrupted write reads as complete; one of 4 GiB or more is refused | None | [Input files](docs/use/command-line.md#input-files) |
| An input from a pipe must be WAV or AIFF and is not checked for a cut-short end; `--inspect` reads a filter from a pipe only when it is a WAV or AIFF IR file needing no default routing; a configuration from a pipe must name its files by full path | None | [Input files](docs/use/command-line.md#input-files) |
| No IR resampling or automatic channel adaptation | IO-2 | [Configuration](docs/use/configuration.md) |
| One VST3 input and output bus of 1–8 channels; no window on Linux | VST3-13, VST3-2 | [Loading a filter](docs/use/plugins.md#loading-a-filter) |
| No migration of old VST2 project state | VST3-6 | [Identities](docs/use/plugins.md#identities) |
| No device playback or clock management | None | [Concepts](docs/use/concepts.md#files-and-continuous-streams) |
| One FFT backend per binary; only FFTW has measured plans and wisdom | None | [FFT guide](docs/develop/fft-backends.md#selection-and-contract) |
| FFTW wisdom is CPU-, build- and size-sensitive and process-global | None | [Planning](docs/use/command-line.md#fftw-plan-tuning) |
| Core processing takes interleaved float buffers that must not overlap | None | [Engine API](docs/develop/library.md#engine-api) |
| Latency and filter replacement are not instantaneous | None | [Replacement](docs/develop/plugin-contract.md#replacement-and-threads) |
| Callback safety depends on the thread contract | ROBUST-1 | [Invariants](docs/develop/architecture.md#invariants-to-preserve) |
| Resource limits cap channels, paths, delays, text, IRs and state | EDGE-12 | [Core limits](docs/develop/library.md#resource-limits) |
| The configuration format is not identical across consumers | CFG-1 | [What Convolver accepts](docs/use/other-programs.md#what-convolver-accepts) |
| Path portability checks are partial | None | [Check that a configuration will travel](docs/use/other-programs.md#check-that-a-configuration-will-travel) |
| Output formats are limited; speaker labels in WAV and RF64 only; no FLAC or Ogg in the packages | IO-1 | [Output formats](docs/use/command-line.md#output-formats) |
| Output writes are not transactional | None | [Output safety](docs/use/command-line.md#output-safety) |
| Gain estimation is not a limiter | EDGE-15 | [Gain](docs/use/command-line.md#gain-and-attenuation) |
| Dither, shaping and valid bits apply to integer file output only | None | [Integer output](docs/use/command-line.md#integer-formats-dither-and-noise-shaping) |
| C++ packages are static development libraries without a stable ABI | None | [Package guide](docs/develop/library.md) |
| Source tags and configured CI do not prove a release is qualified | None | [Versioning](docs/develop/versioning.md) |
| Subnormal numbers are flushed to zero while processing on x86 (64-bit, and 32-bit with SSE2) and AArch64 | None | [Subnormal numbers](docs/develop/architecture.md#subnormal-numbers) |
| The 32-bit Windows package is VST3 for 32-bit hosts only, without the AVX2 kernels, and pluginval cannot test it | None | [32-bit Windows hosts](docs/use/install.md#32-bit-windows-hosts) |
| Finite tests do not prove all-input correctness or hard real time | ROBUST-1 | [Validation limits](docs/develop/testing.md#validation-limits-and-release-work) |
| Equalizer APO 1.4.2 drops up to three bins near half the rate for blocks not a multiple of four | Upstream | [Equalizer APO tests](docs/develop/testing.md#equalizer-apo-export-tests) |
| The historical Windows applications are not built or host-tested | None | [Historical coverage](docs/develop/testing.md#historical-coverage) |

## Done

The [archive of finished items](docs/archive/todo/README.md) holds earlier
entries, including the [99 already listed in 0.22.0](docs/archive/todo/2026-11-29-done-items.md)
and the [166 finished from 29 November to 5 December 2026](docs/archive/todo/2026-12-05-done-items.md).
Each item keeps its ID and its links to the work.

Items finished since then are listed here, newest first, one line each, until the next
move to the archive. Each line arrives in the **Done** section of its pull
request's [change fragment](changes/README.md), and the lines of items
finished since the last fold are still there
([change fragments](docs/develop/workflow.md#change-fragments)).

- [x] **CI-84 — Run fewer platforms on ready portable pull requests.**
  6 December 2026, PR #559, at jrp's decision
  ([portable code](docs/develop/ci.md#portable-code-on-a-ready-pull-request)).
- [x] **DOC-75 — Show how to add Convolver to a track in each host.**
  6 December 2026, PR #555, at jrp's request
  ([add Convolver to a track](docs/use/add-to-a-track.md)).
- [x] **REL-39 — Name the C++ inspection option for its engine latency.** 5 December 2026, PR #536 ([library guide](docs/develop/library.md#inspecting-configurations)).
- [x] **CI-81 — Build the candidates only when a guide's checked content
  changes.** 5 December 2026, PR #551, at jrp's request
  ([documentation-only pull requests](docs/develop/ci.md#documentation-only-pull-requests)).
- [x] **DOC-74 — Tell users of the 2006 Windows Convolver which plug-in to
  load.** 5 December 2026, PR #550, at jrp's request
  ([from the 2006 Windows Convolver](docs/use/install.md#from-the-2006-windows-convolver)).
- [x] **REL-40 — The systems 1.0 claims, with evidence.** 5 December 2026,
  PR #537. The [candidate minimums](docs/develop/releasing.md#candidates),
  [Intel host procedure](docs/develop/host-testing.md#intel-mac-host-under-rosetta)
  and [production gates](docs/develop/releasing.md#production-gates)
  agree. Qualification of the 1.0 candidate is pending.
- [x] **LV2-11 — Report different render lengths in the restored-state test.** 5 December 2026, PR #534 ([LV2 tests](docs/develop/plugin-testing.md#lv2-tests)).
- [x] **DOC-73 — Say what configuration lists are for.** 5 December 2026,
  PR #549, at jrp's request: mention it where the guides describe IR and `.cfg`
  files, without more prominence elsewhere
  ([paths and configuration lists](docs/use/configuration.md#paths-and-configuration-lists)).
- [x] **PLUG-82 — A focused value field shows a preset's value.** 5 December
  2026, PR #535 ([plug-in window](docs/use/plugin-window.md#what-the-window-shows)).
- [x] **PERF-66 — Stop waiting for an Estimated search slot at once.** 5 December 2026, PR #533 ([Estimated gain](docs/develop/plugin-contract.md)).
- [x] **DOC-64 — A website for the user guides at 1.0.** 5 December 2026,
  PR #542; first published from `main` the same day
  ([the user-guide website](docs/develop/documentation.md#the-user-guide-website)).
- [x] **DIAG-29 — Cause and Fix for the macOS reader and saved-state errors.**
  5 December 2026, PR #538 ([troubleshooting](docs/use/troubleshooting.md)).
- [x] **DIAG-22 — Recognise an `.aupreset` given as a filter.** 5 December
  2026, PR #538 ([presets](docs/use/presets.md#messages)).
- [x] **REL-41 — Ship the listening clip in the binary packages.** 5 December
  2026, PR #525 ([smoke test](docs/develop/host-testing.md#smoke-test-for-a-preview)).
- [x] **REL-32 — Name the package's example folder for what it holds.**
  5 December 2026, PR #525 ([where the examples are](docs/use/first-sound-in-a-host.md#where-the-examples-are)).
- [x] **DOC-67 — Start the checking guides from the installers.** 5 December
  2026, PR #525 ([check a stereo filter in a host](docs/use/check-a-stereo-filter.md#1-install-convolver)).
- [x] **DOC-72 — Mac screenshots in the user guides.** 5 December 2026,
  PR #524 ([Convolver's window](docs/use/plugin-window.md)), from jrp's
  offer of screenshots and his 0.22.87 smoke-test captures.
