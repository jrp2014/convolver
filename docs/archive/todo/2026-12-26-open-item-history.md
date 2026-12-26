<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Open TODO items as written before DOC-107

DOC-107 (26 December 2026) shortened these open items, moved some of them to
[deferred items](../../project/deferred.md) and closed others whose remaining
checks are now in [Status](../../project/status.md#checks-left-before-publication).
Their earlier text is kept here exactly as it stood at `6d7c637d` (1.4.103);
only relative links are adjusted, so they resolve from this folder. Use
[TODO](../../../TODO.md) for open work and the
[current documentation](../../README.md) for how Convolver behaves now.

## User experience and distribution

- [ ] **REL-3 — Independent walkthrough of an exact preview.** Someone who
  wrote neither the code nor the guides follows the REL-2 journeys on their own
  machine with the newest package published when they start, using only its
  documentation. **Done when** the record gives the tester, release tag,
  package filename and SHA-256, system and host,
  and for each step whether it worked, where they hesitated and what needed
  help; and each finding has fixed the guides or the product, with the
  affected steps repeated.
- [ ] **REL-4 — Make Convolver findable.** The
  [steps after publishing](../../develop/releasing.md#after-publishing-make-it-findable):
  the listings after each release, and the community posts and the LV2 list
  proposal once, linking the README rather than a release.
- [ ] **REL-42 — Decide Windows signing and Linux packaging.** The
  releases ship unsigned Windows installers, so Windows shows a SmartScreen
  warning, and a Linux ZIP whose plug-ins are copied by hand; jrp's decision
  of 26 November 2026 covered 1.0 only
  ([decisions](../../project/decisions.md#releases)). The options found so
  far are in the [earlier text](2026-12-12-open-item-history.md).
  **Done when** jrp has chosen for each platform, recorded as a decision
  with any build work filed as its own item, or both are out of scope until
  users ask.
- [ ] **REL-59 — Put the previous version back when a Windows upgrade
  fails.** REL-55's checks stop an upgrade before anything changes while a
  file is in use or a drive lacks room, but a failure after the previous
  version is removed (a file opened after the check, a virus scanner, a
  power cut) still leaves none. A tested C++ helper could move the new
  version in and the previous one back on any failure; the
  [stage-and-swap design](https://github.com/jrp2014/convolver/pull/792)
  in REL-55's pull request (commit 79b9073) is a starting point. Do with
  it: the new installer removes the previous version's files itself, from
  the list it already gives the check, instead of running the previous
  uninstaller. REL-54's retry and rename and the check's `--movable` exist
  only because that uninstaller runs from its own folder, so they should
  then go. Deferred by jrp on 24 December 2026. **Done when** a Windows upgrade that fails at
  any step leaves the previous version installed and working, shown on the
  clean machines with a file refused after the previous version was moved
  aside.
- [ ] **HOST-1 — Named host matrix.** REAPER and Audacity on jrp's Mac
  ([checks left](../../project/status.md#checks-left-before-publication) 1 to
  4), with REAPER step 9's check that a file chosen in the window adds no
  undo entry (from VST3-17), then Windows hosts. On 1.2.19, 13 December
  2026 ([record](../reviews/2026-12-13-mac-todo-session.md)), the file choice added no undo entry, steps 12 and
  13 passed in that order, and Audacity's five exports matched the CLI.
  **Remains:** listening by a person, REAPER's *Edit › Undo* after a Gain
  drag (⌘Z in the FX window did not undo it), check 3's guided journeys,
  then Windows hosts. **Done when** each check
  passes or jrp narrows it, recorded as
  [every report](../../develop/host-testing.md#every-report) asks.
- [ ] **HOST-2 — Additional formats.** CLAP, only on request. The October
  comparison found no extra target DAW. On 21 December 2026 jrp asked what it would
  need; the [CLAP plan](../../project/plans/2026-12-21-clap-adapter.md) gives
  the reuse, six steps, the risks and [his decisions](../../project/plans/2026-12-21-clap-adapter.md#jrps-decisions)
  (draft adapter: #766). **Worth doing when** EDGE-2 and EDGE-4 are done
  and it is to be carried through the windows, packages and REAPER checks.
  **Done when** a CLAP plug-in passes the PLUG-2 harness, the lifecycle
  tests and clap-validator, ships in the macOS and Windows packages, and
  passes REAPER checks on macOS and Windows.
- [ ] **HOST-3 — Windows Media Foundation transform (parked).** Name the
  target users first; for system-wide correction the Equalizer APO export
  is cheaper ([plan](../../project/plans/2026-10-21-media-foundation-transform.md)).
- [ ] **HOST-4 — System-wide filtering through Equalizer APO.** The manual
  check on a real Windows device in the
  [guide](../../develop/testing.md#equalizer-apo-export-tests). **Done when**
  its result is recorded there.
- [ ] **HOST-13 — More of the REAPER checks from one command.** What
  HOST-11's [script](../../develop/host-testing.md#reaper-from-one-command)
  does not cover yet: the other packaged presets, a refused preset with
  Latency and the filter kept, the wrong host rate, a Latency change with
  its render in time, and the Audio Unit in REAPER. **Worth doing when** a
  REAPER finding comes from one of them, or before a release whose changes
  touch them; one addition per run on jrp's Mac.
- [ ] **HOST-17 — Host checks from what reverb users report.**
  `native.journeys` ([native production tests](../../develop/testing.md#native-production-tests))
  checks the output of all five difficulties through the layer every format
  shares, and `--small-blocks` times callbacks at 64 and 128 frames while a
  30 s filter loads ([load timing](../../develop/load-timing.md)); no defect
  was found, and since 12 December 2026 (PR #636) `boosting_impulse` holds
  a boosting filter's worst full-scale input within full scale at the
  Manual gain the window recommends and in Clip-safe. Callback deadlines
  while a full-history 30 s filter plays at 64 and 128 frames passed on
  jrp's Mac (1.3.9, 13 December 2026,
  [record](../reviews/2026-12-13-mac-todo-session.md#part-5-load-timing-and-the-restore-benchmark)): both formats
  qualified, no callback was late, and the longest call took 0.17 ms; the
  reset that was slow on CI's virtual machine took 0.05 ms there.
  **Remains:** a host's exported tail. **Done when** each is tested
  automatically or recorded from a host as
  [every report](../../develop/host-testing.md#every-report) asks, with an
  item for each defect found.
- [ ] **HOST-20 — Convolver as a JACK client.** A program that plays a
  filter as its own JACK client, without a plug-in host: ports named and
  counted from the filter, its latency told to JACK on the right ports, a
  configuration list chosen by JACK's rate, the file read again when it
  changes, and a refused filter explained. Today Jalv hosting the LV2
  plug-in does this, short of the latency
  ([Jalv and Carla](../../develop/host-testing.md#jalv-and-carla)). Control
  from other programs belongs to EDGE-21, not to a socket of its own. **Done when** a
  render through `jackd`'s dummy driver matches the command-line tool
  within 1e-5 in CI, and JACK reports the latency. Needs jrp's decision on
  the program and its packaging, which HOST-21 shares.
- [ ] **HOST-21 — A PipeWire virtual device.** A program that adds a
  PipeWire sink with the filter's channel positions, as PipeWire's
  `filter-chain` does with the LV2 plug-in and
  `convolver --pipewire-config`'s configuration, but without editing
  PipeWire's configuration or restarting it, and with the status and the
  file it plays visible. **Done when** a render through a virtual sink
  matches the command-line tool within 1e-5 and a rate change chooses a
  list's entry, tested in CI.
- [ ] **HOST-22 — Playing through ALSA alone.** For a dedicated
  installation without JACK or PipeWire (a music server, say). Deferred
  until a user with such an installation asks; until then, PipeWire's
  `filter-chain` covers Linux desktops. **Done when** that user's
  installation plays a filter and the result is recorded.
- [ ] **DIAG-9 — Numbers in the user's locale.** Low priority. **Done when**
  the window shows numbers in the system locale from one formatting path,
  Status and the log stay plain, and a test covers other separators.

## Plug-ins: VST3, LV2 and AU

- [ ] **PLUG-20 — The VST logo in the window (optional).** **Done when**
  the macOS window shows the logo and notice without crowding the settings,
  and its tests cover it ([trademarks](../../../packaging/trademarks/README.md)).
- [ ] **PLUG-25 — Say which rate the host plays at.** **Remains:**
  whether the window marks a host rate as not yet confirmed (since PLUG-27
  a chosen file waits instead; a placeholder-rate match and restored state
  are still judged against it). **Done when** jrp has decided and, if he
  wants it, the marking is shown and its message tests cover it.
- [ ] **PLUG-43 — Hold a refused filter beside the one that plays.** Since
  PLUG-42 a refusal is final: a later start whose settings suit the refused
  filter keeps the playing one (jrp, 21 November 2026). Holding the refused
  filter to replace it at such a start keeps two filters in memory and adds
  a state. **Needs** a user asking for it; jrp then decides. **Done when**
  he has decided and, if he wants it, the contract and adapter tests cover
  it.
- [ ] **PLUG-88 — Whether VST3 could be a single component.** The last
  open follow-up of the
  [PLUG-83 review](../../project/plans/2026-12-06-plug-83-host-state-review.md#8-vst3s-processor-and-controller):
  which hosts accept a single-component VST3, what happens to 1.0 projects
  that saved a controller class and its state, and how JUCE's VST3 wrapper
  pairs its halves. **Done when** jrp has the report and has decided, and
  the plan is archived; a plug-in identity or saved state changes only by
  his decision.
- [ ] **PLUG-102 — Today's window in the Option E layout.** Step 1 of the
  [filter banks plan](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery),
  after PLUG-101: both windows rebuilt to the agreed layout with today's
  functionality only (Choose Filter, name and Status on one line, problems
  in the agreed form, the filter described, each output's speaker, route
  and level, playback with today's controls, Technical details), nothing
  removed and no bank or display feature yet; kept lean (the plan's
  decision 25). Both windows and their tests are rebuilt (#675). The 1.4.31 smoke test
  gave the macOS window its first look in REAPER and GarageBand
  ([findings](../reviews/2026-12-20-release-evidence-1.4.31.md#host-smoke-test)):
  the crossover's outputs named as surround speakers, host bypass leaving
  the badge at Active, the Mismatch box's rates and Technical details below
  the window's bottom with no scroll cue, the rate under the warning read
  as the host's, a faint Auto (Estimated) Gain figure, and a Reset Peaks
  button whose name does not say what it clears (Processing time too).
  The 1.4.53 smoke test (21 December 2026) found the first four fixed in
  REAPER and GarageBand
  ([findings](../reviews/2026-12-21-release-evidence-1.4.53.md#host-smoke-test)),
  and the [1.4.53 Mac and Windows checks](../reviews/2026-12-21-window-check-1.4.53.md)
  found that Clear Peaks restarts the measurement and that Technical
  details lacked a scroll cue on macOS (fixed in #768). **Remains:** the
  host checks, which are PLUG-110's one pass of the
  [window steps](../../develop/host-testing.md#the-window-in-a-host)
  (scroll cue, keyboard, screen readers, Response's controls and the Dark
  pictures included), and the
  [newcomer's walkthrough](../../develop/host-testing.md#a-newcomers-walkthrough-of-the-window).
  The keyboard and screen reader faults found on 1.4.53 are VST3-33,
  VST3-47 and VST3-48. The
  walkthrough runs on the first release with PLUG-119, so that the
  newcomer meets the simpler first use (jrp, 23 December 2026). **Done when** both
  windows follow the agreed layout at its sizes, with their tests,
  accessible names, the keyboard order, Light and Dark screenshots checked against
  [the agreed design](../test-results/2026-12-19-option-e-design/README.md),
  host checks in REAPER and GarageBand (VoiceOver included), a Windows
  tester's check and a usability walkthrough with a listener new to
  Convolver, without coaching.
- [ ] **PLUG-99 — Make the two diagnostic buttons a little smaller on
  macOS.** In the Technical details row, try one size smaller for the text
  and padding of Copy Diagnostics and Show Log in Finder. Leave the
  disclosure and its label as they are. **Done when** Choose Filter stands
  out, both buttons remain easy to read and click, and keyboard focus and
  VoiceOver still work in REAPER (VST3) and GarageBand (Audio Unit). Check
  both appearances and the Copied confirmation.
- [ ] **PLUG-110 — Keep the plug-in window's frame stable.** Once
  opened, the window changes size only when the user or the host resizes
  it; what it shows never changes its outside dimensions (jrp, 21 December
  2026). From the top: the top line (Choose Filter, the filter's name, the
  status and Bypass), the filter's description, the workspace bar, a
  problem when there is one, with a line under it, then the workspace,
  which takes the height left and scrolls inside it, and playback (Gain,
  Gain mode, Mix and Latency) at the bottom at a fixed height. A problem
  keeps its headline and what still plays in view; its explanation gives
  up height to the workspace, down to a few lines, and scrolls. Replaces
  the automatic growth in the
  [layout policy](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy),
  with the content-driven host resize requests, the screen-room limit for
  Technical details and the height a refused request left. Shared C++
  decides the arrangement; each system measures and draws its controls.
  Built, with the test, in #772. **Remains:** jrp's one pass of the
  [window steps](../../develop/host-testing.md#the-window-in-a-host), which
  also closes PLUG-76 and PLUG-102's host checks. **Done when** a test on
  macOS (VST3 and Audio Unit) and on Windows loads filters, refuses files,
  changes workspaces, opens the disclosures and changes Gain mode, and the window's frame and every playback control
  stay where they were; and jrp has used it in REAPER, GarageBand and a
  Windows host at a laptop, a desktop and an ultrawide size.
- [ ] **PLUG-114 — Shift+Page Down keeps the selection in Technical
  details.** Pressing Shift with Page Down in Technical details drops the
  text selection instead of extending it. Minor; noticed during #772
  (22 December 2026). **Done when** Shift with Page Down and Page Up
  extend the selection there on macOS and Windows.
- [ ] **LV2-12 — Mismatch on the LV2 status port.** The port's values
  (Running, No filter, Load failed, Loading, Fault) come from before
  DIAG-28's Mismatch, so a kept LV2 filter that does not suit the
  instance's fixed rate or ports shows Load failed on the port while the
  log says it is kept and saved (PLUG-86). A sixth value changes the port's
  range and labels in the plug-in's description, which hosts show.
  **Done when** jrp has decided and, if he wants it, the port shows
  Mismatch, `lv2lint` and the LV2 tests pass, and the
  [LV2 port table](../../use/plugin-lv2.md#lv2-ports) says so.
- [ ] **LV2-3 — Named layouts.** **Done when** each PLUG-4 named layout has
  an LV2 URI checked by `lv2lint` and pluginval; only when a host or user
  needs named speakers.
- [ ] **LV2-4 — User guide and host matrix.** The
  [Linux results](../../project/host-compatibility.md#linux-hosts) include
  Qtractor 1.5.11 in an Ubuntu virtual machine, where the LV2 filter played
  before and after reopening without the files.
  **Remains:** a person using the Jalv and Carla windows on a Linux
  desktop, REAPER on Linux and PipeWire on a desktop with a real sound
  card. **Done when** those results are recorded in the matrix.
- [ ] **LV2-6 — Editor report and UI (optional).** The report on the notify
  port, then an LV2 UI reusing the macOS and Windows views; only if Linux
  users need it.
- [ ] **AU-4 — User guide and host matrix.** GarageBand, checks 5 and 8 in
  [checks left](../../project/status.md#checks-left-before-publication);
  other hosts on request. **Done when** they pass or jrp narrows them.
- [ ] **AU-6 — Editor window.** VoiceOver (check 5); the host's
  responsiveness while a long chosen filter loads; a host that runs the unit
  out of process (REAPER, or Rosetta); and from the 1 November redesign, in
  GarageBand, the typed boxes, a light rendering, a manual Mix drag and
  listening to the Latency gap. On 1.2.19, 13 December 2026
  ([record](../reviews/2026-12-13-mac-todo-session.md)): typed boxes and both appearances worked, a simulated Mix
  drag did not move Mix, and VoiceOver's speech followed another window, so
  that check was not done. On 1.4.53, [W9](../reviews/2026-12-21-window-check-1.4.53.md#mac)
  reached the Audio Unit with Tab and VoiceOver, including both labelled
  boxes and the slider values. The manual drag and listening remain.
  **Done when** VoiceOver passes or jrp
  narrows it, and the rest are recorded.
- [ ] **PLUG-76 — Choose Filter under the filter's facts, messages only when
  there is something to say.** Built in PR #421
  ([decision](../../project/decisions.md#plug-in-behaviour);
  [Convolver's window](../../use/plugin-window.md)). The stable frame
  (PLUG-110) replaced its layout: the window no longer asks the host for
  room, and a refusal takes height from the workspace. The bypass messages
  are tested on both systems, and on 1.2.19 REAPER and GarageBand kept the
  name and Choose Filter in place and recovered from the menu
  ([record](../reviews/2026-12-13-mac-todo-session.md)).
  **Done when** step 2 of the
  [window steps](../../develop/host-testing.md#steps-in-every-host), a
  refusal and a recovery from the keyboard, passes in REAPER, GarageBand
  and on Windows in PLUG-110's pass.
- [ ] **VST3-46 — The gain reduction meter in Studio One.** VST3-45 offers
  PreSonus's `IGainReductionInfo`, checked only by `vst3.adapter`'s
  `gain_reduction_meter`. **Done when** Studio One shows Clip-safe's cut
  and a Manual cut on its gain reduction meter, and none for a boost or
  bypassed, or the
  [contract](../../develop/plugin-contract.md#settings) says what it
  shows instead.

## FFmpeg integration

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
  ([compatibility](../../use/other-programs.md)). The other direction counts
  too (external review, 4 December 2026): one Audiolense or JRiver user's
  own `.cfg`, rendered by Convolver and compared with the channel routing
  its owner expects, shows whether the two programs agree.
- [ ] **CFG-2 — Configurations from and for other programs.** Import
  Equalizer APO, CamillaDSP and BruteFIR configurations, export to
  CamillaDSP, each refusing what it cannot represent; after CFG-1. For
  BruteFIR, first the configurations that translate faithfully into
  Convolver's routing (jrp, 12 December 2026).
- [ ] **CFG-4 — Consider a structured configuration format.** Think
  about YAML or another structured format for configurations, beside or in
  place of the `.cfg` text format (jrp, 6 December 2026). Any choice must
  keep reading existing `.cfg` files and lists unchanged, since Roon,
  JRiver and Audiolense use them
  ([configuration files](../../use/configuration.md)), stay within the
  UTF-8-only decision for configurations
  ([decisions](../../project/decisions.md#configuration-and-sound)), and
  needs jrp's decision before any syntax changes. After 1.0. **Done when**
  jrp has chosen whether to add one, and which, from a short comparison of
  the candidates against the current format.
- [ ] **IO-1 — Large files.** **Done when** each container's 4 GiB boundary
  and pipes beyond it have a test; only for a defect or a user need.
- [ ] **IO-2 — Offline IR resampling.** The documented route for an IR at
  one rate and a host at another is done
  ([a filter for another sample rate](../../use/configuration.md#a-filter-for-another-sample-rate),
  7 December 2026). **Remains:** whether Convolver resamples, jrp's
  decision ([edges plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#1-a-filter-for-every-sample-rate)).
  If approved, verify an offline converter against reference
  signals, then add file output and document how to select the converted IR.
  **Done when** he has decided and any conversion is an explicit operation
  that writes a separate IR at a chosen rate. Check gain, delay, length
  and metadata when converting 44.1 and 96 kHz IRs to 48 kHz, including alias
  rejection when downsampling.
  Playback still refuses a rate mismatch by default. Effort M if approved.

## VST3 SDK features not yet used

- [ ] **VST3-2 — Switch filters from the host without an editor.** A
  program list (`IUnitInfo`, `IProgramListData`) over a filter bank's
  filters (EDGE-4, rank 1 since 12 December 2026), switched with the
  usual crossfade; a configuration list's entries still follow the format
  and are not programs. Named Filter Bank, over the Filter Slot parameter
  (jrp, 12 December 2026;
  [design](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#which-slot-plays-one-record),
  step 4).
- [ ] **VST3-5 — Progress for slow filter preparation.** `IProgress` or a
  worker. **Worth doing when** the load-timing tests, run with 60 s or large
  96 kHz multichannel filters, show `setState` holding a host's thread over
  its limit: preparing those took up to 0.2 s on shared machines
  ([measurements](../../develop/fft-measurements.md#supported-workloads)).
- [ ] **VST3-6 — Replacing the old VST2 plug-in.** Only with a migration
  requirement: declare `'Conv'` as compatible and convert old state and
  Gain's mapping.
- [ ] **VST3-11 — Editor window on macOS.** The window's steps in REAPER and
  Audacity, keyboard isolation and VoiceOver (checks 1 and 4). Recorded on
  1.2.19, 13 December 2026 ([record](../reviews/2026-12-13-mac-todo-session.md)): both hosts' window steps, with
  a Space typed in the Gain box going into the box while REAPER played on.
  [W3 and W5–W7 on 1.4.53](../reviews/2026-12-21-window-check-1.4.53.md#mac)
  recorded one REAPER undo after a Gain drag via ReaScript, the restored
  peak and VoiceOver's control names. **Remains:** listen after *Edit ›
  Undo*, recheck Space (VST3-47) and verify that VoiceOver announces
  refusal once without moving focus and confirms a copy. **Done when**
  they pass or jrp narrows them.
- [ ] **VST3-12 — Editor window on Windows.** The scripted
  [1.4.53 checks](../reviews/2026-12-21-window-check-1.4.53.md#windows)
  reached REAPER and Audacity, including Tab, tooltips, trackbar clicks
  and Narrator in REAPER. **Done when** a tester has used it in REAPER
  ([steps](../../develop/host-testing.md#the-windows-window-in-a-host)),
  another Windows host and a screen reader, and the release notes drop
  the limitation.
- [ ] **VST3-47 — Keep keys with the focused control in REAPER.** On 1.4.53 in REAPER 7.86, Space started playback on Technical
  details and Copy Diagnostics on macOS. On Windows Return left Gain
  pending and Escape closed the window and applied the edit. Switching
  keyboard routing on and back off [isolated the Windows dependency](../reviews/2026-12-21-window-check-1.4.53.md#reaper-keyboard-routing-on-windows).
  The view now keeps a key the focused control uses (`onKeyDown`), and
  on Windows a box asks for Return and Escape (`WM_GETDLGCODE`) and no
  longer sets what was typed when the window closes; `vst3.editor`
  (`host_keys()`) checks both systems
  ([contract](../../develop/plugin-contract.md)). What remains is jrp's
  recheck of [window steps](../../develop/host-testing.md#steps-in-every-host)
  4 and 5 in REAPER, with keyboard routing off, in the next release's
  smoke test. **Done when** Q4 and Q5 pass there without taking
  shortcuts elsewhere, or a verified workaround covers any key REAPER
  still keeps.
- [ ] **VST3-48 — Announce a new refusal once with Narrator.** In
  [N7 on 1.4.53](../reviews/2026-12-21-window-check-1.4.53.md#windows),
  neither fresh refusal appeared automatically in Speech Recap. Moving
  to the message exposed the details. Opening a file made the window take
  the new report for its first, which it shows without an announcement,
  and its announcements were live regions set through MSAA, which
  Narrator does not take up. It now announces a refusal of a file it
  opened, as a UI Automation notification, which `vst3.editor` hears once
  for a new refusal, not again for the same one, and again after a
  recovery, without the focus moving. What remains jrp's [Windows step 3](../../develop/host-testing.md#the-windows-window-in-a-host)
  (P3) in the next release's smoke test. **Done when** a
  new refusal is announced once there without taking focus, an unchanged
  message stays quiet and clearing with Echo allows the next refusal to be
  announced.
- [ ] **VST3-49 — Keep the Mac window test's Tab check on macOS 27.**
  vst3.yml fails when `vst3.editor`'s Tab check (`tab_reveals()` in
  `tests/vst3/editor_tests.mm`) had to move the focus itself ("moved by
  the test"). It passes on CI's macOS 26.7, but macOS 27 acts on Tab only
  in the active window, and the test's window is not active: on jrp's Mac
  20 of 80 stops moved with Keyboard navigation off and 68 with it on,
  none with the window activated ([#772](https://github.com/jrp2014/convolver/pull/772)).
  Activating the test's window is the likely fix; jrp has preferred tests
  that do not take the desktop's focus, so weigh activating it only for
  the Tab check, or accepting the test's own moves on macOS 27 with
  window step 5 as the check of Tab. **Done when** vst3.yml passes on a
  macOS 27 runner and still shows that Tab reaches every control.
- [ ] **VST3-33 — The Windows window level with macOS.** In
  [N7 on 1.4.53](../reviews/2026-12-21-window-check-1.4.53.md#windows)
  Narrator gave 48% for −12 dB and omitted “wet” for Mix: it read the
  trackbars' own UI Automation element, which gives their position, and
  not the value given through MSAA. Each trackbar now has an element of
  its own, a slider whose Value is its setting, which `vst3.editor`
  reads. Check in Windows step 3 (P3) that Narrator says the dB and % wet on focus and on
  changes, and whether repeated entries in Speech Recap are spoken twice.
  Still to check with a person are focus, tooltips, trackbar clicks
  and both Narrator and NVDA ([Windows step 3](../../develop/host-testing.md#the-windows-window-in-a-host)).
  Other differences from the 28 November 2026 parity check include
  no tooltips on Reload, Reload When the File Changes or the recent files
  (Win32 menus take none); Cause and Fix as plain lines (needs a rich edit
  control); a dot or ring, not a symbol, for each status; no document
  symbol before the name. **Done when** each is fixed or jrp accepts it;
  host testing stays with VST3-12.
- [ ] **VST3-13 — Editor window on Linux.** A VSTGUI window driven by the
  host's `IRunLoop`, when Linux VST3 users ask
  ([windows plan](../../project/plans/2026-11-10-windows-linux-plugin-windows.md)).

## FFT libraries and performance

- [ ] **PERF-80 — Choose partitions by matrix density.** Compare the current
  layout with one costed by active routes, shared input transforms and
  outputs ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#sound-aware-and-platform-aware-optimisation)).
  Measure the current layout, then test a candidate with the same filters
  and shared inputs. Vary the active pairs (8, 16, 32, 64) in an 8×8 matrix at
  48 kHz with 65,536 taps and 64- and 256-frame callbacks. **Done when** CPU,
  p99 callback time, memory and oracle error show where the choice helps
  or hurts. Keep the current layout unless the measurements justify a change.
  Effort S for the study, M for a planner change if justified.
- [ ] **PERF-2 — Inverse-transform sharing or nonuniform partitions.** The
  non-uniform engine shipped in 0.13.2. **Remains:** of check 9's session,
  listening by a person and projects from 0.12.12 (the 30 s reverb played in
  REAPER and GarageBand, Latency changes recovered and a saved 1024 reopened
  in time on 1.2.19, 13 December 2026, [record](../reviews/2026-12-13-mac-todo-session.md)); and
  the CPU indication beside the Latency menu
  ([measurements](../../develop/fft-measurements.md#the-non-uniform-engine));
  the block sizes were measured on Apple silicon on 29 November 2026 and on
  the x86-64 runners on 1 December 2026, and the largest block is 16,384
  frames since PERF-49.
- [ ] **PERF-29 — A quicker start for long filters in Audacity.** Audacity 4
  prepares the filter afresh at every Play: a 120 s filter adds 0.40 s
  from Play to first sound on jrp's Mac
  ([PERF-22's measurements](../../develop/load-timing.md#a-hosts-playback-start)).
  The restore benchmark on jrp's Mac (1.3.9, 13 December 2026,
  [record](../reviews/2026-12-13-mac-todo-session.md#part-5-load-timing-and-the-restore-benchmark))
  took 52.7 ms for the whole 120 s restore, 31.6 ms of it preparing the
  engine. **Remains:** jrp's choice, since Convolver's part is now about
  an eighth of the 0.40 s measured on 0.19.21: time Play to first sound in
  Audacity again on the current release first; if preparation
  still dominates, share immutable prepared filter data between
  instances in one process (keyed by the coefficients and the settings that
  shape them, with bounded memory, built on PERF-35's and PERF-47's
  sharing) before spreading the transforms over cores (jrp, 27 November
  2026). The design questions and jrp's baseline of 29 November 2026 are
  in the [earlier text](2026-12-12-open-item-history.md).
  Lower priority, and only with a simple design, sketched for jrp first.
  **Done when** the benchmark and jrp's Audacity test show the gain, output
  is bit-identical, and the VST3 adapter and load-timing tests still
  pass.
- [ ] **PERF-17 — Platform audio scheduling in the measurement host.**
  Audio workgroups on macOS and MMCSS on Windows, in the test host only.
- [ ] **PERF-34 — Accumulate in cache-sized tiles.** Tiles of 512 to 1,024
  bins in `accumulate()` (`portable/kernels.inc`) would keep its sums in
  the L1 data cache at large blocks, with the same order of additions.
  Measured on 8 December 2026 (PR #589) on the Linux cloud VM (48 KiB L1
  data cache, AVX2 kernels): tiles of 256 to 2,048 bins were bit-identical
  but gave no consistent gain from 257 to 32,769 bins and were often
  slower; not adopted. **Worth doing when** a measurement on Apple silicon,
  whose L1 data cache is larger, or another CPU shows a gain. **Done
  when** a measured gain, bit-identical output and the kernel divergence
  tests.
- [ ] **PERF-68 — Check the remaining Intel Mac timings.** jrp accepted
  the scheduler on 17 December after the
  [M5 Max comparison](../../develop/fft-measurements.md#m5-max-scheduler-results).
  The [14-job rerun](../../develop/fft-measurements.md#native-windows-arm64-msvc-after-fft-11)
  passed, including native Windows ARM64 MSVC after
  [#691](https://github.com/jrp2014/convolver/pull/691). On MSVC the
  median recurring peak fell 6.23% and p99 fell 9.70%, with mean time
  up 0.03%. Across the original 13 jobs the peak fell 11.83%
  (previously 11.20%) and p99 fell 5.68% (6.00%).
  On hosted Intel Mac PFFFT the short filter mean fell 0.75%, but
  p99 rose 1.70% and the eight-channel mean rose 2.50%. All three
  changed direction across runs.
  **Done when** the 2,048-tap filter's mean and p99 and the eight-channel
  correction's mean have been checked on a quiet Intel Mac with moves
  on and off, and any repeatable increase recorded.

## Loading responsiveness

- [ ] **PERF-75 — Slow macOS loads.** **Remains:** attribute a warm 10 s
  hold over 100 ms. The [repeated trials](../../develop/load-timing.md#later-loads)
  met the limit. **Worth doing when** a qualification records another slow
  VST3 window replacement or Audio Unit restore, or a host pauses.
  **Done when** the stages, caller CPU time and a control distinguish
  runner delays from repeatable work in Convolver, and any excess work
  is removed or kept off the host's thread.

## Edges over other convolvers

- [ ] **EDGE-2 — Show what a filter does.** Steps 5 to 7 of the
  [design](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-filter-display).
  Verify the command-line analysis against a direct DFT, then
  use one display model on macOS and Windows, in that order. Check
  keyboard and screen reader access on both.
  **Done when** `--inspect --response` reports each
  input-to-output pair's impulse response, magnitude, phase, group delay,
  energy decay curves and routing, with text and JSON output checked
  against independent double-precision calculations for a delayed impulse,
  opposite taps, silence, spectral nulls and a routed stereo response. The macOS and
  Windows plug-in windows show the same information graphically, including
  the impulse waveform and frequency response with labelled time,
  frequency and level axes. The displays are accessible and allow
  comparisons between filters, and agree with the text and JSON results,
  silence and spectral nulls included. Individual contributing paths remain
  identifiable where the source information is available (jrp, 12 December
  2026). The installed library API is considered separately after API-1. Effort M.
  **Remains:** the command-line analysis (step 6,
  [`--inspect --response`](../../use/command-line-checks.md#what-a-filter-does)),
  with the decay times that EDGE-27 added, and the displays in both
  windows (steps 7 and 8,
  [Response](../../use/plugin-window.md#what-the-window-shows)) are built,
  and the window resizes from 560 points wide, with no widest, where the
  host allows it, the plot taking the room and prose keeping a readable
  width ([opening the
  window](../../use/plugin-window.md#opening-the-window)). Still open:
  Speakers beside Response where both fit (decision 21); the other
  speakers' annotations a larger window adds; checking each host's
  resizing (for the Audio Unit: zoom, full screen and a host restoring
  its window's size, which the view keeps its own size through outside a
  live resize; out-of-process hosts such as GarageBand; and whether a
  size the view clamped during a drag leaves it out of step with the
  window); the comparison overlay, which needs banks in the window
  (EDGE-4); jrp's VoiceOver check and a Windows tester's Narrator or NVDA
  check.
- [ ] **EDGE-4 — Selectable filter banks, level-matched.** Rank 1 since
  12 December 2026, with VST3-2
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#9-compare-two-filters-level-matched)):
  several treatments of the same audio (such as two room corrections,
  quiet listening, another seat, cinema, and an uncorrected reference that
  keeps the crossover), each with its own sample-rate variants, kept
  separate from configuration lists, which follow the format. Comparing
  two filters is a bank of two, including the previous version when
  Auto-Reload replaces a file
  ([design](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#filter-banks),
  steps 1 to 3, with jrp's decisions of 12 December 2026). **Done when** a
  bank's filters are held and switched from the window, host automation
  and the host's program selection with the crossfade, optionally at
  matched loudness (attenuation only), within the saved-state limit
  together, a host switch landing the same in every render and a project
  reopening as it sounded when saved. Effort M to L. **Remains:** the
  window, host switching (step 4), saved state, automation, blind
  comparison, Clip-safe qualification and a listening check of the
  wait for a new partner. [Preparing matched 30 s pairs](../../develop/fft-measurements.md#preparing-matched-reverbs)
  still needs to meet the load limits. The private processor runs the
  comparison pair continuously and warms a replacement while the current slot plays.
- [ ] **EDGE-5 — Publish the workloads and the evidence.** **Done when**
  the guides state PERF-3's workloads beside open-source convolvers and a
  `docs/use/` page shows a `--compare` null test, with jrp's approval of the
  claims; after PERF-3. jrp (12 December 2026) would include real-world
  comparisons with BruteFIR. Effort S.
- [ ] **EDGE-6 — A reverb's pre-delay, start, length and fades.** **Done
  when** they shape the filter as it loads, match an independent
  computation and leave the output unchanged at their defaults; needs jrp's
  decision on parameter IDs. Effort M.
- [ ] **EDGE-7 — Decay and damping.** Per-band decay reshaping, only after
  EDGE-6 is in use and jrp decides. Effort L.
- [ ] **EDGE-8 — Immersive layouts beyond 8 channels.** **Done when**
  a host opens 7.1.4 and 9.1.6 on a single bus with the intended channels
  in order, and existing stereo and eight-channel projects reopen and
  play unchanged. VST3 and AU now take up to 16 × 16 in adapter tests,
  and LV2 has fixed 12→12 and 16→16 layouts (LV2-16).
  [Host checks](../../project/plans/2026-11-06-edges-over-other-convolvers.md#13-layouts-beyond-8-channels)
  remain open.
- [ ] **EDGE-9 — Delays finer than a sample.** **Done when** an opt-in
  fractional delay is baked into the filter, its cost, bandwidth and error
  stated and tested independently, and the applied delay is shown in
  samples and milliseconds (jrp, 12 December 2026); `.cfg` delays stay
  whole samples. Effort S to M.
- [ ] **EDGE-10 — Sound-aware and platform-aware optimisation.** A
  [catalogue](../../project/plans/2026-11-06-edges-over-other-convolvers.md#sound-aware-and-platform-aware-optimisation),
  investigated one candidate at a time when a measured limitation points at
  it; PERF-3's [measurements](../../develop/fft-measurements.md#supported-workloads)
  found none in the supported workloads, only a full 7.1 matrix at 96 kHz
  beyond them. **Done when** no workload users need is out of reach, or
  each one tried is adopted as its own item or stopped with its numbers.
- [ ] **EDGE-11 — Savings in today's engine.** Idling after the tail is in
  (PR #209). **Remains:** the plan's
  [other candidates](../../project/plans/2026-11-06-edges-over-other-convolvers.md#2-savings-in-todays-engine),
  each only when a workload users need falls short (PERF-3 found only a full
  7.1 matrix at 96 kHz, which the shared-mix candidates target), and Apple
  silicon measurements. **Done when** no workload users need falls short,
  or each one tried is kept or stopped with its numbers, the oracle tests
  passing.
- [ ] **EDGE-12 — Filters larger than the saved-state limit.** **Done
  when** a plug-in saves and restores a filter over 64 MiB through the
  storage jrp chooses, and refuses clearly when it is missing or changed.
  A smaller encoding would help every saved project too: saved state holds
  each impulse as 32-bit floats (twice a 16-bit file's sample data, and
  base64 adds a third in an `.aupreset`), while samples stored at the
  narrowest width that holds them exactly, or losslessly compressed,
  restore bit for bit; a state-format change, so jrp's decision.
  Effort M.
- [ ] **EDGE-13 — Report a filter's own delay, as an option.** **Done
  when** an opt-in delay, given or verified across paths, is added to the
  reported latency with the dry signal delayed to match, tested as the
  [plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#5-report-a-filters-own-delay)
  proposes;
  needs jrp's decision. Effort S to M.
- [ ] **EDGE-14 — Match the loudness of a reverb response, as an option.**
  **Done when** an option, off by default, applies one fixed gain computed
  at load, the same at every rate, and a `.cfg` always plays as designed
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#automatic-gain));
  needs jrp's decision on its ID and saving. Effort S to M.
- [ ] **EDGE-15 — Optional output safety ceiling.** **Done when** an
  opt-in ceiling lets no sample above it leave, output below it is
  bit-identical and nothing new allocates or locks; needs jrp's decisions
  on the action, per output or global, and saving. Waits for REL-3.
  Effort S to M.
- [ ] **EDGE-19 — Import IR collections without writing a configuration.**
  jrp's list of 12 December 2026
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#14-import-ir-collections)):
  a split true-stereo pair or a folder of rates dropped on the window, the
  rates present, missing and playing shown, common channel arrangements
  recognised with a question where ambiguous, an optional conversion
  (IO-2's decision) and a portable preset exported for another user.
  **Done when** the parts jrp chooses play such a collection in the window
  without a hand-written `.cfg` or list, save it in the project as a
  chosen list is saved, ask before guessing an ambiguous layout, and are
  tested through the window model and each adapter that has a window;
  needs jrp's decision on which parts and what the window writes.
  Effort M to L.
- [ ] **EDGE-20 — An Outputs panel: each output's mute, solo, trim, delay
  and polarity.** Rank 2 since 12 December 2026
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#15-an-outputs-panel)),
  built on PLUG-10's per-output meters, so a driver can be isolated,
  measured and aligned without editing the configuration. **Done when**
  each change is smoothed, leaves the crossover's filtering in place (solo
  mutes the others and never bypasses the filter), costs no allocation or
  lock on the audio thread and keeps today's failure behaviour, tested
  against an independent computation
  ([design](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-outputs-panel),
  step 5; saved with the bank, host automation deferred, jrp,
  12 December 2026). Effort M.
- [ ] **EDGE-21 — Control a running engine from other applications.**
  Rank 6 ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#16-control-from-other-applications)):
  a documented local interface for the standalone engine, usable from
  Python, that selects a prepared filter, loads a replacement, applies a
  group of changes at one block, sets channel gains, delays and mutes, and
  reports peaks, status and the active filter; plug-ins use the host's
  controls. **Done when** each command is tested end to end and a change
  group applies at one block boundary. **Remains** after the
  [streaming prototype](../../develop/build.md#live-pcm-and-local-control):
  prepared slots (EDGE-4), per-output controls (EDGE-20), the Windows
  transport and host listening checks. Effort M to L.
- [ ] **EDGE-22 — Combine filters offline.** Rank 7
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#17-combine-filters-offline)):
  filters in series (room correction, then a level correction, then a
  crossover's per-driver corrections) written as one equivalent filter or
  configuration, beside CFG-4. Agree on the tool and output with
  jrp, build the offline cascade, then check it against the separate
  filters: cascade two delayed IRs of lengths N and M and check all
  N + M − 1 taps and their channel routing. **Done when** the result
  matches the series computed independently in double precision within
  the engine oracle tests' bound. Effort M.
- [ ] **EDGE-24 — Volume-dependent correction.** Beside the ranks
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#19-volume-dependent-correction)):
  loudness filters for quiet listening, chosen first as filter banks
  (EDGE-4). **Worth doing when** banks are in use and a player can give
  the playback volume, which a plug-in cannot infer from its input.
  Effort M.
- [ ] **EDGE-25 — Optional SOFA import.** Let a listener choose a measured
  direction and distance from a SOFA file. Agree on the supported
  conventions and reader with jrp, map one position to two ear responses,
  then check import and refusal cases
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#20-sofa-import-for-binaural-listening)).
  Use a redistributable fixture with unequal ear delays.
  **Done when** the left and right head-related impulse responses match
  the source, including relative delay, and unsupported conventions or
  rates give a clear error. Effort M to L, depending on the reader and
  packaging work.
- [ ] **EDGE-26 — Optional stereo width for reverb.** Adjust the wet stereo
  image independently of the dry signal
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#21-stereo-width-for-reverb)).
  Agree on the true-stereo mapping, range and saved settings with jrp.
  Test the wet channel mix before exposing the control and its automation
  to hosts. **Done when** the neutral setting preserves existing renders, mono and hard-panned inputs verify the
  channel mapping, a four-path true-stereo test verifies the wet mix, and
  changing width during playback causes no clicks. Effort M.

## Editor stabilisation of 23 December 2026

- [ ] **TEST-8 — Window tests that check usability, not only size.**
  `usable_everywhere` in `au.editor` and `vst3.editor` checks the sizes,
  states and boxes at the test machine's scale, and on Windows at 125, 150,
  200 and 250% too, through the test adapter's DPI. A hidden playback
  control fails it (shown under Wine); the VST3-52 clipping fails its
  screen-ink comparison, the check that failed without pull request 787's
  fix, and the 1.4.68 GarageBand collapse fails `au.editor`'s fitting-size
  check and `remote_view`'s least size (AU-26). **Remains:** macOS at 2x,
  which needs a 2x screen (CI's Macs have 1x ones). **Done when** that runs
  too.
- [ ] **PLUG-124 — The Windows window's opening size on a monitor at
  another scale.** Since PLUG-120, `Editor::open_at_size()` in
  `plugins/vst3/editor_win.cpp` limits the remembered size to the host
  monitor's work area in that monitor's units, but turns the result into
  pixels at the window's scale before it is attached (the system's, or the
  host's content scale). With the host on a monitor at another scale than
  that (a 100% monitor beside a 200% main one), the size it gives the host
  is wrong until `attached()` takes the window's own DPI: too large on a
  less scaled monitor, too small on a more scaled one. Found in jrp's
  pre-release review of 24 December 2026. **Done when** the opening size
  is in the pixels of the monitor the window opens on, checked through a
  test seam for the monitor's scale (the test adapter's DPI message needs
  the window, which `open_at_size()` runs before), and the window opens
  wholly on a second monitor at another scale.
- [ ] **PLUG-119 — Simpler first use and Response.** With no filter, Try
  an Example is a submenu of Choose Filter (behind the arrow on Windows),
  and Response shows twelve kinds of thing at 560 x 640. A design pull
  request with pictures at 560 x 640, Light and Dark, on both systems,
  comes first: the no-filter state with Try an Example in plain view, and
  Response's first level (the plot, its essential controls and the
  principal finding) with the rest behind the existing disclosure;
  problems never go behind it. A line cut at the workspace's edge shows
  that there is more. **Done when** jrp has agreed the pictures and the
  windows match them at the plan's sizes, with tests.

## Outside engineering review of 19 December 2026

- [ ] **API-5 — Small duplicates and dead code.** `inspection_cli.cpp`
  includes `host.hpp` and uses nothing from it; `is_inspection()` keeps its
  own copy of the CLI's options that take a value; the PipeWire speaker
  table has no check against the identities' count; the `CONVOLVER_LOG`
  check is written twice; the `interleave` and `deinterleave` kernels have
  no caller outside tests; two hand-written copies of `Immortal` remain.
  **Done when** each has one home or is gone, with output unchanged.
- [ ] **PLUG-104 — Report assembly, codec and text apart.**
  `host_report.cpp` holds the report's assembly, the Audio Unit's byte codec
  and the text formatting. **Done when**, after PLUG-102, they are separate
  with audio, state and messages unchanged (jrp narrowed the 11 December
  2026 decision against splitting for this, 19 December 2026). Split
  `host.hpp` only around a dependency boundary shown the same way.
- [ ] **PLUG-106 — Reuse a healthy file-check worker.** `FileWatch` starts
  a thread for every new selection. **Done when** an idle worker is reused,
  with the join at unload kept until a proper lifetime solution exists.
- [ ] **PERF-86 — Build the VST3 report only when read.** The processor
  builds a whole `HostReport` when the Status changes, though the controller
  without a window reads four fields of it. After PLUG-102, which changes
  the report. **Done when** a measurement shows it matters.
- [ ] **VST3-39 — VST3 text without the SDK's shared converter.**
  `to_string128` converts through the SDK's module-wide
  `std::wstring_convert` and a heap string. **Done when** it writes UTF-16
  directly, with the same text for every input (tests compare it with the
  SDK's). Not a threading fix: Steinberg makes these UI-thread calls.
- [ ] **VST3-40 — Controller calls off the UI thread.** **Worth doing
  when** a host is shown to call `setParamNormalized` off the UI thread.
  **Done when** a design for it, which must cover the SDK's own parameters
  (not thread-safe either), is tested against that host's calls.
- [ ] **VST3-41 — The bridge table at unload.** `Bridges::table()` is a
  plain static, unlike the `Immortal` ones ROBUST-21 made. **Done when** its
  teardown order is shown safe or it is made `Immortal`.
- [ ] **LV2-17 — LV2 on `HostInstance`, investigated.** LV2 keeps its own
  control-plane code by design ([implementation map](../../develop/architecture.md#components-and-source-of-truth)).
  **Done when** a study says whether `HostInstance` can serve it while
  keeping its worker and lifecycle, and jrp decides.
- [ ] **AU-25 — Keys in the Audio Unit window in REAPER.** REAPER offers
  keys to a VST3 view first (`IPlugView::onKeyDown`, VST3-47) but has no
  such offer for an Audio Unit's view, so in REAPER on macOS Space on a
  focused button in the Audio Unit's window can still start playback.
  Noticed during VST3-47 (22 December 2026); not checked in REAPER yet.
  **Done when** REAPER is checked, and either the window keeps the keys
  its focused control uses or the guide names REAPER's own setting for it.
- [ ] **DIAG-48 — Faults just before a new processor takes over.** Found
  with DIAG-46: a fault the playing processor counts after the control side
  last observed it and before the audio thread adopts its replacement (a new
  Latency; in the Audio Unit and VST3 also restored state with another
  Latency) is never logged, and Fault shows only for that block. Audio is
  unaffected. jrp's view: low priority. A fix could have
  `PlayingProcessor::reclaim()` let the control side observe each replaced
  processor before freeing it. **Done when** a test in each format shows
  such a fault reported once, without the audio thread allocating or
  locking.
- [ ] **CI-114 — One place for GitHub API calls and release policy.**
  `ci_scope.py` and `nightly.py` repeat the same API calls; the macOS
  deployment target is written in four files; the image patterns of
  `ci_scope.py` and `package_docs.py` differ on single quotes; two
  `check_repository.py` patterns and `nightly.py`'s comment stripping
  misread some text; `collect_candidate.py` and `fetch_nsis.py` run at
  import, so tests cannot import them. **Done when** each has one home, and
  both scripts a `main()`, with focused tests.
- [ ] **VST3-44 — Status after a lifecycle message off the UI thread.**
  The controller reloads Status at once for a lifecycle message only on
  the UI thread (VST3-42); one that a proxy or bridge delivers on another
  thread waits for the next refresh, so a host that keeps its own copy of
  Status, as Carla does, could show the old one until then. **Worth doing
  when** a host is shown to deliver it that way. **Done when** that host's
  Status follows, with a test of its order.

## Developer tooling

- [ ] **TEST-7 — Explain the window test's end on 32-bit Windows.**
  `vst3.editor` ended once on `main` at 1301e0d with exit code 0xc0000409,
  after 20.45 s and with no message
  ([run 51155198390](https://github.com/jrp2014/convolver/actions/runs/51155198390),
  job `vst3 (windows-latest, AUTO, Win32)`). A listener too slow to start
  gave the same end on loaded runners, which TEST-6 fixed, but that is not
  shown for this one: it left no dump, and those came after about
  5 s, where this one came after longer than a whole run usually takes there
  (14.6 s). The test now names the step it is in, how long the
  listener took to start and an end by `std::terminate`. **Done when** the
  same exit code comes again and its log explains it, or it has not come
  back in CI by the end of March 2027.
- [ ] **TEST-9 — Explain the VSTHost check that never loaded the plug-in.**
  On the v1.4.71 tag, the 32-bit Windows job's VSTHost 1.58 check failed
  once: "VSTHost did not report a Convolver session and stereo start
  within 45 seconds", and no Convolver log was written, so the plug-in
  never loaded or never logged
  ([run 51398999476](https://github.com/jrp2014/convolver/actions/runs/51398999476),
  job `vst3 (windows-latest, AUTO, Win32)`, 23 December 2026). It was the
  first such failure in 60 vst3 runs; the overnight run an hour earlier
  and the run started again on the tag passed on the same code. The check
  kept only Convolver's log, so nothing showed what VSTHost, still
  running at 45 s, was doing; since TEST-12 it also lists VSTHost's
  visible windows, dialogs included, and says whether the log was written.
  **Done when** the next such failure is explained, or it has not come
  back in CI by the end of March 2027.
- [ ] **TEST-13 — Explain Ardour 9.11's crashes as its headless tools
  start.** Six Ardour jobs from 22 to 26 December 2026 failed with exit
  code -11 (a segmentation fault), each time straight after Ardour's
  "Falling back to Reasonable Synth for Midi Audition" warning, about a
  second after the tool started: `ardour9-new_session`, which is given no
  plug-in, twice on one branch on 23 December (LV2 job
  [158155932489](https://github.com/jrp2014/convolver/actions/runs/51204593914/job/158155932489)
  and VST3 job 158210351678), and `ardour9-lua` reopening a session twice
  on 25 December: the LV2 crossover at Latency 256 on a branch
  ([job 159819104232](https://github.com/jrp2014/convolver/actions/runs/51699922780/job/159819104232))
  and the VST3 stereo session at Latency 1024 on `main` at 0350b6a
  ([job 159857166169](https://github.com/jrp2014/convolver/actions/runs/51711627815/job/159857166169)),
  which passed on the next merge; and `ardour9-new_session` again in the
  LV2 job on `main` at e5b10280 on 26 December
  ([job 160617290318](https://github.com/jrp2014/convolver/actions/runs/51949100746/job/160617290318))
  and in the VST3 job on `main` at ce556f21 the same day
  ([job 160687947751](https://github.com/jrp2014/convolver/actions/runs/51971664122/job/160687947751)).
  Since the tool that loads no plug-in crashes the same way, the fault is
  most likely Ardour's own. None came back in 4,052 reopenings and 1,845
  session creations with Ardour 9.11 on Ubuntu 24.04, 4 to 32 at once.
  Valgrind found no invalid read or write with Convolver in the stack; it
  found the reopening script releasing Ardour's track and plug-in after
  the session, which TEST-12 fixed, but that comes after the step that
  crashed. CI now keeps a crash's core dump and prints every thread's
  stack from it with gdb (#861). Run the failed job again once.
  **Done when** a crash comes with a backtrace that explains it (and, if
  it is Ardour's, is reported to Ardour), or none has come back in CI by
  the end of March 2027.
- [ ] **CI-112 — Watch speed and loading responsiveness overnight.** The
  workloads' everyday budget (PERF-21), loading responsiveness on macOS
  (REL-44) and the small-block timings (HOST-17) run only on release tags
  or by hand, so a regression shows first on release day. jrp chose on
  15 December 2026 to leave them out of the
  [overnight full CI](../../develop/ci.md#overnight-full-ci) until their
  measurements are repeatable: recent benchmarking showed how easily a
  shared runner's timing noise, up to twice as slow, could raise a false
  failure. **Worth doing when** repeated runs of one commit on GitHub's
  runners agree closely enough to set a threshold that a slow runner does
  not cross. **Done when** the night runs them, reports a regression past
  that threshold as an incident and records each night's figures for
  comparison, within the night's hour.
- [ ] **CI-85 — Check what the portable pull request scope saves.** Since
  CI-84 (6 December 2026) a ready pull request that changes only portable
  code runs the Linux jobs and the Apple silicon VST3 job, with AU PFFFT
  added for FFT and convolution changes (CI-115)
  ([portable code](../../develop/ci.md#portable-code-on-a-ready-pull-request));
  its saving of about two thirds of the macOS runner-minutes is an
  estimate. **Done when**, after a few weeks, those pull requests' macOS
  runner-minutes are compared with full runs before CI-84, the platform
  failures first found on `main` after such merges are counted, and jrp
  has the result to keep, widen or drop the scope.
- [ ] **CI-82 — Spend fewer macOS runner-minutes.** The account's five
  macOS runners set how long two full pull requests take
  ([Linux split trial](../reviews/2026-12-05-linux-split-trial.md),
  5 December 2026): the native macOS jobs and the Intel package builds took
  60% of a pair's macOS time, and CTest about 86% of each native macOS job,
  so profile its numerical stress tests first, for example by running
  `native.kernel_divergence`'s largest cases less often. CI-86's
  measurements of 6 December 2026 are in the
  [earlier text](2026-12-12-open-item-history.md). After
  1.0. **Done when** a full run spends fewer macOS runner-minutes,
  measured before and after with the same test cases, FFT backends and
  sanitizers, and coverage is unchanged.
- [ ] **CI-91 — Stop a documentation-only merge rerunning `main`'s
  workflows.** `scripts/ci_scope.py` compares a push to `main` with the
  newest run that passed in full, so a documentation merge that lands
  while the previous merge's run is still going runs every workflow again:
  five of 25 merges on 5 and 6 December 2026, about 150 macOS
  runner-minutes ([CI throughput](../reviews/2026-12-06-ci-throughput.md)).
  Carrying that run would show a commit on `main` as passed before the run
  it relies on has finished, so the design needs jrp's agreement first.
  **Done when** such a merge runs Lint alone, a later failure of the run it
  carried shows on the carrying commit, a merge after a failed or cancelled
  run still runs in full, and `tests/ci_scope_tests.py` covers them.
