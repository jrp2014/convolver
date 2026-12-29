<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Deferred and parked items

[Documentation index](../README.md) · [TODO](../../TODO.md) · [Status](status.md) · [Decisions](decisions.md)

Parked, dormant, specialist and conditional items moved out of [TODO](../../TODO.md)
on 26 December 2026 (DOC-107) so the active backlog stays focused on current
priorities. Each entry keeps its stable ID; moving an item back into
[TODO](../../TODO.md) re-activates it. Before taking one up, read its
[earlier text](../archive/todo/2026-12-26-open-item-history.md), which has the
evidence, the design notes and when it is done. A reproduced crash, lost state,
unsafe output or wrong audio reopens any item at once.

Contents: [parked platform and format work](#parked-platform-and-format-work) ·
[deferred decisions and edge cases](#deferred-decisions-and-edge-cases) ·
[longer-horizon and specialist features](#longer-horizon-and-specialist-features) ·
[conditional performance studies](#conditional-performance-studies)

## Parked platform and format work

- [ ] **FFMPEG-2 — C API.** A C99 header over `HostProcessor` and the
  configuration loader, with C-only tests matching `Engine`. Parked by jrp:
  the pipe covers FFmpeg (`FFMPEG-1`; [plan](plans/2026-10-21-ffmpeg-filter.md)).
- [ ] **FFMPEG-3 — Out-of-tree `convolver` filter.** A patch series against a
  pinned FFmpeg release, with a CI job comparing it with the CLI. Parked with
  FFMPEG-2.
- [ ] **FFMPEG-4 — Reverb support.** A latency-aligned dry/wet mix and filter
  gain in the FFmpeg filter. Parked with FFMPEG-2.
- [ ] **FFMPEG-5 — Upstream decision.** Whether to submit the FFmpeg filter,
  once FFMPEG-3 has users. Parked with FFMPEG-2.
- [ ] **HOST-3 — Windows Media Foundation transform (parked).** Name the
  target users first; for system-wide correction the Equalizer APO export is
  cheaper ([plan](plans/2026-10-21-media-foundation-transform.md)).
- [ ] **HOST-20 — Convolver as a JACK client.** A standalone JACK client
  without a plug-in host; today Jalv hosting the LV2 plug-in covers this short
  of latency ([Jalv and Carla](../develop/host-testing.md#jalv-and-carla)).
  **Worth doing when** a user whom Jalv and PipeWire's `filter-chain` do not
  serve asks for it.
- [ ] **HOST-21 — A PipeWire virtual device.** Adds a PipeWire sink without
  editing PipeWire's configuration or restarting it. **Worth doing when** a
  user whom PipeWire's `filter-chain` does not serve asks for it.
- [ ] **HOST-22 — Playing through ALSA alone.** For a dedicated installation
  without JACK or PipeWire. **Worth doing when** a user with such an
  installation asks.
- [ ] **VST3-6 — Replacing the old VST2 plug-in.** Declare `'Conv'` as
  compatible and convert old state and Gain's mapping. **Worth doing when**
  there is a stated migration need.
- [ ] **LV2-3 — Named layouts.** Each PLUG-4 named layout with an LV2 URI
  checked by `lv2lint` and pluginval. **Worth doing when** a host or user
  needs named speakers in LV2.
- [ ] **LV2-6 — Editor report and UI (optional).** The report on the notify
  port, then an LV2 UI reusing the plug-in views. **Worth doing when** Linux
  LV2 users ask for one; the VST3 window (VST3-13) is in 1.5.0.
- [ ] **EDGE-28 — Response, Speakers and Details in the Linux window.** The
  workspace between the Linux window's two bars, with the full Outputs panel
  (step 5 of the
  [Linux window plan](plans/2026-12-22-linux-plugin-window.md#steps)). Parked
  by jrp ([decision](decisions.md#direction)): the smaller window stays, with
  the settings in words, **Reset All Alignment…**, the box that stops
  unfiltered sound and the comparison of two filters
  ([the window on Linux](../use/plugin-window.md#on-linux)). **Worth doing
  when** people who use Linux desktops ask for it.
- [ ] **REL-42 — Windows code signing and Linux packaging.** Windows signing
  is left parked as complex during beta (jrp, 26 December 2026); releases keep
  shipping unsigned Windows installers and a Linux ZIP
  ([earlier options](../archive/todo/2026-12-12-open-item-history.md)).
  Revisit when jrp chooses to pursue signing or native Linux packages.
- [ ] **REL-59 — Put the previous version back when a Windows upgrade
  fails.** Transactional stage-and-swap replacement on top of REL-55's
  pre-flight guards ([PR #792](https://github.com/jrp2014/convolver/pull/792)).
  Deferred by jrp on 24 December 2026.

## Deferred decisions and edge cases

- [ ] **IO-1 — Large files.** Tests for each container's 4 GiB boundary and
  pipes beyond it. **Worth doing when** a reproducible defect or user need
  arises.
- [ ] **IO-2 — Offline IR resampling.** The documented route for another
  sample rate is done
  ([a filter for another sample rate](../use/configuration.md#a-filter-for-another-sample-rate)).
  Resampling inside Convolver is left for now (jrp, 26 December 2026;
  [edges plan](plans/2026-11-06-edges-over-other-convolvers.md#1-a-filter-for-every-sample-rate)).
- [ ] **CFG-1 — Verify other readers.** Run redistributable fixtures in Roon,
  JRiver or Audiolense workflows and compare rendered channel routing
  ([other programs](../use/other-programs.md)). **Worth doing when** access to
  those workflows is available.
- [ ] **CFG-2 — Configurations from and for other programs.** Import Equalizer
  APO, CamillaDSP and BruteFIR configurations and export to CamillaDSP,
  refusing what cannot be represented. After CFG-1.
- [ ] **CFG-4 — Consider a structured configuration format.** Compare YAML or
  another structured format beside `.cfg` while keeping `.cfg` and lists
  unchanged. **Worth doing when** jrp chooses to evaluate one.
- [ ] **PLUG-20 — The VST logo in the window (optional).** Show the logo and
  notice in the macOS window without crowding the settings
  ([trademarks](../../packaging/trademarks/README.md)). Waits for jrp's
  decision.
- [ ] **PLUG-25 — Mark an unconfirmed host rate.** Whether the window marks a
  host rate as not yet confirmed. Waits for jrp's decision.
- [ ] **PLUG-43 — Hold a refused filter beside the one that plays.** Keeping
  two filters in memory so a later matching start switches to a previously
  refused filter. **Worth doing when** a user asks and jrp decides.
- [ ] **PLUG-88 — Whether VST3 could be a single component.** Study host
  acceptance and 1.0 project compatibility before any class or state change
  ([PLUG-83 review](plans/2026-12-06-plug-83-host-state-review.md#8-vst3s-processor-and-controller)).
  Deferred as high compatibility risk for low user payoff.
- [ ] **PLUG-114 — Shift+Page Down keeps the selection in Technical
  details.** Minor selection behaviour noticed during #772 (22 December 2026).
- [ ] **DIAG-9 — Numbers in the user's locale.** Format window numbers in the
  system locale from one path while keeping Status and the log plain. Low
  priority; waits on user need.
- [ ] **DIAG-48 — Faults just before a new processor takes over.** Low-priority
  edge case where a fault counted right before a Latency swap is not logged
  (audio is unaffected; from the 19 December 2026 outside review).
- [ ] **API-5 — Small duplicates and dead code.** Residual cleanups from the
  19 December 2026 outside review (`inspection_cli.cpp` include, PipeWire
  table check, `CONVOLVER_LOG` check, unused interleave kernels, two
  hand-written `Immortal` copies). Cosmetic cleanup frozen after the current
  deduplication wave (jrp, 26 December 2026).
- [ ] **VST3-5 — Progress for slow filter preparation.** `IProgress` or a
  worker. **Worth doing when** load-timing tests show `setState` holding a
  host's thread over its limit.
- [ ] **VST3-40 — Controller calls off the UI thread.** **Worth doing when** a
  host is shown to call `setParamNormalized` off the UI thread.
- [ ] **VST3-44 — Status after a lifecycle message off the UI thread.**
  **Worth doing when** a host or bridge is shown to deliver lifecycle messages
  off the UI thread.
- [ ] **VST3-49 — Keep the Mac window test's Tab check on macOS 27.**
  `vst3.editor`'s `tab_reveals()` needs an active window on macOS 27
  ([#772](https://github.com/jrp2014/convolver/pull/772)). **Worth doing when**
  CI's `macos-latest` moves to macOS 27.
- [ ] **LV2-17 — LV2 on `HostInstance`, investigated.** Study whether
  `HostInstance` can serve LV2 while keeping its worker and lifecycle
  ([implementation map](../develop/architecture.md#components-and-source-of-truth)).
  Deferred until LV2 work requires it.
- [ ] **HOST-13 — More of the REAPER checks from one command.** Expand
  HOST-11's [script](../develop/host-testing.md#reaper-from-one-command)
  opportunistically when a REAPER finding or release change calls for it.

## Longer-horizon and specialist features

- [ ] **EDGE-7 — Decay and damping.** Per-band decay reshaping. Deferred until
  EDGE-6 is in use and jrp decides.
- [ ] **EDGE-9 — Delays finer than a sample.** Whole samples are at most 0.04 dB
  out at a 3 kHz crossover at 48 kHz, by calculation
  ([figures](../archive/plans/2026-12-26-outputs-panel.md#delays-finer-than-a-sample)).
  Deferred by jrp on 26 December 2026. **Worth doing when** a user's
  measurement shows that the rounding matters.
- [ ] **EDGE-15 — Optional output safety ceiling.** Opt-in output ceiling with
  bit-identical passthrough below it and no audio-thread allocation or locks.
  Waits for REL-3 and jrp's decisions.
- [ ] **EDGE-24 — Volume-dependent correction.** Loudness filters for quiet
  listening, chosen first through filter banks (EDGE-4). **Worth doing when**
  banks are in use and a player can supply playback volume.
- [ ] **EDGE-25 — Optional SOFA import.** Load a measured direction and
  distance from a SOFA file for binaural listening
  ([plan](plans/2026-11-06-edges-over-other-convolvers.md#20-sofa-import-for-binaural-listening)).
  Specialist feature; waits for jrp's decision on conventions and reader.
- [ ] **CI-91 — Stop a documentation-only merge rerunning `main`'s
  workflows.** Carrying an in-progress `main` run across a docs-only merge
  ([CI throughput](../archive/reviews/2026-12-06-ci-throughput.md)); left
  parked alongside [PR #818](https://github.com/jrp2014/convolver/pull/818)
  (jrp, 26 December 2026).
- [ ] **CI-112 — Watch speed and loading responsiveness overnight.** Add
  `PERF-21`, `REL-44` and `HOST-17` timings to overnight CI only once shared
  runners are repeatable enough to avoid false alarms (jrp, 15 December 2026).

## Conditional performance studies

Reopen only when a supported workload misses its budget or a measurement on
target hardware justifies the maintenance cost.

- [ ] **PERF-17 — Platform audio scheduling in the measurement host.** Audio
  workgroups on macOS and MMCSS on Windows, in the test host only.
- [ ] **PERF-29 — A quicker start for long filters in Audacity.** Retime
  Audacity's start on a current release first (Convolver's 120 s restore on
  jrp's Mac took 52.7 ms on 1.3.9); only if preparation still dominates,
  design shared prepared filter data across instances.
- [ ] **PERF-34 — Accumulate in cache-sized tiles.** Gave no consistent gain
  on the Linux cloud VM (#589); reopen only if Apple silicon or another CPU
  shows a measured gain.
- [ ] **PERF-68 — Check the remaining Intel Mac timings.** Check the 2,048-tap
  and eight-channel PFFFT timings on a quiet Intel Mac if one is available.
- [ ] **PERF-75 — Slow macOS loads.** Attribute a warm 10 s hold over 100 ms
  only if a qualification run or host reproduces one
  ([load timing](../develop/load-timing.md#later-loads)).
- [ ] **PERF-80 — Choose partitions by matrix density.** Compare current
  partitioning against density-costed layouts on an 8×8 matrix only if a
  needed workload falls short.
- [ ] **PERF-86 — Build the VST3 report only when read.** Skip full
  `HostReport` assembly on headless VST3 status changes only if a measurement
  shows it matters.
- [ ] **EDGE-10 — Sound-aware and platform-aware optimisation.** Catalogue of
  candidates investigated one at a time only when a measured limitation points
  at one ([plan](plans/2026-11-06-edges-over-other-convolvers.md#sound-aware-and-platform-aware-optimisation)).
- [ ] **EDGE-11 — Savings in today's engine.** Idling after the tail shipped
  in #209; remaining candidates open only when a needed workload falls short.
