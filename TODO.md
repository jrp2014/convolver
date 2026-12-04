<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver TODO

Open work on the active portable implementation, with a stable ID for each
item. This is the shared backlog, not a promise that every idea will be
implemented. Each item says in a line or two what remains and when it is
done; its pull requests, the plan it links and the [CHANGELOG](CHANGELOG.md)
keep the evidence. The longer text the items had until 20 November 2026 is
[archived](docs/archive/todo/2026-11-20-open-item-history.md), and finished
items are listed under [done](#done).

**In short:** jrp has published sixteen developer previews. The latest,
[0.22.79](https://github.com/jrp2014/convolver/releases/tag/v0.22.79)
(4 December 2026), has signed and notarized Mac downloads and a 32-bit Windows package. Significant features come before corner and edge cases
([decision](docs/project/decisions.md#releases)). The next milestone is an
independent user running a published preview (REL-3).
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
[decision](docs/project/decisions.md#releases)). The runtime freeze of
9 November 2026 was lifted on 10 November, but what jrp parked by name stays
parked ([decisions](docs/project/decisions.md#releases)).

**Next milestone** (jrp's [guidance](docs/review-2026-10/release-readiness-guidance-2026-10-22.md),
22 October 2026): an independent user installs and uses an exact preview
package, following only the documentation (REL-3). The
[walkthrough](docs/project/status.md#next-milestone-an-independent-user-runs-a-preview)
starts with the newest published package. The outstanding host checks use
the signed 0.22.33 as their baseline. Finishing a dependable product matters more than
another substantial refactor: move code into shared layers only when two
formats need the same behaviour, and keep libsndfile at the I/O boundary and
C++20 in the core.

Brought up to date with `main` at `a5ebf22` (0.22.76) on 4 December 2026.

### In progress

Check the open pull requests for an ID before starting anything.

### Ready

| Item | What to do | Note |
| --- | --- | --- |
| **REL-4** | The [steps after publishing](docs/develop/releasing.md#after-publishing-make-it-findable) for the published previews | No code |
| **VST3-35** | Pass text to and from the host with the SDK's `StringConvert`, so non-ASCII text survives | jrp, 3 December 2026 |
| **DIAG-22** | Say plainly that an `.aupreset` given as a filter is not one | |
| **REL-32** | Rename the package's `presets/` folder to `examples/` | jrp, 3 December 2026 |
| **DOC-67**, **PERF-66**, **LV2-11** | Start the checking guides from the installers; stop waiting for a search slot once asked; the restored-state test's failure message | External review, 4 December 2026 |
| **REL-39** | Rename `InspectionOptions::block_frames` to `latency_frames` | Before the 1.0 tag; a `version:minor` pull request |
| **REL-40** | macOS 15 as the minimum, and the Intel Mac's host test under Rosetta | Before the 1.0 candidate |
| **REL-41** | Ship the listening clip in the binary packages | jrp's 0.22.68 and 0.22.79 smoke tests |
| **CI-78** | Stop `vst3.preset` and the upgrade checks repeating work | Engineering audit of 0.22.80 |

### Depends on

| Item | What remains | Waits for |
| --- | --- | --- |
| **REL-3** | The independent walkthrough of the newest published package; an external review of 4 December 2026 suggests a Windows volunteer first, from download to first sound and then saving, reopening and rendering their own filter | A tester, whom jrp chooses |
| **HOST-1**, **VST3-11**, **AU-4**, **AU-6**, **PERF-2**, **COMPAT-1** | [Checks left](docs/project/status.md#checks-left-before-publication) 1 to 5, 8 and 9; COMPAT-1's REAPER project saved with 0.22.33 | jrp's Mac session on 0.22.33 |
| **PERF-2**, after its session | The CPU indication beside the Latency menu | Check 9 |
| **DOC-64** | A website for the user guides, built from `docs/use/` | The run-up to 1.0, and jrp's approval of the site tool |
| **VST3-12**, **HOST-4** | The Windows window in hosts and a screen reader; Equalizer APO on a real device | A Windows tester or device |
| **LV2-4** | Desktop LV2 hosts and PipeWire on a real sound card | A Linux tester |
| **HOST-8** | Ardour 9.0's abort as `new_session` exits | A fixed Ardour on `ubuntu-latest` |
| **CFG-1**, then **CFG-2** | Other `.cfg` readers, then importing and exporting their formats | Access to Roon, JRiver or Audiolense workflows |
| **VST3-5**, **PLUG-11** | Optimisation | A workload that needs it; PERF-3's [measurements](docs/develop/fft-measurements.md#supported-workloads) showed none, though VST3-5 may for 60 s and large 96 kHz multichannel filters |
| **VST3-13**, **VST3-2**, **VST3-6**, **HOST-2**, **LV2-3**, **LV2-6**, **DIAG-9**, **PLUG-43** | The Linux window, switching filters from the host, replacing the old VST2 plug-in, CLAP, named LV2 layouts, an LV2 window, numbers in the user's locale, holding a refused filter beside the one that plays | A stated user need |
| **IO-1** | Large files | A reproducible defect or a user need |
| **HOST-17** | What `native.journeys` cannot reach of five host checks drawn from what reverb users report: the window's entry for a list, deadlines while a full-history 30 s filter plays at 64 and 128 frames, a host's exported tail, and a boosting impulse against the gain the window recommends | jrp's Mac session, after the checks left, or a machine the load-timing tests qualify |
| **PERF-29** | A quicker start for long filters in Audacity: the restore benchmark on jrp's Mac first, then shared prepared filter data, built on PERF-35's sharing within one engine, before parallel preparation | jrp's Mac; a simple design, sketched for jrp first; lower priority (jrp, 27 November 2026) |
| **PLUG-76**, **PLUG-77** | The new window layout and the gap under Mix, built in PR #421: jrp's checks in REAPER (VST3) and GarageBand (the Audio Unit), screenshots of the gap under Mix, then the Windows VST3 check | jrp's Mac session; the Windows check, a Windows tester (as VST3-12) |
| **HOST-13** | More of the REAPER checks from one command, one addition per run | A REAPER finding from one of them, or a release whose changes touch them; jrp's Mac |
| **HOST-15** | The live-session helper as a script in `scripts/` | The next Mac live session that uses it |
| **COMPAT-2** | From 1.0, capture only formal releases and the previews that change the saved state | The 1.0 release |
| **CI-59** | Whether the [full CI rules](docs/develop/workflow.md#full-ci-runs) helped | The fortnight to 12 December 2026 |

### Needs a decision

| Item | What remains | The decision |
| --- | --- | --- |
| **REL-1**, **PLUG-20** | A production candidate and its evidence file, verified minimum versions and the final licence review; the VST logo in the window (optional) | jrp's authorization of 1.0 once the remaining [production gates](docs/develop/releasing.md#production-gates) pass; the signed previews 0.22.27, 0.22.33, 0.22.41, 0.22.68 and 0.22.79 were built from their tags |

### Parked

Until REL-3, from jrp, 8 November 2026: "park any non-essential corner or
edge case robustness tests" ([decision](docs/project/decisions.md#releases)).
No existing test is removed, and a reproduced crash, lost state, unsafe
output or wrong audio reopens an item at once. Features and optimisation
are parked until after 1.0 (jrp, 4 December 2026). The FFmpeg and Media
Foundation items are parked by owner decision instead.

| Items | Note |
| --- | --- |
| **ROBUST-1**, **PLUG-29**, **HOST-6** | Robustness and lifecycle corner cases |
| **CI-32** | The most extreme numerical cases less often; dormant (jrp, 12 November 2026) |
| **PERF-7**, **PERF-8**, **PERF-16** to **PERF-19** | Profiling and measurement-only optimisations; PERF-7 and PERF-8 after 1.0 with the next row |
| **PLUG-10**, **PLUG-45**, **PERF-50**, **PERF-55**, **VST3-33**, **IO-2**, **EDGE-1**, **EDGE-2** and **EDGE-4** to **EDGE-15** | After 1.0: features and optimisation wait while 1.0 is finished (jrp, 4 December 2026); the edges' order is in the [edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build) |
| **PERF-34**, **PERF-35**, **PLUG-71**, **PLUG-72**, **LV2-10** | After 1.0: the pre-1.0 review of 0.19.21 found nothing here that 1.0 would lock in (jrp, 27 November 2026) |
| **PLUG-81**, **ROBUST-15**, **PERF-67**, **CI-79**, **CI-80** | After 1.0: simplification and optimisation from the engineering audit of 0.22.80 (4 December 2026) |
| The rest of **PLUG-25** and **CFG-3** | Marking a host rate as not yet confirmed, and reading Windows-1252 names; each also needs jrp's decision |
| **FFMPEG-2** to **FFMPEG-5**, **HOST-3** | A C API and FFmpeg filter; a Windows Media Foundation transform. Revisit only by jrp's decision |

## User experience and distribution

- [ ] **REL-1 — Production release checklist.** The
  [production gates](docs/develop/releasing.md#production-gates) for 1.0:
  Developer ID signing and notarization on macOS
  ([macOS signing](docs/develop/macos-signing.md)), the
  Windows packages unsigned, verified minimum versions, dependency closure and
  the final licence review. The pipeline's production path exists and
  refuses while `production_enabled` is false. The published 0.22.27,
  0.22.33, 0.22.41, 0.22.68 and 0.22.79 previews were [signed and notarized](docs/develop/releasing.md#sign-a-macos-candidate)
  from their tags on both Mac architectures; **remains** a production
  candidate and its evidence file. The 1.0 release notes repeat,
  under What changed, the C++ interfaces preview users of the library lose
  (REL-19's changelog entry lists them), since a later preview's notes
  replace that section. Before tagging 1.0, every packaged guide drops its
  developer-preview notices and preview wording (the README's and
  `docs/use/README.md`'s notices; in `docs/use/`, `install.md`'s preview
  sections and anchors, and the pages that say "preview package" or
  "previews"; `git grep -n -i preview -- README.md docs/use` lists them), and
  `inspection.hpp` drops "Before 1.0 a code may be corrected"; the generated
  release text already follows the release (REL-21).
  **Done when** one candidate run gives signed, notarized macOS packages and
  the Windows and Linux packages, each gate recorded as passed in its
  evidence file, and jrp publishes them as 1.0.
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
- [ ] **REL-32 — Name the package's example folder for what it holds.** The
  package's `presets/` folder holds each example as `impulse.wav` and
  `filter.cfg` as well as a preset, and the first-use guides have you
  choose its `filter.cfg`, while the guides say a `.cfg` is never a preset.
  jrp decided on 3 December 2026 to rename it `examples/`, beside
  `examples/first-use/` ([decisions](docs/project/decisions.md#releases)).
  **Remains** the rename in the packaging, installers, package and upgrade
  tests (the published previews' manifests keep their `presets/` paths)
  and guides, and the empty window naming the folder after "Choose an IR
  file, .cfg, configuration list or Convolver .vstpreset". **Done when** the next preview's package has
  `examples/` with the 18 examples beside `examples/first-use/`, and no
  guide or message names `presets/`.
- [ ] **REL-39 — Settle the installed C++ interface before 1.0.** jrp
  chose on 4 December 2026 what `engine.hpp`, `io.hpp` and
  `inspection.hpp` hold at 1.0 ([decisions](docs/project/decisions.md#releases)).
  **Remains** renaming `InspectionOptions::block_frames` to
  `latency_frames`, for what it has meant since PERF-2, in a pull request
  labelled `version:minor`. **Done when** that is on `main` before the 1.0
  tag.
- [ ] **REL-40 — The systems 1.0 claims, with evidence.** jrp chose on 4
  December 2026 the oldest systems the clean-machine jobs run, and a test
  under Rosetta for the Intel Mac ([decisions](docs/project/decisions.md#releases)).
  **Remains** macOS 15 as the deployment target and in the
  [candidates table](docs/develop/releasing.md#candidates), install guide and
  release scripts; the Windows Server 2025 and Windows 11 on Arm jobs named
  as Windows 11's evidence; and the steps, evidence entry and
  [release policy](packaging/release-policy.json) production rules for
  `macos-x86_64` in a host under Rosetta. **Done when** those agree and the
  1.0 candidate can collect that evidence.
- [ ] **REL-41 — Ship the listening clip in the binary packages.** The
  smoke test's [listening clip](examples/host-audio/README.md),
  `examples/host-audio/transients-48000-stereo.wav`, is in the repository
  and the source archive but not in the binary ZIPs or installers, so jrp
  took it from the source archive for the 0.22.68 and 0.22.79 smoke tests,
  resampling it for GarageBand at 44.1 kHz in the second. **Done when** each package
  carries it (and a 44.1 kHz copy, if the examples gain one), the package
  checks look for it, and the [smoke
  test](docs/develop/host-testing.md#smoke-test-for-a-preview) takes it from
  the package.
- [ ] **DOC-64 — A website for the user guides at 1.0.** jrp decided on 3
  December 2026 to plan one for 1.0
  ([decisions](docs/project/decisions.md#documentation)): the pages of
  `docs/use/` published as a site with a sidebar, search and per-system
  tabs, built from the same files (for example with MkDocs on GitHub
  Pages) by a workflow, so there is no second copy to keep in step.
  **Remains** choosing the tool (a new dependency for jrp to approve), the
  workflow, and links that work both on GitHub and on the site. **Done
  when** the site publishes from `main` and the README and release notes
  link it.
- [ ] **HOST-1 — Named host matrix.** REAPER and Audacity on jrp's Mac
  ([checks left](docs/project/status.md#checks-left-before-publication) 1 to
  4) on the signed 0.22.33 files, with REAPER step 11's check that a file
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
- [ ] **DIAG-22 — Recognise an `.aupreset` given as a filter.** An
  `.aupreset` is XML text, so `convolver-preset room.aupreset x.vstpreset`
  and `convolver --inspect room.aupreset` read it as a configuration list
  and report `There is no file at <?xml version="1.0" encoding="UTF-8"?>`.
  **Done when** both say that an `.aupreset` is not a filter they read (and
  that `convolver-preset` converts only a `.vstpreset`), with a test.
- [ ] **DOC-67 — Start the checking guides from the installers.**
  [Check a stereo filter](docs/use/check-a-stereo-filter.md) and
  [check a crossover in a host](docs/use/check-a-crossover-in-a-host.md)
  still extract the ZIP and copy the bundle into the account's own plug-in
  folder by hand, where hosts look first, so after an installation for all
  users that copy would hide the installed one (external review, 4 December
  2026). **Done when** both start from the installed plug-in and examples,
  with the ZIP as the alternative, and the command-line steps name where
  the installed tools are.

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
  it); parked. **Done when** jrp has decided and, if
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
  0.22.33's files; other hosts on request. **Done when** they pass or jrp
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
- [ ] **PERF-66 — Stop waiting for an Estimated search slot at once.**
  `SearchSlots::take` (`portable/host_estimator.cpp`) asks `give_up` only
  after each 20 ms wait, so when every slot is taken and the host is already
  stopping or hurrying, it waits up to 20 ms more (external review,
  4 December 2026). **Done when** it asks first, with a host test that a
  search asked to give up while the slots are full returns at once.
- [ ] **LV2-11 — A safe failure message in the restored-state test.** The
  `parted` helper in `tests/lv2/adapter_tests.cpp` reads past the second
  render when it is the shorter one; only a failing run reaches it
  (external review, 4 December 2026). **Done when** it also checks the
  second render's end and says when the lengths differ.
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
- [ ] **PLUG-81 — Code the adapters and windows repeat.** The engineering
  audit of 0.22.80 (4 December 2026), beyond PLUG-71, LV2-10 and VST3-35:
  the Estimated search's error text and `estimate_ready()` written out in
  all three adapters; VST3's own messages without
  `ComponentBase::sendMessageID`, and Bypass registered as a plain
  `Parameter`; VST3's report naming "libsndfile" without the version the
  Audio Unit's fallback gives; the controller taking the control lock three
  or four times per window refresh where the Audio Unit polls once. In
  the Windows window (`editor_win.cpp`): `CoInitializeEx` and
  `CoCreateInstance` for every screen-reader update, a slider drag's every
  step included, where one `IAccPropServices` could be kept; hand-written
  GUIDs `<oleacc.h>` declares; an unused `background_` brush; each control
  moved by its own `SetWindowPos` rather than `DeferWindowPos`. In both
  windows, the Latency note reads the frames back from the menu item's
  text rather than from the list of latencies. In the macOS window, every
  setting passed as an untyped `NSDictionary`. After 1.0. **Done when**
  each is shared or replaced with the adapter, editor and window tests
  unchanged.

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

- [ ] **CFG-1 — Verify other readers.** Run redistributable fixtures in
  Roon, JRiver or Audiolense workflows and record the subsets they accept
  ([compatibility](docs/use/other-programs.md)). The other direction counts
  too (external review, 4 December 2026): one Audiolense or JRiver user's
  own `.cfg`, rendered by Convolver and compared with the channel routing
  its owner expects, shows whether the two programs agree.
- [ ] **CFG-2 — Configurations from and for other programs.** Import
  Equalizer APO, CamillaDSP and BruteFIR configurations, export to
  CamillaDSP, each refusing what it cannot represent; after CFG-1.
- [ ] **CFG-3 — Read configurations saved in Windows-1252.** Non-UTF-8 names
  are refused with advice (PR #211). **Remains:** jrp's decision whether to
  read them, a `.cfg` compatibility choice recorded in the decisions log
  either way. **Done when** he has decided and, if he wants it, such names
  load with a test.
- [ ] **COMPAT-1 — Files from released builds.** Thirteen previews' files are
  kept and checked, with the LV2 and Audio Unit state of 0.14.0, 0.18.29,
  0.19.21, 0.22.10, 0.22.27, 0.22.33, 0.22.41, 0.22.68 and 0.22.79
  ([upgrade tests](tests/upgrade/README.md)).
  **Remains:** a REAPER project saved with 0.22.33. **Done when** it is kept
  and checked.
- [ ] **COMPAT-2 — Which released builds' files to keep from 1.0.** Every
  folder in `tests/upgrade/` stays; from 1.0, only formal releases and the
  previews that change the saved state are captured (jrp, 4 December 2026,
  [decisions](docs/project/decisions.md#releases)). **Remains** that rule
  in the [upgrade tests' guide](tests/upgrade/README.md) and the release
  steps at 1.0. **Done when** both say it.
- [ ] **IO-1 — Large files.** **Done when** each container's 4 GiB boundary
  and pipes beyond it have a test; only for a defect or a user need.
- [ ] **IO-2 — The rate-mismatch workflow, and offline IR resampling.** A
  documented route for an IR at one rate and a host at another. **Done
  when** that route is documented and any conversion is an explicit
  operation tested for gain, delay, length and metadata, with a mismatch
  still refused by default; jrp decides whether Convolver resamples
  ([edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#1-a-filter-for-every-sample-rate)).
- [ ] **ROBUST-1 — Longer fuzz and transition stress.** Worst callback
  times under repeated filter changes, with found inputs kept as
  regressions.
- [ ] **ROBUST-15 — Core code written once.** The engineering audit of
  0.22.80 (4 December 2026): the configuration list's two-pass selection
  in `config.cpp` and again in `inspection.cpp`, which can drift apart;
  `presets.cpp`'s own UTF-8 check, stricter than `utf8.hpp`'s because it
  refuses XML noncharacters (check that each caller uses the one its output
  needs); three bounded file readers (`config.cpp`, `presets.cpp`,
  `main.cpp`) and three Windows `wmain` wrappers; `HostReport`'s facts
  copied field by field into `WindowContent`, with the filter's files
  joined into one string only to be split again; the FFT backends' own
  power-of-two caches; numbers formatted by trial loops where
  `std::to_chars` or `detail::fixed_text` would do; the unused
  `cli::audibility_gain_db()`. One behaviour to settle with it: when
  libsndfile refuses a speaker map, `AudioWriter` leaves the output file it
  has already created. After 1.0. **Done when** each has one home and the
  native, inspection and CLI tests pass unchanged.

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
- [ ] **VST3-35 — Text to and from the host through the SDK's
  `StringConvert`.** Three hand-written loops pass text between UTF-8 and
  VST3's UTF-16 one byte or unit at a time, so they are correct only for
  ASCII: the Status and Latency parameter text (`copy` in
  `plugins/vst3/controller.cpp`), the host's state type (`state_type` in
  `processor.cpp`) and the Windows window's list choices
  (`editor_win.cpp`). Use `public.sdk/source/vst/utility/stringconvert.h`
  instead, cutting text that does not fit `String128` at a whole
  character. Then decide whether the Status line, now ASCII only because
  of these loops (`max_status_text` in `include/convolver/host.hpp`), may
  carry Unicode, such as a filter name with accents (jrp, 3 December 2026:
  handling Unicode is a worthwhile bonus). **Done when** the three use the
  SDK's conversion and adapter tests show non-ASCII text arriving intact.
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
  measurements](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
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
- [ ] **PERF-67 — Smaller load and window costs.** The engineering audit
  of 0.22.80 (4 December 2026), beyond PERF-7, PERF-8, PERF-34 and
  PERF-66: `plays_silence` scans every tap once more after `filter_key()`
  has; `kernel_sums()` (`attenuation.cpp`) scans every route for every
  output and input pair; `HostFilter::touch()` runs on some calls that
  change nothing, which defeats PERF-64's report cache; VST3 `process()`
  walks the input parameter changes twice; the macOS window rebuilds its
  audio facts when they are unchanged, and the Windows window makes its
  pens and brushes at every paint. After 1.0, each measured first.
  **Done when** each kept change shows a measured gain with output
  unchanged.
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

- [ ] **EDGE-1 — A filter for every sample rate in one plug-in state.** For
  a player that runs the plug-in at each track's own rate, which no offline
  conversion can serve; first in the edges since 23 November 2026. Users of
  other players ask which filter plays after a rate change (jrp's review of
  0.22.17); `native.journeys` checks what Convolver does today (HOST-17).
  **Done when** a list's
  entries that fit are saved in the state, the host's rate plays and a rate
  change crossfades, the window and Copy Diagnostics name the entry that
  plays, other rates refused as now; needs jrp's decision on the state
  format. Effort M.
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
  macOS matrix a lot.

- [ ] **CI-78 — Stop tests repeating work.** From the engineering audit of
  0.22.80 (4 December 2026), checked on `main`: `vst3.preset` passes a
  preset path to the VST3 adapter test program, which then runs every
  `vst3.adapter` case before its two preset cases (about 80 s under
  ASan); run only the preset cases then. `tests/upgrade/run_upgrade.py`
  renders the same artifact, input and latency once for each snapshot that
  keeps them; render each once per run and still compare it with every
  snapshot's expected output. Then check whether
  `packaging.consumer.source-no-ctest` needs more than its configure step
  and whether `vst3.validator -e` runs everything `vst3.validator` does;
  before dropping either, name the surviving case that catches the same
  defect at the same point (jrp, 28 November 2026).
  **Done when** those runs are shorter with the same checks made.
- [ ] **CI-79 — Workflow and script steps written once.** The audit of
  0.22.80: `vst3.yml` downloads pluginval itself instead of using
  `.github/actions/pluginval`; the test-evidence, compiler-cache and SDK
  steps are repeated across workflows; the scripts repeat their `git`,
  GitHub API, step-output, hashing and version-parsing helpers;
  `reaper_check.py` holds its REAPER Lua as Python strings, out of any
  linter's reach; links into `testing.md`'s moved-sections anchors could
  point at the new pages, so the anchors can go; `.pre-commit-config.yaml`
  and `.markdownlint-cli2.yaml` still exclude `archives/`, `source/` and
  `review/`, which no longer exist. After 1.0. **Done when** each step has
  one home and lint and CI run as before.
- [ ] **CI-80 — Test and build code written once.** The audit of 0.22.80:
  `tests/vst3/adapter_tests.cpp` repeats the host, bus and stream set-up in
  most cases and copies `view_host.hpp`'s `Handler`; tests write WAV files
  with their own code beside `tests/native/riff_wave.hpp` and
  `tests/plugins/fixtures.py`, and define `require`, allocation counters and
  temporary folders file by file; several test sources are compiled for
  three or four targets where a small static library would do, and the
  warning flags are repeated in four `CMakeLists.txt` files. After 1.0.
  **Done when** the shared helpers exist, the same tests run, and no test
  is retired without its surviving case named.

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
| C++ packages are static development libraries without a stable ABI | REL-1 | [Package guide](docs/develop/library.md) |
| Source tags and configured CI do not prove a release is qualified | None | [Versioning](docs/develop/versioning.md) |
| Subnormal numbers are flushed to zero while processing on x86 (64-bit, and 32-bit with SSE2) and AArch64 | None | [Subnormal numbers](docs/develop/architecture.md#subnormal-numbers) |
| The 32-bit Windows package is VST3 for 32-bit hosts only, without the AVX2 kernels, and pluginval cannot test it | None | [32-bit Windows hosts](docs/use/install.md#32-bit-windows-hosts) |
| Finite tests do not prove all-input correctness or hard real time | ROBUST-1 | [Validation limits](docs/develop/testing.md#validation-limits-and-release-work) |
| Equalizer APO 1.4.2 drops up to three bins near half the rate for blocks not a multiple of four | Upstream | [Equalizer APO tests](docs/develop/testing.md#equalizer-apo-export-tests) |
| The historical Windows applications are not built or host-tested | None | [Historical coverage](docs/develop/testing.md#historical-coverage) |

## Done

The [archive of finished items](docs/archive/todo/README.md) holds earlier
entries, including the [99 already listed in 0.22.0](docs/archive/todo/2026-11-29-done-items.md).
Each item keeps its ID and its links to the work.

Items finished since then are listed here, newest first, one line each, until the next
move to the archive. Each line arrives in the **Done** section of its pull
request's [change fragment](changes/README.md), and the lines of items
finished since the last fold are still there
([change fragments](docs/develop/workflow.md#change-fragments)).

- [x] **DOC-68 — Bring the status page and TODO up to date for the path to
  1.0.** 4 December 2026, PR #510 ([status](docs/project/status.md)).
- [x] **REL-37 — Name another product's bundle in the macOS installer's
  notice.** 4 December 2026, from an external review of 0.22.41 to 0.22.75
  ([older copies on macOS](docs/use/install.md#older-copies-on-macos)).
- [x] **REL-36 — Leave a per-user copy reached through a link.** 4 December
  2026, from an external review of 0.22.41 to 0.22.75
  ([Windows](docs/use/install.md#windows)).
- [x] **REL-35 — Run the scripts on Python 3.8 and 3.9 again.** 4 December
  2026, from an external review of 0.22.68 to 0.22.75
  ([compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
- [x] **REL-34 — Replace only Convolver's own bundle in Common Files.**
  4 December 2026, from an external review of 0.22.68 to 0.22.75
  ([Windows](docs/use/install.md#windows)).
- [x] **REL-38 — Name the Windows runtime beside the download picker.**
  4 December 2026, from an external review of 0.22.41 to 0.22.75.
- [x] **DOC-66 — Correct two of DOC-63's diagrams.** 4 December 2026,
  from an external review of 0.22.41 to 0.22.75
  ([concepts](docs/use/concepts.md)).
- [x] **DOC-65 — Make the quick start match the download.** 4 December
  2026, from two external reviews of 0.22.41 to 0.22.75
  ([README](README.md#quick-start)).
- [x] **DOC-63 — Draw how filters, routes and crossovers fit together.** 3
  December 2026
  ([configuration files](docs/use/configuration.md#a-crossover-example)).
- [x] **DOC-62 — Lead new users with the installers and a short first
  sound.** 3 December 2026 ([install](docs/use/install.md)).
- [x] **DIAG-23 — Name the figure an activation in Estimated plays.**
  3 December 2026, PR #502 ([adapter contract](docs/develop/plugin-contract.md#settings)).
- [x] **REL-33 — Let a newcomer pick a download from the release page.** 3
  December 2026
  ([releasing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **DOC-61 — Put the quick start first for new users.** 3 December
  2026 ([README](README.md#quick-start)).
- [x] **DIAG-21 — The glossary's words in the remaining messages.** 3
  December 2026, PR #501
  ([words Convolver uses](docs/use/concepts.md#words-convolver-uses)).
- [x] **REL-31 — Read Windows plug-in metadata with the VST3 SDK.**
  3 December 2026: the SDK's reader in a small program each Windows
  installer carries, adopted because it is simpler overall than REL-30's
  NSIS reader and testable on every platform
  ([what a package holds](docs/develop/releasing.md#what-a-package-holds)).
- [x] **CI-77 — Fix the flaky LV2 restored-state test.** 3 December 2026
  ([intermittent failures](docs/develop/ci.md#intermittent-failures)).
- [x] **DOC-60 — Explain filters, impulse responses, configurations and
  presets up front.** 3 December 2026, PR #499
  ([concepts](docs/use/concepts.md#where-each-comes-from)).
- [x] **REL-30 — Stop old versions lingering after an installation.**
  2 December 2026, from jrp's 0.22.68 smoke test, where an older per-user
  VST3 hid the new all-users one in REAPER
  ([installers](docs/use/install.md#installers)).
- [x] **DOC-59 — Prepare the host before a preview's smoke test.** 2
  December 2026
  ([smoke test for a preview](docs/develop/host-testing.md#smoke-test-for-a-preview)).
- [x] **CI-75 — A quicker decimal text check.** 2 December 2026
  ([native production tests](docs/develop/testing.md#native-production-tests)).
- [x] **CI-76 — Give each plug-in test its own log folder, so that no test
  shares the recent filters.** 2 December 2026
  ([evidence from failed CI runs](docs/develop/ci.md#evidence-from-failed-ci-runs)).
- [x] **REL-29 — Check that releases ask for no particular processor.**
  1 December 2026, from jrp's compiler-flag review
  ([candidates](docs/develop/releasing.md#candidates)).
- [x] **PERF-65 — Compare the Linux and Windows release compiler flags
  with the callback workloads.** 1 December 2026, from jrp's compiler-flag
  review ([compiler flags](docs/develop/fft-measurements.md#compiler-flags)).
- [x] **PERF-54 — Estimates for many different filters at once.**
  2 December 2026, PR #490. Measured, then a larger figure cache and a
  limit on searches at once, as jrp chose; scaling the taps as the offline
  engine copies them was left out (it saves an 11 MiB copy only while each
  engine is built)
  ([measurements](docs/develop/fft-measurements.md#many-estimates-at-once)).
- [x] **PERF-49 — Test a largest real-time block of 16,384 frames.**
  2 December 2026, PR #489. Measured on the x86-64 runners, then made the
  default ([measurements](docs/develop/fft-measurements.md#largest-block-on-the-x86-64-runners)).
- [x] **PERF-64 — Build the window's report only when it changes.** 1
  December 2026, PR #486
  ([plug-in contract](docs/develop/plugin-contract.md#format-notes)).
- [x] **CI-74 — Run the 30 s reverb journeys side by side, and refuse NaN
  in their comparison.** 1 December 2026, PR #485
  ([native production tests](docs/develop/testing.md#native-production-tests)).
- [x] **CI-73 — Schedule the long tests and the consumer checks better.**
  1 December 2026, PR #485 ([CI](docs/develop/ci.md)).
- [x] **PERF-63 — Read a single filter file once in a playing plug-in.** 1
  December 2026, PR #484
  ([native production tests](docs/develop/testing.md#native-production-tests)).
- [x] **PERF-33 — An idle window does nothing.** 1 December 2026, PR #483
  ([plug-in contract](docs/develop/plugin-contract.md#format-notes)).
- [x] **CI-62 — No candidate builds for evidence and notes changes.**
  1 December 2026, PR #481
  ([CI](docs/develop/ci.md#when-pull-requests-build-the-candidates)).
- [x] **CI-63 — One vcpkg cache step.** 1 December 2026, PR #482
  ([CI](docs/develop/ci.md)).
- [x] **PERF-45 — Quicker command-line tools.** 1 December 2026, PR #476
  ([command line](docs/use/command-line.md)).
- [x] **PERF-41 — Read and write presets with less memory.** 1 December
  2026, PR #478 ([plug-in presets](docs/use/presets.md)).
- [x] **ROBUST-12 — Three small defensive checks.** 1 December 2026,
  PR #479 ([maintenance scripts](scripts/maintenance/README.md)).
- [x] **REL-26 — The packages' VERSION.txt names their release channel.**
  1 December 2026, PR #480
  ([what a package holds](docs/develop/releasing.md#what-a-package-holds)).
- [x] **PERF-42 — Decode raw samples in blocks.** 1 December 2026, PR #475
  ([filter files](docs/use/configuration.md#filter-files)).
- [x] **PERF-44 — Skip the second pass for a layout that cannot match.**
  1 December 2026, PR #474
  ([configuration](docs/use/configuration.md)).
- [x] **PERF-32 — Larger first blocks offline.** 1 December 2026, PR #477,
  closed without a change
  ([offline blocks](docs/develop/fft-measurements.md#offline-blocks)).
- [x] **PERF-46 — Smaller loading and rendering costs.** 1 December 2026,
  PR #473
  ([paths and configuration lists](docs/use/configuration.md#paths-and-configuration-lists)).
- [x] **PERF-61 — Load a long filter with fewer passes over its taps.**
  1 December 2026, PR #471
  ([32-bit Windows](docs/develop/load-timing.md#32-bit-windows-perf-59)).
- [x] **CI-61 — Build the VST3 adapter once for its tests.** 1 December
  2026 ([build targets](docs/develop/architecture.md#build-targets)).
- [x] **PERF-62 — Judge load-timing callbacks on Windows.** 1 December
  2026. From PERF-59
  ([load timing](docs/develop/load-timing.md)).
- [x] **PERF-39 — Compare long files in blocks.** 1 December 2026, PR #463
  ([comparing two files](docs/use/command-line.md#comparing-two-files)).
- [x] **PERF-40 — Read each sound file's header once.** 1 December 2026
  ([implementation map](docs/develop/architecture.md)).
- [x] **PERF-60 — Whole blocks through the spread-block path.** 1 December
  2026. From the optimisation audit of 26 November 2026 (finding 7)
  ([processing](docs/develop/architecture.md#processing-data-flow)).
- [x] **PLUG-75 — Stop an estimate before it prepares a long filter.**
  30 November 2026.
  The stop flag is read first in `claim_estimate()`, then before each stage
  of preparation; `portable/attenuation.hpp` names the stages and which run
  to their end ([locks and their order](docs/develop/architecture.md#locks-and-their-order)).
- [x] **DIAG-20 — Say plainly that a matching difference is within the
  limit.** 30 November 2026, PR #461, from the status audit of 30 November 2026
  ([comparing two files](docs/use/command-line.md#comparing-two-files)).
- [x] **DIAG-18 — `--compare` names a short render beside a level or
  polarity difference.** 30 November 2026, PR #461
  ([comparing two files](docs/use/command-line.md#comparing-two-files)).
- [x] **PERF-59 — Long filters held a 32-bit host's thread too long on
  Windows CI.** 1 December 2026
  ([32-bit Windows](docs/develop/load-timing.md#32-bit-windows-perf-59)).
- [x] **PERF-53 — Save and restore state with one copy of the filter.**
  30 November 2026, PR #462
  ([host state](docs/develop/plugin-state-format.md#host-state)).
- [x] **CI-72 — A quicker FFT planning test.** 30 November 2026.
  From the optimisation audit of 26 November 2026, which found it taking 46
  of 67 s of a Release CTest run
  ([native production tests](docs/develop/testing.md#native-production-tests)).
- [x] **DOC-58 — Superseded records cleared after the signed previews.**
  30 November 2026, PR #457, from jrp's request to clear superseded material
  ([status: checks left](docs/project/status.md#checks-left-before-publication)).
- [x] **DOC-47 — Archive the November macOS test results.** 29 November 2026,
  PR #437. The [archive index](docs/archive/test-results/README.md) lists each run.
- [x] **REL-28 — Publish a 32-bit Windows package.** 30 November 2026,
  PR #454 ([32-bit Windows hosts](docs/use/install.md#32-bit-windows-hosts),
  [32-bit Windows build](docs/develop/build.md#32-bit-windows),
  [FFT on 32-bit x86](docs/develop/fft-backends.md#32-bit-x86)).
- [x] **DOC-57 — Describe other programs neutrally and drop links to
  competing plug-ins.** 30 November 2026, PR #453, at john's request after
  DOC-37 ([writing rules](docs/develop/documentation.md#writing-rules)).
- [x] **PERF-58 — Flush subnormal numbers on 32-bit x86.** 30 November 2026,
  PR #443.
  `portable/denormals.hpp` sets MXCSR's FTZ and DAZ bits on 32-bit x86 with
  SSE2 float arithmetic, as on x86-64; a 32-bit Linux build passed all 18 native tests,
  worst error 3.46e-7 of peak
  ([subnormal numbers](docs/develop/architecture.md#subnormal-numbers)).
- [x] **CI-71 — Build and test a 32-bit Windows VST3 in CI.** 30 November
  2026, PR #443. A second Windows entry in the VST3 workflow's matrix
  ([VST3 tests](docs/develop/plugin-testing.md#vst3-tests),
  [Windows build](docs/develop/build.md#windows)).
- [x] **DOC-56 — One home for each rule in AGENTS.md and CONTRIBUTING.md.**
  30 November 2026, PR #452, from john's documentation review of 0.22.16
  ([CONTRIBUTING](CONTRIBUTING.md)).
- [x] **DOC-55 — Old benchmarks and host-test forensics archived.**
  30 November 2026, PR #451, from john's documentation review of 0.22.16
  ([archived reviews](docs/archive/reviews/README.md)).
- [x] **DOC-54 — The plug-in adapter contract split by topic.** 30 November
  2026, PR #450, phase 2 step 5 of the documentation review of 0.22.16
  ([plug-in diagnostics](docs/develop/plugin-diagnostics.md)).
- [x] **DOC-53 — The testing guide split by reader.** 30 November 2026,
  PR #449, phase 2 step 5 of the documentation review of 0.22.16
  ([plug-in tests](docs/develop/plugin-testing.md), [CI](docs/develop/ci.md)).
- [x] **DOC-52 — A threading and build-target map for contributors.**
  30 November 2026, PR #448, phase 2 step 4 of the documentation review of 0.22.16
  ([threads and locks](docs/develop/architecture.md#threads-and-locks)).
- [x] **DOC-51 — The plug-in guide split for reading.** 30 November 2026,
  PR #447, phase 2 step 3 of the documentation review of 0.22.16
  ([Convolver's window](docs/use/plugin-window.md)).
- [x] **DOC-42 — One wet instance on an aux bus for a shared room.**
  30 November 2026, PR #447, with the plug-in guide's reorganisation in phase 2 of
  the documentation review of 0.22.16
  ([settings](docs/use/plugins.md#settings)).
- [x] **DOC-50 — The limits page lists every known hard limit.** 30 November
  2026, PR #446, phase 2 step 2 of the documentation review of 0.22.16
  ([limits](docs/use/limits.md)).
- [x] **DOC-49 — Small fixes from the documentation review.** 30 November
  2026, PR #445, phase 2 step 1 of the documentation review of 0.22.16
  ([install](docs/use/install.md#what-a-preview-package-contains)).
- [x] **DOC-48 — Every open item in TODO's priority tables.** 30 November
  2026, from the status audit of 0.22.33
  ([automated checks](docs/develop/workflow.md#automated-checks)).
- [x] **FFT-8 — Share the planning checks for Accelerate, Ooura and PFFFT.**
  29 November 2026. The three backends use one implementation for their
  estimate-only planning options and wisdom diagnostics.
- [x] **PLUG-79 — One Latency phrase at 0 frames.** The AU and VST3 windows
  use the same zero-delay wording. Nonzero choices still show the duration
  at the host rate. PR #438.
- [x] **PLUG-78 — Show the retained filter’s playback status.** PR #438.
- [x] **DIAG-19 — Give the first remedy at Choose Filter.** PR #438.
- [x] **REL-27 — Choose a Mac installation destination and see existing
  versions before updating.** 29 November 2026, PR #439
  ([installers](docs/use/install.md#installers)).
- [x] **PERF-57 — Free the CLI's filter samples before rendering.** 29
  November 2026, from jrp's own draft: `portable/main.cpp` clears the
  loaded `Configuration` once the `Engine` and the speaker mask are taken
  from it; nothing after that point reads it.
- [x] **PERF-56 — Plug-in scratch of a fixed size.** 29 November 2026, from
  the resource audit of 29 November 2026 (part of PERF-7's notes) and jrp's
  own draft: `HostProcessor` processes a long callback in 1,024-frame chunks
  instead of sizing its scratch to the host's largest block, and no longer
  copies a filter to widen it to a wider host bus.
- [x] **PERF-52 — Trim trailing exact-zero partitions in `Engine`.**
  29 November 2026, from the memory-usage audit.
- [x] **DOC-46 — Record which users the identity leads with.** 29 November
  2026, PR #435, from jrp's answer to the edges plan's decision 8
  ([edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#decisions-for-jrp)).
- [x] **DOC-37 — Compare recurring reverb complaints with current behavior.**
  29 November 2026, in the [comparison plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#limitations-users-cite).
- [x] **FFT-9 — Resolve the newest stable PFFFT in fresh builds.** Build
  pristine upstream C, report the resolved release, and retain offline
  candidate builds, notices and allocation-failure coverage. See the
  [build guide](docs/develop/build.md#fft-backend).
- [x] **PERF-48 — Size gain-analysis storage to the contributing paths.**
  29 November 2026, from the review of 0.22.17
  ([load timing](docs/develop/load-timing.md)).
- [x] **DOC-45 — Record the identity the edges build.** 29 November 2026,
  PR #430, from jrp's request to document the traits of an outside analysis
  ([edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#the-identity-these-edges-build)).
- [x] **DIAG-15 — A usable Manual Gain in the clipping advice.** 29 November
  2026, from the review of 0.22.17 ([plug-in window](docs/use/plugins.md#convolvers-window)).
- [x] **PERF-51 — Share transient FFT scratch across stages and merge `frequency`/`sum`.**
  29 November 2026, from the memory-usage audit; removes duplicate per-stage
  FFT buffers across all four FFT backends.
- [x] **PERF-43 — Share FFT tables between engines.**
  29 November 2026; caches Accelerate, PFFFT and Ooura read-only setups up to
  2^20 across engines, cutting macOS Accelerate 65k prep time 2.4× and
  removing ~1.8 MiB/instance of duplicate vDSP setup tables.
- [x] **FFT-6 — Compare PFFFT with Accelerate on Apple silicon.** 29
  November 2026: one paired run on jrp's M5 Max; PFFFT 10 to 28% cheaper in
  real time, Accelerate kept as the Mac default; PR #418
  ([measurements](docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).
- [x] **CI-70 — Small fixes to three scripts from the scripts audit.**
  29 November 2026, PR #427, from jrp's check of a scripts audit
  ([scripts](scripts/README.md)).
- [x] **CI-69 — Carry a guide's result only from the commits it was
  tested on.** 29 November 2026, PR #425, from jrp's check of a scripts audit
  ([CI triggers](docs/develop/ci.md#ci-triggers)).
- [x] **DOC-44 — Record the resource-usage audit as TODO items.** 29
  November 2026, from an external audit of memory, callback peaks, saving,
  estimates and the window's timer, each claim checked against `main`.
- [x] **DOC-43 — Check the example and script READMEs' links.**
  29 November 2026, PR #426, from jrp's check of a scripts audit
  ([plug-in candidate checks](docs/develop/testing.md#plug-in-candidate-checks)).
- [x] **DIAG-16 — Report silence after a failed start and a refused replacement.**
  29 November 2026 ([plug-ins](docs/use/plugins.md#status-and-the-convolver-log)).
- [x] **ROBUST-13 — Retire a worktree only with its HEAD saved.**
  29 November 2026, PR #422, from jrp's check of a scripts audit
  ([the local workspace](scripts/maintenance/README.md#the-local-workspace)).
- [x] **HOST-18 — The host doctor's "loaded" means the bundle executable.**
  29 November 2026, PR #423, from jrp's check of a scripts audit
  ([installed plug-ins before a host test](scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- [x] **DIAG-17 — The window's bypass tooltips follow Status.** 29 November
  2026, found beside the failed-start bypass message fix.
- [x] **DOC-41 — Record the review of 0.22.17 as TODO items.** 29 November
  2026, PR #419, from jrp's review before the first signed preview.
- [x] **REL-25 — Check and set the signing secrets from the Mac.** 29
  November 2026, PR #406
  ([the macOS signing secrets](scripts/maintenance/README.md#the-macos-signing-secrets)).
- [x] **DOC-39 — A plainer front door for new users.** 29 November 2026,
  PR #417, from john's documentation review of 0.22.16 ([README](README.md)).
- [x] **DOC-38 — Wrong statements in the contributor build guide.**
  29 November 2026, PR #414, from john's documentation review of 0.22.16
  ([build from source](docs/develop/build.md#which-libraries-each-build-uses)).
- [x] **DOC-40 — Wrong and stale statements in the user guides.**
  29 November 2026, PR #413, from john's documentation review of 0.22.16
  ([plug-ins](docs/use/plugins.md#settings)).
- [x] **FFT-7 — PFFFT as a Mac build option.** 28 November 2026, at jrp's
  request: Mac plug-ins can be built with PFFFT beside Accelerate, with the
  Audio Unit's notices and CI coverage; Accelerate stays the default
  ([PFFFT](docs/develop/fft-backends.md#pffft-on-linux-and-windows)).
- [x] **CI-68 — Workflow comments in step with what they run after FFT-2.**
  28 November 2026, from jrp's request to align the workflows' tags and
  comments.
- [x] **PLUG-74 — Find Estimated's estimate off the host's thread.**
  28 November 2026, PR #395, from the investigation of user-visible
  performance wins ([contract](docs/develop/plugin-contract.md#settings)).
- [x] **REL-24 — Require the newest manual tag CI runs to pass before drafting
  a release.** 28 November 2026, PR #399
  ([releasing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **PERF-47 — Keep the gain figures of the last eight filters loaded in a host session.**
  28 November 2026, PR #394, from the investigation of user-visible
  performance wins ([load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
- [x] **FFT-2 — PFFFT as the Linux and Windows plug-ins' FFT.** 28 November
  2026, after measurements on Linux x86-64: 19–38% less CPU per instance
  than Ooura, with the same oracle accuracy; Ooura, FFTW and Accelerate stay
  selectable, and FFT-6 compares PFFFT with Accelerate on the Mac
  ([PFFFT](docs/develop/fft-backends.md#pffft-on-linux-and-windows)).
- [x] **CI-67 — One host setup for both windows' Mix-note tests.**
  28 November 2026, PR #389, from jrp's review of the test suite
  ([plug-in format tests](docs/develop/plugin-testing.md#plug-in-format-tests)).
- [x] **GAIN-5 — The silent-filter test checks the new gain labels.**
  28 November 2026, from the external audit of 0.22.7.
- [x] **CI-66 — One 24-bit RIFF layout builder for both readers' tests.**
  28 November 2026, PR #387, from jrp's review of the test suite
  ([native tests](docs/develop/testing.md#native-production-tests)).
- [x] **REL-23 — The production gate checks evidence links and the release
  channel.** 28 November 2026, from the external release audit of 0.22.7
  ([production gates](docs/develop/releasing.md#production-gates)).
- [x] **PERF-31 — The noise estimate's kernel sums without a copy.**
  28 November 2026, from the pre-1.0 review of 0.19.21, PR #391; the
  figures are bit-identical except as decided below, and Audacity's time
  from Play to first sound, which the release audit of 0.22.0 asked for,
  needs jrp's Mac and was not measured
  ([load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
- [x] **CI-65 — The package consumer cases say what they prove.**
  28 November 2026, PR #385, from jrp's review of the test suite
  ([package tests](docs/develop/library.md#what-verifies-the-package)).
- [x] **PERF-30 — Decode saved state in bulk.** 28 November 2026, from the
  pre-1.0 review of 0.19.21, PR #390: decoding and comparison timed before
  and after, not a whole restore, whose spread between runs is larger than
  the gain; Audacity's time from Play to first sound, which the release
  audit of 0.22.0 asked for, needs jrp's Mac and was not measured
  ([load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
- [x] **IO-24 — The output's extension picks its file type.** 28 November
  2026, PR #392, as jrp decided
  ([output formats](docs/use/command-line.md#output-formats)).
- [x] **GAIN-4 — Report the gain estimate as a gain.** 28 November 2026,
  PR #392, as jrp decided
  ([gain](docs/use/command-line.md#gain-and-attenuation)).
- [x] **PERF-38 — Stream a piped filter to its temporary file.**
  28 November 2026, from the release audit of 0.22.0.
- [x] **PERF-37 — Refuse an existing preset path before reading the
  filter.** 28 November 2026, from the release audit of 0.22.0.
- [x] **PERF-36 — Write a `.vstpreset` without a second copy of the
  filter.** 28 November 2026, from the release audit of 0.22.0.
- [x] **IO-23 — Name presets and read redirected files as the help
  says.** 28 November 2026, from the release audit of 0.22.0.
- [x] **CI-64 — The release tests find themselves.** 28 November 2026, PR #384, from
  jrp's review of the test suite
  ([candidate checks](docs/develop/testing.md#plug-in-candidate-checks)).
- [x] **DOC-33 — The preset guide's mono filters and the comparison
  limit.** 28 November 2026, from the release audit of 0.22.0.
- [x] **VST3-34 — A parameter value that is not a number.** 28 November
  2026, PR #383, from Claude's audit of 0.22.0
  ([plug-in contract](docs/develop/plugin-contract.md#settings)).
- [x] **DIAG-14 — Messages and option checks from the audit of 0.22.0.**
  28 November 2026, PR #383, from Claude's audit of 0.22.0
  ([output formats](docs/use/command-line.md#output-formats)).
- [x] **HOST-16 — Check only Convolver's own bundles for stale loaded
  copies.** 28 November 2026, from the second release audit of 0.22.0,
  PR #380 ([host doctor](scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- [x] **AU-21 — Tell a chosen file's Audio Unit notices on the main
  thread.** 28 November 2026, from the second release audit of 0.22.0,
  PR #380 ([plug-in diagnostics](docs/develop/plugin-diagnostics.md#status-and-log)).
- [x] **REL-22 — The macOS uninstaller removes itself and its folder.**
  28 November 2026, from the second audit of 0.22.0
  ([install](docs/use/install.md)).
- [x] **REL-21 — No preview wording in a full release's generated text.**
  28 November 2026, from the second audit of 0.22.0
  ([releasing](docs/develop/releasing.md#production-gates)).
- [x] **REL-20 — The gate and the release notes accept the same host
  evidence.** 28 November 2026, from the release audit of 0.22.0
  ([production gates](docs/develop/releasing.md#production-gates)).
- [x] **IO-22 — A moved-from `Quantizer` stays safe to use.** 28 November
  2026, from the second audit of 0.22.0
  ([package guide](docs/develop/library.md#writing-files)).
- [x] **IO-21 — `worst_case_peak()` and `on_each_channel()` validate their
  input.** 28 November 2026, from the second audit of 0.22.0
  ([package guide](docs/develop/library.md#writing-files)).
- [x] **IO-20 — Export only `Convolver::core` and `Convolver::io`.**
  28 November 2026, from the second audit of 0.22.0, PR #377
  ([package guide](docs/develop/library.md)).
- [x] **IO-19 — A core-only installation over a full one refuses `io`.**
  28 November 2026, from the release audit of 0.22.0, PR #377
  ([package guide](docs/develop/library.md#what-verifies-the-package)).
- [x] **IO-18 — Remove superseded I/O names and the preset alias before
  1.0.** 27 November 2026, jrp's decision on the pre-1.0 review of 0.19.21,
  PR #373 ([package guide](docs/develop/library.md#writing-files)).
- [x] **PLUG-73 — Window logic shared by macOS and Windows.** 28 November
  2026, from the pre-1.0 review of 0.19.21, at jrp's request, PR #374
  ([architecture](docs/develop/architecture.md#the-shared-macos-window)).
- [x] **HOST-14 — Check the installed plug-ins before a host test.**
  27 November 2026, PR #367, at jrp's request; not yet run on a Mac
  ([host doctor](scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- [x] **CI-60 — Retired build logs and results do not expire unasked.**
  28 November 2026, from jrp's review of the merged CI-57 scripts, PR #375
  ([maintenance scripts](scripts/maintenance/README.md)).
- [x] **REL-18 — Release scripts that could pass on bad input.** 28 November
  2026, PR #369 ([plug-in candidate checks](docs/develop/testing.md#plug-in-candidate-checks)).
- [x] **PLUG-69 — Warn about a silent filter in the plug-ins.** 28 November
  2026, PR #368, at jrp's request
  ([plug-ins](docs/use/plugins.md#channels)).
- [x] **REL-19 — The installed C++ library is the core and I/O.**
  27 November 2026, jrp's decision on the pre-1.0 review of 0.19.21,
  PR #366 ([package guide](docs/develop/library.md)).
- [x] **CI-58 — Catch large binary files before they enter Git.** 27 November
  2026, PR #364, at jrp's request
  ([large files](docs/develop/workflow.md#large-files)).
- [x] **CI-57 — Maintenance scripts remove only finished work and check
  backups before they expire.** 28 November 2026, PR #363, at jrp's request,
  from his review of CI-56 ([maintenance scripts](scripts/maintenance/README.md)).
- [x] **DOC-32 — Rules for spending full CI runs.** 28 November 2026, PR #370,
  at jrp's request ([full CI runs](docs/develop/workflow.md#full-ci-runs)).
- [x] **PLUG-70 — Keep 4 KiB of saved state for metadata before 1.0.**
  27 November 2026, PR #371, jrp's decision on the pre-1.0 review of 0.19.21
  ([size limit](docs/use/plugins.md#when-a-filter-does-not-fit)).
- [x] **VST3-32 — Controller pairing off the UI thread, reconnection and a
  retried Latency.** 27 November 2026, from the pre-1.0 review of 0.19.21,
  PR #358 ([plug-in diagnostics](docs/develop/plugin-diagnostics.md#status-and-log)).
- [x] **DOC-30 — Plug-in identities page: release status and state
  versions.** 27 November 2026, from the pre-1.0 review of 0.19.21, PR #362
  ([plug-in identities](docs/develop/plugin-identities.md)).
- [x] **PLUG-68 — A click on a Windows trackbar drops unfinished typing.**
  27 November 2026, from the pre-1.0 review of 0.19.21, PR #361
  ([Convolver's window](docs/use/plugins.md#convolvers-window)).
- [x] **AU-20 — Show a bypass switched while the Audio Unit is busy when
  the Status value does not change.** 27 November 2026, from the pre-1.0
  review of 0.19.21, PR #359
  ([calls that do not wait for the lock](docs/develop/plugin-contract.md#calls-that-do-not-wait-for-the-control-lock)).
- [x] **REL-17 — The production gate needs a host test for each plug-in
  format.** 27 November 2026, from the pre-1.0 review of 0.19.21, PR #356
  ([releasing](docs/develop/releasing.md#production-gates)).
- [x] **ROBUST-9 — An activation failure is recorded when memory runs out.**
  27 November 2026, from the pre-1.0 review of 0.19.21, PR #354
  ([adapter contract](docs/develop/plugin-contract.md#states-and-transitions)).
- [x] **PERF-22 — VST3 restore cost at Audacity's playback start.**
  27 November 2026, PR #360: jrp timed Play in Audacity 4.0.2 with 0.19.21
  (a 1 s filter 6 ms, 30 s 122 ms and 120 s 403 ms later than no effect;
  [raw data](docs/benchmarks/2026-11-27-perf22-audacity.csv)). The cloud
  split the plug-in's part; with no simple, safe fix, the delay is
  documented, and a quicker start is the lower-priority PERF-29
  ([load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
- [x] **DOC-31 — Document where scripts go, and audit them.** 27 November
  2026, PR #365, at jrp's request
  ([where a script goes](docs/develop/architecture.md#where-a-script-goes)).
- [x] **ROBUST-10 — Torture-test impulse responses.** 27 November 2026,
  PR #357, at jrp's request
  ([native tests](docs/develop/testing.md#native-production-tests)).
- [x] **ROBUST-11 — A filter that plays as silence.** 27 November 2026,
  PR #357, found by ROBUST-10
  ([gain and attenuation](docs/use/command-line.md#gain-and-attenuation)).
- [x] **DOC-29 — Point users to free impulse responses.** 27 November
  2026, PR #353, asked by jrp; links and licences checked that day
  ([free impulse responses](docs/use/free-impulse-responses.md)).
- [x] **CI-56 — Maintenance scripts in the repository.** 27 November 2026,
  PR #352, at jrp's request ([maintenance scripts](scripts/maintenance/README.md)).
