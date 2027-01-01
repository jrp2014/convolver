<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Decisions

[Documentation index](../README.md) · [Status](status.md) · [TODO](../../TODO.md)

For anyone who needs to know what jrp has already decided, so the question is
not asked again. Each entry gives its date and the decision, and links to the
page that explains it and owns the details. Sections run oldest first, except
releases, newest first.

**In short:** jrp decides anything permanent or user-facing: identities, state
and preset formats, `.cfg` syntax, licences, defaults that change the sound,
shipped dependencies and publishing ([workflow](../develop/workflow.md)). When
jrp decides, the pull request records it with its date in its
[change fragment](../develop/workflow.md#change-fragments), which folding
moves here; no other page carries decision notes or their dates
([workflow](../develop/workflow.md#while-working)). Decisions not yet folded
in are in the **Decisions:** sections of the files in
[`changes/`](../../changes/README.md). A change users will notice, and every
finished TODO item, also goes in the [changelog](../../CHANGELOG.md), through
the same fragment. Changing a decision is a new decision: add an
entry and mark the old one replaced, rather than editing it. Entries that are
wholly replaced, such as the earlier baselines for the checks left, or that
were carried out and no longer guide any work, such as a preview's cut or a
version step before 1.0, move unchanged to the
[superseded decisions](../archive/releases/2026-11-20-superseded-decisions.md).

Contents: [direction](#direction) · [releases](#releases) ·
[plug-in behaviour](#plug-in-behaviour) ·
[identities and file formats](#identities-and-file-formats) ·
[configuration and sound](#configuration-and-sound) · [diagnostics](#diagnostics) ·
[licences and dependencies](#licences-and-dependencies) ·
[documentation](#documentation)

## Direction

- **21 October 2026.** Favour stability and longevity over features. See
  [Plug-in formats
  plan](../archive/plans/2026-10-21-plugin-formats.md#development-frameworks).
- **21 October 2026.** VST3, LV2 and AU are equal first priorities, developed
  in parallel. CLAP and an editor wait for a request (the editor requested 24
  October 2026). Adapters use each format's own headers, not a framework (DPF
  is the fallback if a shared editor is ever needed; the fallback replaced 24
  October 2026: native views). See [Plug-in formats
  plan](../archive/plans/2026-10-21-plugin-formats.md).
- **21 October 2026.** The FFmpeg filter is parked: the pipe covers it, and a
  built-in filter would mean maintaining a patched FFmpeg. See [FFmpeg
  plan](plans/2026-10-21-ffmpeg-filter.md).
- **21 October 2026.** Windows-native adapters (Media Foundation, APO) are
  parked. See [Media Foundation
  plan](plans/2026-10-21-media-foundation-transform.md).
- **22 October 2026.** System-wide filtering on Windows goes through Equalizer
  APO: an export from `.cfg`, with no Windows audio code of our own. See
  [Equalizer APO export](../use/equalizer-apo.md).
- **22 October 2026.** Next milestone: an independent user installs and uses
  an exact preview package by following the documentation. See
  [Status](status.md#next-milestone-an-independent-user-runs-a-preview),
  [guidance](../review-2026-10/release-readiness-guidance-2026-10-22.md).
- **23 October 2026.** jrp's first named hosts, on his Mac: REAPER and
  Audacity for VST3, GarageBand for the Audio Unit (a smoke test only).
  Replaces REAPER and Carla. See [Host
  testing](../develop/host-testing.md#first-hosts).
- **23 October 2026.** The host-facing part of DIAG-1 comes before the
  named-host smoke tests. VST3 and AU show why they are silent in a read-only
  Status parameter and write the full explanation to a Convolver log file (and
  the macOS unified log), detailed enough to send with a report. See [Plug-in
  diagnostics](../develop/plugin-diagnostics.md#status-and-log),
  [plug-ins](../use/plugin-status.md).
- **24 October 2026.** The plug-in editor uses native views with no framework:
  one AppKit view on macOS for VST3 and the Audio Unit, a Win32 view on
  Windows, the content in shared code. Replaces DPF as the fallback for a
  shared editor; VSTGUI and DPF were set aside for their lack of accessibility
  (and, for DPF, replacing our adapters). The Linux window's toolkit is chosen
  in VST3-13 (decided 25 October 2026: VSTGUI as a stop-gap). See [Plug-in
  editor plan](../archive/plans/2026-10-24-plugin-editor.md#framework-choice).
- **25 October 2026.** Plug-ins built with FFTW offer FFTW planning as an
  optional setting (Quick by default, or Measured), with a tooltip stating the
  measured gain (jrp asked for "at most 6%" if that is what was found; the
  whole-engine tests showed 2–6%, and PLUG-11 measures short filters before
  the figure is fixed); released plug-ins keep Ooura or Accelerate and no
  planning setting. Dither is not offered in the plug-ins. See [Plug-in editor
  plan](../archive/plans/2026-10-24-plugin-editor.md#settings).
- **25 October 2026.** The Linux VST3 editor window uses VSTGUI as a stop-gap
  (a BSD-3-Clause dependency of the Linux VST3 build only); macOS and Windows
  keep native views. Editor accessibility is highly desirable but not
  essential: gaps are recorded, not blocking. The window offers drag and drop,
  recent files (a per-user file beside the log) and reload on change, and does
  not save the chosen path with the project. See [Plug-in editor
  plan](../archive/plans/2026-10-24-plugin-editor.md#decisions-for-jrp).
- **24 October 2026.** Use the latest stable Clang formatting and analysis
  tools, replacing the version-18 policy. Local installation on jrp's Mac is
  deferred. CI going red on a new release is accepted: layout changes get a
  separate reformat commit, new clang-tidy findings are fixed in the code. See
  [Contributor tooling](../../CONTRIBUTING.md#formatting-and-analysis), [new
  releases](../../CONTRIBUTING.md#when-a-new-clang-or-ruff-release-turns-ci-red).
- **29 October 2026.** ruff formats and lints the maintained Python, unpinned
  like the Clang tools (the latest stable release), with 120 columns, single
  quotes and as large a rule set as is reasonable (CI-18). As with Clang, Lint
  going red on a new ruff release is accepted: layout changes get a separate
  reformat commit, and new rule findings are fixed in the code, not added to
  the ignore list. See [Python formatting and
  lint](../../CONTRIBUTING.md#python-formatting-and-lint), [new
  releases](../../CONTRIBUTING.md#when-a-new-clang-or-ruff-release-turns-ci-red).
- **1 November 2026.** Third-party GitHub Actions (now only
  `hendrikmuhs/ccache-action`) are pinned to the full commit SHA of their
  newest release, with the release in a comment, and Dependabot keeps them on
  the newest release; GitHub's own actions keep their major tags (CI-21, from
  a Skylos scan). See [GitHub Actions
  versions](../develop/ci.md#action-versions-and-dependency-caches).
- **6 November 2026.** A goal of the project: be better than the most popular
  reverb plug-ins ("Make it a goal of this project to be superior to the
  existing most popular reverb plug-ins. Identify those edges and move towards
  them"). See [Edges plan](plans/2026-11-06-edges-over-other-convolvers.md).
- **6 November 2026.** Accuracy beyond what can be heard is not a priority (no
  double-precision processing); long reverbs matter more than expected; faster
  convolution and more precise lag are to be investigated once the framework
  is more stable ("accuracy is not a priority if differences cannot be heard,
  otherwise we could use double precision FFTW", "Dealing with long reverbs
  seems to be more important than I had expected"). See [Edges
  plan](plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build).
- **6 November 2026.** The goal's "most popular reverb plug-ins" means the
  reverbs that play impulse responses and the room-correction convolvers;
  algorithmic reverbs are left out (decision card: "IR reverbs and
  convolvers"). The products the entry named were removed on 24 December
  2026 under the public neutrality rule. See [Edges
  plan](plans/2026-11-06-edges-over-other-convolvers.md).
- **6 November 2026.** Qualifying that choice: easy wins over the
  room-correction convolvers, where Convolver started, come first ("if there
  are easy wins over room correction reverbs (which is where we started)
  prioritise those"). See [Edges
  plan](plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build).
- **6 November 2026.** Optimisations take each platform's floating-point
  characteristics fully into account, as the subnormal flushing did, and use
  what is known about sound: "Optimizations that reflect that we are dealing
  with DSP and so sound characteristics are the added value that we can bring"
  (EDGE-10). See [Edges
  plan](plans/2026-11-06-edges-over-other-convolvers.md#sound-aware-and-platform-aware-optimisation).
- **7 November 2026.** Benchmark the EDGE-10 candidates (replaced 12 November
  2026, below: a candidate only when a measured limitation justifies it), and
  use OpenMP where it would not lead to cross-platform incompatibilities ("Try
  to use OpenMP where it would not lead to cross-platform incompatibilities"):
  the offline paths, optional, with a serial fallback. See
  [TODO](../../TODO.md) EDGE-10.
- **7 November 2026.** Ship `libomp` in the macOS packages only if OpenMP
  gives a meaningful gain on macOS; otherwise its annotations stay inactive
  there ("ship openmp if there are meaningful performance differences on
  macos, otherwise just make it a platform-specific annotation"). See
  [TODO](../../TODO.md) EDGE-10.
- **7 November 2026.** Make full use of each platform's built-in optimisation
  methods for this kind of work while maximising cross-platform compatibility
  ("make full use of each platform's built-in optimization methods for this
  type of workflow, while maximising the cross-platform compatibility"). See
  [Platform optimisation](../develop/architecture.md#platform-optimisation).
- **7 November 2026.** Limitations that users cite come first among the edges
  ("obviously if we can bypass limitations that users cite, we should
  prioritise them"), and platform- and chip-level micro-optimisation waits for
  the walkthroughs ("we still want to get walkthroughs going before we start
  micro optimizations at the platform or chip level"). See [Edges
  plan](plans/2026-11-06-edges-over-other-convolvers.md#limitations-users-cite).
- **7 November 2026.** An edge or PERF-2 starts only with "a reproducible
  Convolver limitation, an affected intended workflow, and a measurable
  acceptance criterion" ("Add a simple implementation gate"); optimisation
  candidates are "experiments with permission to stop", each stating "the gain
  needed to justify its maintenance cost". See [Edges plan:
  gate](plans/2026-11-06-edges-over-other-convolvers.md#before-an-item-starts),
  [experiments](plans/2026-11-06-edges-over-other-convolvers.md#sound-aware-and-platform-aware-optimisation).
- **8 November 2026.** No multi-threading inside one plug-in instance ("I
  don't want to set up a brittle, complex multi-threaded plug-in, but if there
  are simple, low-hanging big wins available, we should go for them"): hosts
  already spread tracks and instances over cores, one instance of the
  non-uniform engine needs under 2% of a core for a 30 s stereo reverb, and a
  worker thread measured no gain; the command line uses more cores by running
  several renders at once. Revisit only if a measured workload shows one
  instance needing a large share of a core. See [Threads and
  cores](../develop/architecture.md#threads-and-cores).
- **8 November 2026.** Pull requests build the plug-in distribution candidates
  only when they change what the packages are built from or hold, or when
  started by hand; `main`, the weekly run and manual runs build them every
  time (CI-34, approved by jrp to stop spending a candidate run on each
  tweak). A change to a guide in `docs/use/` builds them only when the page
  has a command the candidates run, before or after the change ("Skip unless
  runnable examples"); a page that shows an image builds them too, as only the
  packaging checks where images come from. See [When pull requests build the
  candidates](../develop/ci.md#when-pull-requests-build-the-candidates).
- **10 November 2026.** The Windows VST3 window (VST3-12) is built next, as
  the native Win32 view decided on 24 October, after the window's behaviour
  moves into shared code (PLUG-34) and the plug-in can read sound files there.
  The Linux VST3 window (VST3-13, still VSTGUI if built) waits until LV2 is in
  a Linux package and Linux VST3 users ask for a window; until then Linux
  keeps the host's controls. A change of order, not of toolkit; building waits
  for the runtime freeze to lift (jrp chose "Windows first, Linux later" on a
  decision card). See [Windows and Linux windows
  plan](plans/2026-11-10-windows-linux-plugin-windows.md#recommendation).
- **12 November 2026.** Reduce obligations before adding more (DOC-14, jrp's
  review of the backlog: "I would not turn this review into another dozen
  engineering TODOs"; host sessions first, then one consolidation pass, then
  narrow simplifications when touching those areas). EDGE-10's and EDGE-11's
  candidates are investigated only "when a measured limitation justifies it",
  not each benchmarked, replacing the 7 November row; the sample-rate edge
  starts with "the actual rate-mismatch workflow" (IO-2), where explicit
  offline conversion may be enough, and EDGE-1's multi-rate state is taken up
  only if it is not (that order replaced 23 November 2026); PERF-1, PERF-3
  and EDGE-5 are one measurement exercise;
  meters start with the output peak and clipping, with a callback-load meter
  only if hosts' CPU displays prove insufficient; distribution packages and
  macOS or Windows LV2 bundles only on request; CI-32 stays dormant. See
  [TODO](../../TODO.md#execution-priorities).
- **13 November 2026.** Reviews ask, beside "does this fix the failure?",
  "does this remove an existing special case, or add another state that every
  later change must remember?"; tests protect audio, saved state and host
  behaviour and leave internal machinery free to be replaced. The plug-ins'
  load and restore path gets one focused consolidation with fewer
  independently maintained states as its success criterion (PLUG-39), not a
  split of `host.cpp`, a command framework or a state machine (jrp's review of
  the adapters against the historical VST plug-in). See [Independent
  review](../develop/workflow.md#check), [consolidation
  plan](../archive/plans/2026-11-13-load-restore-consolidation.md).
- **18 November 2026.** Pull requests run the fuzz workflow only when they
  change what the fuzz targets are built from (their harnesses and inputs, the
  parsers, state decoder and audio reader with the code compiled in with them,
  the build configuration, the workflow); every target, `main`, manual runs
  and a new weekly run stay (CI-34's remaining steps, parked on 8 November:
  after asking to "prioritise todos that can be dealt with unattended", jrp
  chose "All five unattended items" on a decision card, CI-34's fuzz triggers
  among them). See [When pull requests run the fuzz
  targets](../develop/ci.md#when-pull-requests-run-the-fuzz-targets).
- **19 November 2026.** Pull requests that change only `tests/upgrade/`, the
  files kept from published releases and their checks, run the native and VST3
  workflows, whose `upgrade.cli` and `vst3.upgrade` read them, and not the
  Audio Unit or LV2 ones; the Audio Unit job's `upgrade.cli`, the only Release
  Accelerate run with the Xcode of `macos-15`, is left to `main` for them
  (CI-42, from jrp's audit of v0.14.0; told that this run is the only one with
  that Xcode, jrp: "sounds fine"; since CI-43, 19 November 2026, the VST3
  macOS job runs it with the same Xcode). See [Pull requests for one plug-in
  format](../develop/ci.md#pull-requests-for-one-plug-in-format).
- **23 November 2026.** EDGE-1 (a filter for every sample rate in one
  plug-in state) comes first among the edges, with IO-2's documented
  route; IO-2's offline conversion follows. A player that runs the plug-in
  at each track's own rate needs the right entry of a list at every rate,
  which no conversion can give, and should show which rate's entry plays.
  The state format still needs jrp's decision. Replaces the order of
  12 November 2026 (jrp approved the usage-review plan: "proceed"). See
  [edges plan](plans/2026-11-06-edges-over-other-convolvers.md#1-a-filter-for-every-sample-rate).
- **28 November 2026.** `workspace.sh empty-retired` keeps a retired folder
  holding the only known copy of local work (commits found nowhere else,
  files Git never saw, and logs and results copied from build folders)
  unless given `--delete-local-work`: "deleting the only known copy should
  require an explicit choice" (CI-57, CI-60). CTest's own run logs under
  `Testing/Temporary/` are copied and checked but do not hold a folder, so
  that the flag does not become routine (CI-60). See
  [maintenance scripts](../../scripts/maintenance/README.md).
- **29 November 2026.** Which users the reference-convolver identity leads
  with (mixing and reverb, room correction, or both) is not chosen: the
  edges' ranked order stays as it is "in the absence of better evidence"
  (jrp: "leave the current ranked order in the absence of better
  evidence"). See [edges plan](plans/2026-11-06-edges-over-other-convolvers.md#the-identity-these-edges-build).
- **4 December 2026.** `scripts/ci_scope.py` stays rather than being
  replaced by the workflows' path filters, and CI-78 goes ahead during the
  freeze before 1.0, measured on the same runners before and after with the
  same checks made (jrp, from the engineering audit of 0.22.80). See
  [CI triggers](../develop/ci.md#ci-triggers).
- **5 December 2026.** jrp, asking "why do we need full ci for a
  documentation change??" after one-sentence edits to `plugins.md` and
  `install.md` built every candidate package, chose to narrow the
  8 November rule now: a guide builds the candidates only when its marked
  commands or images change. See
  [when pull requests build the candidates](../develop/ci.md#when-pull-requests-build-the-candidates).
- **6 December 2026.** After the Linux split trial (pull requests #545
  and #546), jrp kept the free GitHub runners, since the Pro plan keeps
  the same five-Mac limit: "Keep the free runners. I'd change how
  Convolver schedules Mac work before adopting the Linux split." The split
  is not adopted for now. He chose two changes: count macOS demand
  from `main`, release checks and other pull requests when marking one
  ready, letting a small pull request use a spare slot while holding back
  the next five-Mac run; and, for sustained throughput, cut macOS
  runner-minutes, starting with the native numerical stress tests,
  measured with the same cases, backends and sanitizers (CI-82). See
  [full CI runs](../develop/workflow.md#full-ci-runs).
- **6 December 2026.** jrp set the pull request CI scope: "Assume that a
  local pass gives you most of what running on different platforms will,
  as we are largely relying on SDKs." Prose, a brand-new guide included,
  runs Lint alone; executable examples, package-checked images and upgrade
  fixtures keep their checks ("A new page is no reason to build six
  packages. A changed command that users will copy out of that page is a
  good reason to run the check that exercises it."). Portable code keeps
  drafts on Linux and, when ready, adds the Apple silicon VST3 job ("That
  one runner exercises the core with Accelerate and loads the plug-in
  under validation"), with the local sanitizer result recorded on the pull
  request. A platform-specific change keeps that platform's full checks
  before merge (the 32-bit VSTHost probe can fail on Windows while Linux
  and macOS pass), and shared build, toolchain or CI changes keep the full
  matrix. Full CI on `main` after code merges and the release procedure
  stay as they are; the saving is an estimate, checked by CI-85. See
  [full CI runs](../develop/workflow.md#full-ci-runs).
- **6 December 2026.** jrp asked for the first batch of an outside audit of
  the test suite and CI matrix, checked against main first. The check
  found that its largest estimates did not hold: the secondary FFT
  backends spend their time in tests that run audio through that backend
  (labelling the rest would save 20 to 35 s of a 15-minute job), the
  plug-in jobs' core suite costs under a minute of processor time in
  Release, and CI-78 already renders each distinct upgrade file once (so
  the upgrade folders stay, as decided for COMPAT-2). jrp chose this
  scope: the small cuts above plus Release PFFFT and Ooura on macOS ("you
  should not be testing PFFFT and Ooura under Debug+ASan when we are only
  using Accelerate, for now"). Linux, whose plug-ins ship PFFFT, keeps
  both under ASan and UBSan. From the audit's later batches he then chose
  the three items that held up: the Audio Unit PFFFT build off pull
  requests, the historical extraction tests on Linux only and one
  core-only MSVC build. Its other claims did not hold: the pre-release
  pluginval and upstream lilv canaries already skip pull requests (CI-38),
  the repository checks cost seconds, and the load-timing tests are the
  loading-responsiveness gate (PERF-9), which stays on pull requests.
- **6 December 2026.** The main feature after 1.0 is a configuration list
  that follows the host's audio format: a plug-in keeps the whole list and
  switches to the matching entry when the host changes sample rate or
  channel counts, without the user choosing the list again (EDGE-1). The
  order of work: Codex's four audit pull requests (ROBUST-15, PLUG-81,
  PERF-67, CI-80); behaviour-preserving groundwork (PLUG-72, PLUG-71,
  LV2-10); EDGE-1 in two pull requests, the saved layout reviewed
  by jrp first; the measured engine savings; meters, built-in presets and
  the ranked edges; and, in free CI slots, shared workflow steps, Windows
  package tests on current and older Windows, then fewer macOS
  runner-minutes once the portable pull request scope has been measured.
  Configurations in a structured format (CFG-4) and marking an unconfirmed
  host rate (PLUG-25) move from parked to needing jrp's decision. See
  [order after 1.0](../../TODO.md#order-after-10).
- **6 December 2026.** The silent render after reopening that 1.0's smoke
  test found once (ROBUST-16) is parked unless it is seen again ("park the
  silent render issue for now, unless we encounter it again"), and the
  Windows log flake (CI-87) is parked for the moment too. See
  [parked](../../TODO.md#parked).
- **6 December 2026.** jrp asked to maximise CI throughput ("I want
  maximise throughput") and, after the [CI throughput
  measurement](../archive/reviews/2026-12-06-ci-throughput.md), chose
  "Mark ready when final": no count of pull requests or Macs before marking
  one ready, except that a pull request needing more than one Mac waits
  while a release or tag run's macOS jobs are queued. This replaces the
  two full-CI pull requests at a time of 28 November 2026 and the macOS
  count of 6 December 2026; draft-then-ready-once, grouping, the single
  flake retry and scope-based CI stay. See
  [full CI runs](../develop/workflow.md#full-ci-runs).
- **6 December 2026.** The order after 1.0 stands while jrp looks for an
  independent tester for 1.0.0 (REL-3), a Windows user first; their
  findings can re-rank the steps from EDGE-1 on when they come. jrp chose
  this over pausing EDGE-1 and the PERF items until then, from an outside
  review that suggested real users before them. See
  [order after 1.0](../../TODO.md#order-after-10).
- **6 December 2026.** The review's aim (jrp): "to increase robustness,
  maintainability and performance, while also keeping the user informed of
  any issues, rather than just giving empty or generic diagnostics". A
  simplification keeps or improves what the Status, the window and the log
  say.
- **4 December 2026.** Group work into fewer, larger pull requests, since
  each full CI run takes long, weighing the risk of what is grouped. See
  [full CI runs](../develop/workflow.md#full-ci-runs).
- **11 December 2026.** An external review's "heavy portable files" item
  (`host.cpp`, `host.hpp`, `host_report.cpp`) is answered by removing
  duplicated rules inside the files, not by splitting them: a split of
  `host.hpp` or `host.cpp` needs a demonstrable improvement in dependency
  boundaries, and a file's line count alone does not establish one (most of
  `host.hpp` is comments). Such refactors keep audio, saved state and
  diagnostic text unchanged; the Audio Unit's report codec stays, as its
  property crosses as bytes. This confirms the 13 November 2026 decision.
  jrp: "Simplify only, no split." See the
  [implementation map](../develop/architecture.md#components-and-source-of-truth).
- **11 December 2026.** After an outside analysis of 7 to 11 December
  (30 merges, 24 with the full post-merge run at a median 48.6 macOS
  runner-minutes each, 1,178 in all against 1,451 for pull requests), jrp
  set the order of CI
  work: carry prose-only edits forward (CI-96), keep the publication dry
  run's Macs and Windows off drafts (CI-97), then the Mac timing checks,
  then overnight CI, and only "once overnight monitoring is proven" fewer
  candidate builds after a merge, then the Linux split and dependency
  downloads. Overnight CI needs operational ownership first: jrp as named
  owner, a run every night following changes to `main`, an issue assigned
  to him on failure with the failed jobs, logs, artifacts, last passing
  commit and the changes since, an independent watchdog ("An alert
  implemented solely inside the overnight workflow cannot report that the
  workflow never started"), investigation before further unrelated merges,
  and closing the incident after a later full pass. "I would run this
  arrangement for a week alongside the existing merge checks before
  reducing their scope", so `main` keeps its full post-merge run (21
  November 2026) until then. On 12 December he adopted it as built (03:17
  UTC nightly, 09:47 UTC watchdog also on every push to `main`, owner
  `jrp2014`, post-merge CI unchanged for at least a week), asked that
  workflows testing different commits never together count as a full pass
  and that repeated failures added to an open incident raise no watchdog
  incident, and that after the trial week reliability, incident reporting
  and runner-minute savings be assessed before post-merge coverage is
  reduced, with release-tag CI unchanged. See
  [overnight full CI](../develop/ci.md#overnight-full-ci).
- **12 December 2026.** jrp: "Ensure that overnight and watchdog runs only
  do so when there has been a commit since the previous one." As
  implemented, a commit is still tested once in full and a missing night
  is still reported while a commit waits; a failed night with no newer
  commit is not tested again unless started by hand. jrp, on a failed
  night: "If a run fails for reasons outside the project (eg, github
  outages), then it should be rerun until a verdict is reached." See
  [overnight full CI](../develop/ci.md#overnight-full-ci).
- **12 December 2026.** Convolver is positioned as the open reference
  player for impulse responses ("Your impulse response. Exactly as
  intended."): its advantage is the combination of features others have
  singly, and the means to show that they work, not a reverb library or
  sound design. The README leads with the human benefit and four
  demonstrations. This answers the edges plan's decision 8 again, in
  favour of bridging mixing and room-correction users. See the
  [README](../../README.md#four-demonstrations).
- **12 December 2026.** After studying BruteFIR's users, jrp aims to make
  Convolver "the modern, cross-platform equivalent of BruteFIR for the
  plug-in era", and re-ranked the edges: selectable filter banks with
  level-matched comparison (EDGE-4, VST3-2), kept separate from
  format-following configuration lists; each output's mute, solo, trim,
  delay and polarity (EDGE-20); EDGE-2; EDGE-13 and EDGE-9; EDGE-5, with
  BruteFIR among the comparisons; control from other applications
  (EDGE-21); combining filters offline (EDGE-22); a processing-load display
  (EDGE-23); EDGE-12 and EDGE-8; EDGE-6. Volume-dependent correction
  (EDGE-24) starts through filter banks, BruteFIR import stays in CFG-2,
  and EDGE-7 is deferred; EDGE-19, EDGE-14, HOST-17 and EDGE-11 wait for
  him to place them. He declined, without stronger evidence: user-set FFT
  partitioning (Convolver keeps optimising it itself), assigning filters
  to processors (too complex for ordinary users), a built-in graphic
  equaliser (good design tools exist), managing the sound card directly
  (suited to a standalone application), stopping processing below a
  threshold (it risks changing quiet audio) and double precision (single
  precision is enough in practice). Each item still passes the plan's gate.
  This replaces the order in force since 7 November 2026. See the
  [ranked edges](plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build).
- **12 December 2026.** jrp brought four items forward for 1.3.0, to be
  done without his help: PLUG-29 (the Recent list out of the log folder),
  PERF-16 (each loading stage timed), ROBUST-1 (longer fuzz and transition
  stress) and the second part of HOST-17 (a boosting impulse's full-scale
  output against the recommended gain), with a check of whether HOST-17's
  first part can now run on CI's macOS runners. PLUG-29, PERF-16 and
  ROBUST-1 were parked until then. See [parked](../../TODO.md#parked).
- **13 December 2026.** PERF-68 (a lone instance's costliest callbacks) is
  parked: neither measured design lowers the peak for every supported
  workload, both change output by float rounding, and a lone instance's
  p99 is set by transforms no placement splits. Output stays as it is. See
  [staggered instances](../develop/fft-measurements.md#staggered-instances).
- **12 December 2026.** jrp approved the direction of the design for
  filter banks, an Outputs panel, the filter display and a processing-time
  line, in that order (his study of BruteFIR's users ranks them so), with
  the visual design for all four developed together, as one set of
  mock-ups of the whole window, before the window work starts. The
  mock-up's visual language (native typography and colours, consistent
  spacing, tabular numbers, restrained plots, plain explanations, no
  gratuitous graphics or animation, equal care for Light and Dark mode)
  applies throughout Convolver's window, the existing controls included:
  "professional looking and functional", not "cyberpunk candy for kids".
  He named the four things he is least willing to compromise:
  reproducible project recall, deterministic switching, attenuation-only
  level matching, and keeping the crossover and Clip-safe guarantees. See
  [the plan](plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).
- **12 December 2026.** EDGE-2 is done when `--inspect --response` reports
  each input-to-output pair's impulse response, magnitude, phase, group
  delay, decay, decay times (replaced 20 December 2026: they moved to
  EDGE-27) and routing, with text and JSON output checked
  against independent double-precision calculations; the macOS and Windows
  plug-in windows present the same information graphically and
  accessibly, including comparisons between filters; individual
  contributing paths remain identifiable where the source information is
  available. The installed library API is considered separately after
  API-1, and plain `--inspect` stays fast. See
  [computing the analysis](plans/2026-12-12-filter-banks-outputs-and-display.md#computing-the-analysis).
- **12 December 2026.** jrp, reviewing the whole-window mock-ups: "The
  window should help someone make a listening decision. The measurements
  support that decision." Every interpretation in the window distinguishes
  what Convolver measured, what it might mean audibly and what the
  listener can try next, and claims nothing a filter alone cannot show
  (a 63 Hz cut does not establish a room resonance or a successful
  correction without a room measurement). The suggested next step is a
  neutral question ("Which correction do you prefer?") with one prominent
  action, not a button repeated beside each finding. Hear Without
  Correction is offered only when a slot is marked as an uncorrected
  reference that keeps the crossover, never as Bypass. The plot keeps its
  annotations and gains a precision cursor on demand, with keyboard and
  screen-reader access; speakers show "Peak so far: 4 dB below clipping"
  and a visible indication of current activity; a reverb's plain
  interpretation is backed by its individual decay times in an optional
  Details disclosure and in Copy Data. The column layout must work in 720
  points of available height with the essential controls and any failure
  message immediately accessible. See
  [the window](plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **13 December 2026.** jrp adopted Option E for the plug-in window: one
  window that gains detail as it grows, with the listening decision always
  at its centre. The smallest size is the complete everyday window, the
  selected speaker's strip included (560 × 600 points in the mock-ups, a
  target that step 0 confirms or changes with native controls); 760 × 640 adds a larger plot and
  precision controls and keeps the strip, since widening a window should
  never cost the user a capability; 960 × 680 replaces the strip with the
  full speaker table. The selected speaker, comparison pair, view and
  cursor survive resizing, and everything stays reachable at the smallest
  size through disclosures. Choosing a comparison partner never switches
  playback: it selects a candidate and shows its warnings, and pressing
  its button plays it. Findings follow the selected speaker, and
  bank-wide findings say so. Problems appear as exceptions instead of a
  permanent checklist. The plot shows the effective response by default
  (speaker settings and level matching included), with Filter only for
  the design alone, and the cursor, findings and copied data follow the
  mode. The uncorrected reference slot replaces a Hear Without Correction
  button. Native sizing, accessibility and Dark mode are to be checked
  before the window design is signed off. See
  [the window](plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **13 December 2026.** A single filter stays simple: slot letters "are
  fine if there are several filters to test, but confusing otherwise"
  (jrp). With one filter the window shows no slot letters, comparison
  controls or bank wording, and Before and Now carry no letters; Choose
  Filter's menu adds only Compare With Another Filter…, and letters appear
  once a second filter is added, with a line saying what they are. See
  [what a bank is](plans/2026-12-12-filter-banks-outputs-and-display.md#what-a-bank-is).
- **13 December 2026.** jrp's corrections after reviewing Option E. Clip-safe
  guarantees that full-scale input cannot make the filtered signal exceed
  full scale at any output, trims included, at every sample: each
  output's factors (gain, matching, Mix, level, trim, polarity, mute,
  solo) ramp as one linear product, since separate trim and gain ramps
  overshoot (+1.02 dB halfway for a +6 dB trim), and a numerical test
  checks the transition. Clip-safe never scales the dry signal; a positive
  trim's effect on the dry share is included in the peak bound and raises
  a warning. The plot's effective response includes the gain each slot
  plays at, with Mix explained in its caption. Clipping warnings come from
  the effective peak bound, not from a boost's size; a large bass boost is
  a separate advisory. The playing slot always stays in the comparison.
  The panel is called Speakers, or Outputs where the filter names no
  speakers. A filter's purpose is never inferred from its length. See
  [the outputs panel](plans/2026-12-12-filter-banks-outputs-and-display.md#the-outputs-panel).
- **15 December 2026.** jrp agreed to add Jalv, the LV2 reference host, as
  a standing headless CI check, then Carla, and chose to run such host checks in the
  overnight CI rather than for every pull request ("This sounds like the
  sort of thing to run on the overnight tests"). See
  [Jalv, headless](../develop/plugin-testing.md#jalv-headless).
- **15 December 2026.** Asked whether the overnight CI was as comprehensive
  as it could be, jrp chose four additions in one pull request: long soaks
  under the sanitizers (CI-108), deeper fuzzing that keeps its corpus
  (CI-109), the night's packages on the release's clean machines (CI-110)
  and the newest GCC release and next Clang (CI-111). His conditions: keep
  the existing pull request, post-merge and release coverage; keep the night
  under an hour, verified by measurement; reuse the existing incident
  reporting and watchdog; bound the kept fuzz corpus and keep failures
  reproducible; and test the exact packages built that night. He deferred
  speed budgets and Mac loading responsiveness until their measurements are
  repeatable (CI-112), as timing noise could raise misleading failures, and
  saw little value in running Lint overnight. See
  [overnight full CI](../develop/ci.md#overnight-full-ci).
- **15 December 2026.** jrp split the combined PR #686: the PFFFT bin
  order becomes its own pull request, as an independent, bit-identical
  optimisation. PFFFT's unordered transform is used only for the
  engine's pointwise products, behind `RealFft`; every other caller keeps
  the ordered transform chosen on 28 November 2026. See the
  [PFFFT adapter](../develop/fft-backends.md#pffft-on-linux-and-windows).
- **15 December 2026.** PERF-68 resumes, split from the combined PR #686:
  the PFFFT bin order and the Zita benchmark go in their own pull
  requests (#690, #689). jrp makes measured performance the acceptance
  test, not the engine's cost model: repeatable improvements across
  representative workloads on both FFT backends, the average kept, the
  same numerical results and a regression test for the crossover. If that
  needs substantial complexity or machine-specific tuning, the scheduler
  change is abandoned and the other two pull requests stay. See
  [avoiding simultaneous transforms](../develop/fft-measurements.md#avoiding-simultaneous-transforms).
- **17 December 2026.** jrp accepted the [M5 Max crossover
  regression](../develop/fft-measurements.md#m5-max-scheduler-results)
  of 167 ns (+1.27%) in return for lower recurring peaks across the
  other workloads with little change in average time and identical
  samples. Keep the portable scheduler without a machine-specific
  exception. The AVX2 direct sum landed separately in PERF-81 (#698).
- **19 December 2026.** After a week of overnight full CI beside the full
  post-merge runs (13 to 19 December 2026: eight nights, all passed in
  full, no incidents or reruns), jrp chose to stop building the candidates
  after merges that the pull request rules would not build them for. The
  other post-merge workflows and release-tag CI are unchanged. See
  [when pull requests build the candidates](../develop/ci.md#when-pull-requests-build-the-candidates).
- **19 December 2026.** jrp kept the outside engineering review of
  Convolver 1.4.10 as an engineering review, not a programme: each
  substantiated finding became its own TODO item, and the review's
  four-phase roadmap was not adopted. His order: release correctness
  (REL-51 to REL-53) before the next publication; then Audio Unit
  concurrency (AU-23); then diagnostic correctness only where a host or
  test reproduces it (DIAG-46, DIAG-47); then measured speed-ups, each on
  its own with before-and-after figures (PERF-84, PERF-85); then
  maintainability (API-4, PLUG-104, TEST-4); and shared editor behaviour
  only after the Option E window (PLUG-105). Each pull request takes
  one format and one concern: he refused one adapter-hardening pull request
  across VST3, LV2 and the Audio Unit. A race needs a reproduction or a
  demonstrated interleaving, and a speed-up a measurement, before code
  changes. See the [review and its
  verdicts](../archive/reviews/2026-12-19-outside-engineering-review.md)
  and [TODO](../../TODO.md#outside-engineering-review-of-19-december-2026).
- **19 December 2026.** From the same review jrp refused to detach stalled
  file-watch workers at unload (their code may be unmapped), to add a
  condition variable to the LV2 plug-in's cleanup (discarded work never
  signals it), and to weaken atomics without both a measurement and a
  correctness argument (on ARM64 sequentially consistent loads and stores
  are already `ldar` and `stlr`). The VST3 controller gets no
  synchronisation for parameter text or normalised values without host
  evidence, since Steinberg makes those calls on the UI thread. See the
  [review and its
  verdicts](../archive/reviews/2026-12-19-outside-engineering-review.md).
- **19 December 2026.** This narrows the 11 December 2026 "Simplify only,
  no split" entry for the report: separating report assembly, its byte
  codec and its text (PLUG-104) is accepted, after the Option E window
  (PLUG-102) lands, and still keeps audio, saved state and diagnostic text
  unchanged. A split of `host.hpp` stays acceptable only around a real
  dependency boundary; wholesale reorganisation of CMake, workflows and
  test files is deferred. See
  [TODO](../../TODO.md#outside-engineering-review-of-19-december-2026).
- **19 December 2026.** jrp chose a standalone C++ engine streaming raw
  PCM with a separate local NDJSON control channel and a thin Python
  and browser client. Use the existing host controls and apply changes
  together at a block boundary. Leave audio devices to other programs,
  prepared slots to EDGE-4 and per-output controls to EDGE-20.
- **21 December 2026.** After reading the CLAP plan, jrp deferred CLAP:
  it is built and merged only after EDGE-2 and EDGE-4, so a fourth format
  does not multiply the window and saved-state work in between, and only
  when it is to be carried through the windows, the packages and the
  REAPER checks, with no unshipped fourth adapter left on `main`. It stays
  out of the packages until REAPER passes on macOS and Windows; Bitwig
  waits for a tester and does not gate it. See
  [jrp's decisions](plans/2026-12-21-clap-adapter.md#jrps-decisions).
- **23 December 2026.** After his review of 1.4.70, jrp chose to do a short
  editor stabilisation phase before EDGE-4 and EDGE-20, in his order:
  installation recovery and smoke evidence; a predictable top line and
  layout; tests across sizes, scales and states; simpler first use and
  Response; then the newcomer's walkthrough, on the first release with the
  simpler first use, replacing the 21 December 2026 entry that ran it once
  Response was the default. EDGE-4 starts once the first-use design is
  agreed. Native AppKit and Win32 controls stay. See
  [editor stabilisation](../../TODO.md#editor-stabilisation-of-23-december-2026)
  and the
  [checked findings](../archive/reviews/2026-12-23-editor-review-1.4.70.md).
- **24 December 2026.** After a review of the work since 1.4.53, jrp agreed
  two things for the editor stabilisation phase: the Windows window's layout
  function is split, with no change in behaviour and in a pull request of
  its own, before the simpler first use changes Response; and the
  installers, the smoke test, the Windows window and the macOS window each
  have one open pull request at a time. See
  [editor stabilisation](../../TODO.md#editor-stabilisation-of-23-december-2026).
- **26 December 2026.** Backlog and priority reset (DOC-107): freeze cosmetic
  deduplication after the current wave (#857 to #866), move parked, dormant
  and conditional items to [deferred items](deferred.md),
  consolidate remaining host checks into HOST-1 and
  [Status](status.md#checks-left-before-publication), and run
  the independent newcomer walkthrough (REL-3) right after PLUG-119.
- **26 December 2026.** Sample-rate resampling (IO-2), Windows code signing
  (REL-42, noted as complex during beta) and scoped post-merge CI on `main`
  ([PR #818](https://github.com/jrp2014/convolver/pull/818)) stay left for
  now; `tests/upgrade/` fixtures are to be deduplicated. See
  [deferred items](deferred.md).
- **26 December 2026.** Merge the prototype of the Linux plug-in window
  ([PR #777](https://github.com/jrp2014/convolver/pull/777)) after jrp's trial
  of it on an Ubuntu desktop. Hold the rest of that window (VST3-13) and the
  CLAP adapter ([PR #766](https://github.com/jrp2014/convolver/pull/766),
  HOST-2) until after PLUG-119, EDGE-4 and EDGE-20 settle the window and
  shared model; for Linux, prefer a lean window over mirroring every plot
  across a third toolkit if that trades better. See [TODO](../../TODO.md).
- **26 December 2026.** Alongside PLUG-119's simpler first use and Response
  disclosure, switching from Auto (Estimated) or Clip-safe (Static) to Manual
  should adopt (or trim from) the computed gain instead of snapping back to
  0 dB, and Latency should be visually de-emphasised relative to Gain and
  Mix. See [TODO](../../TODO.md#editor-stabilisation-of-23-december-2026).
- **26 December 2026.** Filter banks arrive in this order: two filters
  compared completely, then blind comparison, then up to eight slots with
  host switching. Both filters run all the time, so a switch leaves no hole
  in the sound. **No filter** may be one side wherever unfiltered playback
  is safe, never for a crossover, which replaces the 12 December 2026 rule
  that Bypass is never offered. **Match timing** is offered when two filters
  differ by 1 ms or more and is always on in a blind comparison. **Match
  levels** starts on when a second filter is added, which replaces "off by
  default", attenuates to the quieter filter and shows both adjustments. See
  the [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).
- **22 December 2026.** The Linux plug-in window is prototyped as a
  separate window program that the plug-in starts, with Qt 6, GTK 4 and
  web-page faces: step 1 of the
  [Linux window plan](plans/2026-12-22-linux-plugin-window.md#steps),
  PLUG-112. It ships nothing and runs ahead of the choice of 10 November
  2026 that the Linux window waits until Linux VST3 users ask. jrp picks
  the face, or the VSTGUI fallback, from its record; until then the choice
  of 25 October 2026 (VSTGUI as a stop-gap on Linux) stood unreplaced (his
  choice of 24 December is below).
- **22 December 2026.** After his reviews of the first prototype, jrp set
  its order: the lifecycle and the messages between the plug-in and the
  window program are designed first, with one owner for each piece of
  state
  ([who owns what](plans/2026-12-22-linux-plugin-window.md#who-owns-what)),
  and the code follows the design. The Qt 6 face lands first; the GTK 4
  face and the web page follow it and are not dropped. An ordinary window
  that the desktop manages, shown by the same program, is the first
  fallback if the window cannot be made to behave inside a host's own, and
  VSTGUI the second.
- **22 December 2026.** The plug-in owns the holder, the window of
  Convolver's that stays in the host's whatever the window program does
  ([the holder](plans/2026-12-22-linux-plugin-window.md#the-holder)):
  jrp chose it over a second program that would own it, on five
  conditions. XCB on a connection private to the opening, not Xlib; every
  X11 operation on the editor thread through the host's run loop; no
  watcher program, kept connection or `XKillClient`; scanning and rendering
  without an X server or installed desktop libraries; and tests of repeated
  opening, the window program crashing, the host destroying its window,
  several instances and the X server's places for clients coming back,
  against a deliberately limited X server. The second program stays in
  reserve if a connection inside the host proves unreliable. This replaces
  "no desktop libraries in the plug-in" with "no toolkit, and libxcb loaded
  only when a window opens".
- **22 December 2026.** The [Linux window plan](plans/2026-12-22-linux-plugin-window.md)
  is the one plan for VST3-13 and LV2-6. The filter chooser proposal of 21
  December 2026 (pull request 770) is closed once its useful material is in
  that plan: filter selection, refusal messages and what still plays; the
  file dialog and sandboxes, including files that configurations refer to;
  keyboard access and use without a display; VST3's missing chooser as
  distinct from LV2's host-provided one; and VSTGUI as a fallback with the
  compact window as an option. VST3-13 and LV2-6 stay open for
  implementation.
- **24 December 2026.** The Linux plug-in window stays a separate window
  program drawn with Qt 6, and is not moved to a VSTGUI view inside the
  host. jrp asked for the two to be compared first and chose with
  [both tried side by side](../archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md)
  in a plain X11 host and two Ardours: opening the VSTGUI view with the X
  server's places for clients all taken ended the host, its file dialog
  held the host's window thread until it closed, a screen reader was given
  nothing, and the plug-in no longer loaded with one desktop library
  absent; the window program passed each of those. His answer was to that
  one question, the route. It is the later choice where it differs from
  that of 25 October 2026 (VSTGUI as a stop-gap on Linux). He was not
  asked about, and did not change, the order of fallbacks he set on 22
  December (above) or which face the program has (Qt 6, GTK 4 or the web
  page), which is still to pick.
- **24 December 2026.** The window program always starts without the
  host's `LD_LIBRARY_PATH` and `LD_PRELOAD`, in every host
  ([what the window program is given](plans/2026-12-22-linux-plugin-window.md#what-the-window-program-is-given)).
  jrp turned down an exception that would give it back the environment
  Ardour's packages save before changing it: that is a detail of Ardour's
  launcher and no public contract, one rule behaves the same in every
  host and is what Carla does for the programs it starts, and the only
  user it would help runs Ardour's package with a Qt found through
  `LD_LIBRARY_PATH` alone. The log says what happened if anyone does, and
  the rule can be looked at again then.
- **24 December 2026.** The GTK 4 face is added to the prototype before
  the Qt 6 window program is merged. Asked what should happen next to its
  pull request, with three reviews answered and its checks passed, jrp
  chose that over readying it for merge as it was and over keeping it a
  draft until someone tries it on a real desktop. It stays a draft; the
  face is still to pick, now with
  [both side by side](plans/2026-12-22-linux-plugin-window.md#the-two-faces-side-by-side).
- **26 December 2026.** The Linux window is to be made ready for
  release. jrp: "get the linux versions ready for release, so that we
  don't have to keep saying that the absence of a linux gui is a
  limitation". The first window is a small one: file choice, the main
  controls and the status. VST3-13 is no longer held behind PLUG-119,
  EDGE-4 and EDGE-20, as it was earlier that day (DOC-107). See the
  [Linux window plan](plans/2026-12-22-linux-plugin-window.md#steps).
- **26 December 2026.** The released Linux window has both window
  programs. jrp: "Both. Prefer Qt 6, falling back to GTK 4 when Qt
  cannot run." They use the desktop's own toolkits: "Use the system's
  libraries. Keep the plug-in usable without either toolkit." The web
  version of the window, part of his choice of 22 December 2026, is
  dropped: "Drop it. Reverse the December decision." And: "Keep both
  native programs on the same shared model and behavioural tests to
  minimise duplication." See the
  [plan's decisions](plans/2026-12-22-linux-plugin-window.md#decisions).
- **26 December 2026.** The first Linux window release is VST3 first and
  LV2 afterwards, with hosts in a sandbox deferred. jrp: "Retain the
  Ubuntu desktop trial as a release check, including REAPER if
  available." See the
  [Linux window plan](plans/2026-12-22-linux-plugin-window.md#steps).
- **28 December 2026.** jrp asked to "rationalise the todos into sensible
  groups of changes that can be taken together", and then to "tackle the ones
  that can be progressed unattended". His ranking of 26 December 2026 still
  decides between groups that are ready together. See
  [execution priorities](../../TODO.md#execution-priorities).
- **28 December 2026.** jrp keeps the reduced scope of ready pull requests with
  portable code only (CI-84) as it is, neither wider nor dropped, on CI-85's
  figures: 5.8 macOS runner-minutes each instead of 41.6, and no macOS or
  Windows fault brought to `main` by the 47 merged. See
  [portable code on a ready pull request](../develop/ci.md#portable-code-on-a-ready-pull-request).
- **28 December 2026.** Banks of three to eight filters and switching from
  the host (EDGE-4, VST3-2) are built now, as designed, before anyone has
  heard the pair in a real host. The two figures the plan leaves to
  measurement, which banks are small enough for the host to switch and the
  most a switch by the host may reset, come back to jrp. See
  [filter banks](plans/2026-12-12-filter-banks-outputs-and-display.md#filter-banks).
- **28 December 2026.** A reverb's pre-delay, start, length, fades and Mix
  Lock (EDGE-6) wait until the week of 4 January 2027, with pictures of the
  window agreed first. See
  [pre-delay, start, length and fades](plans/2026-11-06-edges-over-other-convolvers.md#11-pre-delay-start-length-and-fades).
- **28 December 2026.** The Linux window stays the smaller one. Response,
  Speakers with the full Outputs panel, and Details are parked ("OK, Park
  this") until people who use Linux desktops ask (EDGE-28). See
  [deferred items](deferred.md#parked-platform-and-format-work).

## Releases

- **30 December 2026.** Every release has a Linux package for 64-bit Arm,
  permanently named `linux-aarch64`, as `uname -m` prints it. jrp chose
  "Ship it as linux-aarch64" over `linux-arm64` and over not shipping it.
  See [candidates](../develop/releasing.md#candidates).
- **29 December 2026.** The Mac smoke test by hand is a short list at
  every release, with the deeper checks only when what they cover
  changed. Shown that the smoke test of 1.6.19 had recorded all 78
  questions as ok though most were not tried, jrp chose "Short list,
  deeper when changed" over the deeper checks at every release and over
  keeping every question: "Eight steps and the look list at each
  release. VoiceOver, keyboard use, dragging and the like are asked only
  when their code changed. The scripts' findings in REAPER count." In
  every choice the answers are checked against the Convolver log and
  the release notes say how each host was tested. GarageBand and the
  installer stay in every release, and the whole list of questions
  stays as the extended walk. How a change says that a deeper check's
  code changed (its Host look entry names the check) and which checks
  are asked once first (those no person has yet answered ok in a host)
  are the builder's reading of that choice, not part of it. See
  [choose the run](../develop/host-testing.md#choose-the-run).
- **29 December 2026.** For 1.6.19 only, what the smoke test's scripts found
  in REAPER counts as the host test of the questions they answer, with a
  ten-minute check by hand beside it. jrp had skipped most of the steps by
  hand, and chose this over a preview or the whole smoke test again
  (decision card, 21:37 UTC). `SCRIPT_STANDS` in `scripts/mac_smoke.sh` stays
  "no": letting the scripts answer in every release is still to be decided.
  See the [record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test).
- **28 December 2026.** The release smoke test is to run unattended where
  a script can measure what a question asks, with a person looking only
  at what a release changed. jrp chose "Trial on the Mac, then build it":
  one short trial run on his Mac, then the unattended run built in steps,
  each its own pull request. `scripts/mac_smoke.sh` stays the script he
  runs, and his Mac smoke of every release stays. See the
  [plan](plans/2026-12-28-unattended-smoke-test.md).
- **28 December 2026.** The unattended run uses no macOS permission to
  control other programs (Accessibility; from macOS 27.3 System & App
  Protection Override). jrp asked for that when the trial first ran on
  macOS 27.3.1: Convolver's window is worked in a host of the run's own,
  from inside that program, and a click on the window in REAPER or
  GarageBand stays with the person.
- **28 December 2026.** The filter banks and the loudness settings are
  released separately from the release of the weekend of 2 and 3 January
  2027, as a review jrp sent that day advised. Their pull requests (banks
  of up to eight filters switched by the host, EDGE-4 and VST3-2; and Match
  loudness with Width and Report filter delay, EDGE-14, EDGE-26 and
  EDGE-13, which share one pull request) stay unmerged until that release
  is published, and then make the next feature release. See
  [releasing](../develop/releasing.md).
- **27 December 2026.** The Linux package of the release after 1.4.99 is
  checked in two places, as the package is for x86-64 and jrp's Ubuntu
  desktop is Arm. jrp: "Cloud x86-64: Test the actual release package in both
  hosts, including Qt and GTK, keyboard handling and headless scanning", the
  hosts being REAPER and Ardour, and "Ubuntu ARM64 VM: Test the matching
  release source on a real GNOME desktop, particularly Orca, scaling, focus
  and Undo." The release evidence records the architecture and the build's
  origin separately for each, and VST3-13 stays open until the required
  checks pass. See
  [host testing](../develop/host-testing.md#every-report).
- **25 December 2026.** The upgrade check's identical-samples mode is removed:
  every retained file is held to the 1e-5 bound, whichever version, compiler
  and machine reproduces it (jrp, answering "No" to keeping the mode in the
  code audit; COMPAT-1, TEST-19). This replaces the 1 December 2026 rule and
  the part of the 9 November 2026 rule that required identical samples. See
  [the checks](../../tests/upgrade/README.md#the-checks).
- **25 December 2026.** No universal Mac package is planned: the Intel and
  Apple silicon packages stay separate, and the symbol check reads one
  architecture from each file (jrp, answering "No" when the code audit asked
  whether one was still planned; REL-62). See
  [candidates](../develop/releasing.md#candidates).
- **25 December 2026.** CMake no longer explains what became of the `host`
  component, which previews up to 0.19 installed (REL-19); asking for it
  gives the message for any unknown component (jrp, answering "No" to keeping
  the explanation in the code audit; REL-62). See
  [package guide](../develop/library.md).
- **25 December 2026.** The next full release waits until the work in
  progress has landed, so that one smoke test covers it all (jrp). Until then
  "we can issue 82 as a preview": 1.4.82 goes out as a preview, without the
  Mac smoke test.
- **24 December 2026.** 1.4.80 is not published: the Mac's Escape key is
  fixed first (PLUG-115), "particularly because a supposedly cancelled edit
  can still change the sound" (jrp). GarageBand's Undo is no blocker: it
  treats Apple's own Audio Unit the same way
  ([record](../archive/reviews/2026-12-24-release-evidence-1.4.80.md#host-smoke-test)).
- **24 December 2026.** The Mac smoke test's walkthrough stays in the shell
  script rather than moving into Python (jrp: "I think that this would be
  easier"). Version, sample rate and playback get separate answers, as the
  release evidence needs them; the window checks share one answer for each
  step. See
  [smoke test for a release](../develop/host-testing.md#smoke-test-for-a-release).
- **24 December 2026.** When rollback for failed Windows upgrades (REL-59)
  is taken up, the new installer also removes the previous version's files
  itself instead of running the previous uninstaller. It stays deferred. See
  [REL-59](../../TODO.md#user-experience-and-distribution).
- **24 December 2026.** For REL-55 jrp chose two checks before a Windows
  upgrade removes anything: that no program holds a file or bundle folder
  it has to remove, and that each drive has room for the new files. "It
  covers the most likely upgrade failures with relatively little additional
  complexity." He deferred a tested C++ helper that would put the previous
  version back on any failure ("Full rollback remains desirable, but the
  additional implementation and testing burden isn't justified at
  present"); it is REL-59, and the residual risk is documented. See
  [upgrading on Windows](../use/install.md#upgrading-on-windows).
- **18 December 2026.** jrp left v1.4.12 unpublished, as it was tagged
  before #704 (DOC-98), #687 (REL-46) and #705 (ROBUST-23) merged, and
  chose new notes and the tag runs on the tag after them instead ("Skip
  1.4.12. Leave it unpublished, then cut new notes and run the tag CI on
  current main"). See
  [releasing](../develop/releasing.md#publishing-a-preview).
- **17 December 2026.** jrp published 1.3.32 without the Mac smoke test
  ("Skip the smoke test and publish. I want to get on with the next
  release"), as a preview rather than a full release, since the production
  gate requires the Mac host test. See
  [releasing](../develop/releasing.md#publishing-a-preview).
- **13 December 2026.** The REL-4 announcements are not tied to a specific
  release: they announce Convolver, and their links land on the README,
  whose Download line names the latest release ("I don't want to tie the
  announcement to a specific release. We should land on the README"). See
  [releasing](../develop/releasing.md#after-publishing-make-it-findable).
- **13 December 2026.** The release after 1.2.19 is published with the
  checks still outstanding listed in its notes as not verified, rather than
  held for them. Testers are recruited separately, in this order: an
  independent Windows user following the installation guide from scratch; a
  Windows VST3 user checking the window, keyboard operation and display
  scaling; and a Linux user checking Jalv, Carla and PipeWire with real
  audio hardware; the independent walkthrough would give the most useful new
  evidence. The guides' Mac screenshots are retaken during this candidate's
  smoke test (the REAPER window with the Output section, a refused filter,
  the installer's Destination Select); the GarageBand images stay, and
  photography never holds up a release. The REL-4 posts wait for this
  release and invite Windows and Linux testers. After publication,
  development concentrates on Option E and filter banks; PERF-68 stays
  parked, with no further general restructuring unless a concrete defect
  warrants it. See
  [releasing](../develop/releasing.md#after-publishing-make-it-findable).
- **12 December 2026.** Release responsiveness is qualified by the
  dedicated macOS CI job on the candidate source, including cold and
  full-history tests. If CI cannot establish qualification, a named
  reference machine may provide the missing evidence. All timing limits and
  individual results remain recorded. Pull request and overnight CI keep
  the cold timing tests; the verdicts are enforced, as a green workflow with
  a skipped or unqualified timing test is not enough. jrp's Mac is the
  fallback and the reference machine for regressions and inconclusive
  results, and occasional reference measurements continue after substantial
  engine, FFT, scheduling or loading changes; a genuine failure is
  investigated, not overridden by a local pass. The real-host smoke test
  stays separate (jrp, after PERF-69 made the macOS CI timings qualify).
  A case that passes only on a retry counts, keeping the harness's three
  attempts: one complete attempt must meet both limits, functional failures
  stay immediate failures, every attempt is kept and the notes give the
  cases that needed a retry, a case with no qualifying attempt falls back to
  the reference machine, and first-attempt failures that recur for the same
  workload are investigated (jrp, choosing this on 12 December 2026).
  This replaces the 5 November 2026 rule that a named machine qualifies
  each release. See
  [responsiveness qualification](../develop/releasing.md#responsiveness-qualification).
- **12 December 2026.** jrp chose to make the next release 1.3.0 rather
  than another 1.2.x: the LV2 meter ports added in PLUG-10 are new ports
  under the existing URIs, which LV2 allows only with a higher
  `lv2:minorVersion`, and Convolver's LV2 version moves its minor version
  only with VERSION's minor version (LV2-5). The pull request carries
  `version:minor`. See
  [plug-in identities](../develop/plugin-identities.md).
- **6 December 2026.** The published 1.0.0 replaces the signed 0.22.87 as
  the baseline for the checks left: they run on its exact files, since
  the 5 December decision has them follow 1.0. Results recorded on earlier builds
  stay as records of those builds. This supersedes the 5 December choice of
  0.22.87, which moved, with the 30 November choice of 0.22.33, to the
  [superseded decisions](../archive/releases/2026-11-20-superseded-decisions.md).
  See [checks left](status.md#checks-left-before-publication).
- **6 December 2026.** After 1.0 the version bot still tags every source
  change merged to `main` with the next patch number: a tag identifies a
  revision, not a release, and the release-notes merge still makes the tag
  a release is built from. jrp kept this rather than tag only releases. See
  [source versions](../develop/versioning.md).
- **6 December 2026.** 1.0.0's release page is shortened to its downloads,
  guides, what changed and current limitations, pointing to 0.23.2's notes
  for preview-era checks and caveats; the notes as published are
  [archived](../archive/releases/2026-12-06-1.0.0-notes.md).
- **6 December 2026.** jrp authorized 1.0 after his smoke test of the
  signed candidate, choosing to ship with the one silent render after
  reopening in REAPER filed as ROBUST-16 and named in the release notes,
  rather than investigate it first. The same day he chose to have the
  notes list as not verified the upgrades no check ran on the shipped
  files (the Windows installers and every ZIP but the Macs', whose
  installers' upgrades count for them) and the ZIPs' uninstall, which the
  release policy now lets those files ship without, and asked for plainer
  words for both in the generated notes. See
  [the 1.0.0 release evidence](../archive/reviews/2026-12-06-release-evidence-1.0.0.md).
- **5 December 2026.** For 1.0, jrp: "I would not prioritise
  backward compatibility at this stage, which is really just a beta, until
  we have had many more external users." 1.0 makes no promise that
  projects, presets or diagnostic codes keep working in later versions; a
  version that changes one says so in its release notes. The issue form is
  called Feedback ("no need for Preview"). The release notes do not repeat
  the C++ interfaces the previews' library users lose (REL-19's changelog
  entry lists them): "there are not enough users out there for it to
  matter. It will matter later." See
  [old and new versions](../use/presets.md#old-and-new-versions).
- **5 December 2026.** 1.0 is treated as a beta: CI, signing, clean
  installations and one short scripted Mac smoke test on the 1.0 files gate
  it. The hosts (REAPER for VST3, GarageBand for the Audio Unit) and the
  Intel package under Rosetta stay as the release policy and host guide
  already had them. The independent walkthrough (REL-3), the
  responsiveness qualification and the remaining checks left follow after
  1.0, and its notes list them as not verified. jrp chose "One short Mac
  smoke on 1.0" ("This is effectively a Beta so it's more important to get
  it out there and the tyres kicked than to spend a lot of time beforehand
  identifying corner cases that may never arise"). This replaces REL-15's
  44.1, 48 and 96 kHz, mono and stereo for each host test, for later
  releases too until jrp decides otherwise. See
  [production gates](../develop/releasing.md#production-gates).
- **6 December 2026.** For 1.0, a host test of each Mac installer also
  counts for that platform's ZIP, since the installer installs the ZIP's
  files byte for byte and `macos_installer.py` checks that on every
  candidate. 1.0 then needs four Mac host results, VST3 and the Audio Unit
  on Apple silicon and under Rosetta, rather than eight. A failed test of
  the ZIP's own is never replaced. jrp chose "Installer test covers the
  ZIP". See [production gates](../develop/releasing.md#production-gates).
- **4 December 2026.** The engineering audit of 0.22.80 proposed sharing
  the upgrade folders' identical files; every folder stays whole, as
  COMPAT-2 decided, since Git stores the 159 MiB checkout as 25.4 MiB of
  distinct objects (jrp). See
  [files from released builds](../../tests/upgrade/README.md).
- **4 December 2026.** The installed C++ interface at 1.0: only
  `InspectionOptions::block_frames` is renamed, to `latency_frames`, since
  it has meant the latency since PERF-2. `Dither::rectangular`,
  `NoiseShaping::second_order` and `NoiseShaping::sony_sbm` stay, and
  `Diagnostic::code`, `InspectedConfiguration::layout` and
  `SelectionStep::outcome` stay strings, as the JSON report's schema.
  `Quantizer`'s private members stay inline, since the packages are static
  libraries without a stable ABI (jrp, REL-39). See
  [package guide](../develop/library.md).
- **4 December 2026.** 1.0's minimum systems are the oldest the
  clean-machine jobs run: macOS 15, with the Mac deployment target raised
  from 14 to match, and Windows 11, with the Windows Server 2025 and
  Windows 11 on Arm jobs as its evidence (jrp, REL-40). See
  [candidates](../develop/releasing.md#candidates).
- **4 December 2026.** 1.0's Intel Mac host test may be the `macos-x86_64`
  plug-in in a host running under Rosetta on Apple silicon, recorded as a
  test under Rosetta; the Intel CI runners keep testing the AVX2 kernels,
  which the Intel build did not choose under Rosetta on jrp's Mac
  ([measurement](../develop/fft-measurements.md#compiler-flags-on-apple-silicon))
  (jrp, REL-40). This settles what the 4
  December decision on previews left open for 1.0. See
  [production gates](../develop/releasing.md#production-gates).
- **4 December 2026.** Every folder of released builds' files in
  `tests/upgrade/` stays; from 1.0, only formal releases and the previews
  that change the saved state are captured (jrp, COMPAT-2). See
  [files from released builds](../../tests/upgrade/README.md).
- **3 December 2026.** The Windows installer reads a per-user copy's
  `moduleinfo.json` with the VST3 SDK's own parser, in a small program it
  carries, although the change adds lines overall: it replaces a
  hand-written JSON reader with the one hosts use, tested on every
  platform. A copy whose file that parser cannot read, or that has none,
  stays with the installer's "version could not be read" warning. jrp
  chose "Keep the SDK reader". See
  [what a package holds](../develop/releasing.md#what-a-package-holds).
- **3 December 2026.** The package's `presets/` folder, which holds each
  example as an IR file and a `.cfg` as well as a preset, is to be renamed
  `examples/`, beside `examples/first-use/`, so that the guides no longer
  have you choose a `.cfg` from a folder called presets (jrp, on DOC-60's
  review of the words the guides use). TODO REL-32 does it.
- **2 December 2026.** An installation for all users moves the installing
  account's own Convolver plug-ins that are no newer than the all-users ones
  out of the hosts' way by default, with an opt-out, rather than only
  warning; a newer copy, and one whose version cannot be read, is never
  moved. On macOS they go to the Trash; on Windows to
  `%LOCALAPPDATA%\Convolver\Older copies`, because the Recycle Bin may
  delete instead of keeping them (jrp's review of pull request #497 asked
  for a destination that keeps the copy). jrp chose "Move them to the Trash",
  and asked that it also hold for release builds, that users can see what
  happens with mixed per-user and all-users installations, that no
  uninstall.sh or empty folder is left behind, and that a casual user can
  simply click through. See [installers](../use/install.md#installers).
- **1 December 2026.** Keep the release compiler flags (`-O3`, no link-time
  optimisation) and the x86-64 baseline, with AVX2 and FMA only in the
  kernels chosen at run time: on jrp's M5 Max neither `-O2` nor link-time
  optimisation was consistently faster than `-O3`, and nothing measured
  justifies asking more of the processor. Two checks guard the choice: the
  release flag check (REL-29) and a Linux and Windows flag comparison to
  run after major compiler or engine changes (PERF-65). See
  [compiler flags on Apple silicon](../develop/fft-measurements.md#compiler-flags-on-apple-silicon).
- **1 December 2026 (REL-26).** A production package's `VERSION.txt`
  reads `Convolver X.Y.Z` then `Release.`; developer previews keep
  "Developer preview; production qualification incomplete." (jrp chose
  "Release." from three wordings, including "Production release." and the
  version line alone).
- **1 December 2026** (replaced 25 December 2026: every version is held to
  the bound). The upgrade check asks for identical samples only from
  a build of the captured release's own version; later versions are held to
  the 1e-5 bound even when everything else that affects rounding matches the
  capture, so that a later rounding change that stays within the bound does
  not fail a release candidate (jrp, choosing "Only when rebuilding that
  version" on PR #468, COMPAT-1). This narrows the 9 November 2026 rule. See
  [Files from released builds](../../tests/upgrade/README.md#the-checks).
- **30 November 2026.** john: publish a 32-bit Windows VST3 package, with its
  own line in the release notes, as a niche selling point; no 32-bit Linux
  package. The documentation says where to get it, how to build it and what
  it lacks against x64. See
  [32-bit Windows hosts](../use/install.md#32-bit-windows-hosts).
- **29 November 2026.** Start the [independent walkthrough](status.md#next-milestone-an-independent-user-runs-a-preview)
  with the newest published build. Its release tag, package filename and
  SHA-256 identify the files used throughout that run. This replaces the
  28 November choice of 0.19.21 for REL-3.
- **29 November 2026.** Ship one signed installer for each Mac architecture,
  offering both Apple's per-user and all-users destinations. Select VST3 and
  Audio Unit by default and show which installed versions an update affects.
- **27 November 2026.** Before 1.0, remove the superseded C++ names
  (`OutputFormat` and `Pcm16Quantizer`) rather than freeze them, with a
  short migration note for preview users, drop the source-build
  `convolver-vst3-preset` alias, add `convolver -h` and
  `convolver-preset --version`, and smoke-test both from the installed
  binaries. jrp: "Remove the superseded names and add both CLI flags." See
  the [package guide](../develop/library.md#writing-files).
- **27 November 2026.** The 1.0 C++ library is the core and I/O: stop
  installing `host.hpp` and `Convolver::host`, keep the host layer in the
  source tree, and prove it with an external consumer built against the
  installed package with no source-tree headers available. jrp: "Ship core
  and I/O; keep host support in-tree." The 1.0 release notes must say which
  C++ interfaces preview users lose. The CMake package version follows
  `SameMinorVersion` before 1.0 and `SameMajorVersion` from 1.0. See the
  [package guide](../develop/library.md).
- **28 November 2026.** `advice.hpp` leaves the 1.0 install too and stays
  in the source tree: no installed header uses it, so installing it would
  promise an API nothing needs. The consumer test requires it to be absent.
  A structured diagnostic API can be added in 1.x if a caller needs it.
  jrp: "Drop advice.hpp from the 1.0 install, but keep it in-tree."
- **26 November 2026.** No release file name says "preview": a preview and
  the full release name their files the same way, `Convolver-X.Y.Z-<platform>.zip`,
  and only the release's title and pre-release mark tell a preview apart
  (jrp chose "Drop it from all names now"). See
  [production gates](../develop/releasing.md#production-gates).
- **26 November 2026.** The first full release is 1.0, signed with an Apple
  Developer ID and notarized on macOS, and tested in CI elsewhere: the
  Windows packages stay unsigned, so Windows shows a SmartScreen warning,
  and the Windows and Linux plug-ins ship with named-host tests listed as
  not verified (jrp chose "1.0 signed on macOS, CI-tested elsewhere": "Apple
  signing plus Mac host checks; Windows keeps the SmartScreen warning and
  Windows/Linux host tests are listed as unverified"). This replaces
  Authenticode as a production gate for 1.0. See
  [production gates](../develop/releasing.md#production-gates).
- **23 November 2026.** An everyday load budget beside the supported
  ceiling of 21 November: stereo room correction and the 2-to-6 crossover
  stay at or under 3% of one core at 48 kHz, Latency 0 and 64-frame
  callbacks, on the named machines of the workload measurements, checked
  before each preview (jrp approved the usage-review plan: "proceed";
  PERF-21). See [supported workloads](../develop/fft-measurements.md#supported-workloads).
- **21 November 2026.** A seventh unsigned developer preview, for live
  host testing, cut once the open pull requests of that evening were in
  `main`, PLUG-42's fixes from jrp's review included (jrp: "When the current
  set of PRs is in main, cut a further preview release for live testing",
  and "don't make another preview release without these changes"). The
  host checks not repeated on it stay listed in its notes as not checked.
  The full CI runs for every release and preview release (jrp, the same
  day). See [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **21 November 2026.** A plug-in workload is supported when, run as the
  plug-ins run it, its mean cost is at most 25% of one core and its
  99th-percentile callback at most half its period, on every machine
  measured, at both latencies and both callback sizes. By that rule every
  workload that fits the saved state is supported except a full 7.1 (8×8)
  matrix at 96 kHz, and the user guide states the measured loads (jrp chose
  "Adopt as proposed" on PR #248: "Agree. Merge"; PERF-3). See [Supported
  workloads](../develop/fft-measurements.md#supported-workloads),
  [limits](../use/limits.md#filter-length-channels-and-processor-load).
- **18 November 2026.** Lifting the runtime freeze on 10 November also ended
  the 6 November hold on optional features until the first independent
  walkthrough: optional features, such as PLUG-10's meters and the EDGE items,
  start on their own merits and decisions, significant features before corner
  and edge cases. Items jrp parked by name stay parked, and platform- and
  chip-level micro-optimisation still waits for the walkthroughs (7 November)
  (jrp chose "Yes, the hold ended" on a decision card, from the independent
  review of DOC-16). See [TODO](../../TODO.md#execution-priorities).
- **10 November 2026.** The LV2 plug-in joins the previews in the Linux
  package without a named-host session of its own, once its packaging (LV2-5)
  and its Gain, Mix and Latency (LV2-7) are both in; its automated checks
  (lilv, lv2lint, pluginval, the headless Ardour session and the package
  checks) stand for it, and the release notes say so. This replaces the 23
  October condition that LV2 waits until its journeys are demonstrated (jrp:
  "have a crack at the LV2 preview", then "Yes, right after the packaging PR"
  for LV2-7, whose card said LV2 previews when both are in). macOS and Windows
  LV2 bundles stay undecided. See [TODO](../../TODO.md) LV2-5, LV2-7.
- **8 November 2026.** From the second preview, the Windows and Linux packages
  the candidate run already builds are published with the macOS ones, for
  people to try: the VST3 plug-in (no window yet on those systems) and the
  tools. Before the draft is made, an automated check runs the exact files on
  machines that never built Convolver (fresh Linux containers and a fresh
  Windows runner, with a silent install and uninstall); nobody has used them
  in a host, and the release notes say so (jrp chose "Yes, with clean-machine
  check" in the project thread; REL-9). Replaces, for later previews, the
  macOS-only scope of 6 November 2026. See
  [Publishing](../develop/releasing.md#publishing-an-unsigned-preview).
- **8 November 2026.** Use a bounded preview qualification plan: clear
  acceptance and deferred work, one fixed candidate, consequence-based
  blockers and preserved useful test coverage. CI changes stay in a separate
  workstream. Existing required gates, including AU ThreadSanitizer, named-Mac
  responsiveness and independent use, remain in force. See [What blocks a
  preview](../develop/releasing.md#what-blocks-a-preview), [archived
  plan](../archive/plans/2026-11-08-preview-acceptance.md), [CI
  plan](../archive/plans/2026-11-08-ci-scheduling.md).
- **8 November 2026.** Park the non-essential edge-case and robustness items
  until after the independent walkthrough, and smoke test the whole packaging
  and release path instead: "The plug-in clearly works to some extent. We
  should get it to a state where we can smoke test the full packaging and
  release process", then "Park both" (the items, and narrowing when pull
  requests build the candidates, CI-34). Nothing is deleted. See
  [TODO](../../TODO.md#execution-priorities).
- **21 October 2026.** The first releases are unsigned previews on macOS
  (ad-hoc signature, quarantine removed by the user) and Windows (SmartScreen
  warning). Signing stays a production gate. See
  [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **21 October 2026.** Publishing is a manual step owned by jrp, from one
  candidate run. See
  [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **21 October 2026.** Plug-in builds use Ooura on Linux and Windows
  (replaced 28 November 2026 by PFFFT, FFT-2) and
  Accelerate on macOS (PLUG-1). See [FFT
  guide](../develop/fft-backends.md#plug-in-builds).
- **24 October 2026.** CI runs each kind of test only where a configuration
  can change its result; plug-in jobs skip what an identical native or Audio
  Unit job runs, and the release candidates no longer run the CMake package
  consumers. See
  [CI](../develop/ci.md#which-configurations-run-which-tests).
- **24 October 2026.** REL-4's repository side: a README line for users of the
  old Windows Convolver, issue forms, and a social preview source, with the
  steps after publishing. See [TODO](../../TODO.md) REL-4,
  [releasing](../develop/releasing.md#after-publishing-make-it-findable).
- **24 October 2026.** The old SourceForge website stays as it is for now,
  without a banner pointing here; the SourceForge project summary points to
  GitHub. See [TODO](../../TODO.md) REL-4.
- **30 October 2026.** On macOS, builds prefer Apple's own libraries and keep
  the other platforms' libraries as build-time fallbacks. For the FFT this
  means Accelerate by default for every build, the command-line tools included
  ("Prioritise Accelerate for the FFT, but allow FFTW to be used instead" for
  VST3, then "apply the same approach to the cli tools"); FFTW stays available
  with `-DCONVOLVER_FFT_BACKEND=FFTW` (FFT-3). The tools keep libsndfile for
  reading and writing sound files: AudioToolbox could do both, but reading
  alone gains nothing while the tools write with libsndfile, and writing too
  would mean a second, macOS-only writer whose behaviour differs slightly,
  while the other platforms and the packages need libsndfile anyway
  ("agreed"). See [Which libraries each build
  uses](../develop/build.md#which-libraries-each-build-uses), [FFT
  guide](../develop/fft-backends.md#accelerate-by-default-on-macos).
- **5 November 2026.** The trademark wording for the VST3 plug-in, used in the
  README, the packaged guides and the plug-in's credits: "Convolver supports
  VST® 3." and "VST is a registered trademark of Steinberg Media Technologies
  GmbH.", with ® on the first mention of VST in each document and Steinberg's
  unmodified VST Compatible logo where its usage guidelines require it ("jrp
  has approved this wording", PLUG-5). See
  [Trademarks](../../packaging/trademarks/README.md).
- **6 November 2026.** HOST-1's REAPER session also runs the 2→6 crossover
  journey, from the same candidate package, recording the package, platform,
  host version, routing, rendered comparison and save-and-reopen results;
  REL-3 reuses that evidence where it applies, and any gaps are recorded
  separately (jrp's answer on PR #118). See [REAPER smoke
  test](../develop/host-testing.md#reaper-vst3), [check a crossover in a
  host](../use/check-a-crossover-in-a-host.md).
- **5 November 2026.** Loading responsiveness limits, enforced only in
  optimised builds without sanitizers: a load holds the host's thread at most
  100 ms with filters up to 10 s and 250 ms with 30 s (120 s reported only),
  and while a load, a replacement or a reset runs, no callback is late and
  none takes over half its period (PERF-9). See [Load
  timing](../develop/load-timing.md).
- **5 November 2026.** Correctness tests, performance measurement and release
  qualification are separate: CI's timing tests only report "not qualified"
  where they cannot judge, and responsiveness is qualified before each release
  on a named machine with the candidate's source, cold and from a full
  history, with the limits above unchanged (jrp's review of `db54160`: "The
  proposed follow-up scope is right"; REL-6). Replaced in part on 12
  December 2026: the release's macOS CI job now qualifies each release, and
  a named machine only when CI cannot (REL-44). See [Responsiveness
  qualification](../develop/releasing.md#responsiveness-qualification).
- **8 November 2026.** The 18 example presets in the package are named after
  their folder (`KIND-RATE-LAYOUT.vstpreset`) before the first preview, so the
  independent tester learns the final names (PLUG-28). See [Your first sound
  in a host](../use/first-sound-in-a-host.md#optional-load-a-preset).
- **8 November 2026.** The three first-use presets are renamed too, and the
  guides use the new names (jrp, asked in the project thread whether the
  first-use presets should be renamed too: "merge; rename them and update the
  guides"; PLUG-28). PR #144 names them after their example:
  `first-use-mono.vstpreset`, `first-use-stereo.vstpreset` and
  `first-use-crossover.vstpreset`. See [Check a stereo filter in a
  host](../use/check-a-stereo-filter.md).
- **9 November 2026** (replaced in part 25 December 2026: identical samples
  are no longer required anywhere). Audio from an older release's files may change with a
  newer compiler, its version or flags, as long as it stays within the stated
  tolerance; identical samples are required only where everything that affects
  rounding matches the capture ("a compiler version change can change output,
  provided that we are still within tolerance. Try to make that condition
  robust. I always prefer to use newer compilers where straightforward to do
  so"; jrp on PR #170, COMPAT-1). See [Files from released
  builds](../../tests/upgrade/README.md#the-checks), [TODO](../../TODO.md)
  COMPAT-1.

## Plug-in behaviour

- **21 October 2026.** A failed replacement keeps the running filter in every
  format, with an explicit error. See [Adapter
  contract](../develop/plugin-contract.md).
- **21 October 2026.** An empty instance passes audio through unchanged only
  with equal input and output counts; with unequal counts it plays silence.
  See [Adapter contract](../develop/plugin-contract.md).
- **21 October 2026.** A failed first load plays silence, never unfiltered
  audio, with an error shown where the format allows. See [Adapter
  contract](../develop/plugin-contract.md).
- **22 October 2026.** Bypass with unequal counts fades every output to
  silence (refined 6 and 7 November 2026, below: the filter's counts decide
  when a filter plays, and a kept filter's or a failed load when none does).
  See [Adapter contract](../develop/plugin-contract.md).
- **22 October 2026.** VST3 counts its configuration as known only after
  activation (JUCE hosts call `setupProcessing` with placeholder values
  first); no message for a mismatch found at activation until VST3-3 (the
  message part replaced 23 October 2026: the Status parameter and Convolver
  log report it, DIAG-1). See [Adapter
  contract](../develop/plugin-contract.md).
- **22 October 2026.** Saving after a failed first load records the failure
  (host state version 2), so reopening stays silent. See [Adapter
  contract](../develop/plugin-contract.md).
- **23 October 2026.** VST3 speaker arrangements are checked with a notice
  only: no enforced layouts, no host state version 3 and no buses above 8
  channels; revisit on request. See [Plug-in
  identities](../develop/plugin-identities.md#channel-layouts).
- **23 October 2026.** Whether saved state records bypass follows each
  format's convention: VST3 saves its bypass parameter; LV2 and Audio Units
  leave bypass to the host and ignore the flag in restored state. See [Adapter
  contract](../develop/plugin-contract.md#bypass).
- **24 October 2026.** Clarification of the audio thread's mute: silence ends
  only when a filter published after the mute takes over; one published before
  it but not yet picked up stays silent (PLUG-7, PR #58). See [Adapter
  contract](../develop/plugin-contract.md#replacement-and-threads).
- **24 October 2026.** The Status parameter (VST3, AU) and LV2 status port
  gain a fifth value, Fault, shown when the audio thread silenced output that
  overflowed, rejected invalid input or caught a processing failure while a
  filter was loaded, rather than still saying the filter is loaded. Each fault
  is explained in the Convolver log (DIAG-1). See [Plug-in
  diagnostics](../develop/plugin-diagnostics.md#status-and-log).
- **31 October 2026.** The Audio Unit keeps reading and preparing a chosen
  filter on the main thread for now: work on load performance (a worker
  thread, as LV2 has) is deferred. In GarageBand a 1.3-million-tap filter
  showed its report after about 1.4 s and a 5.3-million-tap one after about
  1.7 s, observation included; whether the host stays responsive and the audio
  uninterrupted during the load is not qualified. See [TODO
  AU-6](../../TODO.md).
- **1 November 2026.** A new Audio Unit Latency (PLUG-10, AU-7) plays at once,
  with a gap in the sound while the new processor starts, rather than at the
  next `Initialize`: GarageBand starts the unit before it restores a project.
  See [Adapter contract](../develop/plugin-contract.md#settings).
- **5 November 2026.** The Audio Unit wakes its Latency work with a GCD
  `DISPATCH_SOURCE_TYPE_DATA_OR` source in place of Convolver's own thread
  ("Do AU-12"), although Apple does not document `dispatch_source_merge_data`
  as real-time safe. See [Adapter
  contract](../develop/plugin-contract.md#settings).
- **5 November 2026.** VST3 accepts a host rate that is not a whole number of
  hertz (VST3-9) and matches it strictly: no tolerance beyond floating-point
  rounding, never resampling; a mismatch keeps the filter, names both rates,
  and the filter plays again at its rate. The shared host layout keeps such a
  rate in an added field (`HostLayout::fractional_rate`) rather than turning
  `sample_rate` into a double, so the change stays additive. See [Adapter
  contract](../develop/plugin-contract.md#loading-and-failure).
- **5 November 2026.** `HostProcessor`'s ramps (gain, mix, bypass, mute) and
  its replacement crossfade last a fixed time, 1.33 ms and 5.33 ms, at every
  sample rate, rather than 64 and 256 frames: jrp chose "whichever is easier
  to use, for the final user" (PLUG-17). 48 kHz plays exactly as before. See
  [Adapter contract](../develop/plugin-contract.md#settings).
- **6 November 2026.** A filter plays on an input bus wider than its inputs:
  it reads the first inputs and ignores the rest, while its outputs must still
  match exactly. The dry rule for Mix and bypass follows the filter's own
  counts when a filter plays (extended 26 December 2026: its routes count
  too), so a 2→6 crossover still bypasses to silence and
  stays fully filtered at any Mix. The plug-in says which inputs are ignored,
  and the window must make any mismatch between host and filter plain to the
  user (jrp chose this after HOST-1's REAPER run, where REAPER gave the VST3
  six inputs on a six-channel track and the 2→6 crossover was refused;
  PLUG-23). See [Adapter
  contract](../develop/plugin-contract.md#channel-layouts),
  [channels](../use/plugins.md#channels).
- **7 November 2026.** With no filter playing, a kept filter that does not
  suit the host has a dry signal only if its own input and output counts are
  equal, as well as the host's, so a 2→6 crossover kept at the wrong rate
  stays silent under bypass and Mix (jrp: "Agreed", after the independent
  review of PLUG-23 found it bypassing full-range audio to every output).
  After a failed load with no filter kept there is no dry signal at all, as a
  missing or unreadable file records no counts. The same on a mono instance,
  and Convolver's own bypass and Mix pass nothing; an untouched instance with
  no filter still passes its input, and a failed replacement keeps the
  previous filter with its own behaviour (jrp, 7 November 2026: "After a
  failed load with no retained filter, Convolver should remain silent,
  including its own bypass and Mix controls. Apply this to mono too. An
  untouched instance with no filter can retain its normal pass-through
  behaviour. If a replacement fails, keep the previous filter and its existing
  behaviour. Host bypass/offline routing remains outside Convolver's
  control."). See [Bypass](../develop/plugin-contract.md#bypass), [bypass
  guide](../use/plugin-settings.md#bypass).
- **6 November 2026.** The plug-in window names the filter. The name, with its
  extension, comes first, with the status beside it and, under it, the
  filter's own sample rate, channels, length and speakers as labelled columns,
  while the Audio section gives the host's values, which need not match, as
  short labelled values ("Host sample rate", "Host channels", "Host block
  size") rather than prose (jrp, 7 November: "lay out the facts under the name
  so that they are easier to get"; "under Audio, we make some use of the
  duplication by showing the host's values"; "What's wrong with 'Host sample
  rate', etc, rather than the prose?"); a problem and its fix follow; Added
  delay goes, as the Latency row shows it ("adds 21.3 ms"); "A filter for…" is
  not shown while a filter plays (jrp chose layout 2 "but in the Audio section
  keep the info in layout 1", PLUG-22). The Status value Playing becomes
  Active, which stays true while the host is paused, and a new last value,
  Bypassed, shows while the host or the window bypasses Convolver (jrp chose
  "Active, plus Bypassed"). See [Window](../use/plugin-window.md),
  [status](../use/plugin-status.md#the-status-parameter).
- **7 November 2026.** Once the new engine is in, zero latency is the
  plug-ins' default, and the Latency setting stays and shows what a larger
  value saves ("Zero latency sounds like a good default (with an indication to
  the user of any gain from moving away from it)"; "Users will want control").
  A newly loaded filter plays as soon as possible, as today, rather than after
  the old filter's tail has played out. See [Edges plan, rank
  3](plans/2026-11-06-edges-over-other-convolvers.md#3-long-reverbs-at-low-cpu-and-latency).
- **7 November 2026.** Automatic gain is offered as a "Match loudness"
  checkbox, off by default ("You can add a match loudness checkbox, but leave
  it off"; EDGE-14). See [Edges plan, automatic
  gain](plans/2026-11-06-edges-over-other-convolvers.md#automatic-gain).
- **7 November 2026.** The Status value Not checked yet becomes Waiting, with
  the text "Filter loaded: 48000 Hz, 2 in, 2 out; waiting for audio settings
  from the host." in place of "checked when the host starts it", from jrp's
  Audacity walkthrough ("Waiting for audio settings from the host") and his
  request to make diagnostics "crystal clear and concise"; the LV2 label
  Running becomes Active, as in the other formats. Values and IDs are
  unchanged (DOC-9). See
  [Status](../use/plugin-status.md#the-status-parameter).
- **8 November 2026.** Choosing a Convolver `.vstpreset` in the window
  (PLUG-26, built 12 November 2026) loads the Gain, Mix and Latency saved in
  it too, as the host's preset menu does; a preset from `convolver-preset`,
  which holds only a filter, leaves the current settings. See
  [TODO](../../TODO.md) (PLUG-26).
- **8 November 2026.** A restored filter that has no saved name (an older
  project or preset, or a filter other than the one the saved name belongs to)
  is headed "Restored filter" in the plug-in window, in place of "From the
  saved project or preset", since the plug-in cannot tell whether the host
  restored a project or a preset (jrp's suggestion in his VST3-16 REAPER
  record, chosen on a decision card: "Yes, 'Restored filter'"). Presets made
  by `convolver-preset` carry the filter file's name for VST3, and PLUG-31
  goes in before the first preview (jrp: "Merge before preview"). See
  [Window](../use/plugin-window.md), [preset
  files](../develop/plugin-state-format.md#preset-files).
- **8 November 2026.** In Audacity the first preview supports loading a filter
  from Audacity's own preset menu only (the packaged presets, or one made from
  the user's filter with `convolver-preset`, in the all-users preset folder).
  In Audacity 4.0.2 a filter loaded from Convolver's window (Choose…, Recent,
  Reload, reloading when the file changes) plays but is not exported or saved,
  since Audacity stores a VST3 plug-in's state only after a parameter edit
  (VST3-17, reported upstream by jrp if he chooses); the guides and release
  notes say so, and the preset route is checked once (export, save and
  reopen). jrp first chose to fix it before the final tag, then, after reading
  Audacity's code path, chose "Narrow Audacity to presets" on a decision card;
  the fix waits until after the preview. See [Status: checks
  left](status.md#checks-left-before-publication), VST3-17 in
  [TODO](../../TODO.md).
- **10 November 2026.** LV2 gets Gain, Mix and Latency next (LV2-7), as
  control input ports with the symbols `gain`, `mix` and `latency_frames`, in
  its own pull request after the packaging one (LV2-5), now that jrp has
  lifted the runtime freeze for significant features (jrp chose "Yes, right
  after the packaging PR" in the project thread). See [TODO](../../TODO.md)
  LV2-7.
- **12 November 2026.** A file chosen in a plug-in (PLUG-33) follows the rule
  a preset follows: the host's outputs exactly and at least the filter's
  inputs. From a configuration list, the entry with exactly the host's inputs
  comes first; otherwise the entry for the host's rate and outputs with the
  most inputs below the host's plays (the first such entry in list order). jrp
  chose "Closest fit" after comparing it with "First that fits" and keeping
  lists exact, and after Roon's documented behaviour ("the closest match based
  on the channel layout and sample rate"), "so long as it is clear to the user
  what is happening": Status names the ignored inputs, and the Convolver log
  (for LV2, the host's log) and the window's reference lines name the entry
  chosen and why. The command line still selects exactly. See
  [Channels](../use/plugins.md#channels), [channel
  layouts](../develop/plugin-contract.md#channel-layouts).
- **12 November 2026.** A `.vstpreset` chosen in the window that holds no
  settings leaves Gain, Mix and Latency as they are (PLUG-26). This covers a
  preset from `convolver-preset` as decided on 8 November, and for now also a
  preset a host saved at exactly the default settings, which the saved state
  cannot tell apart because it records only settings that differ from the
  defaults. A later pull request (PLUG-35) makes the VST3 plug-in's saved
  state record its settings even at the defaults, so that presets saved after
  it load their settings in full; until then the guides say so. jrp chose this
  over resetting to the defaults and over keeping the limitation (decision
  card in the PLUG-26 thread: "Stick with the later PR solution and ensure
  that it's documented"). See [A preset in the
  window](../use/plugin-filters.md#a-preset-in-the-window), [TODO](../../TODO.md)
  PLUG-35.
- **12 November 2026.** The VST3 plug-in's saved state records Gain, Mix and
  Latency even at their defaults (PLUG-35), accepting that the first preview,
  0.12.12, which has no Latency 0, refuses VST3 projects and presets saved at
  the defaults from then on as damaged; the guides and CHANGELOG say so. jrp
  chose this over dropping PLUG-35 and keeping the limitation (decision card
  in the PLUG-35 thread: "Accept and document it"). See
  [Settings](../use/plugin-settings.md#settings), [host
  state](../develop/plugin-state-format.md#host-state).
- **12 November 2026.** Each kind of change does only the work it needs, so
  that changing one number never replaces the filter; where the table leaves a
  case open, "the main rule is not to surprise the user", comparing with the
  leading IR reverbs. History is kept for a settings-only change during
  continuous playback, also when it arrives inside a preset; initial
  restoration, an explicit host reset and reopening a project start clean; a
  real filter or Latency change replaces as before (PLUG-37, PLUG-38). See
  [Scope of each change](../develop/plugin-contract.md#scope-of-each-change).
- **20 November 2026.** PLUG-39 step 4a: the Audio Unit's diagnostics become a
  view of state by sharing the accepted filter, held immutable (something like
  `std::shared_ptr<const AcceptedFilter>`) by `HostFilter` and the
  control-side snapshot, rather than copying it into the snapshot or keeping a
  second diagnostic record that can drift. Only fully built filters are
  published; a snapshot captures the filter and its status together, so it
  never mixes generations; allocation, locking and the filter's final
  destruction stay off the audio callback. Tests show that an old snapshot
  stays valid after a replacement and that a refused replacement leaves the
  accepted filter. The public API change goes in 0.17.0 (jrp chose "A, share
  the accepted filter"). See
  [Plan](../archive/plans/2026-11-13-load-restore-consolidation.md#steps),
  [TODO](../../TODO.md) PLUG-39.
- **20 November 2026.** PLUG-27 is brought forward from parked, after jrp's
  Audacity run of 0.14.0 refused a 48 kHz `.cfg` chosen before playback
  against Audacity's placeholder 44.1 kHz
  ([record](../archive/reviews/2026-11-20-vst3-17-audacity.md)). In VST3 and
  the Audio Unit a chosen single IR file or `.cfg` is kept and checked when
  the host supplies its audio settings, as presets are; a file that does not
  suit is still refused while the host plays. A configuration list waits for
  the rate and channels: chosen before them it is refused as any file is, with
  jrp's words "No entry selected. Play audio once so Convolver can check the
  host's sample rate and channel counts, then choose the configuration list
  again.", and the saved state format is unchanged. This replaces, for chosen
  files only, the 13 November rules: VST3 checked one against a start that
  never played, and the Audio Unit checked every request once its formats were
  known. So while the host has stopped the plug-in, a file that does not suit
  replaces the working filter and plays silence at the next start, with the
  reason, instead of being refused. The Audacity check then re-runs the
  no-playback walkthrough (jrp: "A — bring PLUG-27 forward", then "A — ask the
  user to play once, then choose the list again"). Until the host plays a
  chosen file, Status says "Filter selected. Waiting for the host's audio
  settings." with the file's name still shown, even after a brief start at
  another rate; once playback or an export confirms a mismatch, it says Silent
  with both rates (jrp: "A — show 'Waiting for audio settings.'", 20 November
  2026). A list with no entry for the configuration the host last ran with,
  chosen while the host is not playing, is refused as a normal mismatch naming
  that rate, with "If the host has not played audio at your project's rate
  yet, play audio once so Convolver can check the host's sample rate and
  channel counts, then choose the configuration list again." added to the fix;
  no guess at whether a start was Audacity's (jrp, 21 November 2026). The
  waiting ends only when Status is read while the host runs the plug-in and
  has processed audio in that start (in VST3 that read is Convolver's window,
  open during playback, or another message to the plug-in such as a Bypass
  change, since the host's Status control does not ask; in the Audio Unit also
  the host's Status read), never by counting blocks; if the host stops before
  that, Waiting may return, and the filter stays selected either way (jrp: "A
  — drop the one-block rule", 21 November 2026). See [Contract: loading and
  failure](../develop/plugin-contract.md#loading-and-failure),
  [plug-ins](../use/plugin-filters.md#loading-a-filter).
- **21 November 2026.** PLUG-39 closes with step 6. While the processor
  runs, the tail the host reads stays at the longest filter it has played,
  so audio already ringing out has time to finish after a short filter
  replaces a long one; once the host deactivates the VST3 plug-in or
  uninitializes the Audio Unit, the reported tail and the window's
  Ring-out row describe the filter the user has selected. The plan's final
  REAPER and GarageBand check stays open as status checks 2, 5 and 8 on
  the next preview rather than holding the item open (jrp: "A — close
  PLUG-39 when #256 merges and take 0.18.0"). See [Contract: replacement
  and threads](../develop/plugin-contract.md#replacement-and-threads),
  [consolidation plan](../archive/plans/2026-11-13-load-restore-consolidation.md#steps).
- **21 November 2026.** PLUG-40, from jrp's Audacity pass: once the host's
  settings are known, a list refused before them says so, in Status and the
  window from the same known layout ("The host's settings are now known
  (48000 Hz, 2 in, 2 out): choose the configuration list again.", rather
  than "now plays at", since the host may have stopped; jrp chose "Say the
  settings are known now" over loading it automatically on first playback
  or leaving the old text). Then jrp: "Make this the least clunky possible
  while safe? Don't make the user choose again unnecessarily": the list is
  read again by itself, as if chosen, when Convolver's window reads its
  report while the host plays audio through the plug-in, on the window's
  thread, so the project is marked changed as for a chosen file; never from
  the audio thread or a start, and once per refusal. The drop hint is not
  offered after a refusal. The independent review then found that the
  "now known" wording, taken from any configuration the host had started
  with, would after Audacity's 44.1 kHz flush send the user to load the
  wrong entry, so it is shown only for a configuration the host has been
  seen playing with. See [Contract: loading and
  failure](../develop/plugin-contract.md#loading-and-failure),
  [plug-ins](../use/plugin-filters.md#loading-a-filter).
- **21 November 2026.** PLUG-42, from HOST-10's Ardour 8.4 runs (a preset
  loaded just before Ardour restarted the VST3 plug-in with the outputs set
  in Pin Connections was refused, never tried at the outputs that suited
  it, and saved as a failure). Asked whether a filter refused only for the
  channels should be tried again when the host restarts the plug-in with
  channels that fit, jrp: "Yes. That's what the user would expect." Then,
  choosing "fix the Ardour case now and record the other case in TODO":
  in VST3 and the Audio Unit, when no working filter plays, a filter that
  does not suit the host's rate or channels is kept, saved as the filter,
  and the user is told it waits for compatible audio settings; it plays at
  the next start with a matching rate and channel layout. When another
  filter already plays, it stays and the new choice is refused, so "a user
  who sees that refusal should be able to trust that restarting playback
  won't unexpectedly switch filters". The latest choice is the one kept,
  and the rate counts as the channels do. Holding a refused replacement
  beside the playing filter is revisited only if a user asks (PLUG-43).
  LV2, whose configuration never changes, refuses as before. See
  [Contract: loading and
  failure](../develop/plugin-contract.md#loading-and-failure),
  [plug-ins](../use/plugin-filters.md#when-a-filter-does-not-fit).
- **21 November 2026.** From the interface review (PLUG-44), jrp chose
  "Fixes now, presets later": a filter kept until the host's settings
  suit it shows Waiting rather than Load failed (answering PLUG-42's open
  question); the window states each fact once, which merges the host's
  rate and channels into one Host line when they suit the filter, partly
  reversing the 6–7 November choice to show the host's values beside the
  filter's even when equal (they still show separately, and marked, when
  they differ); Loudest peak becomes Worst-case peak; generic host views
  get the played gain, Latency times and VST3 short names; built-in
  example presets wait until after the preview (PLUG-45). See
  [status](../use/plugin-status.md#the-status-parameter),
  [window](../use/plugin-window.md).
- **22 November 2026.** jrp approved the
  [mock-up](https://claude.ai/artifact/2WrL3kAy39753gfJtkW3sn) of the
  window's settings and file button ("Go ahead"): Gain mode inside the Gain
  row, one Choose Filter menu for every file action ("do we need choose +
  recent + reload? Can we not do that in one button?"), and "won't clip"
  rather than no note for a Worst-case peak that cannot clip, since a blank
  note could mean safe or unchecked.
- **26 November 2026.** From the window's design review, jrp chose
  "Everything except the naming": a steady window height (replaced
  29 November 2026), Worst-case peak
  naming Estimated for long reverbs, Audio Unit change gestures, the
  warning colour for a silent kept filter, a Gain slider taper, a visible
  reload note, file names in the Cause, a Ctrl-click reset on Windows and
  plainer no-filter words. Choose File… as a one-click `NSComboButton` only
  if it could carry the fix's accent highlight; it cannot, so Choose Filter
  stays a pull-down. Then the Gain mode names Manual, Estimated and
  Clip-safe, replacing Set, Estimate and No clipping (jrp: "Go with 1. And
  align documentation"). See [settings](../use/plugin-settings.md#settings),
  [the window](../use/plugin-window.md).
- **26 November 2026.** Later the same day, jrp chose tooltips on the
  window's controls (what Gain and Mix do and the click that resets each,
  the value boxes, the status word, the filter's facts) and, from his own
  look at the window: darker secondary text and a status word in the
  ordinary text colour on macOS; Host block size moved from Audio to the
  file, software and log lines, as the host's own and not delay Convolver
  adds; the Latency row saying "adds no delay" at 0 frames. See
  [the window](../use/plugin-window.md).
- **28 November 2026.** The Windows window draws the status word in the
  ordinary text colour, as macOS does, with the status colour on its dot:
  filled for Active, Load failed and Fault, a grey ring for Waiting,
  Bypassed and No filter, as macOS draws filled and outline symbols (jrp,
  "Yes, match the Mac"). See
  [Convolver's window](../use/plugin-window.md).
- **29 November 2026.** The window puts Choose Filter on its own row
  directly under the filter's facts, aligned with the filter's name, with
  the one-line reload (watch) note beside it, and shows a refusal or warning
  immediately below it, only when the report has something to say; no space
  is reserved for a message and the slot no longer keeps the height of the
  tallest message shown. This replaces the steady window height chosen on 26
  November 2026 (PLUG-52). The filter's name and status keep the full width,
  the labelled filter facts and the host's values stay (decision of 6
  November 2026), and ordinary bypass with a dry signal needs little beyond
  the checked box and Bypassed, while a bypass with silent outputs says so
  (jrp: "That puts the action next to the filter it replaces and keeps it in
  the same place when someone needs to try another file"). See PLUG-76 in
  [TODO](../../TODO.md).
- **29 November 2026.** No partition or block-size setting for users, and
  no timing of partition layouts when a filter is loaded or its gain
  estimated. The planner already chooses the cheapest stages for each
  filter and Latency; the balance between mean cost and the largest
  callback depends on the host's buffer, rate, processor and other
  plug-ins, which the plug-in cannot know, and timing at load would vary
  between sessions; Latency is the user's setting for the trade-off (john:
  findings "to document, so that we don't revisit"). See
  [largest block and Latency on Apple silicon](../develop/fft-measurements.md#largest-block-and-latency-on-apple-silicon).
- **29 November 2026.** The badge beside the filter name describes playback.
  A refused choice belongs beside Choose Filter in the instance that received it.
- **4 December 2026.** The Status line keeps its short ASCII wording and
  does not add the filter's name: in a short host field, what plays and why
  is worth more than a long file name, which the window already shows (jrp,
  accepting an external review of text encoding). Text the plug-in gives
  the host is converted so that Unicode would arrive intact if it is ever
  added. See [format notes](../develop/plugin-contract.md#format-notes).
- **4 December 2026.** jrp adopted the whole diagnostics audit of 0.22.79:
  Waiting split into Waiting for host and Mismatch, the Gain mode labels
  Auto (Estimated) and Clip-safe (Static), and every window rename, taking
  the clearer or more consistent of two offered wordings, otherwise the
  first. Status words stay without "(silent)": Status never names silence
  that is not happening. See
  [Convolver's window](../use/plugin-window.md).
- **4 December 2026.** jrp kept silence after a failed load or restore with
  no filter (the 21 October decision stands): after a failed load the user
  expected a particular filter, and passing dry audio could make a broken
  session sound plausible; equal channel counts say nothing about whether
  the missing filter attenuated or corrected the room. A deliberately empty
  instance still passes audio. A refused replacement keeps "Load failed,
  previous filter kept". See
  [status and the Convolver log](../use/plugin-status.md).
- **5 December 2026.** A plug-in user chooses a filter list once; Convolver
  selects the appropriate filter as the host changes sample rate or channel
  counts, and saves the complete usable list with the project. No new
  user-facing settings or modes. Refuse incomplete or oversized lists as a
  whole with a clear explanation, keeping the previous filter; choosing an
  individual configuration remains an explicit recovery route. Implement
  after 1.0. See the [portable filter lists plan](../archive/plans/2026-12-05-edge-1-portable-filter-lists.md).
- **5 December 2026.** When no entry in the accepted list fits the host
  and the list includes a crossover (a retained filter with unequal input
  and output counts), the plug-in stays silent, even with its bypass on
  or Mix set fully dry. This prevents unfiltered audio reaching crossover
  outputs. Keep the list. Tell the user why bypass is silent and which
  sample rate and channel counts would select an entry.
- **6 December 2026.** Restored state: "always keep valid restored state
  and judge it against the host's live format". Malformed, unreadable or newer state is still refused at once, and
  a file chosen in Convolver's own window while the host plays can still be
  refused. The cost jrp accepted: a wrong-rate preset from the host's
  preset menu while a filter plays switches to Mismatch (silent) instead of
  being refused. Replaces the rule of 13 November 2026 that refused
  restored state once the host's settings counted as known. See the
  [adapter contract](../develop/plugin-contract.md#loading-and-failure).
- **6 December 2026.** "Make Mismatch play pure silence (same as Load
  failed)": a kept filter that does not suit the host has no dry share,
  and Convolver's own bypass is silent too, with the reason shown; the
  user can use the host's own effect bypass. This generalises the EDGE-1
  crossover rule of 5 December 2026 to every kept filter, and replaces
  PLUG-42 and PLUG-44's dry share for a kept filter (21 November 2026) and
  the rule of 7 November 2026 that both counts be equal. See
  [bypass](../develop/plugin-contract.md#bypass).
- **7 December 2026.** LV2 keeps valid restored state that does not suit
  the instance too: it plays silence, logs the mismatch and shows Load
  failed on the `status` port, and saving keeps the filter, so a session
  opened at another rate never loses it. A file given through `patch:Set`
  is still refused. One rule across the three formats. See the
  [adapter contract](../develop/plugin-contract.md#loading-and-failure).
- **11 December 2026.** jrp promoted PLUG-45 ahead of the meters and
  further performance work, to make a first sound two clicks. He chose
  eight examples that show what convolution can do (Echo, Ping-pong, Small
  room, Concert hall, Cathedral, Reverse swell, Telephone, Identity; not
  Repeat), and that they ship as generated FIR files rather than being
  synthesised in the plug-in: each a configuration list inside the plug-in's
  bundle, listed under Choose Filter > Try an Example, with identical
  copies in the package's examples, made once and copied to both places;
  choosing one leaves Recent Filters and the file dialog's folder alone and
  saves as any chosen list does. He preferred this to factory presets for
  each format, since it reuses configuration lists and shows users how to
  build such filters. To keep the package and projects small he chose
  16-bit files at all four rates (44.1 to 96 kHz), keeping the
  single-sample direct impulses as 32-bit float so that unity gain stays
  exact, and the saved-state format unchanged.
- **12 December 2026.** jrp set the reverbs' lengths: Small room 0.45 s,
  Concert hall 2.3 s, Cathedral 6 s, Reverse swell 1.5 s, and added
  Reservoir, a 30 s, 24-bit reverb for ambient music, drones and sound
  design, in the same menu and the same single download, since the
  examples exist to save clicks. A list holding it for every layout at
  four rates would need about 166 MB of saved state, so he chose stereo
  only at all four rates (about 63 MiB, inside the 64 MiB limit); it does
  not play on other tracks. It adds about 50 MB to each copy of the examples. See
  [your first sound in a host](../use/first-sound-in-a-host.md#try-an-example).
- **11 December 2026.** The LV2 plug-in, which has no window, gets two
  read-only output control ports for the meters, appended after the
  existing ports so none changes number: the output peak in dBFS and the
  samples over full scale. Hosts such as Ardour and Carla show them as
  meters.
- **13 December 2026.** Auto-Reload notices an edit that keeps a file's
  size and modification time through the file's identity (volume and
  file number), read with the size and time, not through the system's
  file notifications (#637, closed) and not through the change time:
  a permissions or tag change alone does not reload the filter, and an
  in-place rewrite that sets its old size and time back needs Reload. See
  the [plug-in window](../use/plugin-window.md).
- **12 December 2026.** Filter banks: eight slots, A to H, with names the
  user can edit, each holding a filter, `.cfg` or configuration list
  (lists keep choosing by the host's format); a slot keeps its letter when
  another is removed; a single filter stays as simple as today, and a bank
  of two gets one-click comparison. Host switching (automation, VST3
  program changes, the LV2 port) is offered only for a bank whose every
  slot, with its gain and matching figures, is prepared inside the load;
  whether a bank qualifies follows from its sizes alone, never from
  machine load, with 256 MiB as the first memory target, to be fixed by
  measurement. A host switch is never late: a selection that cannot be
  honoured leaves the accepted filter playing, explains why and recalls
  correctly. Larger banks switch from the window, which says each switch
  prepares the filter first. "Repeatable rendering is fundamental." See
  [switching](plans/2026-12-12-filter-banks-outputs-and-display.md#switching).
- **12 December 2026.** After an accepted Auto-Reload the version before
  is kept automatically: "Before (19:42)" and "Now (19:47)", with Keep
  Before and Keep Now (on 13 December jrp dropped the slot letters, which
  confuse a user with one filter). Later revisions replace Now until the user starts
  comparing; then Auto-Reload pauses. Keeping never writes the source file
  or makes it reload at once; closing the window keeps the comparison. A
  project saved during a comparison holds whichever version is selected:
  a project reopens sounding exactly as it did when saved. See
  [Auto-Reload keeps the version before](plans/2026-12-12-filter-banks-outputs-and-display.md#auto-reload-keeps-the-version-before).
- **12 December 2026.** Level matching uses EDGE-14's K-weighted pink-noise
  measure (uncorrelated inputs, outputs weighted equally), is off by
  default, and turns the compared filters down to the quietest one's
  effective level, never up; the adjustment is shown, Clip-safe stays
  safe, silent filters are left out, and it is stated to apply to the
  filtered signal. Blind comparison randomises labels, hides what would
  tell the filters apart (the display by default), keeps the log, offers
  level matching (declinable) when it starts, has an obvious Reveal and
  restores the previous settings when it ends; ABX is deferred. See
  [level matching and blind mode](plans/2026-12-12-filter-banks-outputs-and-display.md#level-matching-and-blind-mode).
- **12 December 2026.** The Outputs panel is per instance and acts after
  the filter, Mix and Bypass, with alignment staying on during Bypass and
  saying so: Trim −24 to +12 dB in 0.1 dB steps; Delay 0 to 50 ms in whole
  samples, entered in ms or samples with single-sample steps; Polarity
  Normal or Inverted; Mute saved, Solo a temporary audition, Mute taking
  precedence over Solo, with Clear Solo, Reset Peaks and Reset Alignment.
  Settings made for one speaker layout are never applied to another;
  theoretical peaks and Clip-safe include the trim; the table stays
  compact. (The trim range, the layout rule and the trim's part in Clip-safe
  replaced 26 December 2026.) Host automation of these settings is deferred. See
  [the outputs panel](plans/2026-12-12-filter-banks-outputs-and-display.md#the-outputs-panel).
- **12 December 2026.** The filter display follows the mock-up: all five
  views, the overlay, difference, summary, cursor, smoothing and Copy Data;
  it says what it leaves out (on 13 December jrp made the default the
  effective response, with speaker settings and level matching, and the
  designed response the Filter only option). The user's display preferences are remembered; refusal
  messages stay immediately beneath Choose Filter; the display opens by
  default only where the host and the screen's height allow. The load
  figures under Technical details are called "Processing time" and are
  figures only (callback budget, average, maximum, overruns), with no
  gauge or coloured indicator. See
  [the filter display](plans/2026-12-12-filter-banks-outputs-and-display.md#the-filter-display).
- **13 December 2026.** The bass advisory appears for a boost of more than
  +6 dB below 100 Hz, as a starting point; it stays informational and
  separate from the clipping exceptions, which come from the effective peak
  bound. `convolver-preset` writes a bank with `--bank` and a repeatable
  `--slot LETTER=FILE` (`convolver-preset --bank --slot A=reference.cfg
  --slot B=corrected.cfg --name "Living room" comparison.vstpreset`),
  leaving every single-filter command unchanged. Host switching's memory
  budget starts at 256 MiB; the final limits are set by measuring
  preparation time, memory and the worst-case switching cost, and larger
  banks keep switching from the window. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).
- **15 December 2026.** jrp requested a 16-channel trial for VST3 and AU
  (EDGE-8), keeping the existing routing and saved-state size limit.
- **13 December 2026.** After the first native measurements of Option E
  and two outside reviews of them, jrp set the rule that settles the
  window's layout: "Listening is the default activity. Analysis is
  available when wanted. Calibration is available when needed. Problems
  are impossible to overlook." The work comes in three stages: step 0
  validates the design only (native mock-ups with today's controls, every
  everyday state and legitimate extremes, accessibility, a usability
  walkthrough); a separate pull request then rebuilds today's window to
  the agreed layout with today's functionality; filter banks and the
  later features follow. Rebuilding the window together with banks would
  couple a large interface change to switching, saved state and the audio
  lifecycle. The selected speaker becomes one row with **▸ Adjust** (Trim,
  one Delay box with a unit menu, Polarity, the peak so far, Reset
  Alignment), showing when adjustments exist; the difference strip under
  a Frequency comparison stays on by default; today's Gain and Mix sliders
  and typed values stay; the wording is **Plot shows: Effective
  response ▾**, **Match levels**, **Polarity:**, **Reset Alignment…**,
  the version under the playing slot's name ("Version 3 · matched
  −1.6 dB"), "Mix 30% wet", **More about this difference** and legends
  with full names; every figure says what its decibels are
  relative to; "Which correction do you prefer?" stays once an
  uncorrected reference is marked; exceptions are never collapsed to make
  room. 560 × 640, 760 × 680 and 960 × 680 are working targets, simplified
  and measured again before any grows. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **13 December 2026.** On the second native measurements of Option E,
  jrp kept the working sizes (560 × 640, 760 × 680, 960 × 680), which
  the everyday layouts meet with 8 points between sections instead of
  10, and kept grow first, then scroll, for Before and Now and the
  exceptions. The Play button keeps its full words, since shortening them
  hides which slot is the uncorrected reference and still fails with long
  names: the two sides are equal and **Change D…** is a menu of its own
  beside them. Keep means keep: a version that changed on disk during a
  Before and Now comparison never loads in place of the one kept; only
  Reload or the next save brings it, and the confirmation says so. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#the-window).
- **15 December 2026.** After an outside review of the measurements at
  4eb92c1, which found that the layout fitted its examples with almost
  no tolerance, that problems never shortened, fixed top and bottom
  regions and a host that will not resize cannot all be guaranteed, and
  that the probes missed words cut short, jrp chose bounded problems and
  three workspaces, a refinement of Option E rather than a redesign. No
  problem may be silently hidden or dismissed: a persistent summary with
  severity and count, the most serious problem with its remedy, the full
  list one click away and a fallback for one problem too long for its
  area (replacing the 13 December rule that none is ever shortened).
  **Analysis** (the default: plot, difference strip, findings, the
  selected-speaker row, Plot options contextual to the plot),
  **Speakers** (complete monitoring and calibration, beside Analysis where
  space permits) and **Details** (technical information and diagnostics);
  switching keeps selections, adjustments, the cursor and scroll
  positions. A shared, content-driven layout policy sets minimum
  dimensions, overflow priorities and responsive behaviour, permanent
  tests keep its checks, and the design is measured again at the three
  working sizes before any grows. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
- **19 December 2026.** Decision 19 added a workspace bar, about 30
  points, so the comparison no longer fitted 560 × 640 and 760 × 680.
  jrp moved **Bypass** from playback to the top line, beside the Status
  that says whether the filter is processing, and trimmed the top and
  bottom margins from 14 to 12 points; measured, the comparison then fits
  all three working sizes on macOS and Windows with "Which correction do
  you prefer?" kept, so no size grows. He preferred this to dropping the
  question (an outside review's suggestion), letting Analysis scroll, or
  growing the sizes. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes).
- **19 December 2026.** An outside review found that Speakers shown
  automatically beside Analysis from 1,152 points narrowed the plot from
  1,151 to 760 points wide, against the rule that a wider window never
  narrows it. jrp chose to show Speakers beside Analysis only on the
  user's request, remembered with the display preferences, where both
  columns' measured least widths fit, with Analysis taking all the width
  left; where the window becomes too narrow, Speakers is a workspace again
  and the user stays in their workspace. A draggable divider was not
  chosen. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
- **19 December 2026.** After his walkthrough of the mock-up, in which
  someone who only wants to apply a reverb could not tell whether to pick
  Analysis or another workspace, jrp chose to label the workspace bar
  **Show:** and call the default workspace **Response**: "Show: Response ·
  Speakers · Details". Before and Now keep their names, with the newer
  version on disk on a line of its own and the note saying what Reload
  replaces before it is pressed. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes).
- **19 December 2026.** After the second walkthrough of the mock-up, jrp
  let the Speakers workspace scroll at 560 × 640 where it must (Windows at
  125% to 200% needs up to 22 points more), keeping "These settings apply to
  every filter in the bank." immediately below the Adjusting heading on
  every system and display scale, provided the fade cue shows, every
  control and explanatory line stays reachable and no text is cut at the
  bottom without the cue. Subject to the checks of the walkthroughs'
  findings, he agreed Option E as the design direction. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
- **19 December 2026.** Until the plot arrives (step 7 of the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery)),
  the workspace bar offers **Show: Speakers · Details** and opens on
  Speakers, with today's output levels, so the bar never offers an empty
  workspace. Response joins in step 7 and becomes the default then. The bar
  and the workspace are laid out for all three now, so adding Response
  needs no further structural change to the layout (decision 24).
- **19 December 2026.** Step 1 kept lean after an outside review of
  #675 (decision 25 of the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions)):
  no abstraction without a production caller; the meters change only
  Speakers' words, never the problems area, a selection or the window's
  size; one problem shown whole with Cause and Fix apart and a typed fix;
  Speakers lists each output's speaker and route before playback;
  clipping stays in Speakers with a sign on the bar. More than one
  problem, Review All…, the quiet line and the layout policy's sizes are
  deferred to steps 2 and 7.
- **19 December 2026.** Colours (jrp): orange for Mismatch, Silent and
  Audio fault, in the problems area as in the Status beside it; red only
  for Load failed and refused files. The words and the symbols' shapes
  say the same without the colour, and each status colour has at least
  4.5:1 contrast against the window's background in Light and in Dark.
- **19 December 2026.** After jrp's review of the window at 689c47cc: the
  problems area gives the Fix before the Cause, so it shows before the
  text scrolls; the note under Speakers' levels is one line, with the
  whole explanation as its tooltip; the output names and levels are in
  the window's text size; and the bar says **Outputs** instead of
  Speakers while no output has a speaker's name.
- **19 December 2026.** When a host changes the sample rate while the
  plug-in runs, Convolver accepts the new rate and starts again at it: a
  configuration list switches to its entry for the new rate; with no
  matching filter it keeps the configuration, shows Mismatch and plays
  silence, in bypass too; when the original rate returns it plays that
  filter again. The old history is cleared and the change logged. The
  filter is never resampled or played at the wrong rate (jrp, after the
  foobar2000 2.26.4 host test).
- **19 December 2026.** For prepared filter comparisons (EDGE-4), keep
  the playing filter at full level while the incoming one builds up its
  history. A deterministic wait is acceptable, a gap in the music is not.
  Set the wait at preparation, independently of callback size and machine
  load, then crossfade over 5.33 ms. Test delayed impulses, linear-phase
  corrections and rapid switches
  ([filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#what-switching-sounds-like)).
- **20 December 2026.** A selection during a prepared switch's warm-up
  replaces that switch, because nothing of the pending filter has been
  heard. Selecting the filter still playing cancels the switch, and
  selecting another starts that filter's warm-up at once. Only a
  crossfade already under way finishes first. The warm-up stays the
  incoming filter's full tail until a shorter rule, such as the remaining
  energy falling below −80 dB, has been compared in renders and by
  listening
  ([filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#what-switching-sounds-like)).
- **20 December 2026.** Run the two filters under comparison continuously,
  including the selected pair in a larger bank. Leave the other prepared
  slots idle. Warm a new partner while the playing filter carries on.
  Keep ordinary single-filter playback at its existing cost
  ([filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#what-switching-sounds-like),
  [measurements](../develop/fft-measurements.md#continuous-ab-comparison)).
- **20 December 2026.** Fix the stale VST3 Status in hosts that keep their
  own copy of each value before the next release, rather than release with
  the limitation and fix it later (jrp, "Fix first, then release", after
  the Carla job failed on the v1.4.30 tag). Replaces the 19 December 2026
  entry that accepted the lag as a documented limitation. See
  [plug-in diagnostics](../develop/plugin-diagnostics.md).
- **20 December 2026.** The window's button that starts the level and
  processing measurements afresh is called **Clear Peaks**, not Reset
  Peaks, which did not say what it does (jrp, after the v1.4.31 Mac smoke:
  "It names exactly what gets cleared"), with a tooltip that says
  measuring starts again at once and the sound and settings stay as they
  are. The planned Outputs panel's reset uses the same name, replacing it
  in the 12 December 2026 Outputs panel entry. See
  [Convolver's window](../use/plugin-window.md#what-the-window-shows).
- **21 December 2026.** PLUG-102's walkthrough with a listener new to
  Convolver runs once step 7 of the filter banks plan has made Response the
  window's default view, not on today's window: a tester is new only once,
  and should meet the window most users will get. The host checks go ahead
  now. See [the window in a host](../develop/host-testing.md#a-newcomers-walkthrough-of-the-window).
- **21 December 2026.** A new CLAP Latency waits until the host restarts
  the plug-in, the old Latency playing meanwhile and Status saying so.
  Ambisonics are ACN order with SN3D or N3D; FuMa is refused. Bitwig's
  remote-control page (Gain, Mix, Gain mode, Bypass) and offline renders
  skipping the real-time timing are kept. See
  [latency and restarts](plans/2026-12-21-clap-adapter.md#latency-and-restarts).
- **21 December 2026.** jrp asked for "optional" support of PreSonus's
  `IGainReductionInfo` in the VST3 plug-in. Read as an optional host
  extension: offered to every host, used only by hosts that know it, with
  no build switch and no new dependency.
- **21 December 2026.** jrp chose that the meter shows any cut the Gain
  makes, Manual's included, not only Estimated's and Clip-safe's. See the
  [plug-in contract](../develop/plugin-contract.md#settings).
- **21 December 2026.** jrp: the meter reads 0 at Mix 0%, where only the
  dry signal plays, as under bypass, and keeps the cut for any Mix above
  0%; and it shows the steady cut, since Convolver has no dynamic gain
  reduction and showing the cut that plays is the meter's point.
- **21 December 2026.** The plug-in window has no widest width: "readability
  the constraint on the contents, and available screen space the
  constraint on the window". The Response plot uses all the width; the
  Routing and speaker tables widen their columns where useful; Technical
  details and error messages keep to about 70 to 80 characters a line;
  file names and paths use the width to cut less; Gain, Mix and Latency
  keep their labels, controls and values together; buttons keep their
  natural size. The 560-point least width stays, and the 1,600 points of
  the plan's test range is not a limit. Acceptance: making the window
  wider never makes it harder to read or operate, tested at laptop,
  desktop and ultrawide sizes on macOS and Windows. See [the plug-in
  window](../use/plugin-window.md#opening-the-window).
- **22 December 2026.** After the independent review of #772, jrp agreed
  to its four design improvements ("yes, please go for the design
  improvements"): the workspace bar stays still when a problem appears or
  clears; the notes under Gain and Mix (and beside Latency) take one line
  (undone the same day, below); the Windows panes scroll by moving a content window, as macOS
  does; and which parts of the top line give way, how the least height is
  composed and what of a message stays in view are decided once, in the
  shared model. Where the bar goes was not jrp's choice (see the order
  below). Giving the
  explanation's height up first made it follow the workspace's content,
  so opening a disclosure moved it under the pointer: the height is now
  shared out only when the size, the problem or the workspace changes,
  and a change inside the workspace scrolls it instead. The problem's
  explanation still gives up height before the plot, as the plan says;
  jrp approved that order on 22 December 2026 (below).
- **22 December 2026.** The notes under Gain and Mix and beside Latency
  keep slots as tall as the longest note, and wrap in full: one line each
  cut "bypass plays silence" from every Mix note at 560 wide.
  "Readability and stability justify the extra 25–30 points. A warning
  that bypass plays silence is important enough to warrant permanent
  space whenever applicable" (jrp). Every note is tested at the least
  width on macOS and Windows.
- **22 December 2026.** jrp confirmed the full-height slots after an
  outside review of #772 suggested shorter or shared notes: "Keep the
  full-height Playback notes. Readability and stable controls outweigh the
  occasional blank space. Measure the cost at 560 × 640 on both platforms.
  I'd reconsider only if the remaining workspace becomes genuinely
  difficult to use."
- **22 December 2026.** From the
  top: the top line, the filter's description, the workspace bar, the
  problem with a line across the window under it, the workspace, playback.
  The outside review pointed out that the problem, between the bar and the
  workspace, read as part of the workspace, and that the description
  belongs with the filter's name. The description keeps its one line's
  room with no filter, so the bar never moves. The alternative was the
  problem above the bar, which would move the bar each time one appears.
  jrp approved this order, and the explanation giving up height before
  the plot, as #772 merged (22 December 2026, 17:07Z): "Keeping the Show
  bar stationary makes switching views predictable. Scrolling a longer
  explanation first preserves useful plot space while keeping the
  essential problem and fix visible."
- **22 December 2026 (a proposal, settled without jrp, who can change
  it).** Plot options becomes a pull-down menu later, as PLUG-111 in
  [TODO](../../TODO.md), not in this change: when the plot fills its room,
  the row Plot options opens lies below what the window shows, and a menu
  opens nothing in the window. The alternatives were to leave it, or to
  put the options above the plot.
- **21 December 2026.** The plug-in window's frame is stable: "Once
  opened, the plug-in window changes size only when the user or host
  resizes it. Changes to its contents never change its external
  dimensions." The top and playback stay where they are, the workspace
  takes the height between them and scrolls inside it, errors stay
  salient (the explanation may collapse, but what was refused and what
  still plays stay in view), readability governs the layout, and space a
  warning or a disclosure gives back goes to the workspace. The window's
  size becomes an input to its layout. Refinements the same evening: the
  window opens at the size the user last chose, or 560 × 640; the least
  height is measured from the native controls and never from what is
  showing; playback reserves its notes' slots ("a little whitespace is
  preferable to moving controls"); no button to collapse the
  explanation, which keeps the refused file, what still plays and the
  fix in view; the workspace bar stays put and the workspace scrolls,
  avoiding nested scrolling and keeping each workspace's scroll position
  and focus; a host that forces the window smaller keeps everything
  reachable and Bypass in view. "Nothing moves under the user's pointer
  unless the user deliberately moves or resizes it." See the
  [layout policy](plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
- **21 December 2026.** The windows keep native AppKit and Win32 controls
  with a layout policy in shared C++, a separate decision from the stable
  frame: first remove the decisions the two windows duplicate, each system
  measuring and drawing its own controls. A custom vector interface is too
  much accessibility work; a WebView is worth a prototype only if demand
  for a Linux window justifies it; a separate inspector may suit advanced
  offline analysis.
- **22 December 2026.** Plot options becomes a pull-down menu: "Keep all
  four controls in the menu at every width, remove the 760-wide special
  case and remembered open row, and keep Technical details foldable.
  Consistent placement across window sizes makes the controls easier to
  find and simplifies the layout." The four are Smoothing, Show Cursor,
  Show Paths and Copy Data. The alternative was to keep some of them on the
  Plot shows line from 760 wide. jrp then agreed to the design's five
  recommendations: an item that does not apply to the view is greyed, not
  left out; Smoothing is a submenu named with its choice; the Frequency
  view names its smoothing under the plot; Show Cursor stays two clicks,
  with no key of its own; and PLUG-113's level bar fix goes in the same
  pull request, in its own commit. See the
  [design](../archive/plans/2026-12-22-plot-options-menu.md#choices).
- **24 December 2026.** Besides AU-28's rule for hosts that keep the
  window's size, every window leaves room for the host's frame on the
  monitor the host's window is on, so that no host opens it off the screen,
  named or not (jrp, agreeing the review of 24 December 2026).
- **26 December 2026.** When a comparison ends, the filter kept stays at the
  level just heard: any reduction that matching gave it moves into Gain, the
  window says so and it can be undone, and nothing gets louder suddenly.
  Comparing leaves Auto-Reload running, with Before fixed and Now following
  each save; only a blind comparison pauses it. Blind rounds repeat, each
  drawn independently, with **I Prefer This One**, **No Preference** and
  **Again**, and are counted until Reveal, for the session only. A filter
  that replaces one during playback warms up first while the old one plays
  on, for its tail or 3 seconds, whichever is shorter; the window shows that
  it is pending, and the newest of several requests wins. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).
- **26 December 2026.** In the Outputs panel, Trim only cuts, from −24 to
  0 dB, and no calculated gain counts it, so a trim never makes a speaker
  louder and never moves another. Output settings stay with their output
  number when a filter's routing changes, with a prominent notice, because
  withholding them on a reload could lift a protective mute or attenuation.
  These replace the trim range, the layout rule and the trim's part in
  Clip-safe of 12 December 2026. See
  [speaker safety](../archive/plans/2026-12-26-outputs-panel.md#speaker-safety)
  and
  [when the filter changes](../archive/plans/2026-12-26-outputs-panel.md#when-the-filter-changes).
- **26 December 2026.** The rest of the Outputs panel's design. A preset or
  undo that holds no output settings leaves the present ones alone, with a
  prominent notice: a protective mute comes before an exact undo. Solo lasts
  until it is cleared or the project reopens, exports included, with a warning
  in every view. **Save Aligned Copy…** is the panel's last step; it never
  overwrites the original or applies an alignment twice. When the copy takes
  over, Gain mode becomes Manual and every loaded filter keeps the gain it was
  playing at, or the change is refused. Output delays are whole samples, and
  EDGE-9 is deferred. See
  [the plan](../archive/plans/2026-12-26-outputs-panel.md#jrps-choices).
- **26 December 2026.** Response's first view at 560 × 640 (PLUG-119) keeps
  the plot, its main controls and one finding: **Plot shows** moves into
  **Plot options**, the caption shows only when it adds something, and the
  **Speaker** row goes, which reverses the decision of 13 December 2026 to
  keep a speaker row there. See
  [Response's first view](plans/2026-12-26-simpler-first-use.md#responses-first-view).
- **26 December 2026.** Choosing Manual in Convolver's window always takes
  over the calculated gain, and the note under Gain names the earlier Manual
  gain (PLUG-119). A calculated gain above +24 dB stops there. For one below
  −100 dB, which Manual could only play louder, Gain mode stays as it is
  and the window says why. See
  [choosing Manual](plans/2026-12-26-simpler-first-use.md#choosing-manual).
- **26 December 2026.** Latency becomes a small grey line at the foot of the
  window, still visible, keyboard-accessible and easy to click (PLUG-119).
  See [Latency](plans/2026-12-26-simpler-first-use.md#latency).
- **26 December 2026.** The Windows window stays light and keeps its native
  controls; a Dark appearance is to be looked at separately. See
  [jrp's decisions](plans/2026-12-26-simpler-first-use.md#jrps-decisions).
- **26 December 2026.** Response's first finding for a reverb is one plain
  sentence, "Fades by 60 dB in …", with the technical figures one click
  away; it says "Estimated decay time" when extended from a shorter fade,
  and explains when no reliable estimate can be made (PLUG-119). See
  [a reverb's first finding](plans/2026-12-26-simpler-first-use.md#a-reverbs-first-finding).
- **26 December 2026.** Crossover Bypass and Mix: "Silent Bypass and no dry
  contribution from Mix. Ship this protection separately and first." A filter
  has a dry signal only with as many inputs as outputs and every output fed
  from the input of the same number, so channel swaps and some upmixes are
  bypassed to silence too. This extends the decisions of 22 October and
  6 November 2026, which looked at the counts alone. The routes cannot show
  whether a filter whose outputs all use their own inputs protects a driver,
  so jrp chose, over guessing from the frequency response, a tick box the user
  sets, "Never play unfiltered sound", saved with the project and shipped with
  the Outputs panel (EDGE-20); until then the guide and the window warn. See
  [bypass](../use/plugin-settings.md#bypass).
- **26 December 2026.** An input at least 40 dB weaker than all an output plays
  does not count as feeding it, so 24-bit noise in an unused crossover channel
  does not bring back full-range Bypass (a long 16-bit file's still can): "Protecting tweeters takes priority over
  preserving Bypass for rare configurations. Apply the same rule consistently
  to Bypass, Mix's dry contribution and No Filter comparisons." The tick box
  "Never play unfiltered sound" stays, for crossovers that this cannot
  identify. See [bypass](../use/plugin-settings.md#bypass).
- **27 December 2026.** The simpler window's notice of late blocks is for
  trouble that needs action now: "Three isolated late blocks over an
  afternoon shouldn't leave a permanent warning." It takes three within ten
  seconds and clears after ten trouble-free seconds; cumulative figures stay
  in Details. An estimated decay time is given without the range it was
  fitted to, which is in More. jrp agreed with the window's other choices as
  merged in #903: how a fade is measured, naming the speaker only when there
  is more than one, naming the folder where the Windows examples are missing,
  the small Latency menu with its full click target, and leaving a pending
  gain to the Gain row. See
  [when Convolver runs late](../use/plugin-window.md#when-convolver-runs-late).
- **28 December 2026.** Match loudness is offered (EDGE-14), as agreed on
  7 November 2026: off by default, one fixed gain worked out when the filter
  loads, and a `.cfg` always plays as designed. Its design, agreed before it
  is built, says whether it is a tick box or a fourth Gain mode and whether
  the warning for a filter over 12 dB too loud is still wanted. See
  [automatic gain](plans/2026-11-06-edges-over-other-convolvers.md#automatic-gain).
- **28 December 2026.** Stereo width for a reverb's wet signal is offered
  (EDGE-26): one control that leaves the dry signal alone and whose neutral
  setting, the default, renders bit for bit as before. Its design, agreed
  before it is built, gives the range and the saved form. See
  [stereo width for reverb](plans/2026-11-06-edges-over-other-convolvers.md#21-stereo-width-for-reverb).
- **28 December 2026.** Three ways of bringing filters in are built
  (EDGE-19): stepping through the filter files of a folder; a left and a
  right file as one true-stereo filter; and a folder of rates as one list.
  The result is held in the saved state and nothing is written beside the
  user's files. No conversion to another rate and no export. See
  [import IR collections](plans/2026-11-06-edges-over-other-convolvers.md#14-import-ir-collections).
- **28 December 2026.** Reporting a filter's own delay to the host is
  offered (EDGE-13) as one tick box, off by default, for filters whose paths
  share one linear-phase delay. A delay typed by the user is left out of
  the first version. See
  [report a filter's own delay](plans/2026-11-06-edges-over-other-convolvers.md#5-report-a-filters-own-delay).
- **28 December 2026.** LV2's status port gains Mismatch as a sixth value
  (LV2-12), leaving the five existing values where they are. See
  [LV2 ports](../use/plugin-lv2.md#lv2-ports).
- **28 December 2026.** Narrator's silence after **Copy Data** is recorded as
  "a Narrator compatibility limitation under PLUG-111", and Convolver does not
  "introduce an arbitrary delay" to work round it (jrp's recommendation after
  testing 1.5.0). See the
  [record](../archive/reviews/2026-12-28-reaper-size-and-narrator-after-menus.md).
- **28 December 2026.** jrp agreed the design of EDGE-19's three imports:
  Previous and Next buttons that step through the folder of the filter
  playing, a left and a right file as one filter, and a folder of sample
  rates as one list, with no new setting, host parameter or saved-state
  version, and nothing written beside the files. The Linux window, LV2, the
  command-line tools, conversion and export are left out for now. A mono file
  on a stereo track is asked about only when its name says that it is one side
  of a pair and the other side is missing ("Agree, warn only for one side"),
  not for every mono file. See
  [pairs and folders](../develop/plugin-contract.md#pairs-and-folders).
- **28 December 2026.** The host may switch the filters of an instance while
  all of them, prepared, take at most 256 MiB; there is no limit on their
  length, nor on what a switch resets. This settles the limits left open on 12
  and 13 December, from
  [measurements](../archive/reviews/2026-12-28-banks-of-filters.md). A
  limit on length "penalises the wrong workloads", as dense matrices cost more
  while playing than long reverbs, and a smaller budget "unnecessarily
  restricts useful configurations". A filter that does not run keeps catching
  up at the measured pace, with "no additional complexity"; the dense 8 × 8
  matrix is investigated apart (PERF-87). The guide says that the budget is
  for each instance and not for all its memory, how long a switch can wait,
  and that the 64 MiB limit on saved filters stands. See
  [switch from the host](../use/compare-two-filters.md#switch-from-the-host-or-among-more-than-two).

## Identities and file formats

- **10 November 2026.** LV2 version numbers double `VERSION`:
  `lv2:minorVersion` is 2 × (100 × MAJOR + MINOR) and `lv2:microVersion` is 2
  × PATCH (0.13.6 is 26.12, 1.0.0 is 200.0), so every release is even, which
  LV2 reads as a release, and later versions are always higher. See [LV2
  versions](../develop/versioning.md#lv2-versions).
- **21 October 2026.** AU codes `aufx Conv CONV`. See [Plug-in
  identities](../develop/plugin-identities.md).
- **22 October 2026.** LV2 URI scheme
  `https://github.com/jrp2014/convolver/lv2#discrete-N-M`, the eight fixed LV2
  layouts, and `io.github.jrp2014.convolver.*` macOS identifiers. See [Plug-in
  identities](../develop/plugin-identities.md).
- **22 October 2026.** Host state version 2 only marks a failed first load;
  everything else is still written as version 1. See [Plug-in
  identities](../develop/plugin-identities.md).
- **22 October 2026.** AU presets keep Apple's standard keys and hold the
  state under `convolver-state`; LV2 presets hold it as an `atom:Chunk` under
  the base URI plus `state`. See [Plug-in state
  format](../develop/plugin-state-format.md#preset-files).
- **23 October 2026.** The LV2 filter parameter and the saved file path share
  one URI, the base URI plus `filter`, which PipeWire `filter-chain` `config`
  entries also use. See [Plug-in identities](../develop/plugin-identities.md).
- **24 October 2026.** Plug-in parameter IDs: VST3 Bypass 1000 and Status
  1001, Audio Unit Status 1001, leaving 0 to 2 free for the old VST2
  parameters (ID 0 replaced 25 October 2026: the editor's Gain). See [Plug-in
  identities](../develop/plugin-identities.md).
- **25 October 2026.** The editor's Gain setting uses VST3 parameter ID 0 (the
  old VST2 attenuation's ID) rather than a new ID, with a new range and
  mapping instead of the old -200 to +200 dB; the range is approved when
  PLUG-10 proposes it. The editor also keeps a wet/dry Mix (the old "Effect
  level"). See [Plug-in editor
  plan](../archive/plans/2026-10-24-plugin-editor.md#settings).
- **25 October 2026.** Gain's range is −100 to +24 dB, linear in decibels,
  default 0 dB. The settings' parameter IDs are the same in VST3 and the Audio
  Unit: Gain 0, Gain mode 1002 (Set, Estimate, No clipping; the names
  replaced 26 November 2026), Mix 1003, Latency
  1004 (64 to 4096 frames, default 256, not automatable). See [Adapter
  contract](../develop/plugin-contract.md#settings).
- **25 October 2026.** The editor's settings are saved in each format's own
  way for now (VST3 host state version 3 only when a setting is not at its
  default; Audio Unit and LV2 parameters and ports), and `convolver-preset`
  gains no setting options yet. Where settings can then diverge between
  formats and hosts is documented. See [Plug-in editor
  plan](../archive/plans/2026-10-24-plugin-editor.md#settings).
- **2 November 2026.** (The size replaced on 27 November 2026 by 4,096
  bytes, PLUG-70.) Saved state keeps a fixed 256 bytes free for the
  settings in every format and in `convolver-preset`, whether or not settings
  are in use, so a filter that loads still saves after any setting changes,
  including settings added later (PLUG-13). Restored states are checked the
  same way; one saved by an earlier build within 256 bytes of 64 MiB is
  refused (none was published). See [Plug-in state
  format](../develop/plugin-state-format.md#host-state).
- **6 November 2026.** `--speaker-map` keeps refusing CAF and AIFF output;
  support comes only when the intended speaker positions are preserved and the
  files are verified with independent readers (jrp's answer on PR #118, IO-5).
  See [Speaker labels](../use/command-line-formats.md#speaker-labels).
- **5 November 2026.** The Audio Unit's macOS installer receipt
  `io.github.jrp2014.convolver.pkg.au`, beside `….pkg.vst3` and `….pkg.tools`
  (approved on the decision card, PLUG-5 and AU-5). See [Plug-in
  identities](../develop/plugin-identities.md).
- **6 November 2026.** The project keeps the chosen filter file's name, with
  its extension and without its folder, so the window still names the filter
  after reopening: the Audio Unit as its preset name (which hosts already
  save), VST3 in its controller state, which older builds ignore. The name is
  shown only while it belongs to the filter that plays. The path itself is
  still not saved (jrp chose design A, "but we should also include the file
  extension as it shows the filter type", PLUG-22). See
  [Window](../use/plugin-window.md).
- **9 November 2026.** A WAV whose last chunk has an odd length and no padding
  byte after it is read, because libsndfile, FFmpeg and macOS's AudioToolbox
  read it whole; a header that counts the missing byte is still refused. jrp
  asked for the fix during the runtime freeze ("Fix IO-10"); the freeze still
  allows fixes for compatibility failures (IO-10). See [Input
  files](../use/command-line.md#input-files).
- **10 November 2026.** A WAV whose sizes were never filled in (`0xFFFFFFFF`,
  as FFmpeg writes to a pipe) is read to the end of the file, as input and as
  a filter, on the command line and in the plug-ins. jrp chose this over
  refusing such files and over reading them as input only, knowing that FFmpeg
  stopped half way through writing a file leaves the same header and that its
  file is read as if complete (three of six did in the review of IO-10). The
  decision was put to jrp without one limit, which is the implementation's and
  not his choice: a file without sizes of 4 GiB or more is still refused,
  because nothing then says where its audio ends and libsndfile reads only the
  first 4 GiB (IO-11). See [Input files](../use/command-line.md#input-files).
- **12 November 2026.** How the plug-ins save the Gain mode (PLUG-10): VST3
  host state version 4, which is version 3 followed by the mode, written only
  when the mode is not Set, so other states keep their version and older
  builds refuse only such a state, with the "newer" message; LV2's new
  `gain_mode` control port, added last so the earlier ports keep their numbers
  (0 Set, 1 Estimate, 2 No clipping); the Audio Unit's parameter 1002,
  approved on 25 October 2026. jrp chose "Approve as proposed" on a decision
  card. Each filter plays at its own figure in Estimate and No clipping, which
  are never clamped to Gain's range, and Gain keeps its value for Set; jrp
  asked that it be clear to the user what plays, so the log, the report and
  the window name the mode and the gain it plays. Where a figure cannot be
  found, the filter still loads and plays on (jrp chose "Play on, say so" over
  the October editor plan's refusal): Estimate plays the No clipping figure
  where the noise estimate overflows, and a filter with neither figure plays
  silence in those modes, which the log and the window say. See
  [Settings](../develop/plugin-contract.md#settings), [host
  state](../develop/plugin-state-format.md#host-state), [how the plug-ins
  behave](../use/plugin-settings.md#settings).
- **26 November 2026.** A named preset heads the window with its own name,
  and the filter file's name moves to the file details, with three checks:
  a named preset shows its name from the host or Choose Filter and keeps it
  through saving and reopening; an older or unnamed preset shows its filter
  file's name; a directly chosen IR or `.cfg` shows its own name and clears
  the preset's. The name is one shared, optional `preset_name` field in the
  host state for VST3, the Audio Unit and LV2 (host state version 5), not a
  separate field in each format, so bundled and user-made presets behave
  the same. jrp accepted that previews up to 0.18.29 cannot open projects
  and presets saved with a name, to be said plainly in the release notes,
  and dropped reopening new projects in an older preview as a check. See
  [host state](../develop/plugin-state-format.md#host-state).
- **27 November 2026.** Before 1.0, the room saved state keeps for metadata
  grows from 256 to 4096 bytes (3,840 bytes more, 960 samples), with one
  rule: never accept a filter that cannot later be saved. jrp: "If that
  excludes a narrow band of preview sessions, say so explicitly; don't
  silently truncate them." The release notes say which saved states 1.0
  can still open. See the
  [plug-in state format](../develop/plugin-state-format.md#host-state).
- **28 November 2026.** The command line's output type follows the output's
  extension when `--output-format` is not given ("Yes" to "should a `.flac`
  (or other) extension pick the format instead?"). As implemented, each
  container gets 32-bit float, as `wav-float` did, except FLAC, which has no
  float type and gets 24-bit PCM. `--output-format` still wins, with a
  warning when it disagrees with the name. See
  [output formats](../use/command-line-formats.md#output-formats).
- **3 December 2026.** The command line's speaker-label option is spelled
  `--speaker-map cfg`, which "points directly to the `.cfg` file that
  supplies the speaker map" (jrp), replacing `--speaker-map config`; before
  1.0 the old spelling is not kept. See
  [speaker labels](../use/command-line-formats.md#speaker-labels).
- **5 December 2026.** Extend the existing versioned plug-in state for
  ordered portable filter lists. Retain backward compatibility and the
  existing 64 MiB limit, including the 4 KiB reservation for settings and
  name. The exact wire layout remains to be specified and reviewed before
  implementation. See the [portable filter lists plan](../archive/plans/2026-12-05-edge-1-portable-filter-lists.md).
- **7 December 2026.** Saved configuration lists use host state version 6,
  as proposed: written only for a list of two or more entries kept (a list
  that keeps one is saved as versions 1 to 5, which 1.0 reads), at most 256
  entries, and each entry labelled with its file name, at most 255 bytes,
  without folders (the label part replaced on 10 December 2026, PLUG-91:
  see the next entry). Which entry plays is never saved. See the
  [state format](../develop/plugin-state-format.md#host-state).
- **10 December 2026.** A saved list entry's label keeps a file name that
  no other entry shares as it is; when file names repeat, it saves just
  enough of the parent folders to tell them apart, within the 255-byte
  limit, so that `stereo/filter.cfg` and `crossover/filter.cfg` still tell
  which filter plays after a project is reopened without its files. This
  replaces the label part of the 7 December 2026 decision ("without
  folders"). See the [state format](../develop/plugin-state-format.md#host-state).
- **12 December 2026.** Filter banks and the output settings share one new
  saved-state version, CNVS 7, written only when either is used, so
  instances that use neither keep writing an earlier version (made precise
  on 13 December: written whenever any bank or output information remains,
  such as a single slot C after A and B are removed). Every slot is
  saved whole within the 64 MiB limit for the whole state, which is checked
  before any change is accepted; the comparison itself is not saved. The
  host controls are named "Filter Slot" (parameter, default A), "Filter
  Bank" (VST3 program list, replacing VST3-2's program list over a
  configuration list's entries) and `filter_slot` (LV2 port), with eight
  stable values. The plan reserves VST3 and Audio Unit parameter ID 1005,
  VST3 program list ID 1 and the LV2 port after `overs`, for the
  registry when host switching is built. See
  [which slot plays](plans/2026-12-12-filter-banks-outputs-and-display.md#which-slot-plays-one-record).
- **13 December 2026.** Speakers get names the user gives them, saved in
  CNVS 7, up to 64 bytes of UTF-8 each: "Left tweeter" is far more useful
  than "Output 5", above all for crossovers. Version 7's positional layout,
  consistent with versions 5 and 6, is accepted in principle; its
  byte-level specification and compatibility tests are confirmed before it
  is built. jrp accepted these, with the rest of an outside review's
  recommendations, on 13 December 2026. See the
  [filter banks plan](plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).
- **15 December 2026.** The fixed LV2 layouts declare port groups, as the
  LV2 port-groups extension describes them ("Follow the LV2
  documentation"), with no change to their URIs or ports. jrp also chose
  seven new LV2 plug-ins: `discrete-4-4`, `discrete-9-9`, `discrete-12-12`,
  `discrete-16-16`, `ambisonic-4-4`, `ambisonic-9-9` and
  `ambisonic-16-16`; the Ambisonic ones are named with the port-groups
  extension's labels ("use the names in the LV2 reference
  documentation"). The pull request is a `version:minor` step. See [plug-in identities](../develop/plugin-identities.md#channel-layouts).
- **15 December 2026.** The Mac installer's shared Try an Example filters
  package has the receipt `….pkg.examples`, beside
  `….pkg.vst3`, `….pkg.au` and `….pkg.tools` (approved on the decision card,
  REL-46). See [Plug-in identities](../develop/plugin-identities.md).
- **21 December 2026.** CLAP identities: plug-in ID
  `io.github.jrp2014.convolver`, name "Convolver" and the registry's vendor,
  features `audio-effect`, `reverb`, `stereo`, `surround` and `ambisonic`,
  macOS bundle identifier `io.github.jrp2014.convolver.clap`, installer
  package identifier `io.github.jrp2014.convolver.pkg.clap`, and VST3's
  parameter IDs. The CLAP state is a little-endian 32-bit CNVS length, the
  CNVS state with settings and bypass, then CVCS v1 with the filter's name
  and identity. See
  [parameters and state](plans/2026-12-21-clap-adapter.md#parameters-and-state).
- **26 December 2026.** Version 7 of the saved state (CNVS 7) holds filter
  banks, output settings, **Never play unfiltered sound** and 16-bit and
  24-bit samples together. It is written only by a state that needs it, and
  1.4.99 and earlier refuse such a state and play silence. What **Match
  levels** adds is worked out from the saved loudness and the settings in
  force, before the first block. A state that does not record output settings
  or the protection box leaves the instance's own as they are. The 64 MiB
  limit stays and counts everything the instance would save. LV2's
  `filter_slot` port starts at **As saved**, then A to H. Its compatibility
  tests pass before anything that writes it ships. See
  [version 7, byte by byte](plans/2026-12-12-filter-banks-outputs-and-display.md#version-7-byte-by-byte).
- **28 December 2026.** The 64 MiB limit on a saved filter and its refusal
  stay, and EDGE-12 closes on the compact packing already built. A
  reference to the file would break the rule that a project reopens
  sounding as it was saved, and a larger state has not been tried against
  any host. See
  [when a filter does not fit](../use/plugin-filters.md#when-a-filter-does-not-fit).
- **28 December 2026.** VST3 and Audio Unit parameters 1006 Match loudness,
  1007 Width and 1008 Report filter delay; LV2 ports `match_loudness`, `width`
  and `report_filter_delay`, after `filter_slot`; host state version 8, written
  only when one of the three is not at its default. See the
  [design](plans/2026-12-28-loudness-width-and-delay.md#saving).

## Configuration and sound

The two from 18 October were decided in conversation with jrp before decisions
were recorded in the repository; this log is their first written record.

- **25 October 2026.** The CLI adds triangular (TPDF) dither by default below
  20 significant bits; from 20 bits dither stays off but available. Options
  another always beats (`rectangular`, `second-order`, `sony-sbm`) are
  dropped, and Convolver warns about a pointless or clearly beaten choice and
  points to a better one ("Drop options where there is clearly a better one").
  See [Integer
  output](../use/command-line-formats.md#integer-formats-dither-and-noise-shaping)
  (IO-7).
- **18 October 2026.** `.cfg` paths are not translated or guessed between
  systems. Relative paths may use `\`; drive, UNC and `\`-rooted paths are
  rejected on macOS and Linux with a message saying to make them relative. See
  [Other programs](../use/other-programs.md).
- **24 October 2026.** The x86-64 AVX2 kernels use fused multiply-add ("add
  FMA, but keep an eye out for significant output divergences"). Output may
  differ between CPUs with and without AVX2+FMA at float-rounding level;
  `native.kernel_divergence` fails on anything larger (1e-6 of the peak, -120
  dBFS, or a worse oracle error). The baseline kernels stay unfused. See [AVX2
  kernels](../develop/fft-backends.md#avx2-kernels-chosen-at-run-time)
  (PERF-4).
- **24 October 2026.** A headerless `.pcm` or `.raw` filter in a `.cfg` is
  read as mono little-endian float32 (`f32le`, what DRC and BruteFIR write) at
  the configuration's rate, unless it starts with a sound-file header.
  Convolver says which type it used, and `--raw-filter-format` chooses
  another; `.cfg` syntax is unchanged. See [Filter
  files](../use/configuration.md#filter-files).
- **1 November 2026.** The command line gains `convolver --compare OUTPUT
  EXPECTED`, so the user journeys check a host's render against `expected.wav`
  by command rather than by ear or with Python (jrp chose "Build what it needs
  first" for REL-5, which named this option). The files match within 0.0001 of
  the expected peak (-80 dB), or two 16-bit steps when that is larger. See
  [Comparing two files](../use/command-line-checks.md#comparing-two-files).
- **5 November 2026.** Convolver flushes denormal numbers itself while
  processing: flush-to-zero (and denormals-are-zero on x86-64) for each
  processing call, the caller's mode restored on return, covering the CLI and
  the whole plug-in processing path, on x86-64 and Apple silicon ("Choose A",
  PERF-15, after the 30 s test filter's denormal tail ran up to six times
  slower). Results below about 1e-38 are flushed rather than kept as IEEE
  subnormals. See [Subnormal
  numbers](../develop/architecture.md#subnormal-numbers) (PERF-15).
- **6 November 2026.** Flushing also covers engine preparation, so loads,
  replacements and the LV2 reset transform a long filter's subnormal tail
  flushed too (jrp: "seems reasonable", since the measured benefit is
  substantial, a 30 s load held about 70 ms rather than 180 ms, and the
  affected values are far below audibility; PERF-15). See [Subnormal
  numbers](../develop/architecture.md#subnormal-numbers) (PERF-15).
- **6 November 2026.** One `--all-configurations` inspection stops at 1 Gi
  decoded IR samples, 16,384 reported paths or 131,072 reported routes, with a
  clear `limit` error saying the inspection is incomplete. The sample limit is
  cumulative decoding work, not peak memory, and the entry that crosses it is
  checked in full (jrp's answer on PR #118, ROBUST-2). See [Inspecting
  configurations](../use/command-line-checks.md#inspecting-and-validating-configurations),
  [resource limits](../develop/library.md#resource-limits).
- **6 November 2026.** `--gain-db no-clip` is to reserve the headroom the
  chosen integer format, dither and noise shaping need, allowing for float
  rounding, and print the applied gain precisely enough to reproduce it;
  numeric gains and float output stay as they are. It changes the output
  level, so it comes in its own pull request (GAIN-3); until then the guide's
  workaround stands (jrp's answer on PR #118). See
  [Gain](../use/command-line.md#gain-and-attenuation), [TODO](../../TODO.md)
  GAIN-3.
- **6 November 2026.** "We want byte-reproducibility of samples, but not
  metadata" (jrp, after CI-33): the same input, filter, options and dither
  seed give byte-identical sample data on the same build and CPU, with the
  default FFT planning or the same FFTW wisdom file; metadata, such as the
  time libsndfile records in float and double WAV and AIFF files, may differ.
  See
  [Dither](../use/command-line-formats.md#integer-formats-dither-and-noise-shaping),
  [comparing renders in tests](../develop/ci.md#intermittent-failures).
- **24 October 2026.** The 64 Mi limit on decoded filter samples counts a
  filter file once for every path that names it, although it is decoded only
  once ("I can't see a use case for different links to the same file in the
  configuration"). See [Resource
  limits](../develop/library.md#resource-limits) (PERF-6).
- **21 November 2026.** jrp: "Ensure that the generated test filters create
  a clearly audible effect, eg a distinct echo, rather that just a slight
  smear", and he often judges by the level meters. The `echo` examples
  became three fading repeats 0.3 s apart. See
  [the plug-in examples](../../examples/plugin-presets/README.md).
- **25 November 2026.** A filter with one input and one output plays on each
  channel of audio with two or more channels (not summed), and a
  four-channel IR file on stereo is true stereo in the order LL, LR, RL, RR,
  the order IR.lv2 and KlangFalter use. An exact channel
  match always wins, a file marked as Ambisonic B-format is never taken for
  true stereo, and Convolver says which routing plays. jrp asked for documentation
  that is "crystal clear, with rationale". See
  [mono and true-stereo IR files](../use/configuration.md#mono-and-true-stereo-ir-files).
- **28 November 2026.** The gain figures (the worst-case peak and the noise
  gain) may differ in their last bit between compilers that fuse multiplies
  and adds differently, as GCC's default does on a processor with FMA, since
  that is far below the resolution of the float gain applied: jrp chose
  "Keep it, allow a last-bit change" for PERF-31's quicker sums over making
  the figures identical on every platform or dropping it. See
  [load timing](../develop/load-timing.md#a-hosts-playback-start).
- **29 November 2026.** For trailing exact-zero padding (PERF-52), jrp accepts
  FFT rounding within the existing numerical bounds. Keep comparison failures
  outside those bounds and warn about small differences within them.
- **1 December 2026 (PERF-46).** A configuration list's entry that is not
  chosen does not stop a load because its IR cannot be resolved, just as a
  missing IR does not: "they should both be treated in the same way (no
  stop)". See
  [paths and configuration lists](../use/configuration.md#paths-and-configuration-lists).
- **2 December 2026 (PERF-49).** The engine's largest block is 16,384
  frames rather than 8,192, after measurements on jrp's M5 Max and on the
  Linux and Windows runners (jrp, choosing "Change to 16,384" in the
  project thread; PR #489). It changes processor load
  and the output by float rounding only; there is still no user setting
  for it (29 November 2026).
- **4 December 2026.** Configurations and lists stay UTF-8 only (a
  byte-order mark and CRLF line endings accepted); Convolver does not guess
  Windows-1252 or another code page, because a guess could pick a different
  IR file. When a required file name is not valid UTF-8 and cannot be
  resolved by its exact bytes, the error identifies the line and the
  offending byte. A name keeps the spelling the user gave: Convolver does not
  normalise accents, so whether a composed spelling finds a decomposed name
  is up to the file system. If users turn up
  with real legacy files, an explicit conversion option is the way to
  consider, not a guess (jrp, accepting an external review of text
  encoding). See [configuration](../use/configuration.md).
- **6 December 2026.** Check the requested speaker map with libsndfile before
  opening the real output. Refusing a map preserves both an existing file and
  the absence of a new one (jrp, ROBUST-15).
- **7 December 2026.** Instances playing at the same time are staggered by
  their order, accepting that an instance beside others differs from the
  command line by float rounding (about 1e-7, inside the 1e-5 of the PLUG-2
  and COMPAT-1 comparisons). Staggering by filter was rejected because
  tracks often share a filter, and moving only the forward transforms and
  multiply-adds (bit-identical) because the inverse transforms that make
  most of each peak would stay aligned. The order is each instance's place
  among those living at that moment, not a running count, so a lone
  instance, and every fresh instance a test compares with the command
  line, is not shifted. jrp also offered, as optional, keeping offline
  renders unshifted so that a bounce of several instances nulls against
  the command line, and said plain staggering by order was completely
  fine; plain staggering was kept, so such a bounce matches within
  rounding.
- **8 December 2026.** Gain mode Estimated and `--gain-db auto` find the
  noise estimate in closed form, replacing the noise run and the
  background search (jrp chose "Options 1-4 in order" on the code review's
  card, whose first option said the figure moves by up to about 1 dB).
  The measurements found narrow filters moving further than that, from
  about 1.6 dB quieter to 2.3 dB louder among those measured, towards the median of many noise
  runs; jrp accepted that on 8 December 2026 ("I'm fine with that"). Manual stays the default Gain mode. Projects saved
  in Estimated play at
  the new figure; the upgrade check compares them after taking out the
  level change, up to 1 dB, rather than editing the retained files. See
  [settings](../develop/plugin-contract.md#settings).
- **12 December 2026.** A `.cfg` or list reached through a symbolic link
  behaves like opening the original: relative names resolve beside the real
  file, in every format and the command-line tool alike, not only in the LV2
  plug-in. jrp: "A symlink should behave like opening the original
  configuration." He required resolution at every level of nested lists,
  absolute paths unchanged, Auto-Reload watching both the link and its
  target (including a redirected link), no silent fallback to a same-named
  IR beside the link, and regression tests where both folders hold
  different `room.wav` files. The accepted risk: someone who deliberately
  linked one configuration into several folders, each with its own IRs
  beside the link, now gets the real folder's IRs. See
  [paths and configuration lists](../use/configuration.md#paths-and-configuration-lists).
- **13 December 2026.** A command-line render without `--block-size` may
  differ from the plug-ins' output by float rounding, for speed: jrp chose
  "Yes, faster renders" over keeping default renders sample-identical to
  the plug-ins. `--block-size 0` keeps that identity. See
  [file rendering](../use/command-line.md#file-rendering).
- **17 December 2026.** The AVX2 kernels keep their fused multiply-add
  intrinsics: jrp chose "Keep the FMA intrinsics" over plain arithmetic
  without contraction, which matched the baseline set's output bit for bit
  and kept accuracy but ran 0–7% slower with GCC 13, Clang and Apple Clang
  and up to 20% slower with ClangCL. See
  [plain arithmetic in the AVX2 kernels](../develop/fft-measurements.md#plain-arithmetic-in-the-avx2-kernels)
  (PERF-83).
- **25 December 2026.** The command line no longer explains the dither and
  noise-shaping names it dropped on 25 October 2026; it refuses them as it
  does any unknown name (jrp, answering "No" to keeping the messages in the
  code audit; IO-26). See [integer
  formats](../use/command-line-formats.md#integer-formats-dither-and-noise-shaping).
- **26 December 2026.** Manual at 0 dB stays the default Gain mode, with one
  safety rule (PLUG-119): if Gain is still at 0 dB and a file chosen in the
  window needs more than 12 dB of reduction, Convolver switches to Auto
  (Estimated) and says so. See
  [a filter too loud for the defaults](plans/2026-12-26-simpler-first-use.md#a-filter-too-loud-for-the-defaults).
- **28 December 2026.** jrp keeps the engine as it is for routes that nearly
  cancel, whose rounding error is one 32-bit step of the signal added up, and
  has the tests judge the error against that signal instead. Adding repeated
  routes to one output together first would not cover two paths that cancel.
  See [native production tests](../develop/testing.md#native-production-tests).
- **28 December 2026.** Filters are combined offline by a new `--combine`
  mode of the existing tool `convolver` (EDGE-22), which takes compatible
  filters in series and writes a new `.cfg` with one WAV beside it, never
  over an input. A series never enters `.cfg` syntax. See
  [combine filters offline](plans/2026-11-06-edges-over-other-convolvers.md#17-combine-filters-offline).
- **28 December 2026.** Match loudness, Width and Report filter delay
  (EDGE-14, EDGE-26, EDGE-13) are built as designed, each off by default ("Agree
  all three"). Match loudness is a tick box, not a fourth Gain mode, and
  takes the place of the 12 dB warning proposed on 7 November 2026. Width is
  0 to 200%, for filters with two inputs, two outputs and a dry signal. The
  delay is reported for linear-phase filters only, with no typed delay. See
  the [design](plans/2026-12-28-loudness-width-and-delay.md).

## Diagnostics

- **21 October 2026.** Messages explain generously: what failed, why and what
  to change, so users need not read the documentation. See
  [TODO](../../TODO.md) DIAG-1.
- **31 October 2026.** DIAG-1's proposals: invalid CLI samples and overflows
  name the file, time and channel and say what to change; damaged sound files
  and `convolver-preset` messages get a next step and the program's name, and
  that tool takes options after the file names; plug-ins log host settings
  they refuse and failed saves. After a failure the CLI only says that its
  output is incomplete (no deleting it, no temporary file). The CLI keeps
  replacing an existing output ("normal macOS / Linux behaviour"). See [Output
  safety](../use/command-line.md#output-safety), [Convolver
  log](../use/plugin-status.md), [archived
  plan](../archive/plans/2026-10-24-diagnostics-by-surface.md#gaps-and-proposals).
- **5 November 2026.** DIAG-2: every message a user can meet states the
  problem, its cause and the fix, with a note for an environment, host or
  design limit; the command-line tools print them as labelled lines, and the
  plug-in window adds one action button beside the fix where the window can
  carry it out (jrp chose "Structure plus fix buttons"). In the macOS window,
  laid out from Apple's Human Interface Guidelines, Bypass moves to the end of
  the title row and Copy Diagnostics and Show Log to the folded "File,
  software and log" row, so nothing sits alone on the bottom edge (jrp chose
  "Move them, as in the mock-up"). See
  [Plan](../archive/plans/2026-11-05-actionable-diagnostics.md),
  [window](../use/plugin-window.md).
- **9 November 2026.** Before 1.0, diagnostic codes favour accuracy over
  stability: a code may be corrected to describe a case more accurately, and
  scripts and tests are updated to match (jrp: "In this early stage of
  development, give more accurate diagnostics and update any of our scripts or
  other tools to match"). So a sound file that is there but cannot be read
  gets its own code, `unreadable-asset`, in place of `syntax` (the file as the
  filter) or `missing-asset` (an IR a configuration names). See [Error
  codes](../use/command-line-checks.md#inspecting-and-validating-configurations).
- **8 November 2026.** A refusal because the filter's rate differs from the
  host's adds one line to its Fix: the host may play at a different rate from
  the one it exports at (PLUG-25, from jrp's Audacity session). See [Plug-ins:
  status and log](../use/plugin-status.md).
- **20 November 2026.** While bypassed, Status and the window's report keep a
  failure visible but describe the audio actually playing, never silence or
  attenuation that is not happening: "Load failed. Bypass is on: only the dry
  signal plays." with the reason for a kept filter that cannot play, and "No
  filter. Bypass is on: audio passes unchanged." with no filter. A wording
  correction only: the audio rules stay, including silence after a failed load
  with no filter kept (jrp chose "Load failed, dry signal plays", with this
  wording; PLUG-36). See [Plug-in diagnostics: status and
  log](../develop/plugin-diagnostics.md#status-and-log),
  [plug-ins](../use/plugin-status.md).
- **21 November 2026.** DIAG-10: LV2's `status` port keeps its five values
  and labels (0 Active, 1 No filter, 2 Load failed, 3 Loading, 4 Fault).
  While the filter plays on during a Latency change or while Estimate's
  figure is found, Active still tells the user what they hear; the details
  go to the host's log, and Fault stays for an actual fault (jrp chose
  "Keep its five values", asking for a test that each pending operation
  leaves the port at Active and logs its detail). The VST3 and Audio Unit
  Status text names a Latency not in use yet and a missing estimate, with
  the values unchanged. See [Plug-in diagnostics: status and
  log](../develop/plugin-diagnostics.md#status-and-log),
  [plug-ins](../use/plugin-status.md).
- **27 November 2026.** A filter that plays as silence (every tap zero or
  below the smallest normal float) is loaded with a clear warning, not
  refused, and gets no noise estimate and no clip figure. The command line
  does this; the plug-ins give no warning and show 0 dB, as for any silent
  filter. The check is a
  cheap one at load: jrp would "do sanity checks on the filter when loading
  it", but not "a load of tests for one-in-a-lifetime cases at the expense
  of responsiveness". See
  [gain and attenuation](../use/command-line.md#gain-and-attenuation).
- **28 November 2026.** The command line labels its gain estimates "gain",
  not "attenuation" ("Yes", to relabelling "no-clip attenuation", since
  the printed figure is a gain). See
  [gain](../use/command-line.md#gain-and-attenuation).
- **30 November 2026.** john: `--compare` reports the largest difference,
  says that it is within the limit, then prints `Match`, rather than a
  warning before the match. That keeps the measured difference visible and
  the verdict clear.
- **6 December 2026.** A VST3 host's call that does not match its setup
  shows Audio fault, as an Audio Unit host's does, rather than only
  returning an error ("Yes, show the Audio fault, too"). See
  [Status and the Convolver log](../use/plugin-status.md).
- **7 December 2026.** After a user's report that Clip-safe made a long
  reverb inaudible, which measurement showed was the correct −37.9 dB cut,
  jrp chose to explain the cut in the plug-in (a note under the Gain row)
  rather than only reply to the user or wait for more diagnostics. See
  [settings](../use/plugin-settings.md#settings).
- **12 December 2026.** jrp closed AU-22 on his 1.2.19 smoke test: "G3
  verified the refusal, recovery advice and continued playback." The red
  box naming the Downloads folder is tracked separately, after the
  release (DIAG-33).
- **12 December 2026.** Every Convolver command-line tool uses the same
  exit statuses: 0 success; 1 operational failure, including unreadable
  files, invalid filter configurations or rendering errors; 2 incorrect
  command-line usage, including missing arguments, unknown options and
  invalid option values. jrp: "This makes scripting more predictable and
  distinguishes an incorrectly invoked command from one that encountered a
  processing problem." The change is recorded in the changelog, because
  existing scripts may test for 1. A `.cfg` with a decimal sample rate
  gets its own diagnostic, that the rate must be a whole number, where it
  can be identified unambiguously. See
  [exit status](../use/command-line.md#exit-status).
- **13 December 2026.** Keep ordinary routing reports as they are and
  explicitly summarise oversized detail only
  ([plug-in window](../use/plugin-window.md)).
- **13 December 2026.** A filter that suits the host but whose outputs are
  silent shows the status Silent, not Active, but only when the outputs
  really are silent: every IR value zero or too small to play, or no gain
  in the Gain mode, with no dry signal from Mix. With the dry signal
  audible, or when only the speaker labels differ, it stays Active in
  orange, so Status still never names silence that is not happening (4
  December 2026). LV2's status port keeps its values. jrp chose "Add
  Silent status" when asked what the window should say instead of Active.
  See [status and the Convolver log](../use/plugin-status.md).
- **19 December 2026.** After the 1.4.14 Mac smoke test, jrp chose separate
  “Could not load” and “Still playing” lines in the plug-in window. Show
  enough of the folders to identify each file. When a list plays, name
  the entry and its list. Keep full paths in Technical details.
- **19 December 2026.** For contrast, jrp chose the normal text colour
  and semibold weight for “Could not load” on macOS, keeping the red
  explanation box.
- **20 December 2026.** Where the evidence does not support a claim, the
  decay summary says so instead of making one (jrp, reviewing #735 at
  45e53d9): a band's noise floor is `found`, `none` or `indeterminate`, an
  indeterminate end has no range (null in JSON), where the decay meets an
  established floor is kept apart from where the curve was integrated to,
  and the first arrival's sign is given apart from the peak's. Better ways
  to tell a cut-off decay from a noise floor belong to EDGE-27, not to
  further rules here. See
  [what a filter does](../use/command-line-checks.md#what-a-filter-does).
- **21 December 2026.** `--inspect --response` gives a decay time (EDT, T20
  or T30) only when its curve passes three independent checks, and
  otherwise names the first that failed and says why; the curve is kept
  either way (jrp, 20 December 2026: "Separate measuring a decay from
  deciding whether that measurement is trustworthy"). The thresholds are
  the policy frozen before the held-out responses were analysed: coverage
  with no step in level without a sample over a tenth of the range,
  linearity by ISO 3382-2's non-linearity of at most 10 per mille, and
  reliability by ISO 3382-1's decay range, an end margin of 10 dB and, in
  an octave band, bandwidth times decay time of at least 16. Offered 10 or
  a looser 20 per mille, jrp chose 10 ("10 for 752"): on held-out rooms
  the times that only 20 per mille admits were outliers about a quarter of
  the time. Replaces the 20 December 2026 entry that withheld decay times
  until EDGE-27 settled. See
  [decay times](../use/command-line-checks.md#decay-times) and the
  [research record](../archive/test-results/2026-12-20-edge-27-decay-times/README.md).
- **24 December 2026.** Convolver Doctor, a standalone read-only Windows
  diagnostic program, is installed with every release, as the command-line
  tools are. jrp: "Install it with every release (just like the command
  line tools)." Each release page also offers it as a download of its
  own, so that a computer whose installation is broken can still run it:
  jrp chose that too, before the release after 1.4.71 ("Installers and own
  download"), weighing one more unsigned file on every release page. It
  follows the decision that Windows packages stay unsigned. See
  [Convolver Doctor](../use/report-a-problem.md#convolver-doctor).

## Licences and dependencies

- **21 October 2026.** The Audio Unit is built with Apple's AudioUnitSDK and
  distributed under GPL-3.0-or-later with its Apache-2.0 notices; everything
  else stays GPL-2.0-or-later. See
  [licences](../use/install.md#licences).
- **22 October 2026.** AudioUnitSDK 1.4.0, so the AU target builds as C++23
  while everything else stays C++20 (the pin is replaced by CI-6, 24 October
  2026; the C++23 choice stands). See [Build from
  source](../develop/build.md#when-a-new-release-breaks-the-build).
- **24 October 2026.** Supporting libraries and tools (VST3 SDK, lv2,
  AudioUnitSDK, FFTW, libsndfile, NSIS, pluginval, lv2lint) follow their
  newest releases instead of pins, for security and bug fixes, provided every
  build records exactly what it used (version, commit, checksum) in its
  summary and manifests, and a recorded build can be repeated exactly (CI-6).
  lilv follows the newest Ubuntu 24.04 package (replaced 19 November 2026,
  CI-43: the newest Ubuntu image's packages). A new upstream release can
  therefore turn CI red; Convolver is then changed to work with it, or a build
  chooses an older release with `--version`. Replaces the pins of PLUG-6 (22
  October 2026). See [Supporting
  libraries](../develop/build.md#supporting-libraries), [when a new release
  breaks the build](../develop/build.md#when-a-new-release-breaks-the-build).
- **24 October 2026.** The critical gate is the latest formal release on the
  current platform; upstream issues, including those of newer pre-releases,
  are warnings ("the critical gate is the latest formal release on the current
  platform, but warn if there are any upstream issues, including formal
  pre-releases"). So formal tests use the newest full release of each tool,
  never a beta or release candidate, and a newer pre-release is only tried,
  with what it signposts reported as a warning (pluginval: formal 1.0.4,
  advisory 2.0 beta). The exception is the pluginval acceptance test, which
  needs pluginval 2's `test` command: it stays required on the newest 2.0 beta
  until 2.0 is released. LV2 tests use Ubuntu's lilv packages formally; an
  advisory job flags the issues the newest upstream lilv, serd, sord, sratom
  and zix reveal. Archives without a published checksum are trusted on first
  download and their checksum recorded (CI-6). See [Pre-releases and newer
  upstream
  versions](../develop/build.md#pre-releases-and-newer-upstream-versions).
- **24 October 2026.** The preview packages do not ship libFLAC, libogg,
  libvorbis or libopus (IO-6), so they neither read FLAC or Ogg nor write
  FLAC; the limitation and the workarounds (convert, or build against a
  libsndfile that has them) are documented. See [FLAC and
  Ogg](../use/command-line-formats.md#flac-and-ogg).
- **30 October 2026.** The Audio Unit reads the filter files chosen in its
  window (AU-6) with macOS's own AudioToolbox, not libsndfile, so the
  component links nothing beyond macOS. Chosen over linking libsndfile into it
  (built in for packages) and over leaving Choose Filter out; the formats it
  reads can differ slightly from the command-line tool's. See [The Audio
  Unit's window](../use/plugin-window.md),
  [architecture](../develop/architecture.md).
- **30 October 2026.** On macOS, prefer Apple's own libraries but keep the
  other platforms' as build fallbacks ("it would be good to be able to fall
  back to the libraries that the other platforms use, such as libsndfile,
  fftw"): the Audio Unit reads filter files with AudioToolbox unless built
  with `CONVOLVER_AU_FILE_READER=LIBSNDFILE`, and the plug-ins use Accelerate
  unless built with `CONVOLVER_FFT_BACKEND=FFTW` (VST3: "prioritise Accelerate
  for the FFT, but allow FFTW"). The same for the command-line tools is to
  follow. See [Build: Audio Unit](../develop/build.md#audio-unit), [FFT
  backends](../develop/fft-backends.md#plug-in-builds).
- **5 November 2026.** Source builds may need macOS 13.3 or later: the
  Equalizer APO exporter uses floating-point `std::to_chars` (IO-9, "Do
  io-9"), and the build guide documents what an older target would need
  ("Document what would have to happen to build on older macOS"). See
  [Building for macOS before
  14](../develop/build.md#building-for-macos-before-14).
- **10 November 2026.** The VST3 plug-in on Windows and Linux reads the filter
  files chosen in its window with libsndfile, as the command-line tool and LV2
  do, not with Windows' Media Foundation: the same files load everywhere
  outside macOS with the same messages, and nothing new ships. Without FLAC
  (IO-6), as the packaged tools; Media Foundation would have read FLAC but not
  AIFF, CAF or raw files, and is missing from Windows' N editions (jrp chose
  "libsndfile (as the CLI)" on a decision card). See [Windows and Linux
  windows
  plan](plans/2026-11-10-windows-linux-plugin-windows.md#decisions-for-jrp).
- **19 November 2026.** Every external dependency is kept on its newest formal
  release, not only the libraries and tools of 24 October 2026: compilers, CI
  runner images, Python and the GitHub actions too (jrp: "Check that the
  standing instructions say that we should keep the SDKs and other such
  external dependencies up to date", "Use the latest stable CI images, where
  possible"; he chose "Rule and compiler bumps" on a decision card). CI takes
  the newest generally available runner images, the newest GCC and Xcode they
  have, the newest LLVM release branch from apt.llvm.org and the newest stable
  Python. The LV2 jobs' lilv therefore comes from the newest Ubuntu image's
  packages, replacing the Ubuntu 24.04 packages of 24 October 2026; the Ardour
  test stays on Ubuntu 24.04's Ardour 8.4 until it works with Ardour 9
  (HOST-7). An older image or compiler stays only with a recorded reason: the
  Linux packages build on Ubuntu 22.04 for glibc 2.35, and the Windows
  packages with Visual Studio 2022, as the card jrp chose said, so that they
  do not need the 2026 Microsoft C++ runtime (CI-43). See [Compilers and CI
  machines](../develop/build.md#compilers-and-ci-machines).
- **28 November 2026.** PFFFT (the maintained fork, v1.3.1, BSD-style
  FFTPACK licence, with one local fix so that a failed allocation in its
  setup returns `NULL` instead of crashing) is a shipped dependency: the Linux and Windows plug-ins'
  FFT in place of Ooura, compiled with SSE and without FMA on x86-64 (NEON,
  where it is built, fuses multiply-adds as upstream ships it), using
  its ordered transforms and not its convolution routine. Ooura, FFTW and
  Accelerate stay buildable and tested; macOS keeps Accelerate unless a
  paired comparison says otherwise (john: "Add PFFFT as the default. Keep
  other options and variants buildable and documented. Make sure that the
  packaging works"). See
  [PFFFT on Linux and Windows](../develop/fft-backends.md#pffft-on-linux-and-windows).
- **29 November 2026.** The Mac plug-ins and tools keep Accelerate as their
  FFT, although PFFFT with NEON cost 10 to 28% less CPU in FFT-6's paired
  run (john: "Don't change Accelerate as the default FFT library for the
  Mac"). This settles the paired comparison the PFFFT decision of 28
  November 2026 left open. PFFFT stays a Mac build option (FFT-7). See
  [Accelerate by default on macOS](../develop/fft-backends.md#accelerate-by-default-on-macos).
- **29 November 2026.** Resolve PFFFT's newest stable release when configuring
  a fresh build, so new builds can pick up an upstream release without a
  Convolver commit (FFT-9).
- **4 December 2026.** The scripts keep Python 3.8 as their minimum (jrp,
  from the engineering audit of 0.22.80). See
  [compilers and CI machines](../develop/build.md#compilers-and-ci-machines).
- **5 December 2026.** libsndfile's Apple ALAC code is Apache-2.0, which is
  compatible with version 3 of the GPL but not version 2. jrp: "Keep
  Convolver's own source under GPL-2.0-or-later. Distribute the CLI tools on
  all platforms, the Linux and Windows VST3, and the Linux LV2 under
  GPL-3.0-or-later when they include libsndfile's Apple ALAC code. Include
  the GPLv3 and Apache-2.0 texts and Apple's attribution alongside the
  existing libsndfile licence and corresponding source. Have the release
  check verify those materials in both ZIPs and installers." See
  [licences](../use/install.md#licences) and the
  [review](../archive/reviews/2026-12-05-licence-review.md).
- **5 December 2026.** jrp signed off the
  [licence review of 0.22.87](../archive/reviews/2026-12-05-licence-review.md)
  ("OK. Let's go with that."), having confirmed that it states facts and
  complies with the existing licences: Convolver's own source stays
  GPL-2.0-or-later, and the programs that contain libsndfile's ALAC code
  are distributed under GPL-3.0-or-later with the Apache-2.0 text and
  Apple's attribution. The 1.0 candidate needs only a check that its
  packages hold the same dependencies. See
  [licences](../use/install.md#licences).
- **11 December 2026.** jrp chose Selene, with `reaper_check.py`'s Lua
  moved into files, to lint the REAPER and Ardour scripts in pre-commit,
  over luacheck (which needs Lua and LuaRocks installed), moving the Lua
  without a linter, or leaving it in Python strings. See
  [lint checks](../../CONTRIBUTING.md#lint-checks).
- **12 December 2026.** Builds pick up each dependency's newest tagged
  release, never an upstream head (jrp: "Document our policy (picking up
  latest tagged releases)"). PFFFT, adopted after the 24 October 2026
  decision, follows the same rule; its 1.3.2 minimum (FFT-2) is a lower
  bound, not a pin. See
  [supporting libraries](../develop/build.md#supporting-libraries).
- **15 December 2026.** Compiler warnings in Convolver's own sources fail
  CI: every workflow that compiles builds with warnings as errors, while
  builds outside CI only warn and warnings in SDKs and libraries stay
  theirs. jrp chose this on being shown that CI printed about 40 warnings
  nobody had fixed. He also asked that the known false warnings be checked
  periodically against the newest compilers, which the overnight full CI
  now does, and that code not be bent out of shape to avoid a false or
  unhelpful warning: unless the fix is simple and plain to read, the code
  stays and a pragma with the reason silences the warning there. See
  [compilers and CI machines](../develop/build.md#compilers-and-ci-machines).
- **16 December 2026.** The newest stable GCC release is a mandatory
  overnight check: a new GCC that warns or fails opens an overnight
  incident, while the development Clang stays advice until it is formally
  released, and pull request and merge CI are unchanged. jrp: "A new stable
  GCC warning is precisely the sort of problem overnight CI should catch
  before runner images adopt it. The existing incident reporting gives it
  an owner and ensures follow-through." A compiler update alone does not
  start a night: nights without a new commit stay skipped (CI-103). See
  [compilers and CI machines](../develop/build.md#compilers-and-ci-machines).
- **15 December 2026.** The optional Linux benchmark may link
  zita-convolver (GPL-3.0-or-later), with the licence documented, as
  jrp asked when he split PR #686 ("PERF-79 — Zita benchmark, with the
  GPL-3.0-or-later dependency documented"). It is off by default, builds
  only on Linux, and is never installed, packaged or built by CI, so no
  shipped file is GPL-3.0-or-later on its account. See
  [comparison with Zita](../develop/fft-measurements.md#comparison-with-zita-convolver).
- **20 December 2026.** Every Convolver package, macOS included, carries
  `licenses/Ooura.txt`: the command line's response analysis compiles a
  double-precision copy of Ooura's FFT on every platform, so the analysis
  is the same everywhere (jrp: "A shared double-precision FFT keeps
  analysis consistent across platforms, simplifies testing and leaves
  real-time audio processing unchanged. The additional licence notice is
  a negligible packaging cost"). See
  [what a filter does](../use/command-line-checks.md#what-a-filter-does).
- **21 December 2026.** The MIT-licensed CLAP 1.2.11 headers are compiled
  into the CLAP plug-in, with their licence in the packages. Windows CLAP
  builds are x64 and arm64 only. No Linux `.clap` is packaged until Linux
  users have a verified way to load a filter in real CLAP hosts; CI still
  builds and tests it on Linux. See
  [build and packages](plans/2026-12-21-clap-adapter.md#build-and-packages).
- **24 December 2026.** Convolver Doctor may ship with Microsoft's C++
  runtime linked in (`/MT`), so that it runs where that runtime is missing
  (jrp). Every other Windows file uses the one installed on the computer.
- **25 December 2026.** The Intel Mac jobs stay on GitHub's newest Intel
  image, `macos-26-intel`, although its runners sometimes lose contact
  during long builds
  ([actions/runner-images#13882](https://github.com/actions/runner-images/issues/13882)):
  such a job is run again, rather than moved to the older `macos-15-intel`
  (decision card: "Stay on newest, re-run stalls"). See
  [intermittent failures](../develop/ci.md#intermittent-failures).
- **29 December 2026.** The nightly rehearsal of the Mac release smoke
  test installs REAPER on its CI Mac and works the parts a script plays
  in REAPER, with REAPER's unlicensed evaluation copy. jrp chose "REAPER
  every night" over REAPER only in runs started by hand, no REAPER in CI,
  and asking Cockos first, after being told that REAPER's licence gives
  an unlicensed copy to evaluation. See
  [rehearsal on a CI Mac](../develop/host-testing.md#rehearsal-on-a-ci-mac).
- **29 December 2026.** REAPER's unlicensed evaluation copy runs on the
  Linux and Windows CI machines only in a rehearsal started by hand, to
  play each package's upgrade in REAPER; it is not fetched there each
  night. jrp chose "By hand only" over every night, as on the Mac, and
  over not at all: "Start with manual rehearsals on Linux and Windows",
  avoiding "nightly evaluation-copy downloads and potential licensing
  concerns", and "Revisit nightly runs once reliability and licensing
  are established." See
  [the Linux and Windows packages in REAPER](../develop/host-testing.md#the-linux-and-windows-packages-in-reaper).
- **29 December 2026.** The nightly rehearsal of the Mac release smoke
  test no longer installs REAPER: it plays the installers and
  Convolver's window alone, and REAPER's evaluation copy runs on the CI
  Mac only in a rehearsal started by hand. This replaces jrp's "REAPER
  every night" of earlier the same day: asked whether the Mac's
  rehearsal should be by hand too, since it uses the same evaluation
  copy, he answered "retain nightly window-only rehearsals on the Mac".
  See
  [rehearsal on a CI Mac](../develop/host-testing.md#rehearsal-on-a-ci-mac).

## Documentation

- **18 October 2026.** In repository documents the owner is called jrp. See
  [Documentation guide](../develop/documentation.md#writing-rules).
- **23 October 2026.** Maintained pages are sorted by reader into `docs/use/`,
  `docs/develop/` and `docs/project/`. See [Documentation by
  reader](../archive/plans/2026-10-23-documentation-by-reader.md).
- **23 October 2026.** One plug-in page for all formats; TODO holds open work
  only; `REVIEW.md` is retired into [status](status.md); all of `docs/use/`
  ships in packages; this decisions log is kept. See [Documentation by
  reader](../archive/plans/2026-10-23-documentation-by-reader.md#decisions).
- **24 October 2026.** Decision notes and their dates appear only in this log,
  not as "(owner's decision, *date*)" on other pages. See
  [Workflow](../develop/workflow.md#while-working).
- **27 October 2026.** Every finished TODO item gets a changelog entry naming
  its ID in the pull request that finishes it, contributor-only items
  included. See [Workflow](../develop/workflow.md#recording-progress-in-todo).
- **7 November 2026.** "Filter" is the word for what Convolver applies,
  whether given as an IR file, a `.cfg` or a configuration list ("I'd use
  filter for the concept that covers .cfg, sound files, lists, etc"), and
  "preset" and "project" are the host's words: a preset is the plug-in's
  filter and settings in the host's preset format, never a `.cfg` or IR file
  ("Preset is a host concept"), and a project is the host's saved document
  ("Similarly for Project"). Pages and every user message use the glossary
  (DOC-9). See [Words Convolver
  uses](../use/concepts.md#words-convolver-uses), [writing
  rules](../develop/documentation.md#writing-rules).
- **12 November 2026.** An open TODO item says what remains, what would
  justify doing it and what counts as finished; progress narratives stay out
  of it, with the evidence in pull requests, records and the CHANGELOG
  (DOC-14, jrp: "let each open item state what remains, what would justify
  doing it, and what counts as finished. No information needs to be
  discarded"). Its form was replaced on 20 November 2026, below; the rule
  against progress narratives stands. See [Recording
  progress](../develop/workflow.md#recording-progress-in-todo).
- **20 November 2026.** The project records are slimmed, from an outside
  audit: each open TODO item is a line or two, with its earlier text and the
  finished items archived; the status page describes the latest published
  preview; this log is written as short dated entries; and the changelog
  leads with what users and library consumers see. Every finished TODO item,
  contributor-only ones included, keeps its changelog entry until formal
  releases (jrp: "Do all of those but for the CHANGELOG, prioritise the user
  facing changes, but keep the rest for now, until we get to formal
  releases"). This replaces the 12 November form of an open item, not its
  rule against progress narratives. See
  [Workflow](../develop/workflow.md#recording-progress-in-todo).
- **21 November 2026.** Pull requests record their changelog entries,
  finished TODO items and jrp's decisions in their own change fragments
  under `changes/`, folded into the CHANGELOG, TODO and this log before each
  preview or sooner, instead of editing those pages; a version step is a
  `version:minor` or `version:major` label applied by the version workflow
  on merge, not an edit to `VERSION`. Whatever has been processed or
  consolidated is deleted or archived in the same change (jrp: "Yes,
  complete with a rule to get rid of, or archive, cruft once things are
  processed or consolidated"; DOC-20). Every finished TODO item still gets
  a changelog entry. See [Change
  fragments](../develop/workflow.md#change-fragments), [clearing
  processed records](../develop/workflow.md#clearing-processed-records),
  [source versioning](../develop/versioning.md#minor-and-major-versions).
- **21 November 2026.** Simple changes take fewer CI runs and review rounds
  (DOC-21, CI-53, CI-54), from a count of that day's pull requests: a later
  push runs only what changed since the last full run that passed; a draft
  runs Lint and the Linux jobs; `main` is merged into a branch only on a
  conflict or on request; a review round is answered in one push; an
  independent review is needed only for code, DSP, plug-in, saved-state,
  `.cfg` and release changes, and wording findings never block; a ready pull
  request's handoff note keeps only its State; the status page changes only
  at milestones. jrp kept two safeguards: every release and preview gets the
  full CI, and `main` keeps the full post-merge run whenever a merge changes
  code or tests ("keep the full post merge ci as now, when there have been
  code or test changes"); he chose that over skipping post-merge runs whose
  code a pull request had already tested. On 23 November, after his review
  found a documentation push carrying a result tested against an earlier
  `main`, he chose to count what has landed on `main` since the earlier run
  as changed before a pull request carries a result, and that a newer
  failed run hides every older pass until the workflow passes again. See
  [while working](../develop/workflow.md#while-working) and
  [CI triggers](../develop/ci.md#drafts-and-later-pushes).
- **27 November 2026.** Scripts that build, test, check, version or release
  Convolver go in `scripts/`; scripts that look after a copy of the
  repository or the developer's own computer go in `scripts/maintenance/`.
  See [where a script goes](../develop/architecture.md#where-a-script-goes).
- **28 November 2026.** jrp adopted five rules for spending full CI runs
  (DOC-32): push the final commit while still a draft and mark the pull
  request ready once, when a full-CI slot is available ("The aim is one full
  run on the intended SHA, not zero cancelled draft jobs"); start with two
  full-CI pull requests at a time, as a coordination rule, "not a new
  scheduler or CI gate"; group fixes when they belong in the same review ("A
  shared code path or regression test is a good reason to group; a shared
  pre-1.0 deadline alone isn't"), keeping one commit and one fragment per
  TODO item; retry a recognised flake's failed job once on the current
  commit, investigating if the signature differs or recurs; and keep
  scope-based CI. He chose "a short edit to the contributor workflow, not
  another maintenance script", and measures success by the macOS
  runner-minutes spent on cancelled full runs over the following fortnight
  (CI-59), "not the number of red or cancelled entries". See
  [full CI runs](../develop/workflow.md#full-ci-runs).
- **30 November 2026.** No links to competing plug-ins in the user guide,
  and nothing pejorative about other apps ("lose the links. Don't say
  anything pejorative about other apps"). See [writing
  rules](../develop/documentation.md#writing-rules).
- **30 November 2026.** Sources about other products are named by title
  and date without links, in the edges plan's Sources list too (jrp
  answered "yes" when asked whether those links should go as well). See
  [writing rules](../develop/documentation.md#writing-rules).
- **3 December 2026.** Turn on GitHub Discussions with a Q&A category, so
  new users can ask setup questions without filing a bug; the guides point
  there once it is on.
- **3 December 2026.** Plan a website for the user guides for 1.0, built
  from `docs/use/` itself so that the pages keep one source (DOC-64). See
  [TODO](../../TODO.md).
- **4 December 2026.** TODO's done list is cleared at the next fold, once
  each entry is recorded in the changelog or the decisions log (jrp, from
  the engineering audit of 0.22.80). See
  [clearing processed records](../develop/workflow.md#clearing-processed-records).
- **5 December 2026.** The user-guide website is built with MkDocs NG, the
  maintained continuation of MkDocs 1.x, rather than the unmaintained
  MkDocs 1.6.1 or Zensical, which is not yet at 1.0. jrp: "Build the
  user-guide site with MkDocs NG from the existing docs/use pages, with
  search, a sidebar and per-system tabs that still read properly on
  GitHub", with `install.md`'s macOS, Windows and Linux sections as the
  first check. See
  [the user-guide website](../develop/documentation.md#the-user-guide-website).
- **10 December 2026.** jrp still approves and merges documentation-only pull
  requests himself; they get light CI (Lint) once the author has checked that
  the scripts in the changed documentation are still valid. See the
  [verification table](../develop/workflow.md#verification-for-each-kind-of-change).
- **19 December 2026.** jrp chose to let each page lead with what its
  readers need. Audience statements and summaries are optional under the
  [writing rules](../develop/documentation.md#writing-rules).
- **24 December 2026.** Five rules join the agent guidance, adapted from
  jrp's wording to Convolver's own surfaces: separate observations from
  root causes, preserve diagnostics and verify the real user path; tie
  asynchronous callbacks and timers to their owner's lifetime, ignore stale
  completions and apply each check alike on every surface; never change a
  feature in isolation, but update every connected workflow and surface;
  land focused behavioural changes with no unrelated formatting or
  line-ending churn; and keep public material about Convolver and
  open-source projects, never naming or comparing proprietary competing
  products or describing investigations of them. See
  [rules](../../AGENTS.md#rules).
- **24 December 2026.** Pages that already name proprietary convolution
  products are neutralised under the public neutrality rule: current
  pages, scripts and tests drop the names, the comparisons and the
  investigations, and the REAPER comparison with a bundled convolution
  reverb is retired. Commits, merged pull requests, published release
  notes, the changelog and the archive stay as they are (decision card:
  "Neutralise current pages"). See [rules](../../AGENTS.md#rules).
- **26 December 2026.** Keep the number of files in the repository down:
  delete or archive old material and store one copy of each artefact
  (DOC-108, jrp: "Reduce the number of files in the repository"). See
  [Workflow](../develop/workflow.md#clearing-processed-records).
- **27 December 2026.** After the audit of v1.4.116, jrp chose two
  follow-ups, one after the other: command-line mistakes reported one way
  (DIAG-56), with an option given twice still keeping its last value, then
  the long pages trimmed (DOC-110): the dated measurement records and the
  changelog before 1.0.0 move to the archive, and the rule for source
  comments is reworded to match the code. The audit's other proposals
  (clang-tidy on the VST3 sources, writing only the newest state version,
  dropping Ooura as an engine backend, measuring the FFTW planning
  options) are not decided. See
  [measurements](../develop/fft-measurements.md),
  [documentation guide](../develop/documentation.md#current-claims-and-dated-evidence).
- **27 December 2026.** Of the proposals the audit of v1.4.116 left
  undecided, clang-tidy on the VST3 sources goes ahead (CI-143), after the
  v1.5.0 tag (jrp: "C is routine once the files are free"). The run of
  the checks he posted that day recommended it after the release, with
  each report dealt with where it is and no check turned off elsewhere.
  Writing only the newest state version,
  dropping Ooura as an engine backend and measuring the FFTW planning
  options stay undecided. See
  [formatting and analysis](../../CONTRIBUTING.md#formatting-and-analysis).
- **28 December 2026.** jrp asked for a way through the open items by the
  end of the week, given how long CI and a release take, and chose the second
  of three options. Pull requests stop editing `TODO.md`, which almost every
  one did, so that a merge no longer puts the others into conflict and through
  full CI again; a fold a day brings the page up to date. He merges in two or
  three rounds a day, and only the last run on `main` of a round is kept. The
  macOS and Windows windows keep one open pull request at a time, but their
  groups are built one on top of the other and reach him as one pull request
  a day. He answers the open decision groups in one sitting; a group whose
  design is not agreed by the evening of Thursday 31 December 2026, or whose
  build is not in review by the evening of Friday 1 January 2027, moves to the
  following week. One release follows at the weekend. The figures: 13 to 18
  minutes for a full run on a pull request with the runners free, a median of
  22 minutes over 64 such runs and of 33 minutes over 31 runs on `main` after
  a merge, on 27 and 28 December 2026. See
  [recording progress](../develop/workflow.md#recording-progress-in-todo),
  [merging](../develop/workflow.md#merging-and-afterwards).
- **28 December 2026.** The user guides make two measured claims (EDGE-5):
  that the output is correct, with a null test anyone can run with
  `--compare` against a reference render shipped in the package; and what a
  plug-in is known to handle, as the supported workloads with processor
  time, memory and saved-state size on named machines. The timings beside
  other open-source convolvers wait until every program is measured on the
  same machines. See
  [publish the evidence](plans/2026-11-06-edges-over-other-convolvers.md#10-publish-the-evidence).
