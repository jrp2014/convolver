<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver TODO

Active work on the portable implementation, with a stable ID for each item.
This is the shared backlog, not a promise that every idea will be implemented.
Parked, dormant, specialist and conditional items live in
[deferred items](docs/project/deferred.md) so this page stays focused on what
moves the product forward; earlier longer text is
[archived](docs/archive/todo/2026-11-20-open-item-history.md)
([12 December](docs/archive/todo/2026-12-12-open-item-history.md) and
[26 December](docs/archive/todo/2026-12-26-open-item-history.md) cutbacks), and
finished items are listed under [done](#done).

**In short:** [1.6.19](https://github.com/jrp2014/convolver/releases/tag/v1.6.19)
(29 December 2026) is the newest release, treated as a beta like those
before it. It compares two filters by ear (EDGE-4), steps through folders
and pairs files (EDGE-19) and shows Speakers beside Response (EDGE-2,
EDGE-20). For the release after it, `main` has up to eight filters to
compare, switched from the host and in the window (EDGE-4, #932 and #945),
and the settings Match loudness, Width and Report filter delay (#936).
The open items are
[grouped](#execution-priorities) by what they share and what they wait for:
groups that can be built unattended, decisions for jrp, checks by a person,
and what is held. CLAP (#766), resampling (IO-2), Windows signing (REL-42) and
scoped `main` CI (#818) stay parked (jrp, 26 December 2026, DOC-107).
[Status](docs/project/status.md) tracks host verification and what users can
run now, [decisions](docs/project/decisions.md) records what jrp has decided,
and the [limitations table](#documented-limitations) lists current constraints.

Read the [execution priorities](#execution-priorities), then search for your
item's ID. To take an item on, open a draft pull request titled with its ID;
that is the claim, and its description holds the handoff note. Record progress
as the [workflow guide](docs/develop/workflow.md#recording-progress-in-todo)
describes, and confirm the current source first. Compatibility takes priority
over speed. Do not change the historical archive to implement a portable
feature.

## Execution priorities

This is the order for active work, not approval to start every item.
Correctness regressions come first whenever they are found: crashes, lost
state, wrong audio, compatibility failures and dropouts are fixed at once,
with a regression test where practical
([preview acceptance](docs/develop/releasing.md#what-blocks-a-preview)). Each
open item here is named in a table below; parked and conditional items live
in [deferred items](docs/project/deferred.md).

The items are grouped into changes that can be taken together, by the code
and tests they share, and by what they wait for (jrp, 28 December 2026,
DOC-112, checked against `main` at `4bca515`, 1.5.6). A group is one pull
request unless its row says otherwise. Before starting one, search the open
pull requests and `changes/` for its IDs: that is where work in progress
and work just finished show, since pull requests no longer edit this page
and a daily [fold](docs/develop/workflow.md#change-fragments) brings it up to
date (DOC-113).

**To Sunday 3 January 2027** (jrp, 28 December 2026, DOC-113): everything
below that needs no outside person is attempted this week. The groups that
share the macOS and Windows windows no longer wait for each other's merge:
they are built in their order on one branch and reach jrp as
[one pull request a day](docs/develop/workflow.md#full-ci-runs), and window
work from the decisions joins the same queue. jrp has answered the
[decision groups](#decisions-that-start-the-next-groups) and merges in
rounds. A group whose design he has not agreed by the evening of
Thursday 31 December, or whose build is not in review by the evening of
Friday 1 January, moves to the following week. The week's release came
early: 1.6.19 was published on 29 December 2026. It leaves out the filter
banks and the three new settings (Match loudness, Width and Report filter
delay), which make the next feature release
([decision](docs/project/decisions.md#releases)) and are all on `main`
since 30 December 2026.

### Groups that can be built unattended

These need no decision, host or hardware to build. jrp still merges each,
and what only a person can check afterwards joins the
[checks by a person](#checks-by-a-person).

**Side by side:** groups can proceed together where they touch different files.

| Item | What can start | Waits for |
| --- | --- | --- |
| **ROBUST-78** | Model interrupted playback and measure the cost of replay | Nothing |

**One after another:** no group waits here. Groups that share the
macOS and Windows windows are built one after another, with only one pull
request open at a time (jrp, 24 December 2026).

### Decisions that start the next groups

jrp has answered every row ([decisions](docs/project/decisions.md)). Each
group is its own pull request; a new setting is built once its one-page
design is agreed.

| Group | Items | What jrp decided |
| --- | --- | --- |
| Banks of three to eight, switched by the host | **EDGE-4** | Built as designed, before the pair had been heard in a real host: the host's part (#932) and the windows' part (#945) are on `main`. All the filters of an instance, prepared, take at most 256 MiB, from measurements he confirmed. For the release after 1.6.19 |
| Reverb shaping | **EDGE-6** | Waits for the week of 4 January 2027, with pictures of the window agreed first |
| Evidence | **EDGE-5** | The guides make two measured claims, and the timings beside other open-source convolvers wait |

### Checks by a person

One sitting on each machine clears a row. The steps are in
[status](docs/project/status.md#checks-left-before-publication).

| Where | Items | What to check |
| --- | --- | --- |
| Mac, with REAPER, GarageBand and Logic | **PLUG-99**, **AU-25**, **PLUG-119**, **TEST-8**, **EDGE-2**, **HOST-1** | The two small diagnostic buttons, keys in the Audio Unit window, Logic's undo, new guide pictures, a 2x display, a pair of filters by ear, Response with VoiceOver, and the rest of HOST-1's Mac list |
| Windows, with REAPER and Narrator | **PLUG-124**, **EDGE-2**, **HOST-1** | A second monitor at another scale, Response with Narrator, and the rest of HOST-1's Windows list |
| Linux desktop with a sound card | **LV2-4** | The LV2 plug-in's hosts, and the window's comparison |
| Any computer with FFmpeg and headphones | **EDGE-21** | Music through `convolver-stream` while its page changes settings and switches between two filters ([command](docs/develop/build.md#live-pcm-and-local-control)) |
| Someone new to Convolver | **REL-3**, then **REL-4** | The newest release with only its guides; then the steps that make it findable |
| Mac, with REAPER and GarageBand | **HOST-31** | The first run of the [short walk](docs/develop/host-testing.md#choose-the-run), at the next release's smoke test: the scripts, eight steps by hand and the look list |

### Order after 1.0

<a id="order-after-10"></a>

jrp's ranking of what users gain (6 December 2026, re-ranked 12 and
26 December; [decisions](docs/project/decisions.md#direction)) decides between
groups that are ready together:

1. The independent newcomer walkthrough (REL-3) and the host checks.
2. Filter banks: the pair, then blind comparison, then three to eight
   (EDGE-4).
3. The Response display (EDGE-2).
4. EDGE-6, EDGE-5 and EDGE-21.
5. Held platform work (HOST-2).

Cosmetic deduplication stays frozen (jrp, 26 December 2026).

### Held and watched

| Item | What remains | Waits for |
| --- | --- | --- |
| **HOST-2** | CLAP adapter (#766) | EDGE-4 to settle the window and shared model |
| **TEST-7**, **TEST-9**, **TEST-13**, **TEST-28**, **TEST-31**, **TEST-33** | Nothing to do unless one comes back: a 32-bit Windows window test's exit, 32-bit VSTHost's silent time limit, Ardour 9.11's startup crashes, Linux `vst3.editor` stopped at its time limit, a slow call in macOS load timing, an Audio Unit window test with no result | Close at the end of March 2027 if none recurs with its new diagnostics |

### Parked

<a id="parked"></a>

Parked, dormant, unrequested and conditional items have moved to
[deferred items](docs/project/deferred.md) (49 items, including FFMPEG-2 to
FFMPEG-5, HOST-3, IO-2, REL-42, REL-59, API-5, CI-91, CI-112 and the
conditional PERF/EDGE optimisation studies).

## Editor stabilisation of 23 December 2026

<a id="editor-stabilisation-of-23-december-2026"></a>

From jrp's [review of 1.4.70](docs/archive/reviews/2026-12-23-editor-review-1.4.70.md)
and his 26 December 2026 priorities: keep window geometry, focus and host
interactions predictable and make first use simple before adding filter banks
and the Outputs panel. Native AppKit and Win32 controls stay.

- [ ] **PLUG-99 — Make the two diagnostic buttons a little smaller on
  macOS.** Copy Diagnostics and Show Log in Finder in the Technical details
  row now use `NSControlSizeSmall` and the small font (leaving the disclosure
  and label unchanged), checked in `au.editor` and `vst3.editor`.
  **Remains:** visual and VoiceOver check in REAPER and GarageBand in both
  appearances, including the Copied confirmation. **Done when** Choose Filter
  stands out, both buttons stay legible and keyboard focus and VoiceOver work
  in REAPER and GarageBand.
- [ ] **PLUG-124 — The Windows window's opening size on a monitor at
  another scale.** `Editor::Editor()` and `Editor::open_at_size()` in
  `plugins/vst3/editor_win.cpp` now read the target monitor's DPI before
  attachment and size `getSize()` in that monitor's pixels, verified through
  `win::set_test_monitor` in `vst3.editor`. **Remains:** check on a physical
  second monitor at another scale on Windows. **Done when** the window opens
  wholly on that monitor.
- [ ] **AU-25 — Keys in the Audio Unit window in REAPER.** REAPER offers
  keys to a VST3 view first (`onKeyDown`), but not to an Audio Unit view,
  so Space on a focused button in the AU window can still start playback.
  **Done when** REAPER on macOS is checked and either the window keeps the
  focused control's keys or the guide documents REAPER's setting.
- [ ] **TEST-8 — Window tests that check usability, not only size.**
  `usable_everywhere` runs at 1x on macOS CI and 100–250% on Windows.
  **Remains:** macOS at 2x on a 2x display. **Done when** that runs too.
- [ ] **PLUG-119 — Simpler first use, Response and playback ergonomics.**
  jrp agreed the pictures on 26 December 2026 ([plan](docs/project/plans/2026-12-26-simpler-first-use.md)).
  Its Gain part (Manual takes over the calculated gain, and a file that is far
  too loud starts in Auto) is done, but for a check in REAPER and Logic that
  host undo after Manual is chosen in the window restores Gain and Gain mode,
  together or one after the other. Its layout part (the empty window,
  Response's first view, the scroll cue and Latency) is done, with tests and
  the guides' words. Undo passed in REAPER on 1.5.0's package
  ([record](docs/archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)).
  **Remains:** the undo check in Logic, and pictures of the new
  window for the guides, taken in real hosts during the Mac smoke test of the
  first release with it. **Done when** both are in.

## User experience and distribution

<a id="user-experience-and-distribution"></a>

- [ ] **REL-3 — Independent walkthrough of an exact preview.** Runs on 1.5.0 or
  later, so the newcomer meets the simpler first use of PLUG-119
  (includes PLUG-102's newcomer walkthrough). Someone who wrote neither the
  code nor the guides installs and uses the newest published package on their
  own machine using only its documentation. **Done when** the record gives
  tester, release tag, filename, SHA-256, system, host and each step's
  findings, and every finding has been fixed and rechecked.
- [ ] **HOST-1 — Consolidated macOS and Windows host and device checks.**
  All remaining human host checks for REAPER, Audacity, GarageBand, Studio One,
  Windows hosts/screen readers, 16-channel layouts, exported tails, 30 s
  Latency-0 listening and Equalizer APO on a real Windows device are tracked
  together in
  [Status: checks left](docs/project/status.md#checks-left-before-publication)
  (consolidated from AU-4, AU-6, VST3-11, VST3-12, VST3-33, VST3-46 to
  VST3-48, PLUG-76, PLUG-102, PLUG-110, PERF-2, HOST-4, HOST-17 and EDGE-8).
  Two of the smoke test's
  [deeper checks](docs/develop/host-testing.md#the-deeper-checks) are among
  them: `keyboard` and `voiceover` have never passed in a real host. They now
  also cover the Reverb view and the box beside Latency (EDGE-13, EDGE-14), and
  wait for a sitting of their own, as the look list takes ten entries.
  **Done when** each check passes or jrp narrows it, recorded per
  [every report](docs/develop/host-testing.md#every-report).
- [ ] **HOST-31 — An unattended release smoke test.** Replace the Mac
  smoke test's questions that a script can answer with scripts, and have a
  person look only at what a release changed
  ([plan](docs/project/plans/2026-12-28-unattended-smoke-test.md#steps)).
  The [trial](docs/develop/host-testing.md#trial-of-an-unattended-run) passed
  on jrp's Mac on 28 December 2026
  ([what it showed](docs/project/plans/2026-12-28-unattended-smoke-test.md#what-the-trial-showed)),
  step 2 has a script answer in REAPER what a script can, and step 3 works
  Convolver's window by script and keeps its pictures, both beside the
  questions; step 4 makes the smoke test's
  [look list](docs/project/host-look.md) from the **Host look** entries of
  change fragments; and step 5 has the release evidence read what the
  scripts wrote and
  [rehearses the smoke test](docs/develop/host-testing.md#rehearsal-on-a-ci-mac)
  on a CI Mac each night, without REAPER; step 6 plays the upgrade of the
  Linux and Windows packages in REAPER by script when a rehearsal is started
  by hand; and step 7 makes the walk by hand eight steps and the look list,
  with the scripts' findings standing, each ok checked against the Convolver
  log, and the deeper checks worked only where the look list names one.
  **Remains:** the first run of the short walk on jrp's Mac, at the next
  release's smoke test; the item is finished when that run's evidence passes
  the gate.
  **Done when** `scripts/mac_smoke.sh` asks only what a
  script cannot measure, and the production gate and host-testing guide say
  the same.
- [ ] **LV2-4 — Linux desktop host and sound-card checks.** Record real
  Linux desktop runs (Jalv and Carla windows, REAPER on Linux, PipeWire on a
  physical sound card) in
  [host compatibility](docs/project/host-compatibility.md#linux-hosts).
- [ ] **REL-4 — Make Convolver findable.** Run the
  [steps after publishing](docs/develop/releasing.md#after-publishing-make-it-findable)
  once REL-3 is complete.

## Edges over other convolvers

<a id="edges-over-other-convolvers"></a>

Ranked order from the
[edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build)
and the
[filter banks, Outputs and display design](docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md).
Each item passes the plan's
[gate](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#before-an-item-starts)
and preserves its
[non-negotiables](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#non-negotiables).

- [ ] **EDGE-4 — Selectable filter banks, level-matched.** Up to eight slots
  (A–H), Before/Now Auto-Reload comparison, attenuation-only K-weighted level
  matching, Blind mode and an uncorrected-reference slot (also solving
  level-matched comparison against bypass), switched with the crossfade from
  the window, host automation and program lists. A filter replaced
  during playback already waits until it can play without a gap, and the
  engine holds two filters, matched in level and time. Projects and presets
  keep both, `convolver-preset --bank` makes such a preset, and the window on
  macOS, Windows and Linux adds, switches, matches and removes one, or compares
  with **No filter**. On macOS and Windows a file saved again is compared
  with the version before, and Response draws both filters and their
  difference. **Start Blind Test** hides which of the two plays until Reveal.
  A project or preset holds up to eight filters, and the host switches among
  them with **Filter Slot**, which can be automated and is VST3's program
  list **Filter Bank** and LV2's `filter_slot`. The window on macOS, Windows
  and Linux compares up to eight: **Add Filter to Compare…** adds one and
  **Compare with…** (on Linux, the Choose Filter menu) chooses which to hear
  next.
  **Remains:** the blind comparison in the Linux window, Clip-safe
  qualification, and load limits for matched pairs of 30 s.
- [ ] **EDGE-2 — Finish the filter display.** `--inspect --response` and
  both windows' Response views are built, with the overlay of two filters
  compared, Speakers beside Response and the notes a wide plot adds.
  **Remains:** screen-reader checks (tracked in HOST-1).
- [ ] **EDGE-6 — A reverb's pre-delay, start, length, fades and Mix Lock.**
  Load-time IR shaping matching an independent computation and bit-identical
  at defaults, plus optional Mix Lock across presets. Waits for the week of
  4 January 2027, with pictures of the window agreed first.
- [ ] **EDGE-5 — Publish the workloads and the evidence.** The user guides
  have a `--compare` null test anyone can run and the supported plug-in
  workloads on named machines. **Remains:** the supported workloads timed
  beside open-source convolvers (real-world BruteFIR comparisons included),
  on the same machines; it waits.
- [ ] **EDGE-21 — Control a running engine from other applications.**
  The experimental `convolver-stream` loads filters, compares two of them and
  sets gain, mix, bypass and each output, on every platform. **Remains:** a
  listening check by a person, the switch between two filters included.

## Held platform and format work

<a id="vst3-sdk-features-not-yet-used"></a><a id="ffmpeg-integration"></a><a id="fft-libraries-and-performance"></a><a id="kernel-rounding"></a><a id="loading-responsiveness"></a>

Held until PLUG-119 and EDGE-4 settle the window and shared model, as the
Outputs panel now has (jrp, 26 December 2026). FFmpeg, Media Foundation and conditional FFT/kernel
studies live in [deferred items](docs/project/deferred.md); kernel rounding
and the loading-responsiveness history remain
[archived](docs/archive/todo/2026-11-20-open-item-history.md#kernel-rounding)
and in [load timing](docs/develop/load-timing.md).

- [ ] **HOST-2 — CLAP plug-in adapter.** Held in draft (#766) until EDGE-4
  lands, then carried through windows, packages and REAPER checks
  ([CLAP plan](docs/project/plans/2026-12-21-clap-adapter.md)).

## Engineering hygiene and CI watches

<a id="outside-engineering-review-of-19-december-2026"></a>

Remaining genuine boundary and lifetime items from the
[19 December 2026 review](docs/archive/reviews/2026-12-19-outside-engineering-review.md)
(cosmetic deduplication is frozen after #857 to #866, jrp, 26 December 2026),
plus active CI checks and passive flake watches.

- [ ] **ROBUST-78 — Check interrupted playback changes against a model.**
  Extend the replay tests to check what each thread can observe across
  overlapping switches, resets and loads. Record the shortest failing
  sequences. Finish when the model detects injected errors and replay
  measurements cover both shared and separate routes. See the
  [implementation plan](docs/project/plans/2027-01-02-playback-architecture.md).
- [ ] **TEST-7 — Watch: 32-bit Windows `vst3.editor` exit `0xc0000409`.**
  Seen once on `main` (22 December 2026); test now logs step, listener start
  time and `std::terminate`. Close if not seen again by the end of March 2027.
- [ ] **TEST-9 — Watch: 32-bit Windows VSTHost start with no log.**
  Seen once on v1.4.71 (23 December 2026); check now dumps visible VSTHost
  windows and dialogs. Close if not seen again by the end of March 2027.
- [ ] **TEST-13 — Watch: headless Ardour 9.11 startup segfaults.**
  Seven times 22–27 December 2026. Five were in `ardour9-new_session`: a race
  in Ardour, repeated outside CI and now avoided
  ([Ardour, headless](docs/develop/plugin-testing.md#ardour-headless)). Two were
  in `ardour9-lua` as it reopened a session, cause unknown; CI prints a
  backtrace if one comes back. jrp reported the race to Ardour
  ([issue 10610](https://tracker.ardour.org/view.php?id=10610)), which has
  fixed it since 9.11 but for one narrow case; the page above says when the
  test's way round it can go. Close if no Ardour tool has ended with signal
  11 by the end of March 2027.
- [ ] **TEST-28 — Watch: Linux `vst3.editor` stopped at its time limit.**
  Seen once in three runs on jrp's Ubuntu 26.04 Arm machine (27 December
  2026), after its main cases, with nothing reported
  ([the record](docs/archive/test-results/2026-12-26-linux-window-ubuntu-vm/README.md#the-stopped-test-what-is-known));
  the test now ends itself first, naming the case and what each of its
  processes waits in. Close if not seen again by the end of March 2027.
- [ ] **TEST-31 — Watch: a slow call in macOS load timing.** Once on
  GitHub's Apple silicon runner (27 December 2026, `vst3.load_timing`, "1 s
  setState"): callback 40 of 124 of the first load took 12.33 ms, 12.31 ms of
  it counted as CPU time, in a 10.67 ms period. The test's bare probe had been late once with
  no plug-in loaded. The one retry passed (0.21 ms), as did two runs on jrp's
  Mac; the cause is not shown
  ([evidence](https://github.com/jrp2014/convolver/pull/892#issuecomment-8128552371)).
  Twice in one job on GitHub's Mac runner (1 January 2027, `au.load_timing`,
  "30 s RestoreState", first load), callbacks 99 of 315 and 231 of 313 took
  5.46 and 5.34 ms, all of it counted as CPU time, over the 5.33 ms limit; the
  re-run's longest was 0.51 ms
  ([evidence](https://github.com/jrp2014/convolver/pull/991#issuecomment-8290556518)).
  jrp keeps the limits. Look further if the slow call comes back at the same
  point; close if not seen again by the end of March 2027.
- [ ] **TEST-33 — Watch: an Audio Unit window test with no result.** On
  `main` at `89f13b5` (28 December 2026) the `au` job's
  `tests/au/remote_view.swift` ended out of process with "no result within 90
  seconds" ([the job](https://github.com/jrp2014/convolver/actions/runs/52191887981/job/161393463642));
  the next commit passed. The log could not tell whether macOS did not make
  the unit or did not give its view, so the cause is not known; the test now
  names the stage it waits in and says when its main thread is blocked. Seen
  again on 29 December 2026, in the first attempt of the `au` job of #966's
  full run at `0973098`: "no result within 90 seconds, waiting 98.9 s at:
  macOS gives the unit's view (requestViewController)"
  ([the job](https://github.com/jrp2014/convolver/actions/runs/52629705682/job/162867072420)).
  macOS made the unit at 0.4 s and then did not give its view; the in-process
  half had passed, no line says the main thread was blocked, #966 changes
  nothing that job builds, and the job passed when run again. Close if not
  seen again by the end of March 2027.

## Documented limitations

Constraints the guides state, some deliberate. Each guide linked owns the
detail; change one only for an explicit need, with compatibility tests.

| Limitation | Open item | Owning page |
| --- | --- | --- |
| A preset from `convolver-preset`, or state moved between formats, carries the filter, not the settings | None | [Settings](docs/use/plugin-settings.md#settings) |
| Changing the Audio Unit's or LV2's Latency while playing leaves a gap and cuts a tail | None | [Latency and tail](docs/use/plugin-settings.md#latency-and-tail) |
| Closing LV2 in a JUCE-based host can still let queued work reach the freed instance | Upstream (JUCE) | [Format notes](docs/develop/plugin-contract.md#format-notes) |
| Narrator does not say "Data copied" after **Copy Data**: it drops what is announced just after a menu closes. **Copied** shows beside the button (PLUG-111) | None | [The window](docs/use/plugin-window.md) |
| In a host built on JUCE, VST3's Gain can stay at an earlier value when Status changes just as automation ends | Upstream (JUCE) | [Hosts built on JUCE](docs/use/plugin-hosts.md#hosts-built-on-juce) |
| Bypass, and Mix below 100%, send unfiltered sound through a crossover that sums its inputs into every output, or a filter that feeds each driver from its own input: the filter alone does not show that it protects a driver. Width away from 100% mixes the two outputs of a crossover that Convolver does not recognise as one, and so can send bass to a tweeter. **Never play unfiltered sound** stops all three, but LV2, which has no window, cannot tick it | LV2-6 | [The tick box](docs/use/crossovers-and-bypass.md#never-play-unfiltered-sound) |
| On Linux, and in LV2, each speaker's mute, trim, delay and polarity play as a project or preset holds them, but nothing there can change one; the VST3 window on Linux lists them and can clear them all | EDGE-28 (Linux window), LV2-6 | [Line up speakers while listening](docs/use/line-up-speakers.md) |
| A host rate that is not a whole number of hertz plays silence or is refused | None | [When a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit) |
| A WAV with unfilled sizes is read to the end of the file, so one left by an interrupted write reads as complete; one of 4 GiB or more is refused | None | [Input files](docs/use/command-line.md#input-files) |
| An input from a pipe must be WAV or AIFF and is not checked for a cut-short end; `--inspect` reads a filter from a pipe only when it is a WAV or AIFF IR file needing no default routing; a configuration from a pipe must name its files by full path | None | [Input files](docs/use/command-line.md#input-files) |
| No IR resampling or automatic channel adaptation | IO-2 | [Configuration](docs/use/configuration.md) |
| Convolver Doctor checks that the libraries the plug-in needs are present, not that the Visual C++ runtime is new enough for it | None | [Convolver Doctor](docs/use/report-a-problem.md#convolver-doctor) |
| One VST3 input and output bus of 1–16 channels | None | [Loading a filter](docs/use/plugin-filters.md#loading-a-filter) |
| On Linux, a key pressed in the first tenth of a second after the window's file dialog closes goes to the host (up to about two and a half seconds while the desktop's own dialog is still closing): the window takes the keyboard back only after the window manager has given it to the host | None | [On Linux](docs/use/plugin-window.md#on-linux) |
| The VST3 window on Linux is a smaller one (no Response, Speakers or Details), needs Qt 6 or GTK 4 on the computer, and the LV2 plug-in has no window | LV2-6, EDGE-28: steps 4 and 5 of the [Linux window plan](docs/project/plans/2026-12-22-linux-plugin-window.md#steps) | [On Linux](docs/use/plugin-window.md#on-linux) |
| No migration of old VST2 project state | VST3-6 | [Identities](docs/use/plugins.md#identities) |
| No device playback or clock management | None | [Concepts](docs/use/concepts.md#files-and-continuous-streams) |
| One FFT backend per binary; only FFTW has measured plans and wisdom | None | [FFT guide](docs/develop/fft-backends.md#selection-and-contract) |
| FFTW wisdom is CPU-, build- and size-sensitive and process-global | None | [Planning](docs/use/command-line-fft-tuning.md) |
| Core processing takes interleaved float buffers that must not overlap | None | [Engine API](docs/develop/library.md#engine-api) |
| Latency and filter replacement are not instantaneous | None | [Replacement](docs/develop/plugin-contract.md#replacement-and-threads) |
| Callback safety depends on the thread contract | None | [Invariants](docs/develop/architecture.md#invariants-to-preserve) |
| Resource limits cap channels, paths, delays, text, IRs and state | None | [Core limits](docs/develop/library.md#resource-limits) |
| The configuration format is not identical across consumers | CFG-1 | [What Convolver accepts](docs/use/other-programs.md#what-convolver-accepts) |
| Path portability checks are partial | None | [Check that a configuration will travel](docs/use/other-programs.md#check-that-a-configuration-will-travel) |
| Output formats are limited; speaker labels in WAV and RF64 only; no FLAC or Ogg in the packages | IO-1 | [Output formats](docs/use/command-line-formats.md#output-formats) |
| A Windows upgrade that fails after the previous version is removed leaves no working Convolver | REL-59 | [Upgrading on Windows](docs/use/install.md#upgrading-on-windows) |
| Output writes are not transactional | None | [Output safety](docs/use/command-line.md#output-safety) |
| Gain estimation is not a limiter | EDGE-15 | [Gain](docs/use/command-line.md#gain-and-attenuation) |
| Dither, shaping and valid bits apply to integer file output only | None | [Integer output](docs/use/command-line-formats.md#integer-formats-dither-and-noise-shaping) |
| C++ packages are static development libraries without a stable ABI | None | [Package guide](docs/develop/library.md) |
| Source tags and configured CI do not prove a release is qualified | None | [Versioning](docs/develop/versioning.md) |
| Subnormal numbers are flushed to zero while processing on x86 (64-bit, and 32-bit with SSE2) and AArch64 | None | [Subnormal numbers](docs/develop/architecture.md#subnormal-numbers) |
| The 32-bit Windows package is VST3 for 32-bit hosts only, without the AVX2 kernels, and pluginval cannot test it | None | [32-bit Windows hosts](docs/use/install.md#32-bit-windows-hosts) |
| Finite tests do not prove all-input correctness or hard real time | None | [Validation limits](docs/develop/testing.md#validation-limits-and-release-work) |
| Equalizer APO 1.4.2 drops up to three bins near half the rate for blocks not a multiple of four | Upstream | [Equalizer APO tests](docs/develop/testing.md#equalizer-apo-export-tests) |
| The historical Windows applications are not built or host-tested | None | [Historical coverage](docs/develop/testing.md#historical-coverage) |
| `--inspect --response` cannot tell a response cut off while it still decays slowly from one that has met a noise floor: it calls the end indeterminate and gives no decay range, often in the low octave bands of a short measurement, and it judges a band up to the response's last sound without allowing for the band filter's delay. The decay times have their own check of the response's end | None | [What a filter does](docs/use/command-line-checks.md#what-a-filter-does) |

## Done

The [archive of finished items](docs/archive/todo/README.md) holds earlier
entries, including the [166 finished from 29 November to 5 December 2026](docs/archive/todo/2026-12-05-done-items.md),
the [48 finished from 5 to 8 December 2026](docs/archive/todo/2026-12-08-done-items.md),
the [22 finished from 8 to 11 December 2026](docs/archive/todo/2026-12-12-done-items.md)
and the [134 finished from 12 to 21 December 2026](docs/archive/todo/2026-12-21-done-items.md).
Each item keeps its ID and its links to the work.

Items finished since then are listed here, newest first, one line each, until the next
move to the archive. Each line arrives in the **Done** section of its pull
request's [change fragment](changes/README.md), and the lines of items
finished since the last fold are still there
([change fragments](docs/develop/workflow.md#change-fragments)).

- [x] **ROBUST-77 — Preserve cancellation at Clip-safe gain.**
  1 January 2027, PR #994
  ([gain](docs/use/command-line.md#gain-and-attenuation)).
- [x] **PLUG-140 — Keep a blind round silent across a host reset.**
  1 January 2027, PR #993
  ([plug-in contract](docs/develop/plugin-contract.md#comparing-from-the-window)).
- [x] **PERF-89 — Share inverse transforms in matrix filters.**
  1 January 2027, PR #992
  ([engine](docs/develop/architecture.md#processing-data-flow)).
- [x] **PERF-88 — Take turns catching up and hide both waits in a blind round.**
  1 January 2027, PR #991
  ([plug-in contract](docs/develop/plugin-contract.md#a-bank-of-up-to-eight)).
- [x] **PERF-87 — A cheaper catch-up for dense matrices.**
  1 January 2027, PR #990
  ([plug-in contract](docs/develop/plugin-contract.md#a-bank-of-up-to-eight)).
- [x] **ROBUST-76 — Count the same feeds for delay and Bypass in any input order.**
  1 January 2027, PR #989
  ([plug-in contract](docs/develop/plugin-contract.md#report-filter-delay)).
- [x] **ROBUST-75 — Find a filter's delay whatever the order of its routes.**
  1 January 2027, PR #988
  ([plug-in contract](docs/develop/plugin-contract.md#report-filter-delay)).
- [x] **ROBUST-74 — Replay playback changes across callback sizes and keep blind switches hidden.**
  1 January 2027, PR #987 ([plug-in contract](docs/develop/plugin-contract.md)).
- [x] **TEST-44 — Limit repeated loudness measurements in the host transitions
  fuzzer.** 1 January 2027, PR #983
  ([overnight fuzzing](docs/develop/testing.md#overnight-fuzzing)).
- [x] **ROBUST-72 — Keep playback transitions consistent across callback sizes.**
  1 January 2027, PR #984 ([plug-in contract](docs/develop/plugin-contract.md)).
- [x] **ROBUST-73 — Close four gaps left by ROBUST-71.** 1 January 2027, PR
  #985 ([settings](docs/use/plugin-settings.md#match-loudness)).
- [x] **ROBUST-71 — Protect playback levels and correct the release guide.**
  31 December 2026, PR #982 ([settings](docs/use/plugin-settings.md#match-loudness)).
- [x] **REL-69 — Keep the last line of the Mac installer's scripts in the
  installation log.** 31 December 2026
  ([intermittent failures](docs/develop/ci.md#intermittent-failures)).
- [x] **DOC-115 — What earlier versions do with a newer project, and how Width
  reaches a tweeter.** 1 January 2027, PR #983
  ([old and new versions](docs/use/presets.md#old-and-new-versions)).
- [x] **VST3-57 — Recover keyboard focus after a late host response to
  a click or closing the Linux file chooser.** 30 December 2026
  ([keyboard handling](docs/project/plans/2026-12-22-linux-plugin-window.md)).
- [x] **TEST-43 — Window tests lose a click when the window manager is
  slow.** 31 December 2026
  ([what is tested](docs/project/plans/2026-12-22-linux-plugin-window.md)).
- [x] **REL-68 — A Linux package for 64-bit Arm.** 30 December 2026
  ([candidates](docs/develop/releasing.md#candidates)).
- [x] **ROBUST-70 — Review comparisons, presets and guide navigation.**
  30 December 2026, PR #975 ([walkthrough across hosts](docs/develop/host-testing.md#walkthrough-across-hosts)).
- [x] **TEST-42 — Catch a port that would crash Jalv.** 30 December 2026
  ([Jalv, headless](docs/develop/plugin-testing.md#jalv-headless)).
- [x] **EDGE-26 — Optional stereo width for reverb.** 28 December 2026, PR #936
  ([Width](docs/use/plugin-settings.md#width)).
- [x] **EDGE-14 — Match the loudness of a reverb response, as an option.** 28
  December 2026, PR #936
  ([Match loudness](docs/use/plugin-settings.md#match-loudness)).
- [x] **EDGE-13 — Report a filter's own delay, as an option.** 28 December 2026,
  PR #936 ([Report filter delay](docs/use/plugin-settings.md#report-filter-delay)).
- [x] **TEST-40 — Tests that can fail.** 29 December 2026
  ([testing](docs/develop/testing.md)).
- [x] **REL-67 — Check the Linux window programs' symbols and compile
  options, and every file of the source bundle.** 29 December 2026
  ([debugging symbols](docs/develop/releasing.md#debugging-symbols)).
- [x] **CI-146 — Check the backups of folders whose name starts with a dot
  before deleting retired ones.** 29 December 2026
  ([maintenance scripts](scripts/maintenance/README.md)).
- [x] **VST3-2 — Switch filters from the host without an editor.** 28 December
  2026 ([the host's Filter Slot](docs/develop/plugin-contract.md#the-hosts-filter-slot)).
- [x] **ROBUST-69 — The smaller product faults of the 1.6.15 audit.** 29 December
  2026, PR #965
  ([two filters in Response](docs/use/plugin-window.md#two-filters-in-response)).
- [x] **VST3-56 — Manual chosen during a comparison changes the level on Linux.** 29 December
  2026, PR #962 ([compare two filters](docs/use/compare-two-filters.md)).
- [x] **ROBUST-68 — A preset saved over a file being compared can lose its filter.** 29 December
  2026, PR #962
  ([compare a file before and after an edit](docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit)).
- [x] **TEST-39 — Prevent false passes in the FFT planning and PipeWire
  configuration tests under optimised Python.** 29 December 2026.
- [x] **REL-66 — Package checks that cannot pass without checking.**
  29 December 2026
  ([candidate checks](docs/develop/testing.md#plug-in-candidate-checks)).
- [x] **PLUG-139 — The triangles' names in the accessibility list.**
  29 December 2026, PR #957
  ([the adapter contract](docs/develop/plugin-contract.md)).
- [x] **PLUG-138 — No picture read by its symbol's name.** 29 December
  2026, PR #957 ([the window](docs/use/plugin-window.md)).
- [x] **PLUG-137 — Only the file name shortened in the reload line.**
  29 December 2026, PR #957 ([the window](docs/use/plugin-window.md)).
- [x] **PLUG-136 — The plot under a long problem.** 29 December 2026,
  PR #957 ([the window](docs/use/plugin-window.md)).
- [x] **PLUG-135 — A preset that keeps the whole list.** 29 December 2026,
  PR #957 ([presets](docs/use/presets.md)).
- [x] **PLUG-134 — The plot whole in a low window.** 29 December 2026,
  PR #957 ([the window](docs/use/plugin-window.md)).
- [x] **ROBUST-66 — Codebase audit: cut dead code and duplication, harden core, plug-ins, tooling and docs.** 28 December 2026, PR #948.
- [x] **ROBUST-67 — Audit command and stream handling and correct the build
  map.** 28 December 2026, PR #949
  ([review](docs/archive/reviews/2026-12-28-command-and-stream-audit.md)).
- [x] **TEST-37 — Count the Response analyses once both are done.**
  29 December 2026 (#952).
- [x] **EDGE-20 — An Outputs panel: mute, solo, trim, delay, polarity and
  meters.** 28 December 2026, PRs #901, #913, #918 and #943: each output's
  controls, level and peak, **Never play unfiltered sound**, **Save Aligned
  Copy…** and the input's peak, in the macOS and Windows windows; the settings
  in words in the Linux window, whose full panel is parked as EDGE-28
  ([line up speakers](docs/use/line-up-speakers.md)).
- [x] **EDGE-19 — Effortless IR browsing and collection import.** 28 December
  2026, PR #937, in the macOS and Windows windows: a folder's filters one by
  one, a left and a right file as one filter, and a folder of sample rates as
  one list ([loading a filter](docs/use/plugin-filters.md#a-folder-of-sample-rates)).
- [x] **VST3-53 — Narrator says nothing after Copy Data.** 28 December 2026.
  The focus is told again; that Narrator drops the
  announcement is recorded as its limitation
  ([record](docs/archive/reviews/2026-12-28-reaper-size-and-narrator-after-menus.md)).
- [x] **PLUG-133 — REAPER's scroll bars around a small window on Windows.** 28
  December 2026. REAPER gives the view Convolver's least size and scrolls it;
  the [guide](docs/use/plugin-hosts.md#reaper) says so.
- [x] **PLUG-132 — Whole curve names beside the plot.** 28 December 2026.
- [x] **CI-145 — Stop a stalled package download before trying again.**
  28 December 2026
  ([dependency caches](docs/develop/ci.md#action-versions-and-dependency-caches)).
- [x] **EDGE-22 — Combine filters offline.** 28 December 2026, PR #935
  ([combining filters](docs/use/command-line.md#combining-filters)).
- [x] **ROBUST-65 — A page of convolver-stream undid another client's
  changes.** 28 December 2026
  ([live PCM and local control](docs/develop/build.md#live-pcm-and-local-control)).
- [x] **EDGE-12 — Filters larger than the saved-state limit and compact
  packing.** 28 December 2026: the packing is built and the plug-ins use it
  for what would not fit otherwise; the 64 MiB limit and its refusal stay
  ([when a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit)).
- [x] **DOC-114 — Record the decisions that start the rest of the list.**
  28 December 2026 ([decisions](docs/project/decisions.md)).
- [x] **LV2-12 — Mismatch on the LV2 status port.** 28 December 2026
  ([LV2 ports](docs/use/plugin-lv2.md#lv2-ports)).
- [x] **VST3-54 — A Gain change lost in a JUCE host when Status changes.**
  28 December 2026: the cause is JUCE's, shown in 8.0.3 and 9.0.7, and it
  stays as a documented limitation
  ([hosts built on JUCE](docs/use/plugin-hosts.md#hosts-built-on-juce)).
- [x] **TEST-32 — pluginval's editor tests on Linux.** 28 December 2026: they
  run in CI's Linux window job with the Qt 6 and the GTK 4 program, and
  found no fault in the window
  ([pluginval](docs/develop/plugin-testing.md#pluginval)).
- [x] **DOC-113 — Pull requests leave TODO.md alone, merges go in rounds and
  the windows take one pull request a day.** 28 December 2026
  ([recording progress](docs/develop/workflow.md#recording-progress-in-todo)).
- [x] **TEST-36 — Restore what was saved in the host transitions fuzzer.**
  28 December 2026
  ([overnight fuzzing](docs/develop/testing.md#overnight-fuzzing)).
- [x] **TEST-35 — Judge the engine soak's error before routes cancel.**
  28 December 2026
  ([native production tests](docs/develop/testing.md#native-production-tests)).
- [x] **CI-144 — Soak the FFT backend the plug-ins ship with.** 28 December 2026
  ([overnight soaks](docs/develop/testing.md#overnight-soaks)).
- [x] **VST3-55 — The old name stays when a filter is renamed on Ubuntu
  22.04.** 28 December 2026
  ([the window on Linux](docs/use/plugin-window.md#on-linux)).
- [x] **PLUG-104 — Report assembly, codec and text apart.** 28 December
  2026 ([implementation map](docs/develop/architecture.md)).
- [x] **TEST-34 — Keep pluginval's window from taking the window test's
  focus.** 28 December 2026
  ([causes of intermittent failures](docs/develop/ci.md#intermittent-failures)).
- [x] **CI-85 — Check what the portable pull request scope saves.**
  28 December 2026
  ([the count](docs/archive/reviews/2026-12-28-ci-85-portable-scope.md)).
- [x] **CI-82 — Spend fewer macOS runner-minutes.** 28 December 2026
  ([where the time goes](docs/archive/reviews/2026-12-28-ci-82-macos-test-time.md)).
- [x] **CI-114 — One place for GitHub API calls and release policy.**
  28 December 2026: the macOS target and the image patterns each have one
  home, after the API calls (#875) and the parsers (#905).
- [x] **DOC-112 — Group the open items into changes that can be taken
  together.** 28 December 2026
  ([execution priorities](TODO.md#execution-priorities)).
- [x] **VST3-13 — Editor window on Linux.** 28 December 2026: in the
  released Linux package since 1.5.0, from the Qt 6 or the GTK 4 already on
  the computer, and tried in REAPER and Ardour (#892, #917); the three
  faults the desktop trial found are pull request #916
  ([the window on Linux](docs/use/plugin-window.md#on-linux)).
- [x] **CI-143 — Analyse the VST3 adapter and the Linux window in CI.**
  27 December 2026, from the audit of v1.4.116
  ([formatting and analysis](CONTRIBUTING.md#formatting-and-analysis)).
- [x] **PLUG-131 — A new instance's Gain can read 0.000001 dB.**
  27 December 2026, PR #892
  ([the record](docs/archive/test-results/2026-12-27-linux-window-ubuntu-desktop/README.md#the-gain-box)).
- [x] **PLUG-112 — Prototype the Linux window as a separate window
  program.** 27 December 2026, PR #777
  ([Linux window plan](docs/project/plans/2026-12-22-linux-plugin-window.md#steps)).
- [x] **DOC-111 — Document the FFTW timer option for Ubuntu on 64-bit Arm.**
  27 December 2026 ([build dependencies](docs/develop/build.md#dependencies)).
- [x] **TEST-30 — End `stream_player.py` on every Ctrl-C.** 27 December 2026
  ([intermittent failures](docs/develop/ci.md#intermittent-failures)).
- [x] **TEST-29 — Let `versioning` outlast a stalled Windows runner.** 27
  December 2026
  ([intermittent failures](docs/develop/ci.md#intermittent-failures)).
- [x] **VST3-39 — VST3 text without the SDK's shared converter.** 27 December 2026 ([implementation map](docs/develop/architecture.md)).
- [x] **ROBUST-64 — Fix the faults found by the audit of v1.4.123.** 27 December
  2026, PR #905 ([implementation map](docs/develop/architecture.md)).
- [x] **DOC-110 — Move the dated measurement records and the changelog
  before 1.0.0 to the archive, and make the comment rule say what the code
  does.** 27 December 2026, from the audit of v1.4.116
  ([measurements](docs/develop/fft-measurements.md),
  [changelog before 1.0.0](docs/archive/releases/2026-12-06-changelog-before-1.0.md)).
- [x] **DIAG-56 — Report a command-line mistake the same way in every mode
  of `convolver`.** 27 December 2026, from the audit of v1.4.116
  ([exit status](docs/use/command-line.md#exit-status)).
- [x] **PLUG-118 — Buttons keep their names.** 26 December 2026
  ([plug-in window](docs/use/plugin-window.md)).
- [x] **DIAG-54 — Describe all entries of a mismatched configuration list.**
  26 December 2026 ([troubleshooting](docs/use/troubleshooting.md)).
- [x] **ROBUST-63 — Run the defect-finding clang-tidy checks, not three of
  them.** 27 December 2026, from the audit of v1.4.116
  ([formatting and analysis](CONTRIBUTING.md#formatting-and-analysis)).
- [x] **DIAG-55 — Give a wisdom file that cannot be used its cause and a
  fix.** 27 December 2026, from the audit of v1.4.116
  ([FFT tuning](docs/use/command-line-fft-tuning.md)).
- [x] **ROBUST-58 — Keep empty measurements and non-finite output out of
  benchmark results.** 27 December 2026, #891, from the codebase audit of v1.4.82
  ([native tests](docs/develop/testing.md#native-production-tests)).
- [x] **ROBUST-61 — Catch missing or incorrect command-line results.**
  27 December 2026, #890, from the codebase audit of v1.4.82
  ([native tests](docs/develop/testing.md)).
- [x] **ROBUST-59 — Detect ignored delays and wrong partition selection in
  the historical tests.** 27 December 2026
  ([historical coverage](docs/develop/testing.md#historical-coverage)).
- [x] **ROBUST-62 — Check CI and packaging outcomes directly.**
  27 December 2026, #888, from the codebase audit of v1.4.82
  ([CI](docs/develop/ci.md)).
- [x] **ROBUST-60 — Catch false passes in the Carla host checks.**
  27 December 2026, from the codebase audit of v1.4.82
  ([Carla, headless](docs/develop/plugin-testing.md#carla-headless)).
- [x] **ROBUST-53 — Share the first-use and Windows file checks in the
  release tests.** 26 December 2026, from the codebase audit of v1.4.82
  ([candidate checks](docs/develop/releasing.md#candidates)).
- [x] **ROBUST-55 — Share GitHub response handling in CI and release
  scripts.** 26 December 2026, from the codebase audit of v1.4.82
  ([overnight CI](docs/develop/ci.md#overnight-full-ci),
  [release evidence](docs/develop/releasing.md#drafting-the-release-evidence)).
- [x] **ROBUST-56 — Simplify the native host and Response tests.**
  26 December 2026 ([native tests](docs/develop/testing.md#native-production-tests)).
- [x] **ROBUST-57 — Consolidate file fixtures and refusal checks.**
  26 December 2026 ([reader tests](tests/native/audio_toolbox_tests.cpp),
  [nesting cases](tests/native/limits_tests.cpp)).
- [x] **ROBUST-54 — Keep each example's generator and description together.**
  26 December 2026 ([generator](examples/try/generate.py),
  [test](tests/native/try_examples_tests.cpp)).
- [x] **VST3-41 — The bridge table at unload.** 27 December 2026
  ([process-wide objects](docs/develop/architecture.md#components-and-source-of-truth)).
  Both faults were shown with AddressSanitizer in tests; no host was seen to
  meet either.
- [x] **PLUG-106 — Reuse a healthy file-check worker.** 27 December 2026
  ([adapter contract](docs/develop/plugin-contract.md)). Unloading still
  waits for the worker outside Windows' Microsoft runtime.
- [x] **DOC-109 — Explain the tweeter protection in full.** 27 December 2026
  ([crossovers, Bypass and Mix](docs/use/crossovers-and-bypass.md)).
- [x] **PLUG-130 — No unfiltered sound from an equal-count crossover.** 26
  December 2026, PR #883 ([bypass](docs/use/plugin-settings.md#bypass)).
- [x] **DOC-108 — Reduce the number of files in the repository.** 26 December
  2026 ([clearing processed records](docs/develop/workflow.md#clearing-processed-records)).
- [x] **CI-141 — Build the Linux candidate's tests with GCC 12.3 again.**
  26 December 2026 ([compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
- [x] **TEST-27 — Add content-addressed object store for `tests/upgrade/` and deduplicate the first 11 retained releases** (26 December 2026): [files from released builds](tests/upgrade/README.md#what-each-folder-holds).
- [x] **ROBUST-48 — Consolidate CMake target and test settings.**
  26 December 2026 ([build](CMakeLists.txt),
  [VST3](plugins/vst3/CMakeLists.txt), [AU](plugins/au/CMakeLists.txt)).
- [x] **ROBUST-44 — Simplify the Windows editor and its window tests.**
  26 December 2026 ([editor](plugins/vst3/editor_win.cpp),
  [window tests](tests/vst3/editor_win_tests.cpp)).
- [x] **ROBUST-45 — Share host operations in the VST3 adapter tests.**
  26 December 2026 ([adapter tests](tests/vst3/adapter_tests.cpp)).
- [x] **ROBUST-46 — Share playback and setup in the native tests.**
  26 December 2026 ([native tests](docs/develop/testing.md#native-production-tests)).
- [x] **ROBUST-47 — Check the stored component and inspected header directly.**
  26 December 2026 ([sound files](portable/sound_files.cpp),
  [preset tests](tests/native/preset_tests.cpp)).
- [x] **DOC-107 — Rationalise TODO, move deferred items out and record
  26 December 2026 priorities.** 26 December 2026
  ([TODO](TODO.md), [deferred items](docs/project/deferred.md)).
- [x] **AU-4 — User guide and host matrix.** 26 December 2026: consolidated
  into HOST-1 and [Status](docs/project/status.md#checks-left-before-publication).
- [x] **AU-6 — Editor window.** 26 December 2026: built; remaining GarageBand
  host checks consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **VST3-11 — Editor window on macOS.** 26 December 2026: built; remaining
  REAPER and Audacity checks consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **VST3-12 — Editor window on Windows.** 26 December 2026: built; remaining
  Windows host and screen-reader checks consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **VST3-33 — The Windows window level with macOS.** 26 December 2026:
  UI Automation slider elements built; remaining Narrator and NVDA checks
  consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **VST3-46 — The gain reduction meter in Studio One.** 26 December 2026:
  `IGainReductionInfo` built and tested in `vst3.adapter`; Studio One check
  consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **VST3-47 — Keep keys with the focused control in REAPER.** 26 December
  2026: code and `vst3.editor` checks landed; REAPER recheck consolidated into
  HOST-1 and [Status](docs/project/status.md#checks-left-before-publication).
- [x] **VST3-48 — Announce a new refusal once with Narrator.** 26 December 2026:
  UI Automation notification and `vst3.editor` checks landed; Windows recheck
  consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **PLUG-76 — Choose Filter under the filter's facts, messages only when
  there is something to say.** 26 December 2026: built in #421 and superseded
  by PLUG-110; remaining keyboard recovery check consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **PLUG-102 — Today's window in the Option E layout.** 26 December 2026:
  built in #675; host checks consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication), and the
  newcomer's walkthrough into REL-3.
- [x] **PLUG-110 — Keep the plug-in window's frame stable.** 26 December 2026:
  built in #772; remaining host pass consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **PERF-2 — Inverse-transform sharing or nonuniform partitions.**
  26 December 2026: non-uniform engine shipped in 0.13.2; check 9 listening
  consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication), and
  Latency CPU context into PLUG-119.
- [x] **HOST-4 — System-wide filtering through Equalizer APO.** 26 December
  2026: export and Windows CI checks shipped; real-device check consolidated
  into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **HOST-17 — Host checks from what reverb users report.** 26 December
  2026: automated checks and Mac callback timings passed; host exported-tail
  check consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **EDGE-8 — Immersive layouts beyond 8 channels.** 26 December 2026:
  16 × 16 layouts shipped in VST3, AU and LV2; 7.1.4 and 9.1.6 host checks
  consolidated into HOST-1 and
  [Status](docs/project/status.md#checks-left-before-publication).
- [x] **ROBUST-52 — Remove dead and repeated code in the Audio Unit and the
  macOS window.** 26 December 2026, from the codebase audit of v1.4.82
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **ROBUST-51 — Remove dead and repeated code in the VST3 and LV2
  adapters.** 26 December 2026, from the codebase audit of v1.4.82
  ([adapter contract](docs/develop/plugin-contract.md)).
- [x] **ROBUST-50 — Remove dead and repeated code in the command-line tools.**
  26 December 2026, from the codebase audit of v1.4.82
  ([components](docs/develop/architecture.md)).
- [x] **ROBUST-49 — Remove dead and repeated code in the portable library.**
  26 December 2026, from the codebase audit of v1.4.82
  ([components](docs/develop/architecture.md)).
- [x] **TEST-26 — Remove the repeated steps in the Audio Unit tests.**
  26 December 2026, from the codebase audit of v1.4.82
  ([Audio Unit tests](docs/develop/plugin-testing.md#audio-unit-tests)).
- [x] **TEST-25 — Remove the LV2 tests' second lifecycle runner and repeated
  steps.** 26 December 2026, from the codebase audit of v1.4.82
  ([LV2 tests](docs/develop/plugin-testing.md#lv2-tests)).
- [x] **REL-65 — Stop an upgrade over a folder that cannot be listed.**
  26 December 2026, from an outside audit of v1.4.98
  ([installing](docs/use/install.md)).
- [x] **PLUG-129 — Save Recent Filters and Response choices held for a
  moment.** 26 December 2026, from an outside audit of v1.4.98
  ([Response](docs/use/plugin-window.md)).
- [x] **CI-140 — Correct five faults in the scripts.** 26 December 2026,
  from an outside audit of v1.4.98
  ([CI](docs/develop/ci.md)).
- [x] **TEST-24 — Share the Python tests' repeated helpers.** 26 December
  2026, from the codebase audit of v1.4.82
  ([change and test map](docs/develop/architecture.md#change-and-test-map)).
- [x] **TEST-23 — Remove unused benchmark programs and test options.**
  26 December 2026, from the codebase audit of v1.4.82
  ([historical regressions](docs/develop/testing.md#historical-tests-run-with-cmakectest)).
- [x] **ROBUST-38 — Consolidate repeated host and saved-state test code.**
  26 December 2026 ([host tests](tests/native/host_tests.cpp),
  [state tests](tests/native/state_tests.cpp)).
- [x] **REL-64 — Stop an upgrade that cannot examine an installed file.**
  26 December 2026, from the codebase audit of v1.4.82
  ([installing](docs/use/install.md)).
- [x] **PLUG-128 — Take a typed `-6dB` on macOS.** 26 December 2026, from the
  codebase audit of v1.4.82 ([the window](docs/use/plugin-window.md)).
- [x] **PLUG-127 — Correct four faults in the Windows window.** 26 December
  2026, from the codebase audit of v1.4.82
  ([the window](docs/use/plugin-window.md)).
- [x] **PLUG-126 — Correct six faults in the Response view.** 26 December
  2026, from the codebase audit of v1.4.82
  ([Response](docs/use/plugin-window.md)).
- [x] **DIAG-53 — Correct five messages the codebase audit found.**
  26 December 2026 ([messages](docs/use/troubleshooting.md)).
- [x] **AU-24 — Audio Unit refusal figures read whole.** 26 December 2026
  ([the Convolver log](docs/develop/plugin-contract.md)).
- [x] **ROBUST-40 — Simplify setup and property reads in the plug-in adapter
  tests.** 26 December 2026 ([VST3](tests/vst3/adapter_tests.cpp),
  [Audio Unit](tests/au/adapter_tests.cpp)).
- [x] **ROBUST-39 — Share the CTest preset defaults.** 26 December 2026
  ([presets](CMakePresets.json)).
- [x] **ROBUST-42 — Keep Git test templates stable during copies.**
  26 December 2026 ([maintenance tests](tests/maintenance_tests.py),
  [change fragment tests](tests/fold_changes_tests.py)).
- [x] **ROBUST-41 — Consolidate editor message handling and SDK setup.**
  26 December 2026 ([Windows editor](plugins/vst3/editor_win.cpp),
  [Mac view](plugins/editor/mac/diagnostic_view.h)).
- [x] **REL-60 — Avoid copying ELF section data and buffer dependency archives only in chunks during release checks.** 25 December 2026
  ([Guide](docs/develop/releasing.md)).
- [x] **CI-133 — Build only the Release targets the Audio Unit checks use and compile their Swift renderer once.** 25 December 2026
  ([Guide](docs/develop/ci.md)).
- [x] **TEST-16 — Cache tracked-file scans and run `ci_scope_tests.py` CLI
  cases in-process.** 25 December 2026.
- [x] **TEST-15 — Reuse warm CMake workspaces in parallel across
  `compile_options_tests.py`.** 25 December 2026.
- [x] **TEST-22 — Capture REAPER projects as safely as LV2 states.**
  26 December 2026, from the codebase audit of v1.4.82
  ([upgrade tests](tests/upgrade/README.md)).
- [x] **TEST-21 — Correct five faults in test helpers and benchmarks.**
  26 December 2026, from the codebase audit of v1.4.82
  ([testing](docs/develop/testing.md)).
- [x] **TEST-20 — Make the tests that could not fail able to.** 26 December
  2026, from the codebase audit of v1.4.82
  ([plug-in comparisons](docs/develop/plugin-testing.md#plug-in-comparisons)).
- [x] **ROBUST-43 — Correct the maintenance scripts' five faults.**
  26 December 2026, from the codebase audit of v1.4.82
  ([maintenance](scripts/maintenance/README.md)).
- [x] **REL-63 — Refuse a release download that was cut short.** 26 December
  2026, from the codebase audit of v1.4.82
  ([supporting libraries](docs/develop/build.md#supporting-libraries)).
- [x] **CI-139 — Make CI steps and the cloud setup report what went wrong.**
  26 December 2026, from the codebase audit of v1.4.82
  ([evidence from failed CI runs](docs/develop/ci.md#evidence-from-failed-ci-runs)).
- [x] **CI-128 — Run the Linux Clang backends side by side.** 26 December
  2026, PR #812
  ([CI](docs/develop/ci.md#which-configurations-run-which-tests)).
- [x] **CI-100 — Keep or drop the Linux Clang split.** 26 December 2026,
  PR #812: jrp chose to finish the three-job split (CI-128), which replaces
  the two jobs
  ([CI](docs/develop/ci.md#which-configurations-run-which-tests)).
- [x] **TEST-19 — One rule for the upgrade checks.** 25 December 2026
  ([the checks](tests/upgrade/README.md#the-checks)).
- [x] **REL-62 — No support for the `host` component or universal Mac
  files.** 25 December 2026 ([library](docs/develop/library.md),
  [candidates](docs/develop/releasing.md#candidates)).
- [x] **IO-26 — No explanations for names dropped before the first release.**
  25 December 2026 ([integer
  formats](docs/use/command-line-formats.md#integer-formats-dither-and-noise-shaping)).
- [x] **ROBUST-35 — Simplify tooling and release test setup.**
  25 December 2026 ([CI scope tests](tests/ci_scope_tests.py),
  [release tests](tests/release/prepare_release_tests.py)).
- [x] **PLUG-121 — The Windows layout in parts.** 24 December 2026
  ([the Windows window](docs/develop/plugin-contract.md#format-notes)).
- [x] **REL-61 — Silent Windows installs that never wait.** 25 December
  2026 ([Windows](docs/use/install.md#windows)).
- [x] **PLUG-125 — Keep the keyboard focus in Response's legend.** 25
  December 2026 ([the plug-in window](docs/use/plugin-window.md)).
- [x] **DIAG-52 — Check the installed plug-in, not a copy below it.** 25
  December 2026
  ([Convolver Doctor](docs/use/report-a-problem.md#convolver-doctor)).
- [x] **ROBUST-36 — Protect personal preferences in the VST3 and Audio
  Unit window tests.** 25 December 2026.
- [x] **ROBUST-33 — Remove redundant plug-in state, helpers and test setup.**
  25 December 2026.
- [x] **ROBUST-34 — Remove redundant setup and checks from native and
  plug-in tests.** 25 December 2026.
- [x] **ROBUST-32 — Remove unused data and forwarding functions in the
  portable implementation.** 25 December 2026
  ([components](docs/develop/architecture.md#components-and-source-of-truth)).
- [x] **ROBUST-29 — Fail checks that miss the expected result.** 25 December 2026
  ([native tests](docs/develop/testing.md#native-production-tests)).
- [x] **CI-138 — Parallelize `check_format.py` and avoid per-file re-checks on
  dirty trees.** 25 December 2026, PR #843.
- [x] **TEST-18 — Compile sanitizer Debug builds with `-O1`.** 25 December 2026, PR #838
  ([build guide](docs/develop/build.md#sanitizer-build-for-changes)).
- [x] **ROBUST-37 — Defer the memory diagnostic to the caller when analysis
  runs out of memory.** 25 December 2026
  ([response worker](portable/response_worker.cpp)).
- [x] **ROBUST-31 — Recheck each list entry before decoding or skipping it.**
  25 December 2026 ([configuration lists](docs/use/plugin-filters.md#configuration-lists)).
- [x] **ROBUST-27 — Protect local files during site builds and workspace
  cleanup.** 25 December 2026
  ([site builder](scripts/build_user_site.py),
  [workspace cleanup](scripts/maintenance/workspace.sh)).
- [x] **ROBUST-30 — Recover LV2 worker replies the host refuses.**
  25 December 2026 ([LV2 tests](docs/develop/plugin-testing.md#lv2-tests)).
- [x] **TEST-17 — Reuse fixtures and in-process fakes across four Python
  test suites.** 25 December 2026, PR #841.
- [x] **TEST-11 — Audit regression coverage and remove duplicate test work.** 25 December 2026, PR #811 ([test audit](docs/archive/reviews/2026-12-25-test-audit.md)).
- [x] **TEST-14 — Reuse a Git fixture per worker in `maintenance_tests.py`.**
  25 December 2026, PR #839.
- [x] **ROBUST-28 — Install the checked Mac candidates.** 25 December 2026
  ([release walkthrough](docs/develop/host-testing.md#smoke-test-for-a-release)).
- [x] **CI-137 — Fuzz campaigns stopped by ASan's own memory.** 25 December
  2026, PR #837 ([fuzzing](docs/develop/testing.md#fuzz-smoke-tests-and-longer-campaigns)).
- [x] **CI-136 — Reuse a built Ardour across sessions.** 25 December 2026
  ([Ardour, headless](docs/develop/plugin-testing.md#ardour-headless)).
- [x] **CI-134 — Compile the Windows CI builds through ccache.** 25 December
  2026 ([compiler cache](docs/develop/ci.md#compiler-cache)).
- [x] **CI-135 — Bounded local builds and clang-tidy on changed sources.**
  25 December 2026
  ([sanitizer build](docs/develop/build.md#sanitizer-build-for-changes)).
- [x] **CI-124 — Skip the other guides when image references are unchanged.**
  25 December 2026, PR #806 ([CI triggers](docs/develop/ci.md#documentation-only-pull-requests)).
- [x] **HOST-30 — Write Mac smoke messages with Bash builtins.**
  25 December 2026, PR #809 ([Mac smoke test](docs/develop/host-testing.md#smoke-test-for-a-release)).
- [x] **HOST-29 — Wake the REAPER check when its child exits.**
  25 December 2026, PR #808 ([REAPER checks](docs/develop/host-testing.md#reaper-from-one-command)).
- [x] **TEST-10 — Run synthetic repository checks in the test process.**
  25 December 2026, PR #807 ([repository checks](docs/develop/workflow.md#automated-checks)).
- [x] **CI-125 — Check open pull requests in one GitHub CLI call.**
  25 December 2026 ([review workflow](docs/develop/workflow.md#merging-and-afterwards)).
- [x] **TEST-12 — Find and fix the root causes of CI's intermittent
  failures.** 25 December 2026
  ([record](docs/archive/reviews/2026-12-25-flake-hunt.md)).
- [x] **CI-131 — Faster setup and rebuilds in cloud sessions.** 25 December
  2026 ([faster rebuilds](docs/develop/build.md#faster-rebuilds)).
- [x] **CI-130 — Check only what a commit affects before a push.** 25 December
  2026 ([while working](docs/develop/workflow.md#while-working)).
- [x] **DOC-106 — Neutralise the pages that named proprietary convolution
  products.** 24 December 2026, PR #805 ([rules](AGENTS.md#rules)).
- [x] **DOC-105 — Add jrp's diagnosis, lifetime, connected-feature,
  focused-change and neutrality rules to the agent guidance.** 24 December
  2026, PR #805 ([rules](AGENTS.md#rules)).
- [x] **PLUG-115 — Escape puts a Mac setting back.** 24 December 2026,
  PR #804 ([window tests](docs/develop/plugin-testing.md)).
- [x] **AU-28 — A window the host cannot resize opens on the screen.**
  24 December 2026: GarageBand 10.4.15 opened 1.4.80's window at its first
  size, wholly on the screen, after a window as large as the screen in REAPER
  ([record](docs/archive/reviews/2026-12-24-release-evidence-1.4.80.md#host-smoke-test)).
- [x] **DIAG-51 — Convolver Doctor.** 24 December 2026, PR #799
  ([Convolver Doctor](docs/use/report-a-problem.md#convolver-doctor)).
- [x] **PLUG-123 — Response's curve labels are readable.**
  24 December 2026
  ([the plug-in window](docs/use/plugin-window.md)).
- [x] **PLUG-122 — Response's finding agrees with its plot.**
  24 December 2026
  ([the plug-in window](docs/use/plugin-window.md)).
- [x] **PLUG-120 — A remembered size leaves room for the host's frame.**
  24 December 2026
  ([plug-in contract](docs/develop/plugin-contract.md#format-notes)).
- [x] **AU-27 — The out-of-process Audio Unit test checks the content.**
  24 December 2026
  ([plug-in testing](docs/develop/plugin-testing.md#audio-unit-tests)).
- [x] **REL-58 — Separate answers for what the evidence needs.**
  24 December 2026 ([#795](https://github.com/jrp2014/convolver/pull/795),
  [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release)).
- [x] **REL-57 — Smoke evidence names the candidate that played.**
  24 December 2026 ([#795](https://github.com/jrp2014/convolver/pull/795),
  [release evidence](docs/develop/releasing.md#drafting-the-release-evidence)).
- [x] **REL-56 — Both Windows packages on one computer.** 23 December
  2026, PR #789 ([candidates](docs/develop/releasing.md#candidates)).
- [x] **HOST-27 — The 64-bit VSTHost in CI.** 23 December 2026, PR #789
  ([VST3 tests](docs/develop/plugin-testing.md#vst3-tests)).
- [x] **DIAG-50 — Which file and architecture a log session ran.**
  23 December 2026, PR #789
  ([the Convolver log](docs/use/plugin-status.md#the-convolver-log)).
- [x] **HOST-28 — Move repeatable walkthrough checks into CI.**
  23 December 2026 ([#790](https://github.com/jrp2014/convolver/pull/790), [host testing](docs/develop/host-testing.md#smoke-test-for-a-release)).
- [x] **REL-55 — Keep the working version when a Windows upgrade fails.**
  24 December 2026, PR #792
  ([upgrading on Windows](docs/use/install.md#upgrading-on-windows)).
- [x] **PLUG-117 — Four kinds of change, each with its own effect.**
  24 December 2026, PR #793
  ([plug-in contract](docs/develop/plugin-contract.md#format-notes)).
- [x] **PLUG-116 — A top line that does not move.** 24 December 2026, PR #793
  ([plug-in contract](docs/develop/plugin-contract.md#format-notes)).
- [x] **AU-26 — Audio Unit window at its own size in GarageBand.** 23
  December 2026, PR #785. The 1.4.68 Mac smoke found GarageBand opening
  the window at 1123 by 162 points, only the top line showing; the next
  candidate's Mac smoke confirms the fix in GarageBand
  ([plug-in contract](docs/develop/plugin-contract.md)).
- [x] **REL-54 — Finish a Windows upgrade when the old uninstaller is held.**
  23 December 2026, PR #786 ([upgrading on Windows](docs/use/install.md#upgrading-on-windows)).
- [x] **VST3-52 — Show the Windows status word whole after it changes.**
  23 December 2026, PR #787
  ([VST3 tests](docs/develop/plugin-testing.md#vst3-tests)).
- [x] **VST3-51 — Let go of the UI Automation elements of a closed window.**
  23 December 2026, PR #783
  ([screen readers](plugins/vst3/editor_win_access.cpp)).
- [x] **VST3-50 — Count the UI Automation elements' references atomically.**
  22 December 2026, PR #783
  ([screen readers](plugins/vst3/editor_win_access.cpp)).
- [x] **TEST-6 — Report a slow start of the Windows window test's listener.**
  22 December 2026, PR #783: the listener's thread is stopped and joined
  when the start fails, and the message names the operation and the elapsed
  time ([window test](tests/vst3/editor_win_tests.cpp)).
- [x] **HOST-26 — Streamline the release smoke and host walkthrough.**
  22 December 2026, PR #784 ([host testing](docs/develop/host-testing.md#smoke-test-for-a-release)).
- [x] **PLUG-113 — A speaker's level bar empty with "no audio yet".**
  22 December 2026, PR #781 ([window](docs/use/plugin-window.md)).
- [x] **PLUG-111 — Make Plot options a pull-down menu.** 22 December 2026,
  PR #781 ([window](docs/use/plugin-window.md)).
- [x] **HOST-25 — Test the newest Ardour, without old releases' workarounds.**
  22 December 2026, PR #778 ([Ardour, headless](docs/develop/plugin-testing.md#ardour-headless)).
- [x] **ROBUST-26 — End the stream player however soon its input ends.**
  22 December 2026, PR #779: the control thread waits on a stop pipe as
  well as the socket, as a missed `shutdown()` left it blocked on macOS
  ([stream pump](portable/stream_main.cpp)).
- [x] **PLUG-108 — Open the Windows window at the height it then shows
  (low priority).** 21 December 2026, PR #772, by PLUG-110: every window
  opens at the size the user last gave one, or 560 × 640, whatever it
  shows, and never asks the host for another height
  ([window](docs/use/plugin-window.md#opening-the-window)).
- [x] **PLUG-109 — Make Technical details scrolling visible and keep the
  expanded window on screen.** 21 December 2026, PR #768
  ([window](docs/use/plugin-window.md#opening-the-window)).
- [x] **DOC-104 — Document VST3 project saves in Carla 2.5.10.**
  21 December 2026
  ([host and JUCE comparisons](docs/archive/test-results/2026-12-19-carla-vst3-save/README.md)).
- [x] **VST3-43 — Log a refused block size while active.** 21 December
  2026, PR #776 ([plug-in contract](docs/develop/plugin-contract.md#vst3-setup-and-transport-host-24)).
- [x] **DIAG-49 — Say whose commit the Software line names.** 21 December
  2026, PR #776 ([supporting libraries](docs/develop/build.md#supporting-libraries)).
- [x] **VST3-45 — PreSonus gain reduction for the VST3 plug-in.**
  21 December 2026, PR #765 ([plug-in contract](docs/develop/plugin-contract.md#settings)).
- [x] **DOC-103 — Tidy the repository for newcomers.** 21 December 2026
  ([repository layout](CONTRIBUTING.md#repository-layout)).
