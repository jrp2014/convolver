<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Open TODO items as written before DOC-84

DOC-84 (12 December 2026, jrp's spring-clean) cut these open items back to
what remains, why and when they are done, merged PLUG-83 into PLUG-88, its
last open follow-up, and closed the items that had no likely trigger. Their
earlier text is kept here exactly as it stood at `74c0e61` (1.2.24); only
relative links are adjusted, so they resolve from this folder. Use
[TODO](../../../TODO.md) for open work and the
[current documentation](../../README.md) for how Convolver behaves now.

## User experience and distribution

- [ ] **REL-4 — Make the preview findable.** The
  [steps after publishing](../../develop/releasing.md#after-publishing-make-it-findable)
  at each preview, and for 0.13.12, which added LV2, the community posts and
  the LV2 list proposal those steps name. Recurs with each preview.
- [ ] **REL-42 — Decide Windows signing and Linux packaging after 1.0.**
  1.0 ships unsigned Windows installers, so Windows shows a SmartScreen
  warning, and a Linux ZIP whose plug-ins are copied by hand; jrp's decision
  of 26 November 2026 covers 1.0 only
  ([decisions](../../project/decisions.md#releases)). Starting points for
  Windows: Microsoft's Artifact Signing (formerly Trusted Signing), open
  to individuals only in some countries, and the SignPath Foundation's
  free signing for open-source projects; `git show
  f4519022c:scripts/release/sign-windows.ps1` is the historical script.
  For Linux: a `.deb`, a Flatpak extension for plug-in hosts, or the ZIP as
  now. **Done when** jrp has chosen for each platform, recorded as a
  decision, with any build work filed as its own item; or both are recorded
  as out of scope until users ask.
- [ ] **HOST-1 — Named host matrix.** REAPER and Audacity on jrp's Mac
  ([checks left](../../project/status.md#checks-left-before-publication) 1 to
  4) on the published 1.0.0's files, with REAPER step 9's check that a file
  chosen in the window adds no undo entry (from VST3-17), then Windows hosts. **Done when**
  each check passes or jrp narrows it, recorded as
  [every report](../../develop/host-testing.md#every-report) asks.
- [ ] **HOST-6 — Explain an Ardour export 16 frames early.** Seen once in
  about 300 local runs on 6 November 2026. **Done when** a kept session
  (`CONVOLVER_ARDOUR_KEEP`) shows whether Ardour or Convolver moved it.
- [ ] **HOST-13 — More of the REAPER checks from one command.** What
  HOST-11's [script](../../develop/host-testing.md#reaper-from-one-command)
  does not cover yet: the other packaged presets, a refused preset with
  Latency and the filter kept, the wrong host rate, a Latency change with
  its render in time, and the Audio Unit in REAPER. **Worth doing when** a
  REAPER finding comes from one of these, as the refused preset that reset
  Latency to 0 in jrp's live session of 22 November 2026 did, or before a
  release whose changes touch them; one addition per run on jrp's Mac.
- [ ] **HOST-17 — Host checks from what reverb users report.** Five
  difficulties that user reports and vendor guidance repeat (jrp's review of
  0.22.17, 29 November 2026; the sources are in the pull request that added
  this item), the most common journeys first. Since 1 December 2026 `native.journeys`
  ([native production tests](../../develop/testing.md#native-production-tests))
  checks, through the layer every format shares, the output of all five: a
  30 s filter's whole tail at 64 and 128-frame callbacks and after a
  replacement; which entry of a list plays after a rate change and after
  reopening; Estimated beside Clip-safe either side of its estimate; a
  moved IR library; and routing. The load-timing tests' `--small-blocks`
  time callbacks at those buffers while the 30 s filter loads, outside CI
  ([load timing](../../develop/load-timing.md)). No defect was found.
  Since EDGE-1 part 2 (7 December 2026), `native.journeys`
  `list_after_rate_change` and `vst3.adapter` `list_window_entry` check
  the window's entry for a list at selection, after a rate change and
  after reopening.
  **Remains:** (1) callback deadlines, not average CPU, while a
  full-history 30 s filter plays at 64 and 128 frames, which needs a
  machine the load-timing tests qualify (for example `--small-blocks
  --warm` in the [responsiveness qualification](../../develop/releasing.md#responsiveness-qualification),
  or [check 9](../../project/status.md#checks-left-before-publication)), and a
  host's exported tail; (2) for a boosting impulse, the
  full-scale output against the gain the window recommends. Use the
  command line, HOST-11's REAPER script or the adapter tests wherever they
  reach the same behaviour. **Done when** each is tested automatically or
  recorded from a host as [every report](../../develop/host-testing.md#every-report)
  asks, and each defect found has its own item.

## Plug-ins: VST3, LV2 and AU

- [ ] **PLUG-11 — FFT planning in FFTW-built plug-ins (optional).** A Quick
  or Measured planning choice, only in plug-ins built with FFTW, applied
  while preparing. **Worth doing when** a workload needs it: with estimate
  plans FFTW was already cheaper than Ooura where the transforms matter
  ([measurements](../../develop/fft-measurements.md#supported-workloads)),
  and no release ships FFTW-built plug-ins.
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
- [ ] **PLUG-83 — Check that each host and plug-in state is needed.** jrp,
  6 December 2026. The [plan](../../project/plans/2026-12-06-plug-83-host-state-review.md)
  lists every state and transition between the hosts and the adapters,
  why each exists, a first verdict and the follow-up items PLUG-84 to
  PLUG-89 in order. **Done when** each follow-up is done or decided, and
  the plan is archived.
- [ ] **PLUG-88 — Whether VST3 could be a single component.** Which hosts
  accept a single-component VST3, what happens to 1.0 projects that saved
  a controller class and its state, and how JUCE's VST3 wrapper pairs its
  halves. **Done when** jrp has the report and has decided; a plug-in
  identity or saved state changes only by his decision.
- [ ] **AU-4 — User guide and host matrix.** GarageBand, checks 5 and 8 in
  [checks left](../../project/status.md#checks-left-before-publication), on
  1.0.0's files; other hosts on request. **Done when** they pass or jrp
  narrows them.
- [ ] **PLUG-76 — Choose Filter under the filter's facts, messages only when
  there is something to say.** Built in PR #421 as jrp chose on 29 November
  2026 ([decision](../../project/decisions.md#plug-in-behaviour);
  [Convolver's window](../../use/plugin-window.md)). **Remains:**
  jrp's checks, with the window near the bottom of a laptop display and the
  recovery done from the keyboard, and a new
  `docs/use/images/window-refused-rate.jpg` (the guide's shows a refused
  file's earlier wording, before 1.2.19). **Done when** in REAPER (VST3),
  GarageBand (the Audio Unit) and the Windows VST3 the sequence (load a valid filter, refuse a
  replacement, load a valid filter again) keeps the name and Choose Filter
  in place, says what is actually audible after the refusal and leaves no
  empty space on recovery; ordinary stereo bypass shows no message; and a
  2-in/6-out crossover's bypass says the outputs are silent; and the host
  makes room for the taller window after a refusal, Choose Filter keeps
  usable focus and the controls below it stay reachable.

## Compatibility and robustness

- [ ] **IO-2 — The rate-mismatch workflow, and offline IR resampling.** A
  documented route for an IR at one rate and a host at another: documented
  since EDGE-1 part 2 (7 December 2026) in
  [a filter for another sample rate](../../use/configuration.md#a-filter-for-another-sample-rate),
  with the level rule checked against FFmpeg's resampler. **Done
  when** that route is documented and any conversion is an explicit
  operation tested for gain, delay, length and metadata, with a mismatch
  still refused by default; jrp decides whether Convolver resamples
  ([edges plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#1-a-filter-for-every-sample-rate)).

## VST3 SDK features not yet used

- [ ] **VST3-33 — The Windows window level with macOS.** The running list
  of its remaining differences, most useful first (parity check of
  28 November 2026): a person has not yet checked its focus, tooltips and
  trackbar click in a real host
  ([steps](../../develop/host-testing.md#the-windows-window-in-a-host); CI's
  window messages are not evidence for them, jrp, 28 November 2026), nor
  what Narrator and NVDA announce for the Gain and Mix trackbars on focus
  and after an arrow key (step 9 of those steps; CI checks the values UI
  Automation gives them); no
  tooltips on Reload, Reload When the File Changes or the recent files
  (Win32 menus take none); Cause and Fix are plain lines, not in the label
  column with Fix in bold (needs a rich edit control); a dot or ring, not a
  symbol for each status; no document symbol before the name. **Done when**
  each is fixed or jrp accepts it; host testing stays with VST3-12.

## FFT libraries and performance

- [ ] **PERF-29 — A quicker start for long filters in Audacity.** Audacity 4
  makes a fresh plug-in pair at every Play, so the filter is prepared from
  scratch each time: a 120 s filter adds 0.40 s from Play to first sound on
  jrp's Mac, and on a Linux cloud machine preparing it (the forward
  transforms of every partition) cost more than restoring and saving its
  state together ([PERF-22's
  measurements](../../develop/load-timing.md#a-hosts-playback-start)).
  First run `convolver_vst3_restore_benchmark` on jrp's Mac, since the split
  there is not known. If preparation dominates there too, investigate
  sharing immutable prepared filter data between instances before spreading
  the transforms over cores (jrp, 27 November 2026): sharing removes the
  repeated work, while parallel preparation still does every transform at
  every Play. The deciding question is whether prepared data can outlive an
  instance under a bounded memory policy while each instance keeps its own
  convolution history. Build on PERF-35's sharing within one engine, and
  share PERF-43's FFT
  tables under the same design: key shared data by coefficient content and
  the preparation settings that shape it (FFT backend, rate, partition
  layout), let simultaneous loads of one filter share one preparation, as
  PERF-47's figure cache already does for gain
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
- [ ] **PERF-18 — Performance regressions measured apart from CI.**
  Interleaved base and head runs on one machine, with every result kept.
- [ ] **PERF-19 — Copies of whole configurations on the control side.**
  Remove a copy only where a profiler shows it in preparation time or peak
  memory.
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
  `accumulate()` reaches those runs too, but each is short, so it helps
  larger Latency settings and the command line's larger blocks most; measure the spread
  blocks on their own. Measured on 8 December 2026 (PR #589) on the Linux
  cloud VM (Intel Xeon at 2.1 GHz, 48 KiB L1 data cache per core, AVX2
  kernels, `convolver_kernel_benchmark`): tiles of 256, 512, 1,024 and
  2,048 bins, bit-identical, gave no consistent gain from 257 to 32,769
  bins and were often slower (16,385 bins by 32 partitions: 351,000 ns
  untiled against 346,000 to 394,000 tiled); not adopted. **Worth doing
  when** a measurement on Apple silicon, whose L1 data cache is larger,
  or another CPU shows a gain.
- [ ] **PERF-68 — Smoother callbacks for a lone instance.** PERF-55
  spread the costliest callbacks of instances playing together, but one
  instance's costliest callback is still the one before each
  largest-block boundary, where the last boundary of every spread block
  size falls, each with an inverse transform
  ([staggered instances](../../develop/fft-measurements.md#staggered-instances)).
  A prototype of 28 November 2026 that finished each block size's spread
  work a different number of boundaries early lowered a lone 30 s
  reverb's costliest callback position by 9% at 64 frames, and raised the
  mean callback by 11% (PFFFT, a Linux cloud machine, 7 December 2026:
  [measurements](../../develop/fft-measurements.md#staggered-instances)), so
  the design needs more work before it is worth jrp's decision. It changes the
  order of additions to the output, so output changes by float rounding,
  the command line's too: jrp decides whether that is acceptable, and the
  PLUG-2 comparison of plug-in and command line still holds, since both
  would change alike. Choosing the boundary of each forward transform and
  multiply-add alone is bit-identical but cannot move the inverse
  transforms that make most of the peak. Measure with PFFFT and
  Accelerate. **Done when** a lone instance's p99 and costliest callback
  position at 64-frame callbacks fall by a measured amount for the
  supported workloads, with the oracle tests passing and jrp's choice on
  rounding recorded.

## Edges over other convolvers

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
  [rules](../../develop/workflow.md#full-ci-runs). Count minutes, not red
  or cancelled entries: a superseded draft costs little, a nearly finished
  macOS matrix a lot. The [5 December queue and run time baseline](../../archive/reviews/2026-12-05-ci-queue-and-run-times.md) records feedback time on five release PRs.
- [ ] **CI-85 — Check what the portable pull request scope saves.** Since
  CI-84 (6 December 2026) a ready pull request that changes only portable
  code runs the Linux jobs and the Apple silicon VST3 job, and `main`'s
  post-merge run tests the other platforms
  ([portable code](../../develop/ci.md#portable-code-on-a-ready-pull-request)).
  The saving of about two thirds of a pull request's macOS runner-minutes
  is an estimate. **Done when**, after a few weeks, the macOS
  runner-minutes of such pull requests are compared with those of full
  runs before CI-84, the platform failures first found on `main` after
  such a merge are counted, and jrp has the result to keep, widen or drop
  the scope.
- [ ] **CI-82 — Spend fewer macOS runner-minutes.** The account's five
  macOS runners, not Linux, set how long two full pull requests take: in
  the [Linux split trial](../../archive/reviews/2026-12-05-linux-split-trial.md)
  of 5 December 2026 all five Macs were busy for most of the last macOS
  job's wait, and the baseline pair spent 95:03 of macOS time, 57:26 (60%)
  of it in the native macOS jobs and the Intel package builds. CTest took
  about 86% of each native macOS job, so profile its numerical stress
  tests first ([CI-32](../../../TODO.md#developer-tooling) is one way to act on them).
  CI-86 measured the rest on 6 December 2026: the native macOS job's
  Accelerate and FFTW builds (Debug with sanitizers) spend about 3 minutes
  each in CTest, the serial load-timing tests take 1 to 2 minutes in each
  macOS plug-in job, and the Intel candidate's Audio Unit and VST3
  lifecycle tests 5 minutes of processor time (CI-86 itself made the macOS
  PFFFT and Ooura builds Release without sanitizers, so measure from after
  it). After 1.0. **Done when** a full run spends fewer macOS
  runner-minutes, measured before and after with the same test cases, FFT
  backends and sanitizers, and coverage is unchanged.
- [ ] **CI-91 — Stop a documentation-only merge rerunning `main`'s
  workflows.** `scripts/ci_scope.py` compares a push to `main` with the
  newest run that passed in full, so a merge of documentation alone that
  lands while the previous merge's run is still going counts that merge's
  code as changed and runs every workflow again. Five of 25 merges did so
  on 5 and 6 December 2026, for about 150 macOS runner-minutes
  ([CI throughput](../../archive/reviews/2026-12-06-ci-throughput.md)).
  One way: when everything changed since the first parent is documentation
  and that commit's run of the workflow is still going or passed in full,
  carry it, so that its result stands for both commits and a failure there
  still stops the next carry. That would show a commit on `main` as
  passed before the run it relies on has finished, so the design needs
  jrp's agreement first. **Done when** such a merge runs Lint alone, a
  later failure of the run it carried is visible on the carrying commit,
  a merge after a failed or cancelled run still runs in full, and
  `tests/ci_scope_tests.py` covers them.
