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
wholly replaced, such as the earlier baselines for the checks left, move
unchanged to the [superseded decisions](../archive/releases/2026-11-20-superseded-decisions.md).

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
  [plug-ins](../use/plugins.md#status-and-the-convolver-log).
- **24 October 2026.** jrp asked for a plug-in editor window ("helpful, not
  least for debugging"), the request the 21 October direction waited for. Its
  framework, order and contents were open choices in the plan (all answered by
  25 October 2026). See [Plug-in editor
  plan](../archive/plans/2026-10-24-plugin-editor.md#decisions-for-jrp).
- **24 October 2026.** The plug-in editor also configures the plug-in as the
  old Convolver's windows did, using them "as inspiration for the new setup"
  rather than copying them; better, more ergonomic ideas are welcome. Which
  settings and their saved form were open choices in the plan (answered 25
  October 2026). See [Plug-in editor
  plan](../archive/plans/2026-10-24-plugin-editor.md#what-the-old-convolver-configured).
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
  reverbs that play impulse responses (Altiverb, Reverberate, Space Designer
  and the like) and the room-correction convolvers (Hang Loose Convolver,
  CamillaDSP, X-MCFX); algorithmic reverbs such as Valhalla's are left out
  (decision card: "IR reverbs and convolvers"). See [Edges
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
- **7 November 2026.** A working release comes before any revision of the core
  algorithm ("I want to get to a working release before revising the core
  algorithm"): the long-reverb experiment, the review of other convolvers and
  the automatic-gain findings stay in a draft pull request, and the engine is
  to adopt the new design (non-uniform partitions, a direct head for zero
  latency, the work spread over callbacks) after the release, "but not yet".
  See [Edges plan, rank
  3](plans/2026-11-06-edges-over-other-convolvers.md#3-long-reverbs-at-low-cpu-and-latency),
  [TODO](../../TODO.md) PERF-2.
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
  plan](../archive/plans/2026-11-13-load-restore-consolidation.md#steps).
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
  plan](../archive/plans/2026-11-13-load-restore-consolidation.md#decisions).
- **18 November 2026.** PLUG-39's step 1 starts with the redundant analysis on
  a restore: once `HostFilter::load()` has established that the request holds
  the accepted filter, equal in full, it reuses that filter's peak and gain
  figures and finds an estimate only when newly needed, as part of step 1's
  single decision rather than a separate cache (jrp's review of 0.13.28). See
  [Consolidation plan](../archive/plans/2026-11-13-load-restore-consolidation.md#steps).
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
- **6 December 2026.** The host and plug-in state review fits inside the
  work on filter lists that follow the host's format: PLUG-84 is decided
  with EDGE-1's saved layout review and is the EDGE-1 branch's own first
  commit, so a regression from the simplification can be told apart from
  one in list selection, and split off if it rewrites many adapter tests;
  PLUG-85 and PLUG-86 follow EDGE-1 part 1 (jrp chose this over
  simplifying first or reviewing after EDGE-1). See the
  [plan](plans/2026-12-06-plug-83-host-state-review.md#order-and-how-it-fits-edge-1).
- **6 December 2026.** The review's aim (jrp): "to increase robustness,
  maintainability and performance, while also keeping the user informed of
  any issues, rather than just giving empty or generic diagnostics". A
  simplification keeps or improves what the Status, the window and the log
  say.
- **6 December 2026.** PERF-35, then PERF-55, run beside EDGE-1 part 1
  instead of after EDGE-1, because they are the engine savings users notice
  and touch only the engine: PERF-35 first, as it is bit-identical, then
  PERF-55's measurements and design for jrp, since smoothing callback peaks
  across instances is not bit-identical. PERF-7, PERF-8 and PERF-34 save
  fractions of a percent of a core on workloads already at 0.3 to 2% and
  follow later. See [order after 1.0](../../TODO.md#order-after-10).

## Releases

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
- **4 December 2026.** Until 1.0, only fixes, the independent
  walkthrough's findings (REL-3) and the work 1.0 needs (REL-32, REL-39,
  REL-40, VST3-35, DIAG-22) go ahead; PLUG-10, PLUG-45, PERF-50, PERF-55,
  VST3-33, IO-2 and the EDGE items wait until after 1.0 (jrp, accepting
  the recommendations of the review of 4 December 2026). See
  [TODO](../../TODO.md#execution-priorities).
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
- **4 December 2026.** The preview after 0.22.68 ships its Intel Mac
  package (`macos-x86_64`) without a named-host test of its own, signed and
  notarized like the Apple silicon package and checked automatically on
  macOS CI machines. jrp, asked whether to find an Intel Mac tester or ship
  it with its host tests not verified: "yes, ship". This covers previews
  only; whether 1.0 needs a named-host test on an Intel Mac stays open (see
  [production gates](../develop/releasing.md#production-gates)).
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
- **1 December 2026.** The upgrade check asks for identical samples only from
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
- **27 November 2026.** A tenth unsigned developer preview, cut from
  `main` once the restore fix (VST3-31) and the window fixes (PLUG-67) from
  jrp's first-pass review of 0.18.27 to 0.18.34 had merged (jrp: "When
  they're in, cut another preview"), with the pipe fixes (IO-17) that jrp
  approved meanwhile ("Merge 349"). See
  [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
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
- **25 November 2026.** The ninth preview is not cut from v0.18.20: jrp's
  review of `main` at `33971caf` found that a delayed pairing message can
  reconnect the VST3 window to another instance's processor ("fix one
  pairing bug before cutting the preview"), so the preview waits for that
  fix (VST3-27) and is cut from a tag that has it and these notes. It is
  measured against the load budget only if PERF-21 is a release step by
  then. See
  [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **25 November 2026.** A ninth unsigned developer preview, cut from
  `main` once the VST3 sequence test (VST3-25) and the redesigned sync
  between the VST3 plug-in's halves (VST3-26) had merged (jrp: "issue a
  new preview on the basis of the current state of play"). It was cut
  before the everyday load budget of 23 November became a release step:
  jrp chose "Cut now, budget from next one", since nothing after 0.18.12
  changed the engine. See
  [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **23 November 2026.** An everyday load budget beside the supported
  ceiling of 21 November: stereo room correction and the 2-to-6 crossover
  stay at or under 3% of one core at 48 kHz, Latency 0 and 64-frame
  callbacks, on the named machines of the workload measurements, checked
  before each preview (jrp approved the usage-review plan: "proceed";
  PERF-21). See [supported workloads](../develop/fft-measurements.md#supported-workloads).
- **22 November 2026.** An eighth unsigned developer preview, cut as soon
  as PLUG-49 and PLUG-48 merged, because 0.18.10 was already published
  when jrp's live session on it found them (jrp chose "Yes, right after
  #271", then "Merge them all and cut new preview", which also brought in
  PLUG-50's window changes). See [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **21 November 2026.** A seventh unsigned developer preview, for live
  host testing, cut once the open pull requests of that evening were in
  `main`, PLUG-42's fixes from jrp's review included (jrp: "When the current
  set of PRs is in main, cut a further preview release for live testing",
  and "don't make another preview release without these changes"). The
  host checks not repeated on it stay listed in its notes as not checked.
  The full CI runs for every release and preview release (jrp, the same
  day). See [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **21 November 2026.** Version 0.18.0, after 0.17.x, for PLUG-39 step 6's
  library change (`HostChange::inactive_tail` is removed;
  `HostFilter::filter_tail()` gives the accepted filter's tail), following
  the rule that an incompatible API change before 1.0 needs a minor step
  (jrp chose "A — close PLUG-39 when #256 merges and take 0.18.0"). LV2's
  minor version 36 is even, which LV2 accepts. See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
- **21 November 2026.** A plug-in workload is supported when, run as the
  plug-ins run it, its mean cost is at most 25% of one core and its
  99th-percentile callback at most half its period, on every machine
  measured, at both latencies and both callback sizes. By that rule every
  workload that fits the saved state is supported except a full 7.1 (8×8)
  matrix at 96 kHz, and the user guide states the measured loads (jrp chose
  "Adopt as proposed" on PR #248: "Agree. Merge"; PERF-3). See [Supported
  workloads](../develop/fft-measurements.md#supported-workloads),
  [limits](../use/limits.md#filter-length-channels-and-processor-load).
- **20 November 2026.** Version 0.17.0, after 0.16.x, for PLUG-39 step 4a's
  library change (`HostFilter::filter()` returns a
  `std::shared_ptr<const Configuration>` instead of a
  `std::optional<Configuration>`, and `HostPlayback::filter` holds the same
  shared filter), following the rule that an incompatible API change before
  1.0 needs a minor step (jrp chose "A, share the accepted filter" and asked
  for the API change to go in 0.17.0). LV2's minor version 34 is even, which
  LV2 accepts. See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
- **20 November 2026.** Version 0.16.0, after 0.15.0, for PLUG-39 step 1b's
  library change (`HostFilter::load()` returns a `HostChange` decided from
  `HostRequest::kind`, and `set_estimating()` is removed because a load
  follows its state's settings' Gain mode), following the rule that an
  incompatible API change before 1.0 needs a minor step (jrp chose "0.16.0 in
  this PR" on a decision card). LV2's minor version 32 is even, which LV2
  accepts. See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
- **20 November 2026.** Version 0.15.0, after 0.14.6, for ROBUST-8's library
  change (`HostFilter::activate(const HostLayout&)` split into `activation()`,
  which changes nothing, and `activate(HostActivation&&)`, which records it),
  following the rule that an incompatible API change before 1.0 needs a minor
  step (jrp chose "0.15.0 in this PR" on a decision card). LV2's minor version
  30 is even, which LV2 accepts. See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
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
  left](status.md#checks-left-before-publication),
  [publishing](../develop/releasing.md#publishing-an-unsigned-preview).
- **19 November 2026.** PLUG-39 continues with step 3, the shared ownership of
  the playing processor for VST3 and the Audio Unit, before steps 1b and 2,
  which it does not depend on; ROBUST-8 (after steps 3b and 3c), PLUG-30 (with
  step 4), PLUG-36 (after step 1b) and PLUG-24 (its own pull request) leave
  the parked list and are folded into PLUG-39's sequence (jrp's "yes" to
  continuing it unattended with those four folded in). See [Consolidation
  plan](../archive/plans/2026-11-13-load-restore-consolidation.md#steps).
- **18 November 2026.** Lifting the runtime freeze on 10 November also ended
  the 6 November hold on optional features until the first independent
  walkthrough: optional features, such as PLUG-10's meters and the EDGE items,
  start on their own merits and decisions, significant features before corner
  and edge cases. Items jrp parked by name stay parked, and platform- and
  chip-level micro-optimisation still waits for the walkthroughs (7 November)
  (jrp chose "Yes, the hold ended" on a decision card, from the independent
  review of DOC-16). See [TODO](../../TODO.md#execution-priorities).
- **18 November 2026.** Five parked items come back because they can be done
  unattended, with no host session, Mac or further decision from jrp: DIAG-5,
  PLUG-25's agreed Fix line, CFG-3's report of a `.cfg` that is not UTF-8,
  CI-34's fuzz triggers and EDGE-11's exact idle once silent input has
  outlasted the tail, for jrp's aim of a low system load with complex setups
  and with the output kept bit-identical, which for EDGE-11 replaces the 12
  November row's wait for a measured limitation. The rest of PLUG-25, CFG-3
  and EDGE-11, and the other parked items, stay parked (jrp: "prioritise todos
  that can be dealt with unattended", then chose "All five unattended items"
  on a decision card). See [TODO](../../TODO.md#execution-priorities).
- **16 November 2026.** A patch preview, from the 0.13.x tag made by its
  release-notes change (PR #199), is published for macOS, Windows and Linux on
  the earlier previews' terms, so that 0.13.20's Linux LV2 users get LV2-9's
  fix (PR #198) for a host crash after a Gain mode change. Its notes list that
  fix alone since 0.13.20, say that the other plug-ins and tools are unchanged
  apart from the version number, and say which earlier previews lack the Gain
  mode. The checks left stay on 0.13.20, the baseline chosen on 16 November,
  unless jrp moves it; none of them involves the LV2 plug-in (jrp: "yes", to a
  patch preview with the LV2 fix). See [Status: checks
  left](status.md#checks-left-before-publication),
  [publishing](../develop/releasing.md#publishing-an-unsigned-preview).
- **14 November 2026.** A fourth preview, from the 0.13.x tag made by the
  release-notes change (PR #192), is published for macOS, Windows and Linux on
  the earlier previews' terms: without the checks left or REL-3's walkthrough,
  which stay open as follow-up work, and without jrp's Mac session on 0.13.12.
  Its notes list what changed since 0.13.12 and say that the new features (the
  Gain mode, a preset chosen in the window, **Choose…** on wider input buses,
  a preset or undo that keeps the playing filter) are checked only by
  automated tests. The checks left stay on 0.13.12, the baseline chosen on 11
  November, unless jrp moves it (jrp: "Create a new pre release, please"). See
  [Status: checks left](status.md#checks-left-before-publication),
  [publishing](../develop/releasing.md#publishing-an-unsigned-preview).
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
  left](status.md#checks-left-before-publication),
  [publishing](../develop/releasing.md#publishing-an-unsigned-preview).
- **10 November 2026.** The runtime freeze of 9 November is lifted now that
  previews are out, and significant features come before corner and edge cases
  (jrp: "Now that we are on to pre releases, we can unfreeze, but prioritise
  significant features over corner or edge cases"). This lets the Windows
  window (VST3-12) be built, which the 10 November direction held until the
  freeze lifted. See [TODO](../../TODO.md#execution-priorities).
- **10 November 2026.** The LV2 plug-in joins the previews in the Linux
  package without a named-host session of its own, once its packaging (LV2-5)
  and its Gain, Mix and Latency (LV2-7) are both in; its automated checks
  (lilv, lv2lint, pluginval, the headless Ardour session and the package
  checks) stand for it, and the release notes say so. This replaces the 23
  October condition that LV2 waits until its journeys are demonstrated (jrp:
  "have a crack at the LV2 preview", then "Yes, right after the packaging PR"
  for LV2-7, whose card said LV2 previews when both are in). macOS and Windows
  LV2 bundles stay undecided. See [TODO](../../TODO.md) LV2-5, LV2-7.
- **9 November 2026.** After the second preview, runtime changes are frozen
  and further optimisation waits until feedback on the preview arrives;
  crashes, lost state, wrong audio, compatibility failures and dropouts are
  still fixed (jrp: "freeze runtime changes and defer further optimisation
  until preview feedback arrives"). See
  [TODO](../../TODO.md#execution-priorities).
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
  left](status.md#checks-left-before-publication).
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
  left](status.md#checks-left-before-publication).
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
  left](status.md#checks-left-before-publication), [what blocks a
  preview](../develop/releasing.md#what-blocks-a-preview).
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
- **22 October 2026.** Preview packages ship `convolver-preset` and
  `convolver-equalizer-apo`, not the older `convolver-vst3-preset`. See
  [TODO](../../TODO.md) PLUG-5.
- **23 October 2026.** The independent walkthrough (REL-3) uses the chosen
  candidate run's exact files before they are uploaded, so the pre-release can
  say what was demonstrated. See
  [Releasing](../develop/releasing.md#publishing-an-unsigned-preview).
- **23 October 2026.** The first preview holds VST3, the `convolver` CLI and
  the preset tool; LV2 and AU join later previews once their own journeys are
  demonstrated (AU moved into the first preview on 25 October 2026; narrowed
  to macOS on 6 November 2026, below). See
  [first-preview record](../archive/releases/2026-11-08-first-preview-gates.md#user-journeys-for-the-first-preview).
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
- **24 October 2026.** Start the 0.5 series before end-to-end testing, so the
  first preview is cut from a 0.5.x tag (replaced on 25 October 2026 by the
  0.6 series, below). See
  [Status](status.md#next-milestone-an-independent-user-runs-a-preview),
  [versioning](../develop/versioning.md#minor-and-major-versions).
- **25 October 2026.** Start the 0.6 series rather than restore 0.5.x API
  compatibility, and keep no bridges to older library interfaces until the API
  is more stable; the project must stay internally consistent. The first
  preview is cut from a 0.6.x tag (replaced on 31 October 2026 by the 0.7
  series, below). See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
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
- **31 October 2026.** Start the 0.7 series as a milestone, once the Audio
  Unit's window (AU-6) and the pre-preview fixes (PLUG-12, ROBUST-3) are
  merged, so the first preview is cut from a 0.7.x tag (replaced on 1 November
  2026 by the 0.8 series, below). See
  [Status](status.md#next-milestone-an-independent-user-runs-a-preview),
  [versioning](../develop/versioning.md#minor-and-major-versions).
- **1 November 2026.** Version 0.8.0 for PLUG-10's library change
  (`HostProcessor` takes its block size from the settings), following the rule
  that an incompatible API change before 1.0 needs a minor step; the first
  preview is cut from a 0.8.x tag (replaced on 5 November 2026 by the 0.9
  series, below). See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
- **5 November 2026.** Start the 0.9 series before the host smoke tests
  (HOST-1), so the first preview is cut from a 0.9.x tag ("yes" to the bump
  offered after the review of 0.8.13); LV2's minor version 9 is odd, which LV2
  reads as a development version, acceptable while LV2 is not in the preview
  (replaced the same day by the 0.10 series, below). See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
- **5 November 2026.** Version 0.10.0, after 0.9.0, for DIAG-3's and DIAG-4's
  library changes (`HostFaultReport`'s fields, `HostFailure::message` as
  `Advice`), following the rule that an incompatible API change before 1.0
  needs a minor step ("0.10.0 after #111's 0.9.0"); the first preview is then
  cut from a 0.10.x tag (replaced on 7 November 2026 by the 0.11 series,
  below). See [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
- **7 November 2026.** Version 0.11.0, after 0.10.13, for PLUG-23's library
  changes (`HostFilter::activate()` returns a `HostPlayback`, the
  `HostFilter::load()` install callback takes one and its last parameter is a
  `HostLoadCheck`), following the rule that an incompatible API change before
  1.0 needs a minor step ("Go for 11"); the first preview is then cut from a
  0.11.x tag (replaced the same day by the 0.12 series, below). LV2's minor
  version 11 is odd, which LV2 reads as a development version, acceptable
  while LV2 is not in the preview. See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
- **7 November 2026.** Version 0.12.0, after PLUG-23's 0.11.0, for PLUG-22's
  library change (`HostStatus::playing` renamed `active`, `bypassed` added),
  by the same rule; jrp chose 0.11.0 for PLUG-23, which merges first, so
  PLUG-22 takes the next minor step. The first preview is then cut from a
  0.12.x tag; LV2's minor version 12 is even, which LV2 accepts. See
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [CHANGELOG](../../CHANGELOG.md).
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
  [Versioning](../develop/versioning.md#minor-and-major-versions),
  [TODO](../../TODO.md) PERF-2.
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
  proposed follow-up scope is right"; REL-6). See [Responsiveness
  qualification](../develop/releasing.md#responsiveness-qualification).
- **6 November 2026.** The loading-responsiveness gate for the first preview
  uses a finite set of workloads, the ones its test already runs: a stereo 48
  kHz filter of 1, 10 and 30 s with 512-frame callbacks, loaded, replaced and
  reset through each adapter's entry points. PERF-3's wider workloads (more
  channels, 96 kHz, other block sizes, memory) become stated supported
  workloads after the first preview (jrp's review of 0.10.8: "yes"). See
  [Loading responsiveness](../../TODO.md#loading-responsiveness).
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
- **9 November 2026.** Audio from an older release's files may change with a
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
- **25 October 2026.** The first preview waits for the editor's settings
  (gain, mix, latency) and windows: VST3 on macOS, Windows and Linux (PLUG-9,
  PLUG-10, VST3-3, VST3-4, VST3-11 to VST3-13). It also holds the Audio Unit,
  with the same settings and the shared macOS window (AU-3 to AU-7); LV2 still
  joins later (narrowed to macOS on 6 November 2026, below). See [Plug-in
  editor
  plan](../archive/plans/2026-10-24-plugin-editor.md#phases-and-todo-items).
- **31 October 2026.** The first preview keeps the 25 October scope (all three
  desktop platforms' windows), not a macOS-only preview as jrp's review of
  `6920a45` suggested (reversed on 6 November 2026, below); an earlier,
  explicitly limited macOS walkthrough of the stereo journey (REL-5) runs
  first as a usability trial. See
  [TODO](../../TODO.md#user-experience-and-distribution) (REL-5).
- **31 October 2026.** The Audio Unit keeps reading and preparing a chosen
  filter on the main thread for now: work on load performance (a worker
  thread, as LV2 has) is deferred. In GarageBand a 1.3-million-tap filter
  showed its report after about 1.4 s and a 5.3-million-tap one after about
  1.7 s, observation included; whether the host stays responsive and the audio
  uninterrupted during the load is not qualified. See [TODO
  AU-6](../../TODO.md).
- **1 November 2026.** REL-5 closes as a package and command-line check of a
  macOS candidate, without its host steps; those (install, render, save and
  reopen, presets that do not fit) move to HOST-1's REAPER smoke test and
  REL-3 (jrp chose "Close REL-5 as CLI-only"). See [TODO](../../TODO.md#done)
  (REL-5); evidence [archived](../archive/todo/2026-11-06-done-entries.md).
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
- **6 November 2026.** The first preview is macOS-only (from the second,
  Windows and Linux packages are published too: 8 November 2026, under
  [releases](#releases)): the VST3 plug-in and the Audio Unit with the
  existing shared window and their Gain, Mix and Latency settings, the CLI and
  the preset tool, qualified by HOST-1, AU-4 and REL-3. The Windows and Linux
  windows (VST3-12, VST3-13), the other gain modes and the meters (PLUG-9,
  PLUG-10, AU-7) and PERF-3's wider workloads move to later previews. Until
  the first independent walkthrough, optional features and further hardening
  wait (the hold on optional features ended with the freeze on 10 November: 18
  November 2026, under [releases](#releases)); crashes, lost state, wrong
  audio, ordinary compatibility failures and demonstrated dropouts are still
  fixed at once (jrp's review of 0.10.8, and his "yes" to the macOS-first
  preview). See [first-preview record](../archive/releases/2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview),
  [TODO](../../TODO.md#execution-priorities).
- **6 November 2026.** A filter plays on an input bus wider than its inputs:
  it reads the first inputs and ignores the rest, while its outputs must still
  match exactly. The dry rule for Mix and bypass follows the filter's own
  counts when a filter plays, so a 2→6 crossover still bypasses to silence and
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
  guide](../use/plugins.md#bypass).
- **6 November 2026.** The Audio Unit's ThreadSanitizer build (AU-3) and the
  qualification of the loading gate on a named machine (REL-6) stay
  first-preview gates, although further hardening waits for the first
  walkthrough (jrp: "yes"). See
  [first-preview record](../archive/releases/2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview), [responsiveness
  qualification](../develop/releasing.md#responsiveness-qualification).
- **8 November 2026.** The host smoke tests stay first-preview gates,
  GarageBand's (AU-4) and HOST-1's remaining Audacity steps included, and
  every step, including those that passed on earlier candidates, is run again
  on the preview candidate, so the earlier results hold for the current window
  and code (jrp: "yes, make sure that the older tests still pass!", answering
  DOC-11). See [first-preview record](../archive/releases/2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview),
  [TODO](../../TODO.md) (HOST-1, AU-4).
- **8 November 2026.** An exception to the row above for PLUG-31 ([PR
  #148](https://github.com/jrp2014/convolver/pull/148)): the REAPER part C and
  GarageBand steps that passed on the 0.12.5 candidate (`4117a6d`) stand for
  the final candidate after PLUG-31. On that candidate only what PLUG-31
  touches is retested (loading a packaged preset, and save and reopen), with
  the steps not yet checked (jrp: "today's results can stand", answering
  whether to re-run them). See
  [REAPER](../archive/reviews/2026-11-08-host1-reaper-window.md) and
  [GarageBand](../archive/reviews/2026-11-08-au4-garageband.md) records,
  [first-preview record](../archive/releases/2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview).
- **8 November 2026.** For REAPER, the PLUG-31 retest in the row above is
  done: loading packaged presets, and save and reopen, passed with the
  candidate from `f11a3dd` (the merge of PR #148) and stand for the final
  candidate, since later commits change no plug-in code, so REAPER's part C
  there needs only listening and the Status display. GarageBand's preset and
  reopen retest is unchanged (jrp chose "Yes, they count" on a decision card).
  See [PLUG-31 REAPER record](../archive/reviews/2026-11-08-plug31-reaper.md),
  [first-preview record](../archive/releases/2026-11-08-first-preview-gates.md#what-still-blocks-the-first-preview).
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
  "Active, plus Bypassed"). See [Window](../use/plugins.md#convolvers-window),
  [status](../use/plugins.md#status-and-the-convolver-log).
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
  [Status](../use/plugins.md#status-and-the-convolver-log).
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
  [Window](../use/plugins.md#convolvers-window), [preset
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
- **9 November 2026.** VST3-17 is fixed now, during the runtime freeze, as
  lost state (one of the freeze's exceptions): in Audacity a filter chosen in
  the window must reach the export and the saved project. This replaces "the
  fix waits until after the preview" in the row above; jrp's terms of 8
  November for the fix still apply (keep any workaround narrow, with no
  manufactured Gain or Mix edits; the regression check is Choose, export, save
  and reopen with no parameter touched) (jrp: "Fix now"). See VST3-17 in
  [TODO](../../TODO.md), [PR
  #177](https://github.com/jrp2014/convolver/pull/177).
- **10 November 2026.** The VST3-17 fix merges and ships in the next preview
  without an Audacity check ("go ahead without any new audacity test for now";
  decision card: "Merge #177 untested, then release"). The guides and release
  notes say it is checked only by automated tests and keep Audacity's preset
  menu as the checked route until jrp's Audacity check. See VST3-17 in
  [TODO](../../TODO.md), [PR
  #177](https://github.com/jrp2014/convolver/pull/177).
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
  window](../use/plugins.md#a-preset-in-the-window), [TODO](../../TODO.md)
  PLUG-35.
- **12 November 2026.** The VST3 plug-in's saved state records Gain, Mix and
  Latency even at their defaults (PLUG-35), accepting that the first preview,
  0.12.12, which has no Latency 0, refuses VST3 projects and presets saved at
  the defaults from then on as damaged; the guides and CHANGELOG say so. jrp
  chose this over dropping PLUG-35 and keeping the limitation (decision card
  in the PLUG-35 thread: "Accept and document it"). See
  [Settings](../use/plugins.md#settings), [host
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
  [plug-ins](../use/plugins.md#loading-a-filter).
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
  [plug-ins](../use/plugins.md#loading-a-filter).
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
  [plug-ins](../use/plugins.md#when-a-filter-does-not-fit).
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
  [status](../use/plugins.md#status-and-the-convolver-log),
  [window](../use/plugins.md#convolvers-window).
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
  align documentation"). See [settings](../use/plugins.md#settings),
  [the window](../use/plugins.md#convolvers-window).
- **26 November 2026.** Later the same day, jrp chose tooltips on the
  window's controls (what Gain and Mix do and the click that resets each,
  the value boxes, the status word, the filter's facts) and, from his own
  look at the window: darker secondary text and a status word in the
  ordinary text colour on macOS; Host block size moved from Audio to the
  file, software and log lines, as the host's own and not delay Convolver
  adds; the Latency row saying "adds no delay" at 0 frames. See
  [the window](../use/plugins.md#convolvers-window).
- **28 November 2026.** The Windows window draws the status word in the
  ordinary text colour, as macOS does, with the status colour on its dot:
  filled for Active, Load failed and Fault, a grey ring for Waiting,
  Bypassed and No filter, as macOS draws filled and outline symbols (jrp,
  "Yes, match the Mac"). See
  [Convolver's window](../use/plugins.md#convolvers-window).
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
  [status and the Convolver log](../use/plugins.md#status-and-the-convolver-log).
- **5 December 2026.** A plug-in user chooses a filter list once; Convolver
  selects the appropriate filter as the host changes sample rate or channel
  counts, and saves the complete usable list with the project. No new
  user-facing settings or modes. Refuse incomplete or oversized lists as a
  whole with a clear explanation, keeping the previous filter; choosing an
  individual configuration remains an explicit recovery route. Implement
  after 1.0. See the [portable filter lists plan](plans/2026-12-05-edge-1-portable-filter-lists.md).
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
- **25 October 2026.** Keep the first version of the settings simple: Gain and
  Mix only, Audio Unit first for GarageBand; the gain modes, the Latency
  choice and the meters wait. See [TODO PLUG-10](../../TODO.md).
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
  See [Speaker labels](../use/command-line.md#speaker-labels).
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
  [Window](../use/plugins.md#convolvers-window).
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
  behave](../use/plugins.md#settings).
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
  [output formats](../use/command-line.md#output-formats).
- **28 November 2026.** No backward compatibility for presets and saved
  plug-in state is promised before 1.0. jrp: "I don't yet need backward
  compatibility for presets but you could mention the point." The upgrade
  tests still check every kept preview's files, so a break is seen and
  stated in the release notes. See
  [old and new versions](../use/presets.md#old-and-new-versions).
- **3 December 2026.** The command line's speaker-label option is spelled
  `--speaker-map cfg`, which "points directly to the `.cfg` file that
  supplies the speaker map" (jrp), replacing `--speaker-map config`; before
  1.0 the old spelling is not kept. See
  [speaker labels](../use/command-line.md#speaker-labels).
- **5 December 2026.** Extend the existing versioned plug-in state for
  ordered portable filter lists. Retain backward compatibility and the
  existing 64 MiB limit, including the 4 KiB reservation for settings and
  name. The exact wire layout remains to be specified and reviewed before
  implementation. See the [portable filter lists plan](plans/2026-12-05-edge-1-portable-filter-lists.md).
- **7 December 2026.** Saved configuration lists use host state version 6,
  as proposed: written only for a list of two or more entries kept (a list
  that keeps one is saved as versions 1 to 5, which 1.0 reads), at most 256
  entries, and each entry labelled with its file name, at most 255 bytes,
  without folders. Which entry plays is never saved. See the
  [state format](../develop/plugin-state-format.md#host-state).

## Configuration and sound

The two from 18 October were decided in conversation with jrp before decisions
were recorded in the repository; this log is their first written record.

- **25 October 2026.** The CLI adds triangular (TPDF) dither by default below
  20 significant bits; from 20 bits dither stays off but available. Options
  another always beats (`rectangular`, `second-order`, `sony-sbm`) are
  dropped, and Convolver warns about a pointless or clearly beaten choice and
  points to a better one ("Drop options where there is clearly a better one").
  See [Integer
  output](../use/command-line.md#integer-formats-dither-and-noise-shaping)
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
  [Comparing two files](../use/command-line.md#comparing-two-files).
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
  configurations](../use/command-line.md#inspecting-and-validating-configurations),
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
  [Dither](../use/command-line.md#integer-formats-dither-and-noise-shaping),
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
  the order REVerence, SIR3, IR.lv2 and KlangFalter use. An exact channel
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
  log](../use/plugins.md#status-and-the-convolver-log), [archived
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
  [window](../use/plugins.md#convolvers-window).
- **9 November 2026.** Before 1.0, diagnostic codes favour accuracy over
  stability: a code may be corrected to describe a case more accurately, and
  scripts and tests are updated to match (jrp: "In this early stage of
  development, give more accurate diagnostics and update any of our scripts or
  other tools to match"). So a sound file that is there but cannot be read
  gets its own code, `unreadable-asset`, in place of `syntax` (the file as the
  filter) or `missing-asset` (an IR a configuration names). See [Error
  codes](../use/command-line.md#inspecting-and-validating-configurations).
- **8 November 2026.** A refusal because the filter's rate differs from the
  host's adds one line to its Fix: the host may play at a different rate from
  the one it exports at (PLUG-25, from jrp's Audacity session). See [Plug-ins:
  status and log](../use/plugins.md#status-and-the-convolver-log).
- **20 November 2026.** While bypassed, Status and the window's report keep a
  failure visible but describe the audio actually playing, never silence or
  attenuation that is not happening: "Load failed. Bypass is on: only the dry
  signal plays." with the reason for a kept filter that cannot play, and "No
  filter. Bypass is on: audio passes unchanged." with no filter. A wording
  correction only: the audio rules stay, including silence after a failed load
  with no filter kept (jrp chose "Load failed, dry signal plays", with this
  wording; PLUG-36). See [Plug-in diagnostics: status and
  log](../develop/plugin-diagnostics.md#status-and-log),
  [plug-ins](../use/plugins.md#status-and-the-convolver-log).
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
  [plug-ins](../use/plugins.md#status-and-the-convolver-log).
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
  [Status and the Convolver log](../use/plugins.md#status-and-the-convolver-log).
- **7 December 2026.** After a user's report that Clip-safe made a long
  reverb inaudible, which measurement showed was the correct −37.9 dB cut,
  jrp chose to explain the cut in the plug-in (a note under the Gain row)
  rather than only reply to the user or wait for more diagnostics. See
  [settings](../use/plugins.md#settings).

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
  Ogg](../use/command-line.md#flac-and-ogg).
- **30 October 2026.** The Audio Unit reads the filter files chosen in its
  window (AU-6) with macOS's own AudioToolbox, not libsndfile, so the
  component links nothing beyond macOS. Chosen over linking libsndfile into it
  (built in for packages) and over leaving Choose Filter out; the formats it
  reads can differ slightly from the command-line tool's. See [The Audio
  Unit's window](../use/plugins.md#convolvers-window),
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
