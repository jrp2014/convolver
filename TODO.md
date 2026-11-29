<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver TODO

Open work on the active portable implementation, with a stable ID for each
item. This is the shared backlog, not a promise that every idea will be
implemented. Each item says in a line or two what remains and when it is
done; its pull requests, the plan it links and the [CHANGELOG](CHANGELOG.md)
keep the evidence. The longer text the items had until 20 November 2026 is
[archived](docs/archive/todo/2026-11-20-open-item-history.md), and finished
items are listed under [done](#done).

**In short:** jrp has published eleven unsigned developer previews, the latest
[0.22.10](https://github.com/jrp2014/convolver/releases/tag/v0.22.10)
(28 November 2026). Significant features come before corner and edge cases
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
within a table the order is the suggested one. The runtime freeze of
9 November 2026 was lifted on 10 November, but what jrp parked by name stays
parked ([decisions](docs/project/decisions.md#releases)).

**Next milestone** (jrp's [guidance](docs/review-2026-10/release-readiness-guidance-2026-10-22.md),
22 October 2026): an independent user installs and uses an exact preview
package, following only the documentation (REL-3). The walkthrough and the
host checks left run on the published 0.19.21 files, the baseline jrp chose
on 28 November 2026. Finishing a dependable product matters more than
another substantial refactor: move code into shared layers only when two
formats need the same behaviour, and keep libsndfile at the I/O boundary and
C++20 in the core.

Brought up to date with `main` at `a174850` (0.22.1) on 28 November 2026.

### In progress

Check the open pull requests for an ID before starting anything.

### Ready

| Item | What to do | Note |
| --- | --- | --- |
| **PLUG-10** | The meters, starting with the output peak and a clip count | Moved to later previews on 6 November 2026 ([decision](docs/project/decisions.md#plug-in-behaviour)) |
| **VST3-33** | The Windows window's remaining differences from macOS, first the trackbars' values for screen readers; its real-host check waits for a Windows computer | Windows code is built only by CI |
| **REL-4** | The [steps after publishing](docs/develop/releasing.md#after-publishing-make-it-findable) for the published previews | No code |
| **PERF-32**, **PERF-33** | Quick wins from the pre-1.0 review of 0.19.21: larger first blocks offline, and an idle window that does nothing | Small and bit-identical; just before or after 1.0 (jrp, 27 November 2026) |
| **PERF-39** to **PERF-42**, **PERF-44** to **PERF-46**, **CI-61** to **CI-63**, **ROBUST-12** | From the release audits of 0.22.0: comparing long files, fewer file opens and copies when loading, quicker tools; a shared VST3 test library, fewer release builds and one vcpkg cache step in CI; three small defensive checks | None changes the API, saved state or sound, so none blocks 1.0 |
| **PLUG-75**, **DIAG-18** | From jrp's review of 0.22.17: an estimate that stops before it prepares a long filter, and `--compare` naming a short render beside a level or polarity difference | Neither changes the API, saved state or sound, so neither blocks the signed preview |
| **REL-26** | Preview wording in a production package's `VERSION.txt` | Before 1.0's first production candidate; the signed previews keep it |
| **PLUG-77**, **PLUG-76** | The cramped gap under Mix in the macOS window; then Choose Filter under the filter's facts with messages only when there is something to say, in both windows | jrp chose the layout on 29 November 2026; the Windows window is built only by CI, so its check waits for a Windows computer |
| **PERF-53**, **PERF-54** | From the resource audit of 29 November 2026: saving and restoring a long filter's state with one copy of it; estimates for many different filters at once, measured first | Neither changes the API, saved state or sound |

### Depends on

| Item | What remains | Waits for |
| --- | --- | --- |
| **REL-3** | The independent walkthrough of the published 0.19.21 files | A tester, whom jrp chooses |
| **HOST-1**, **VST3-11**, **AU-4**, **AU-6**, **PERF-2**, **COMPAT-1** | [Checks left](docs/project/status.md#checks-left-before-publication) 1 to 5, 8 and 9; COMPAT-1's REAPER project saved with 0.19.21 | jrp's Mac session on 0.19.21 |
| **PERF-2**, after its session | The CPU indication beside the Latency menu | Check 9 |
| **VST3-12**, **HOST-4** | The Windows window in hosts and a screen reader; Equalizer APO on a real device | A Windows tester or device |
| **LV2-4** | Desktop LV2 hosts and PipeWire on a real sound card | A Linux tester |
| **HOST-8** | Ardour 9.0's abort as `new_session` exits | A fixed Ardour on `ubuntu-latest` |
| **CFG-1**, then **CFG-2** | Other `.cfg` readers, then importing and exporting their formats | Access to Roon, JRiver or Audiolense workflows |
| **VST3-5**, **PLUG-11** | Optimisation | A workload that needs it; PERF-3's [measurements](docs/develop/fft-measurements.md#supported-workloads) showed none, though VST3-5 may for 60 s and large 96 kHz multichannel filters |
| **VST3-13**, **VST3-2**, **VST3-6**, **HOST-2**, **LV2-3**, **LV2-6**, **DIAG-9** | The Linux window, switching filters from the host, replacing the old VST2 plug-in, CLAP, named LV2 layouts, an LV2 window, numbers in the user's locale | A stated user need |
| **IO-1** | Large files | A reproducible defect or a user need |
| **HOST-17** | Five host checks drawn from what reverb users report: long filters at small buffers, the filter after a rate change, the gain either side of an estimate, a moved IR library, and routing | jrp's Mac session, after the checks left; the parts the command line, the REAPER script or the adapter tests reach can start now |
| **DOC-42** | A tip for one wet instance on an aux bus in the plug-in guide | PR #413, which is changing `docs/use/plugins.md`, to merge |
| **PERF-29** | A quicker start for long filters in Audacity: the restore benchmark on jrp's Mac first, then shared prepared filter data, built on PERF-35's sharing within one engine, before parallel preparation | jrp's Mac; a simple design, sketched for jrp first; lower priority (jrp, 27 November 2026) |
| **CI-59** | Whether the [full CI rules](docs/develop/workflow.md#full-ci-runs) helped | The fortnight to 12 December 2026 |

### Needs a decision

| Item | What remains | The decision |
| --- | --- | --- |
| **REL-1**, **PLUG-20** | Signing and notarization, verified minimum versions and the final licence review; the VST logo in the window (optional) | The first signed preview, built from its tag ([signing trial passed](docs/project/status.md), 28 November 2026), and the remaining [production gates](docs/develop/releasing.md#production-gates) |
| **PERF-55** | Smoother callbacks at small buffers, from the resource audit of 29 November 2026 | A design sketch for jrp first, and whether output may change by float rounding (stages or instances finishing at different boundaries) |
| **IO-2**, **EDGE-1** and the other **EDGE** items | First EDGE-1, with IO-2's documented route; then the other limitations users cite (IO-2's conversion, EDGE-11's other candidates, EDGE-10, EDGE-13); then EDGE-12, EDGE-9, EDGE-2, EDGE-4 and EDGE-5; then EDGE-6 to EDGE-8; EDGE-14 and EDGE-15 | Each starts with the owner's decision its row in the [edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build) names, and the plan's gate. Feedback that asks for one moves it up |

### Parked

Until REL-3, from jrp, 8 November 2026: "park any non-essential corner or
edge case robustness tests" ([decision](docs/project/decisions.md#releases)).
No existing test is removed, and a reproduced crash, lost state, unsafe
output or wrong audio reopens an item at once. The FFmpeg and Media
Foundation items are parked by owner decision instead.

| Items | Note |
| --- | --- |
| **ROBUST-1**, **PLUG-29**, **HOST-6** | Robustness and lifecycle corner cases |
| **CI-32** | The most extreme numerical cases less often; dormant (jrp, 12 November 2026) |
| **PERF-7**, **PERF-8**, **PERF-16** to **PERF-19** | Profiling and measurement-only optimisations; PERF-7 and PERF-8 after 1.0 with the next row |
| **PERF-34**, **PERF-35**, **PLUG-71**, **PLUG-72**, **LV2-10** | After 1.0: the pre-1.0 review of 0.19.21 found nothing here that 1.0 would lock in (jrp, 27 November 2026) |
| The rest of **PLUG-25** and **CFG-3** | Marking a host rate as not yet confirmed, and reading Windows-1252 names; each also needs jrp's decision |
| **FFMPEG-2** to **FFMPEG-5**, **HOST-3** | A C API and FFmpeg filter; a Windows Media Foundation transform. Revisit only by jrp's decision |

## User experience and distribution

- [ ] **REL-1 — Production release checklist.** The
  [production gates](docs/develop/releasing.md#production-gates) for 1.0:
  Developer ID signing and notarization on macOS
  ([signing plan](docs/project/plans/2026-11-09-macos-signing.md)), the
  Windows packages unsigned, verified minimum versions, dependency closure and
  the final licence review. The pipeline's production path exists and
  refuses while `production_enabled` is false; **remains** the first approved [signed candidate](docs/develop/releasing.md#sign-a-macos-candidate)
  on both Mac architectures and the evidence file for the candidate. The 1.0 release notes repeat,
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
  wrote neither the code nor the guides follows the REL-2 journeys from the
  published 0.19.21 files on their own machine, using only the documentation.
  **Done when** the record gives the tester, package hash, system and host,
  and for each step whether it worked, where they hesitated and what needed
  help; and each finding has fixed the guides or the product, with the
  affected steps repeated.
- [ ] **REL-4 — Make the preview findable.** The
  [steps after publishing](docs/develop/releasing.md#after-publishing-make-it-findable)
  at each preview, and for 0.13.12, which added LV2, the community posts and
  the LV2 list proposal those steps name. Recurs with each preview.
- [ ] **REL-26 — The packages' VERSION.txt names their release channel.**
  Every package's `VERSION.txt` says "Developer preview", whatever the
  release policy's channel; right for previews, wrong for 1.0. **Done when**
  a production candidate's staged `VERSION.txt` says it is a release, a
  preview's still says preview, and a test reads the staged file for both.
- [ ] **HOST-1 — Named host matrix.** REAPER and Audacity on jrp's Mac
  ([checks left](docs/project/status.md#checks-left-before-publication) 1 to
  4) on the published 0.19.21 files, with REAPER step 11's check that a file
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
  this item), the most common journeys first, using test filters whose
  effect shows plainly on the level meters: (1) extending
  [check 9](docs/project/status.md#checks-left-before-publication), a long
  reverb, 30 s or more, at 64- and 128-frame buffers with
  nonzero input, recording callback deadlines rather than average CPU, which
  hides short overruns, and checking the exported tail, also while a long
  filter is replaced; (2) which filter plays after a rate change: a
  configuration list with distinct left and right echoes at each rate and
  one rate it lacks, comparing the window's filter, the recorded output and
  what plays after reopening (keeping several rates in one state is
  EDGE-1); (3) Gain mode Estimated on a long diffuse reverb: the applied gain
  and output level before and after the estimate is found, beside
  Clip-safe; (4) a moved IR library: save and quit, move both the
  configuration and its impulse files, reopen and compare the whole render
  with the one before, which the embedded filter should keep identical;
  (5) routing: a distinct impulse for each input, as a mono filter on each
  channel, four-path true stereo and a general matrix, checking every output
  for crossfeed, swapped channels or a missing path. Use the command line,
  HOST-11's REAPER script or the adapter tests wherever they reach the same
  behaviour. **Done when** each scenario is tested automatically or
  recorded from a host as [every report](docs/develop/host-testing.md#every-report)
  asks, and each defect found has its own item.
- [ ] **DOC-42 — One wet instance on an aux bus for a shared room.** The
  plug-in guide does not say how to feed several tracks to one reverb. Add
  a tip: when several tracks feed exactly the same room and only the summed
  wet return is needed, send them to one Convolver with Mix at 100% on an
  auxiliary bus; convolution is linear, so one instance processes the send
  mix for the cost of one. Separate printed stems, automation for each
  track, a different correction for each track or further processing of
  each wet signal still need an instance on each track, each costing its
  own CPU. From jrp's review of 0.22.17. It waits for PR #413, which
  is changing `docs/use/plugins.md`, and goes with the next reorganisation
  of that page. **Done when** the plug-in guide gives the tip with its
  limits.
- [ ] **DIAG-9 — Numbers in the user's locale.** Low priority. **Done when**
  the window shows numbers in the system locale from one formatting path,
  Status and the log stay plain, and a test covers other separators.
- [ ] **DIAG-18 — `--compare` names a short render beside a level or
  polarity difference.** The diagnosis in `portable/compare_cli.cpp`
  reports a missing tail with a timing shift, or when the output matches as
  far as it goes, but its level and polarity branches compare only the
  frames both files hold. A 240-frame export 6.02 dB quieter than the first
  240 frames of a 480-frame reference failed correctly, yet said only that
  it would match at a different level, so a user who changed the gain would
  still fail (jrp's review of 0.22.17, 29 November 2026). Add the
  timing branch's short-render sentence to the level and polarity verdicts
  when the expected file's omitted samples exceed the limit; PERF-39's
  block-by-block rework keeps whatever these diagnoses say. **Done when**
  that case names both the level and the short render, a short render whose
  omitted samples are all within the limit still names only the level,
  `tests/native/compare_cli_tests.py` covers both, and
  [comparing two files](docs/use/command-line.md#comparing-two-files) says
  that a verdict can name two causes.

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
  0.19.21's files; other hosts on request. **Done when** they pass or jrp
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
- [ ] **PLUG-75 — Stop an estimate before it prepares a long filter.** A
  search (`detail::search_estimate` in `portable/host.cpp`) reads its stop
  flag in `claim_estimate` (`portable/figure_cache.cpp`) only after waiting
  behind another instance's claim, and the noise estimate
  (`estimate_validated` in `portable/attenuation.cpp`) only after each
  4,096-frame chunk of noise. So a search stopped before it starts still
  copies the gains, validates the filter, copies and scales it
  (`unit_scaled`) and prepares an `OfflineEngine`: on the session helper's
  120 s stereo filter ([load timing](docs/develop/load-timing.md)) a search
  stopped in advance made 291 allocations and took 32 to 43 ms in three runs
  on an Apple M5 Max (jrp's review of 0.22.17, 29 November 2026).
  `HostEstimator::stop()` joins that worker when an instance closes, and a
  replacement's own search waits behind it. Read the flag before each stage
  of preparation, and say in `attenuation.hpp` which stages can be
  interrupted and which run to their end, starting in `search_estimate` and
  `claim_estimate`. **Done when** a search stopped in advance returns before
  it copies or prepares the filter, a test stops a search during preparation
  and another after it, the comment names the stages, and the host and
  attenuation tests pass with unchanged figures.
- [ ] **PLUG-76 — Choose Filter under the filter's facts, messages only when
  there is something to say.** Both windows leave about 95 pt empty between
  the filter's facts and Choose Filter in normal playback (jrp's REAPER
  screenshot of 0.19.21 on PR #417; still so on 0.22.17): a line reserved
  for a file note, the message slot's two reserved lines (`least_message`)
  and their padding, and since PLUG-52 the slot keeps the height of the
  tallest message shown until the window closes (`tallest_` in
  `diagnostic_view.mm` and `editor_win.cpp`, `message_slot()` in
  `window_model.hpp`). The layout jrp chose on 29 November 2026
  ([decision](docs/project/decisions.md#plug-in-behaviour)): Choose Filter
  on its own row directly under the filter's facts, aligned with the
  filter's name, so the name and status keep the full width for a long name
  beside Load failed; the one-line reload (watch) note beside the button,
  so turning the reload setting on or off moves nothing; any refusal or
  warning immediately below the button, so the button stays put when
  someone tries another file; no
  reserved message space and no `tallest_` ratchet, keeping `most_text` so
  long messages still scroll; whether there is something to say comes from
  the report (`host_report.cpp`), not a list of statuses, including when a
  refused replacement leaves the previous filter playing. Ordinary bypass
  with a dry signal needs little beyond the checked box and Bypassed (jrp),
  while a bypass with no dry signal, such as a 2-in/6-out crossover, still
  says the outputs are silent. The labelled filter facts and the Audio
  section's host values stay ([decision of 6 November
  2026](docs/project/decisions.md#plug-in-behaviour)). The 110 to 130 pt
  saving is an estimate until the revised window is measured. **Done when**
  both editors, the window-model and host-report tests, the Audio Unit's
  PLUG-52 window test ([testing](docs/develop/testing.md)) and the plug-in
  guide's [window section](docs/use/plugins.md#convolvers-window) follow
  this layout, and on jrp's checks in REAPER (VST3), GarageBand (the Audio
  Unit) and the Windows VST3 the sequence (load a valid filter, refuse a
  replacement, load a valid filter again) keeps the name and Choose Filter
  in place, says what is actually audible after the refusal and leaves no
  empty space on recovery, and ordinary stereo bypass and a crossover's
  bypass each behave as above.
- [ ] **PLUG-77 — The gap under Mix in the macOS window.**
  `diagnostic_view.mm` sets 4 pt after the Mix row for the note that can
  follow it, but the note is hidden whenever Mix applies, so in normal
  playback Mix's Dry and Wet labels nearly touch the Latency row, where
  Gain to Mix has 12 pt (jrp's screenshot of 0.19.21 on PR #417).
  **Done when** the gap after Mix is 12 pt with the note hidden and 4 pt
  above the note when shown, and a screenshot of each on jrp's Mac shows
  it.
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

- [ ] **CFG-1 — Verify other readers.** Run redistributable fixtures in
  Roon, JRiver or Audiolense workflows and record the subsets they accept
  ([compatibility](docs/use/other-programs.md)).
- [ ] **CFG-2 — Configurations from and for other programs.** Import
  Equalizer APO, CamillaDSP and BruteFIR configurations, export to
  CamillaDSP, each refusing what it cannot represent; after CFG-1.
- [ ] **CFG-3 — Read configurations saved in Windows-1252.** Non-UTF-8 names
  are refused with advice (PR #211). **Remains:** jrp's decision whether to
  read them, a `.cfg` compatibility choice recorded in the decisions log
  either way. **Done when** he has decided and, if he wants it, such names
  load with a test.
- [ ] **COMPAT-1 — Files from released builds.** Eight previews' files are
  kept and checked, with the LV2 and Audio Unit state of 0.14.0, 0.18.29,
  0.19.21 and 0.22.10 ([upgrade tests](tests/upgrade/README.md)).
  **Remains:** a REAPER project saved with 0.19.21. **Done when** it is kept
  and checked.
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
- [ ] **ROBUST-12 — Three small defensive checks.** `editor_win.cpp`
  calls `SetFocus(hwnd_)` without checking that the control exists;
  `attenuation.cpp` leaves paths whose taps are all subnormal unzeroed on a
  CPU that does not flush them; `delete_merged_branches.py`'s
  `default_branch()` calls the GitHub API without checking
  `CONVOLVER_PULLS_JSON`, which its tests use instead. From the second
  release audit of 0.22.0; none is a reproduced fault. **Done when** each
  is checked, with a test where one can reach it.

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
  window messages are not evidence for them, jrp, 28 November 2026); screen
  readers get the trackbars' raw positions, not "−6 dB" and "50% wet"; no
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
  the block sizes were measured on Apple silicon on 29 November 2026, and
  PERF-49 tests the one change they suggest.
- [ ] **PERF-49 — Test a largest real-time block of 16,384 frames.** On
  jrp's M5 Max a 30 s stereo reverb cost 33% less CPU with a largest block
  of 16,384 frames than with 8,192 (0.76 → 0.51% of a core at Latency 0),
  for 0.8 MiB and 1.4 ms more, and a p99.9 callback of 48 µs against 26;
  filters up to about 1.4 s never reach the cap
  ([sweep](docs/develop/fft-measurements.md#largest-block-and-latency-on-apple-silicon)).
  **First** measure 8,192 against 16,384 on the Linux and Windows x86-64 runners (the
  [workload measurements](docs/develop/fft-measurements.md#supported-workloads))
  at 96 kHz in 64-frame callbacks (667 µs), where one 32,768-point
  transform has the least room. **Done when** the change is made with every
  supported workload's p99 callback well under the 50% ceiling on every
  runner and the oracle tests passing, or the measurements rule it out. It
  changes a default (processor load, and output by float rounding), so ask
  jrp before changing it.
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
  resource audit of 29 November 2026 adds three: when every input pointer
  is null (the Audio Unit's `Render` turns the host's
  `kAudioUnitRenderAction_OutputIsSilence` into null inputs), give the
  engine an empty input span, which it already takes as silence, so neither
  scan runs (VST3 keeps reading input the host flags silent, by VST3-8's
  design); size the scratch (`input`, `wet`, `old_wet` and the three share
  vectors) to a fixed chunk of a few hundred frames, processing a longer
  callback in chunks, instead of the host's largest block, which may be up
  to 2^20 frames; and note while mixing whether each output is silent, so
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
- [ ] **PERF-32 — Larger first blocks offline.** `OfflineEngine`
  (`portable/offline_engine.hpp`, PERF-23) raises the largest block to
  65,536 frames but keeps the real-time first partition of 64, so the
  estimate of a 30 s filter runs about 250,000 64-frame steps; a first
  partition near 4,096 frames would cut that dispatch 64 times. Quick win
  (§4.7). **Done when** the estimate's time falls on the
  [workloads](docs/develop/fft-measurements.md#offline-blocks), its figure
  differs only by float rounding within the attenuation tests' bounds, and
  `native.engine` passes.
- [ ] **PERF-33 — An idle window does nothing.** Every 500 ms an open
  window rebuilds the whole report: VST3 takes its control lock three
  times, AU sends all 34 report fields across processes, the decimal text
  uses `std::ostringstream` where `std::to_chars` would do
  (`portable/decimal_text.hpp`), and the macOS view sets its title, Status,
  symbol and notes before it checks whether anything changed
  (`diagnostic_view.mm`). Move those setters after the check and build the
  report only when its inputs change. Quick win (§4.9). **Done when** an
  unchanged report touches no control and formats no text, the window-model
  and editor tests pass, and the decimal text is byte-identical. The
  resource audit of 29 November 2026 adds: the macOS view's 500 ms
  `NSTimer` sets no `tolerance`, so macOS cannot group its wakeups with
  others'; a tolerance of about a tenth of the interval, as Apple
  recommends, and `SetCoalescableTimer` for the Windows window's timers
  (`plugins/vst3/editor_win.cpp`), would. The macOS view already skips the
  report while its window is hidden or covered (`refreshIfShown`).
- [ ] **PERF-34 — Accumulate in cache-sized tiles.** `accumulate()`
  (`portable/kernels.inc`) sweeps every bin of each partition: at an
  8,192-frame block its sums spill a typical L1 data cache, and offline at
  65,536 frames a 30 s filter streams about 22 MiB of accumulator traffic per
  path per block. Tiles of 512 to 1,024 bins keep the sums in cache with
  the same order of additions. The audit of 26 November 2026 found
  register-blocking faster only below about 1,025 bins, so measure first.
  After 1.0 (§4.2). **Done when** a measured gain, bit-identical output and
  the kernel divergence tests. The resource audit of 29 November 2026
  found that at the default Latency 0 only blocks of the first size call
  `accumulate()`: every larger block is spread
  (`portable/partitions.cpp`), and `advance()` (`portable/engine.cpp`)
  calls `multiply()` one partition at a time, a few partitions per 64-frame
  boundary. Tiling therefore helps the offline engine and larger Latency
  settings most; measure the spread blocks on their own before tiling
  them too.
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
- [ ] **PERF-39 — Compare long files in blocks.** `--compare`
  (`portable/compare_cli.cpp`) holds both decoded files in memory, so it
  refuses a file over 67,108,864 samples: only 2 minutes 55 seconds of 8
  channels at 48 kHz, too short for a surround export
  ([comparing two files](docs/use/command-line.md#comparing-two-files)). It
  also reads both whole before checking their rates and channel counts,
  without reserving. Check rate, layout, peaks and the largest difference
  block by block, and run the timing and level diagnosis in a second pass
  only when the files differ. From the release audits of 0.22.0. **Done
  when** a three-minute 8-channel file compares with itself in bounded
  memory, a rate or layout mismatch is refused before any decoding, the
  verdicts and diagnoses are unchanged, and `tests/native/cli_tests.py`
  passes.
- [ ] **PERF-40 — Read each sound file's header once.** Loading one WAV
  filter opens it four times, with five `stat()` calls and two RIFF chunk
  walks, and a `.cfg` or list entry five or six times; the RIFF and Wave64
  chunk walk is written three times (`check_wave`, `ambisonic_b_format`,
  `declared_extensible` in `portable/io.cpp`,
  `portable/audio_toolbox.cpp` and `portable/sound_files.cpp`), and
  `ambisonic_b_format()` runs even for files that are not four-channel or
  are inside a `.cfg`. One header inspection in `sound_files.cpp` would do.
  From the second release audit of 0.22.0. **Done when** a WAV IR is opened
  at most twice and a `.cfg` entry likewise, one chunk walker remains, and
  the I/O, configuration and fuzz tests pass unchanged.
- [ ] **PERF-41 — Read and write presets with less memory.**
  `read_vst3_preset_file()` (`portable/presets.cpp`) reads up to 64 MiB a
  byte at a time through `istreambuf_iterator`, about 26 reallocations,
  without checking `bad()` or bounding a special file whose size cannot be
  read. The AU and LV2 writers (`au_text()`, `lv2_text()`) hold the base64
  text, its wrapped copy and the joined document at once, about 350 MiB
  for a 64 MiB preset. A bounded `read()` and output reserved up front
  would cut peak memory two to three times. From the release audits of
  0.22.0; the VST3 writer's extra copy is fixed separately. **Done when** reading is bounded
  and checked, peak memory for the largest preset is measured lower, and
  the presets are byte-identical in `tests/plugins/preset_tests.py`.
- [ ] **PERF-42 — Decode raw samples in blocks.** `AudioReader::read()` for
  raw files and `StoredSampleFile::read()` (AudioToolbox raw and extensible
  Wave64 float) call `decode_raw()` in another translation unit for every
  sample, branching on byte order and calling `std::ldexp()` each time, even
  for native-order 32-bit float, which is one `memcpy`. A
  `decode_raw_samples()` for a block would do. From the second release
  audit of 0.22.0. **Done when** decoding is bit-identical in the I/O and
  fuzz tests and measured faster for a long raw IR.
- [ ] **PERF-44 — Skip the second pass for a layout that cannot match.**
  When the first pass of EDGE-3's layout choice finds no exact match, the
  second re-opens and re-parses the whole file or list
  (`portable/config.cpp`, `portable/inspection.cpp`), even for a single IR
  file such as a mono or four-channel one on a stereo track, and even when
  no first-pass candidate can match `candidate_layout()`. From the second
  release audit of 0.22.0. **Done when** such a load reads the file once,
  the same entry is chosen in the configuration and host tests, and the
  inspection report is unchanged.
- [ ] **PERF-45 — Quicker command-line tools.** `convolver-equalizer-apo`
  decodes every IR twice (`inspect_configuration()`, then
  `load_configuration()` for each entry), which also lets a file change
  between the two; `--inspect` and `--validate` build the whole JSON report
  without `--json` only to find invalid UTF-8 (`inspection_cli.cpp`), and
  twice when there is some; `--profile portable-paths` opens a new
  directory listing for each path component and reopens raw files
  (`inspection.cpp`). From the second release audit of 0.22.0. **Done
  when** each decodes or lists once, with identical output in the CLI and
  inspection tests.
- [ ] **PERF-46 — Smaller loading and rendering costs.** Two `% channels`
  divisions per rendered sample in `portable/main.cpp`; a `push_back` per
  sample when decoding an IR in `portable/config.cpp`, which prevents a
  copy for mono and vectorising for more channels; 1 MiB allocated and
  zeroed for every small `.cfg`, and 1 MiB of a binary WAV read before it
  is refused as text (`portable/filter_file.cpp`); `weakly_canonical()` for
  every repeated or unselected IR path in `Resolver::visit()`. From the
  second release audit of 0.22.0. **Done when** each is gone with
  bit-identical output and the native tests pass.
- [ ] **PERF-53 — Save and restore state with one copy of the filter.**
  Saving a long filter's state holds it twice: VST3's `write_state()`
  (`plugins/vst3/processor.cpp`) encodes the whole state into a vector
  before writing it to the host's stream, and the Audio Unit's
  `SaveState()` (`plugins/au/effect_state.cpp`) encodes it into a vector
  that `CFDataCreate()` then copies. Restoring in VST3 holds it twice too:
  `read_state()` reads all the bytes, then `decode_host_state()` builds the
  impulses beside them. That is up to 64 MiB more each time a host saves
  or restores an instance, autosaves included. `encoded_host_state_size()`
  already gives the exact size, so the encoder can write into the Audio
  Unit's `CFMutableData`, or in blocks to the VST3 stream, and VST3 can
  decode the impulses from the stream in blocks. The Audio Unit's restore
  already reads the host's data in place. From the resource audit of 29
  November 2026. **Done when** the largest state saves and restores with
  one copy of the filter (peak memory measured), the saved bytes are
  identical, the same damaged states are refused, and the state, preset
  and adapter tests pass.
- [ ] **PERF-54 — Estimates for many different filters at once.** Gain mode
  Estimated searches on a thread that each instance keeps from its first
  search until it closes (`portable/host_estimator.hpp`, PLUG-74). Opening
  a project with many instances in Estimated, each with a different long
  filter, runs every search at once, each holding a scaled copy of the
  whole filter (`unit_scaled()` in `portable/attenuation.cpp`) and an
  offline engine for it, so peak memory and processor load grow with the
  number of instances while the host opens the project. The figure cache
  keeps the last eight filters (`figure_cache_size` in
  `portable/figure_cache.hpp`) and replaces the one used longest ago, so
  Audacity, which makes fresh instances at every Play, misses it every time
  once a project plays more than eight different filters in Estimated.
  Measure first: peak memory and the time to the last estimate when
  opening a project with 4, 8 and 16 different 30 s filters in Estimated.
  Then, as the measurement warrants: a larger cache (each entry holds a few
  figures); a limit of a few searches at once across the process, with an
  activation still running a queued search in place as
  `HostEstimator::wait()` does; and the scaling applied as the offline
  engine copies the taps, instead of in a copy of the filter. From the
  resource audit of 29 November 2026. **Done when** the measurement is
  recorded, each change kept shows its gain, the figures are bit-identical,
  and the attenuation, host and adapter tests pass.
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
  0.22.17); HOST-17 checks what Convolver does today. **Done when** a list's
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

- [ ] **CI-61 — Build the VST3 adapter once for its tests.**
  `plugins/vst3/CMakeLists.txt` compiles the whole adapter and window
  (about 4,000 lines: `processor.cpp`, `controller.cpp`, `memorystream.cpp`
  and the editor files) for each of 8 test, probe and benchmark targets,
  with about 70 lines of repeated setup; `convolver_vst3_restore_benchmark`
  also misses the warning flags. A `convolver_vst3_test_adapter` static
  library, as the Audio Unit has, keeps the shipped bundle uninstrumented in
  sanitizer builds. From the second release audit of 0.22.0. **Done when**
  the adapter is compiled once for the tests, every target has the warning
  flags, and the VST3 jobs pass with a shorter build.
- [ ] **CI-62 — No candidate builds for evidence and notes changes.**
  `scripts/ci_scope.py` counts `packaging/evidence/`,
  `scripts/release/prepare_release.py` and its tests as release changes,
  so editing them builds candidates on all four platforms (about 25
  minutes), though `candidate.py` reads none of them and `publish.yml`'s
  pull request dry run already tests them. From the second release audit
  of 0.22.0. **Done when** such a change runs the dry run and lint only,
  with `tests/ci_scope_tests.py` covering it.
- [ ] **CI-63 — One vcpkg cache step.** The Windows vcpkg binary-cache
  setup is repeated in `regression.yml`, `vst3.yml` and `workloads.yml`;
  a shared `.github/actions/vcpkg-cache` action would hold it once. From
  the second release audit of 0.22.0. **Done when** the three workflows use
  it and their Windows jobs still restore the cache.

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
| Subnormal numbers are flushed to zero while processing on x86-64 and AArch64 | None | [Subnormal numbers](docs/develop/architecture.md#subnormal-numbers) |
| Finite tests do not prove all-input correctness or hard real time | ROBUST-1 | [Validation limits](docs/develop/testing.md#validation-limits-and-release-work) |
| Equalizer APO 1.4.2 drops up to three bins near half the rate for blocks not a multiple of four | Upstream | [Equalizer APO tests](docs/develop/testing.md#equalizer-apo-export-tests) |
| The historical Windows applications are not built or host-tested | None | [Historical coverage](docs/develop/testing.md#historical-coverage) |

## Done

Finished items move out of this file so that it holds open work only. Each
keeps one line, with its ID, title, date, pull request and the page that now
describes it, in the [archive of finished items](docs/archive/todo/README.md):
everything finished up to 20 November 2026 is in
[that day's list](docs/archive/todo/2026-11-20-done-items.md). The
[repository checks](docs/develop/workflow.md#automated-checks) treat an ID
listed there as defined and done. What each item delivered is described on
its linked page and in the [CHANGELOG](CHANGELOG.md).

Items finished since then are listed here, newest first, one line each, until the next
move to the archive. Each line arrives in the **Done** section of its pull
request's [change fragment](changes/README.md), and the lines of items
finished since the last fold are still there
([change fragments](docs/develop/workflow.md#change-fragments)).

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
- [x] **PERF-50 — Reclaim retired `HostProcessor` engines promptly after replacement.**
  29 November 2026, from the memory-usage audit; frees outgoing engines after
  the 5.3 ms crossfade instead of holding them until state save or the next
  load.
- [x] **FFT-6 — Compare PFFFT with Accelerate on Apple silicon.** 29
  November 2026: one paired run on jrp's M5 Max; PFFFT 10 to 28% cheaper in
  real time, Accelerate kept as the Mac default; PR #418
  ([measurements](docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).
- [x] **CI-70 — Small fixes to three scripts from the scripts audit.**
  29 November 2026, PR #427, from jrp's check of a scripts audit
  ([scripts](scripts/README.md)).
- [x] **CI-69 — Carry a guide's result only from the commits it was
  tested on.** 29 November 2026, PR #425, from jrp's check of a scripts audit
  ([CI triggers](docs/develop/testing.md#ci-triggers)).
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
  ([plug-in format tests](docs/develop/testing.md#plug-in-format-tests)).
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
  PR #380 ([plug-in contract](docs/develop/plugin-contract.md#status-and-log)).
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
  PR #358 ([adapter contract](docs/develop/plugin-contract.md#status-and-log)).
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
- [x] **REL-16 — A release-notes merge makes the tag.** 27 November 2026,
  found preparing the tenth preview, PR #351
  ([source versioning](docs/develop/versioning.md#automatic-patch-versions)).
- [x] **PLUG-67 — Window fixes from the first-pass review.** 27 November
  2026, from jrp's first-pass review of 0.18.27 to 0.18.34, PR #347
  ([Convolver's window](docs/use/plugins.md#convolvers-window)).
- [x] **VST3-31 — Restored values at the host's first read, and no other
  filter's name saved.** 27 November 2026, from jrp's first-pass review of
  0.18.27 to 0.18.34 and §2.1 of his review of `7bd024f`, PR #345
  ([plug-in contract](docs/develop/plugin-contract.md)).
- [x] **IO-17 — A filter or input from a pipe that is read more than once.**
  27 November 2026, PR #349
  ([input files](docs/use/command-line.md#input-files)).
- [x] **REL-15 — Production gate: covered evidence and a boolean switch.**
  27 November 2026, from jrp's first-pass review of 0.18.27 to 0.18.34,
  PR #348 ([production gates](docs/develop/releasing.md#production-gates)).
- [x] **IO-16 — Pipes named by path as input or filter.** Found in the IO-12
  review, 27 November 2026, PR #346
  ([input files](docs/use/command-line.md#input-files)).
- [x] **PLUG-66 — Routing brackets decided from the routes.** 27 November
  2026, from jrp's review of `d6d03ec9` (simplification 3), PR #341
  ([Convolver's window](docs/use/plugins.md#convolvers-window)).
- [x] **IO-12 — Float samples in an extensible Wave64 file.** 27 November
  2026, from jrp's review of `ca12f773`, PR #335
  ([input files](docs/use/command-line.md#input-files)). The libsndfile
  report is drafted for jrp to post.
- [x] **EDGE-18 — No output-count remedy that cannot help.** jrp's review
  of `d6d03ec9`, 27 November 2026, PR #340
  ([configurations](docs/use/configuration.md)).
- [x] **PLUG-59 — Preset data without a borrowed state.** jrp's review of
  `d6d03ec9`, 27 November 2026, PR #343
  ([architecture](docs/develop/architecture.md)).
- [x] **DOC-28 — Split the folded details' description.** jrp's review of
  `d6d03ec9`, 27 November 2026, PR #344
  ([Convolver's window](docs/use/plugins.md#convolvers-window)).
- [x] **IO-15 — Remove an unfinished preset.** jrp's review of `d6d03ec9`,
  27 November 2026, PR #339 ([plug-in presets](docs/use/presets.md)).
- [x] **REL-14 — Next preview's notes from 0.18.29.** jrp's reviews of
  `d6d03ec9` and `9f9debed`, 27 November 2026, PR #342
  ([releasing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **PLUG-65 — One source for the Gain mode and Latency help.**
  27 November 2026, from jrp's review of `ca12f773`
  ([architecture](docs/develop/architecture.md#the-shared-macos-window)).
- [x] **DIAG-12 — Window text not taken apart from the log's sentences.**
  27 November 2026, from jrp's review of `547e2dd8` (section 3), PR #318
  ([status and log](docs/develop/plugin-contract.md#status-and-log)).
- [x] **PERF-28 — Check and encode a preset's state once for every
  format.** 27 November 2026, from jrp's duplication review of `547e2dd8`,
  PR #320
  ([presets](docs/use/presets.md)).
- [x] **PLUG-63 — The accepted filter's figures in one record.** 27 November
  2026 (#337, [host.hpp](include/convolver/host.hpp)).
- [x] **REL-13 — Release-notes text outside the release script.** jrp's
  review of `7bd024f`, 27 November 2026, PR #336
  ([releasing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **IO-13 — Paths too long for Windows named as such.** Found 26
  November 2026 with a preset test on the Windows runners (PR #308); jrp
  asked for the item. PR #332
  ([output safety](docs/use/command-line.md#output-safety)).
- [x] **PERF-27 — Peak and noise gain in one pass.** jrp's review of
  `7bd024f`, 26 November 2026, PR #323
  ([implementation map](docs/develop/architecture.md)).
- [x] **PLUG-51 — Every output's routes.** 26 November 2026, PR #315
  ([Convolver's window](docs/use/plugins.md#convolvers-window)).
- [x] **PLUG-57 — Mono filters laid out on each channel only where they are
  built.** jrp's review of `7bd024f`, 26 November 2026, PR #330
- [x] **PLUG-58 — The VST3 controller reads only a restored state's
  header.** jrp's review of `7bd024f`, 26 November 2026, PR #331
- [x] **IO-14 — One definition of each RAW format's sample width.**
  27 November 2026, from jrp's duplication review of `547e2dd8`, PR #329
  ([RAW streams](docs/use/command-line.md#raw-streams)).
- [x] **PLUG-62 — One accepted-load log line for every format.** 26 November
  2026 (#325, [host_log.hpp](portable/host_log.hpp)).
- [x] **PLUG-61 — One processor-start step for every format.** 26 November
  2026 (#321, [host.hpp](include/convolver/host.hpp)).
- [x] **PLUG-60 — One way to build a HostProcessor.** 26 November 2026
  (#317, [host.hpp](include/convolver/host.hpp)).
- [x] **EDGE-17 — One routing decision for loading and `--inspect`.**
  jrp's review of `547e2dd`, 26 November 2026, PR #327
  ([implementation map](docs/develop/architecture.md)).
- [x] **PERF-26 — Saves from a snapshot, encoded outside the lock.** jrp's
  review of `7bd024f`, 26 November 2026, PR #319
  ([host state](docs/develop/plugin-contract.md#host-state)).
- [x] **REL-12 — Release notes from the evidence.** jrp's review of
  `7bd024f`, 26 November 2026, PR #314
  ([production gates](docs/develop/releasing.md#production-gates)).
- [x] **PLUG-64 — One step for a new Gain mode in every format.**
  27 November 2026, from jrp's duplication review of `547e2dd8`, PR #328
  ([settings](docs/develop/plugin-contract.md#settings)).
- [x] **PERF-25 — Saved samples in one copy.** jrp's review of `7bd024f`,
  26 November 2026, PR #310
  ([host state](docs/develop/plugin-contract.md#host-state)).
- [x] **PLUG-56 — Option-click reset that holds to the release.** jrp's
  review of `7bd024f`, 26 November 2026, PR #309
  ([the window](docs/use/plugins.md#convolvers-window)).
- [x] **PLUG-55 — Numbers that do not follow the host's locale.** jrp's
  review of `7bd024f`, 26 November 2026, PR #309
  ([the window](docs/use/plugins.md#convolvers-window)).
- [x] **PLUG-54 — Refuse a `--name` a preset cannot keep.** jrp's reviews
  of `7bd024f`, 26 November 2026, PR #308
  ([make a preset](docs/use/presets.md#make-a-preset)).
- [x] **PERF-24 — Plug-in mixing as one formula.** 26 November 2026
  (#313, [HostProcessor](portable/host_processor.cpp)).
- [x] **VST3-30 — A pending Latency or Gain mode kept as one record.**
  27 November 2026, from jrp's duplication review of `547e2dd8`, PR #326
  ([settings](docs/develop/plugin-contract.md#settings)).
- [x] **PERF-23 — The noise estimate in large blocks again.** 26 November
  2026 (#311, [offline blocks](docs/develop/fft-measurements.md#offline-blocks)).
- [x] **DIAG-13 — One record for a kept filter that cannot play.** jrp's
  duplication review of `547e2dd8`, 26 November 2026, PR #322
  ([states and transitions](docs/develop/plugin-contract.md#states-and-transitions)).
- [x] **DOC-27 — One authoritative table for what plays, is saved and
  shows.** jrp's review of `547e2dd8`, 26 November 2026
  ([states and transitions](docs/develop/plugin-contract.md#states-and-transitions)).
- [x] **CI-55 — The engine stress test's time limit fits the slowest
  build.** 27 November 2026, PR #324
  ([native production tests](docs/develop/testing.md#native-production-tests)).
- [x] **EDGE-16 — Ambisonics B-format recognised in RF64, Wave64 and after
  many chunks.** jrp's review of `7bd024f`, 26 November 2026, PR #307
  ([mono and true-stereo IR files](docs/use/configuration.md#mono-and-true-stereo-ir-files)).
- [x] **PLUG-53 — The preset's own name as the window's heading.** jrp's
  choice of 26 November 2026, from the window's design review, with one
  shared preset name in the host state. 26 November 2026, PR #304
  ([the window](docs/use/plugins.md#convolvers-window)).
- [x] **PLUG-52 — The window's design review of 26 November 2026.** jrp
  chose findings 1 to 8, 10 and 11, and then the Gain mode names (finding
  9). 26 November 2026, PR #300
  ([the window](docs/use/plugins.md#convolvers-window)).
- [x] **REL-11 — Clean installs on the oldest systems CI offers.** 26 November
  2026, PR #302
  ([publishing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **VST3-29 — Keep host edits with their connection, and restores made
  off the UI thread out of the controller's way.** 25 November 2026, from
  jrp's review of `main` since `v0.18.16`
  ([adapter contract](docs/develop/plugin-contract.md#settings)).
- [x] **DIAG-11 — Word a declined channel layout as an offer.** 25 November
  2026 (jrp asked for it after the HOST-12 soak's log).
- [x] **HOST-12 — A long REAPER soak with reverb returns.** 25 November
  2026, PRs #288 and #294; jrp's run on the 0.18.23 candidate: no new
  underrun ([record](docs/archive/reviews/2026-11-25-host12-reaper-soak.md)).
- [x] **DOC-26 — Bring the host evidence on the status page up to date.**
  25 November 2026 ([status](docs/project/status.md)).
- [x] **VST3-28 — Keep a pending VST3 choice with the connection it was
  made on.** 25 November 2026, from jrp's review of `777299f3`
  ([adapter contract](docs/develop/plugin-contract.md#settings)).
- [x] **EDGE-3 — Reverb file layouts without a configuration.** 25 November
  2026, PR #292 ([configuration](docs/use/configuration.md#mono-and-true-stereo-ir-files)).
- [x] **PERF-21 — An everyday load budget.** 25 November 2026, PR #284
  ([the everyday budget](docs/develop/fft-measurements.md#the-everyday-budget)).
- [x] **DOC-25 — Correct and tighten the README and user guides.**
  25 November 2026, PR #291 ([configuration](docs/use/configuration.md#reverb-responses)).
- [x] **VST3-27 — Pair the VST3 controller only through its current
  connection.** 25 November 2026, from jrp's review of `33971caf`
  ([adapter contract](docs/develop/plugin-contract.md#status-and-log)).
- [x] **FFT-5 — Estimate's overflow decided the same in every build.**
  25 November 2026, PR #286
  ([extreme levels and the FFTW plan](docs/develop/fft-measurements.md#extreme-levels-and-the-fftw-plan)).
- [x] **VST3-26 — The VST3 controller calls its processor directly.** 24
  November 2026, from jrp's step back after VST3-18 and VST3-19
  ([adapter contract](docs/develop/plugin-contract.md#settings)).
- [x] **VST3-25 — Generated sequences for the two VST3 halves.** 24 November
  2026, from jrp's review of the shared-processor proposal
  ([VST3 tests](docs/develop/testing.md#vst3-tests)).
- [x] **VST3-19 — Let an accepted preset win over a Latency or Gain mode
  chosen before it.** 24 November 2026, PR #279, jrp's review of 0.18.14
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **VST3-22 — A damaged report leaves Status as it was.** 24 November
  2026, jrp's review of 0.18.14
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **VST3-21 — Windows Gain note in the notes' small type.** 24 November
  2026, jrp's review of 0.18.14
  ([settings](docs/use/plugins.md#settings)).
- [x] **VST3-20 — Restore digest without a second copy of the filter.**
  24 November 2026, jrp's review of 0.18.14
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **VST3-18 — Keep settings changed after a refused preset when its
  answer arrives late.** 23 November 2026, PR #278, jrp's review of 0.18.12
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **CI-53 — Later pushes carry a passed result forward.** 21 November
  2026, PR #264 ([drafts and later pushes](docs/develop/testing.md#drafts-and-later-pushes)).
- [x] **CI-54 — Drafts run Lint and the Linux jobs.** 21 November 2026,
  PR #264 ([drafts and later pushes](docs/develop/testing.md#drafts-and-later-pushes)).
- [x] **DOC-21 — Fewer pushes and review rounds for simple changes.**
  21 November 2026, PR #264 ([while working](docs/develop/workflow.md#while-working),
  [which changes need a review](docs/develop/workflow.md#which-changes-need-one)).
- [x] **DOC-24 — What to expect, for each use.** 23 November 2026, PR #277
  ([README](README.md#what-to-expect)).
- [x] **DOC-23 — Record performance then and now.** 22 November 2026,
  PR #270 ([measurements](docs/develop/fft-measurements.md#performance-then-and-now)).
- [x] **PLUG-50 — Gain mode in the Gain row; one Choose Filter menu.**
  22 November 2026, PR #273 ([Convolver's
  window](docs/use/plugins.md#convolvers-window)).
- [x] **PLUG-49 — Keep a waiting configuration list when Audacity starts
  playback.** 22 November 2026, PR #271, jrp's live session on 0.18.10
  ([loading a filter](docs/use/plugins.md#loading-a-filter)).
- [x] **PLUG-48 — Keep the shown settings when a restored preset is
  refused.** 22 November 2026, PR #271, jrp's live session on 0.18.10
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **HOST-11 — One command for the REAPER checks.** 22 November 2026,
  PRs #245, #251, #255 and #274; jrp's run on 0.18.10 built from the
  published tag ([REAPER from one command](docs/develop/host-testing.md#reaper-from-one-command)).
- [x] **PLUG-47 — Add a list read again by itself to Recent.** 21 November
  2026, PR #269, jrp's review of the 0.18 candidate
  ([loading a filter](docs/use/plugins.md#loading-a-filter)).
- [x] **PLUG-46 — Report a stopped plug-in's tail at the filter's own
  rate.** 21 November 2026, PR #269, jrp's review of the 0.18 candidate
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **AU-19 — Show an uninitialized Audio Unit's Latency as selected for
  the next start.** 21 November 2026, PR #269, jrp's review of the 0.18
  candidate ([Status](docs/use/plugins.md#status-and-the-convolver-log)).
- [x] **PLUG-44 — Say each fact once in the window and host views.** 21
  November 2026, PR #267, jrp's choice of items 1 to 12 from the
  interface review of the same day
  ([window](docs/use/plugins.md#convolvers-window)).
- [x] **DOC-22 — Host-testing steps that match the 0.18 defaults.**
  21 November 2026, PR #268
  ([host testing](docs/develop/host-testing.md#prepare-the-mac)).
- [x] **REL-10 — Make the example echo clearly audible.** 21 November 2026,
  PR #266 ([plug-in examples](examples/plugin-presets/README.md)).
- [x] **CI-52 — Time limits for the fuzz and version jobs.** 21 November
  2026, PR #263
  ([fuzz smoke tests](docs/develop/testing.md#fuzz-smoke-tests-and-longer-campaigns)).
- [x] **PLUG-42 — Keep a filter refused only for the host's channels or
  rate.** 21 November 2026, PR #258, jrp's decision of the same day (found
  in Ardour 8.4 by HOST-10): VST3 and the Audio Unit refuse a filter that
  does not suit the host only while one that suits it plays; otherwise
  they keep it, save it as the filter and play it at the next start that
  suits it ([contract](docs/develop/plugin-contract.md#loading-and-failure)).
- [x] **DOC-20 — Shared records without merge conflicts.** 21 November
  2026, PR #257
  ([change fragments](docs/develop/workflow.md#change-fragments)).
- [x] **DIAG-10 — Status says what the window says.** 21 November 2026,
  PR #261 ([plug-ins](docs/use/plugins.md#status-and-the-convolver-log),
  [decision](docs/project/decisions.md#diagnostics)).
- [x] **PLUG-24 — `HostProcessor` in its own source file.** 21 November
  2026, PR #260 ([architecture](docs/develop/architecture.md#components-and-source-of-truth)).
- [x] **CI-51 — One Audio Unit job instead of three.** 21 November 2026,
  PR #259 ([CI triggers](docs/develop/testing.md#ci-triggers)).
- [x] **CI-50 — The VST3 lifecycle test's time limit matches the other
  formats'.** 21 November 2026, PR #259
  ([lifecycle sequences](docs/develop/testing.md#lifecycle-sequences-plug-7)).
- [x] **CI-49 — Advisory upstream lilv off pull requests; Monday runs
  staggered.** 21 November 2026, PR #259
  ([pre-releases](docs/develop/build.md#pre-releases-and-newer-upstream-versions)).
- [x] **PLUG-39 — One consolidation of the load and restore path.** 21
  November 2026, PRs #200, #205, #213, #217, #219, #224, #226, #230 to
  #232, #236, #246, #250 and #256 ([plan](docs/archive/plans/2026-11-13-load-restore-consolidation.md),
  [adapter contract](docs/develop/plugin-contract.md#replacement-and-threads)).
- [x] **HOST-10 — Ardour's VST3 channels and settings.** 21 November 2026,
  PR #247: on Ardour's default Strict-I/O tracks mono and stereo play; a
  crossover needs the LV2 on a Flexible-I/O track, where the VST3 gets 2
  in, 2 out (a mono filter plays once its outputs are set by hand); the
  VST3's Gain mode and Latency are hidden
  ([plug-ins](docs/use/plugins.md#ardour)).
- [x] **VST3-17 — Audacity keeps a filter chosen in the window.** 21
  November 2026, PRs #177, #233 and #252: jrp's Audacity pass on 0.16.14
  ([in Audacity](docs/use/first-sound-in-a-host.md#in-audacity),
  [record](docs/archive/reviews/2026-11-21-vst3-17-audacity-pass.md));
  the drafted upstream issue stays in the project files for jrp.
- [x] **PLUG-40 — Keep a refused list's advice current.** 21 November
  2026, PR #252: a list refused before the host's settings were known is
  read again by itself once the window sees the host playing, and says the
  settings are known meanwhile
  ([plug-ins](docs/use/plugins.md#loading-a-filter)).
- [x] **PLUG-41 — A chosen file waits for audio in this start.** 21
  November 2026, PR #252, from jrp's review of the same day: VST3 no longer
  refuses a file chosen after a restart from the earlier start's audio, and
  an Audio Unit render of zero frames no longer counts as playing
  ([contract](docs/develop/plugin-contract.md#loading-and-failure)).
- [x] **PERF-3 — One measurement exercise: budgets, supported workloads and
  published evidence.** 21 November 2026, PR #248
  ([supported workloads](docs/develop/fft-measurements.md#supported-workloads),
  [limits](docs/use/limits.md#filter-length-channels-and-processor-load)).
- [x] **PLUG-30 — One rule for state a busy lock makes a call skip.**
  21 November 2026, PR #236, with PLUG-39 step 4a
  ([calls that do not wait for the control lock](docs/develop/plugin-contract.md#calls-that-do-not-wait-for-the-control-lock)).
- [x] **CI-48 — No GCC 12 warnings from our sources in the Linux package.** 21
  November 2026, PR #244
  ([compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
- [x] **CI-47 — Every plug-in target builds with the same warnings.** 21
  November 2026, PR #243
  ([compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
- [x] **AU-18 — Render the Audio Unit in the hosts' orders of events.** 21
  November 2026, PR #242 ([AVAudioEngine render](docs/develop/testing.md#avaudioengine-render)).
- [x] **HOST-9 — Play the VST3 and a saved Latency in the Ardour test.** 21
  November 2026, PR #237 ([Ardour, headless](docs/develop/testing.md#ardour-headless)).
- [x] **PLUG-27 — Read a chosen filter before the host's audio settings
  are known.** 21 November 2026, PR #233: a chosen file waits ("Filter
  selected. Waiting for the host's audio settings.") until the host plays
  ([plug-ins](docs/use/plugins.md#loading-a-filter)); checked in Audacity
  on 0.16.14 ([record](docs/archive/reviews/2026-11-21-vst3-17-audacity-pass.md)).
- [x] **CI-46 — The VST3 plug-in builds with the others' warnings.** 20
  November 2026, PR #235
  ([compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
- [x] **DOC-19 — Shorter project records.** 21 November 2026, PRs #238 to
  #241 ([recording progress](docs/develop/workflow.md#recording-progress-in-todo)).
