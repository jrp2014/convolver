<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Edges over the leading convolution plug-ins

For jrp and contributors deciding which improvements to convolution reverb and
room correction to pursue. The product comparison began on 6 November 2026
at `f6895f3`; jrp repositioned the product and re-ranked the edges on
12 December 2026 at `d4eeb4e`, as [by task](#by-task-what-convolver-offers-and-what-comes-next)
and the [ranked edges](#ranked-edges-to-build) record. The [backlog](../../../TODO.md#edges-over-other-convolvers)
tracks open work and the [decisions](../decisions.md#direction) record the
order jrp chose. The [user reports](#limitations-users-cite) were revisited
on 29 November at `4656486b`. On 14 December 2026, at `f3b830b`, the
[products compared](#the-products-compared) were checked again: Hang Loose
Convolver brought up to [its 2.14 release](#hang-loose-convolver-214),
seven products added, and [what the rows show](#what-the-other-rows-show)
for the ranked edges.

**In short:**

- **Positioning (jrp, 12 December 2026).** Convolver is the open
  reference player for impulse responses: "Your impulse response. Exactly
  as intended." After his BruteFIR study, also "the modern,
  cross-platform equivalent of BruteFIR for the plug-in era". Nearly every feature it could advertise exists in some
  other product (zero added latency, true stereo, long filters, free
  source, filters embedded in the project, choosing a filter by sample
  rate); its advantage is having them together and being able to show
  that they work. The README leads with "Play the filter you intended" and
  four demonstrations: lose the original files, change the design live,
  play a 30-second reverb, build a six-output crossover. The
  [by task](#by-task-what-convolver-offers-and-what-comes-next) section
  says what each kind of user gets now and next.
- **Which plug-ins.** Most of the recommended reverb plug-ins are
  algorithmic (13 of the 15 in LANDR's 2026 list); they use no impulse
  response, so Convolver cannot meet them on their own ground. This plan
  reads jrp's goal as the reverbs that play impulse responses (Altiverb,
  LiquidSonics Reverberate and Seventh Heaven, Logic's Space Designer, Waves
  IR) and the convolvers Convolver's room-correction users choose between
  (Hang Loose Convolver, CamillaDSP, X-MCFX), leaving algorithmic reverb
  out, as jrp [chose](../decisions.md#direction).
- **Where Convolver can lead.** Not in libraries of sampled spaces or in
  algorithmic sound design, nor in precision beyond what can be heard, but
  in long reverbs at low CPU and low latency, output that is correct and
  checkable, failing safely, explaining itself, free source on every
  platform, and the `.cfg` files of Roon, JRiver and Audiolense; and, after
  the work below, sample-rate changes, more precise delays, showing what a
  filter does and common reverb file layouts.
- **Edges Convolver already has** (keep and state them): output tested
  against an independent double-precision reference, which catches the
  faults that can be heard (wrong routing, a misplaced block, a lost tail);
  silence rather
  than unfiltered audio when a first load fails (at the default 100% Mix,
  and always for a crossover, which has no dry signal); a Status and log that
  say why it is silent; free GPL source and [preview downloads](../status.md) for macOS, Windows
  and Linux. The packages contain the plug-ins available on each platform.
- **What users complain about** ([limitations users cite](#limitations-users-cite)).
  CPU spikes and dropouts with long responses at small host buffers; a
  filter recommended for every sample rate, with resampled filters that
  changed level; memory per instance; strict true-stereo file rules;
  room-correction delay that breaks lip sync; and bounces that drop out with
  threaded convolvers. jrp's rule until 12 December 2026: remove the
  limitations users cite first,
  once an item passes the [gate](#before-an-item-starts): a reproducible
  Convolver limitation, an affected intended workflow and a measurable
  acceptance criterion.
- **The ranked edges to build** (each tracked in TODO; jrp's order of
  12 December 2026, revised that day from [what BruteFIR's users
  show](#what-brutefirs-users-show)). Selectable filter banks with
  level-matched comparison (EDGE-4, VST3-2); each output's mute, solo,
  trim, delay and polarity (EDGE-20); show what a filter does (EDGE-2); a
  filter's own delay and delays finer than a sample (EDGE-13, EDGE-9);
  published comparisons (EDGE-5); control from other applications
  (EDGE-21); combining filters offline (EDGE-22); a processing-load
  display (EDGE-23); larger filters and layouts beyond 8 channels
  (EDGE-12, EDGE-8); reverb editing (EDGE-6). Volume-dependent correction
  (EDGE-24) starts with filter banks, decay shaping (EDGE-7) is deferred,
  and EDGE-19, EDGE-14 and HOST-17 wait for jrp to place them. EDGE-1 (a
  filter for every sample rate) and EDGE-3 (true-stereo and other file
  layouts without a `.cfg`) are done. Every item still passes the
  [gate](#before-an-item-starts) first.
- **What every edge keeps.** The rules in [non-negotiables](#non-negotiables)
  apply to each item: the oracle tests, no allocation or locks on the audio
  thread, failing safe, clear diagnostics, each platform's guidelines, `.cfg`
  compatibility, and jrp's decision on anything permanent.
- **The identity these edges build** ([section](#the-identity-these-edges-build),
  recorded 29 November 2026 at jrp's request). A reference convolver:
  verifiable, transparent, light on the system and hard to surprise, with
  three pillars (audibly exact, sound-aware efficiency; never silently
  wrong; a live engineering tool). Which users it leads with is not
  chosen: the ranked order stays in the absence of better evidence
  ([decision 8](#decisions-for-jrp)).

Contents: [by task](#by-task-what-convolver-offers-and-what-comes-next) ·
[the products compared](#the-products-compared) ·
[edges Convolver already has](#edges-convolver-already-has) ·
[limitations users cite](#limitations-users-cite) ·
[before an item starts](#before-an-item-starts) ·
[ranked edges to build](#ranked-edges-to-build) ·
[automatic gain](#automatic-gain) ·
[other convolvers and algorithms](#other-convolvers-and-algorithms) ·
[sound-aware optimisation](#sound-aware-and-platform-aware-optimisation) ·
[the identity these edges build](#the-identity-these-edges-build) ·
[not pursued](#not-pursued) · [non-negotiables](#non-negotiables) ·
[decisions for jrp](#decisions-for-jrp) · [sources](#sources)

## By task: what Convolver offers and what comes next

jrp's positioning of 12 December 2026, by the job a user brings. "Now" is
what `main` does at `d4eeb4e`, with the page that shows it; "next" names
the ranked items that would improve that job. The public statement is the
README's opening, its [four demonstrations](../../../README.md#four-demonstrations)
and [what sets it apart](../../../README.md#what-sets-it-apart).

| Task | Now | Next |
| --- | --- | --- |
| Room correction | Plays the IR file or `.cfg` a design program wrote, with no added latency by default, and a [configuration list](../../use/plugin-filters.md#configuration-lists) with a filter for each sample rate; Gain mode Clip-safe for a filter that boosts | Filter banks switched from the listening chair, level-matched (EDGE-4, VST3-2), with loudness filters for quiet listening (EDGE-24); see the response (EDGE-2); report the filter's own delay (EDGE-13) |
| Loudspeaker crossovers | One `.cfg` of up to 16 inputs and outputs in VST3 and AU, with routes, gains and per-driver delays, in one instance; no full-range audio reaches a tweeter when it fails or Convolver's own bypass is on ([check a crossover in a host](../../use/check-a-crossover-in-a-host.md)) | Each output's mute, solo, trim, delay and polarity while it plays (EDGE-20); delays finer than a sample (EDGE-9); the filter's own delay (EDGE-13); stages combined offline (EDGE-22) |
| Convolution reverb | Mono, stereo and four-channel true-stereo IR files without a `.cfg`; a 30 s stereo reverb took 0.9% of a core on the maintainer's M5 Max at Latency 0, measured with 0.22.17 ([measured load](../../../README.md#measured-load)); VST3 and the Audio Unit report the tail, so an export keeps it | Import IR collections without writing a configuration (EDGE-19); pre-delay, start, length and fades (EDGE-6); decay shaping deferred (EDGE-7) |
| Designing filters | Auto-Reload While Window Is Open plays a design program's saved change within a second or two; the project saves the version that played; `--compare` checks a host's render ([Convolver's window](../../use/plugin-window.md#what-the-window-shows)) | Keep the previous version when a file is reloaded and compare the two (EDGE-4); see the difference (EDGE-2) |
| Moving projects | A project keeps the whole filter, and a whole list, and plays without the original files; 64 MiB at most ([size limit](../../use/plugin-filters.md#when-a-filter-does-not-fit)) | Filters larger than the limit (EDGE-12) |
| Publishing IRs | A collection packaged as a list, checked with `--validate --profile portable-paths`, with presets and a `--compare` check for users ([publish filters](../../use/publish-filters.md)) | Building the list from a folder, and exporting a portable preset, in the window (EDGE-19) |
| Checking the result | Output tested against an independent double-precision convolution; renders of released presets kept and reproduced ([upgrade tests](../../../tests/upgrade/README.md)) | Publish reproducible comparisons and host evidence (EDGE-5, HOST-17); show whether the computer keeps up (EDGE-23) |
| Building larger systems | The C++ library and the command-line tool; a host's automation of the plug-in's settings | Control from other applications (EDGE-21); host checks for immersive layouts (EDGE-8) |

jrp's review of 12 December 2026 compared ten products from their own
pages that day: Altiverb 8, Reverberate 3, Pro-R 2, VintageVerb, Ableton's
Hybrid Reverb, Convology XT, SIR3, Hang Loose Convolver, mcfx_convolver and
Roon's convolution. Its lessons for Convolver: a reverb library's
recordings are much of its value, and sound design would need substantial
development (both [not pursued](#not-pursued)); loading unfamiliar IR
collections should be effortless (EDGE-19); users expect sample-rate
management to look after itself (EDGE-1, done; IO-2's conversion is jrp's
decision); and level-matched switching between filters already exists in
room-correction convolvers (EDGE-4).

### Practical comparisons at 0.22.87

jrp's summary, on 12 December 2026, of earlier Mac comparisons with
Convolver 0.22.87, published on 5 December 2026: REAPER's bundled ReaVerb,
with [`compare_reaverb.py`](../../develop/host-testing.md#compare-the-published-plug-in-with-reaverb),
and mcfx_convolver. The results stay on his Mac, not in the repository,
and were not repeated with a later version.

| Task | Finding |
| --- | --- |
| Ordinary stereo convolution | ReaVerb and Convolver both reproduced the reference accurately |
| Live monitoring | Both added zero samples in the cases tested |
| Editing a reverb tail | ReaVerb was more convenient (EDGE-6) |
| Revising a six-output crossover | Convolver's single configuration was much simpler than the six-instance ReaVerb arrangement tested |
| Moving projects | Convolver embedded its filter; ReaVerb worked when its external files were collected with the project |
| Multichannel | mcfx also handled the crossover and recalled it from the project; Convolver accepted the existing `.cfg` directly |

The discipline jrp drew from them: when someone already has a good
reverb, give them a concrete reason to install Convolver beside it.

## What BruteFIR's users show

jrp's study of 12 December 2026 read BruteFIR's manual and release
history, its development history, user discussions, installations and
published research that used it. BruteFIR, by Anders Torger, was first
released in 2001; in November 2025 it moved from several processes to
threads, and its manual calls it an established reference convolution
engine. Its value to this plan is evidence: people have built and run real
systems with it for over two decades, so what they asked for and used shows
demand better than speculation. jrp's aim from it: Convolver as the
modern, cross-platform equivalent of BruteFIR for the plug-in era, keeping
its own strengths in low latency, portable projects, diagnostics and
verifiable results. The sources, named here without links as
[sources](#sources) explains, are listed there.

| BruteFIR capability | Evidence of use | Convolver on `main` | jrp's priority |
| --- | --- | --- | --- |
| Switching between preloaded filters | Strong: a 2011 question on switching banks by remote control, answered with configurations and scripts; a 2019 installation switching room corrections and loudness filters by infrared remote | Replacement with a crossfade, and a configuration list that follows the format; no selectable bank | High (EDGE-4, VST3-2) |
| Each output's mute and level during playback | Strong: a 2025 discussion of delay and polarity measured in REW, whose author then asked how to change the output delay through the running command interface; a fault report on muting single outputs of ten-channel interfaces, fixed in later releases | Per-output meters (PLUG-10) and the routing gains a configuration sets | High (EDGE-20) |
| Remote and scripted control while it plays | Strong: sockets, pipes and scripts, several changes applied together at a block boundary; research systems (Parma's virtual microphones, the Binaural Sky) driving it from other programs | Host automation of its parameters, and Auto-Reload | High (EDGE-21) |
| Changing a channel's delay while it plays | Good: the same 2025 discussion | Whole-sample delays set in the configuration, which needs a new filter preparation | High (EDGE-20) |
| Volume-dependent correction | Good: the 2019 installation's loudness filters; Volumio's BruteFIR plug-in chose among up to seven filters by volume (VoBAF) | None | Medium (EDGE-24, through filter banks first) |
| Filters in series | Good: a 2025 question on a 65,536-tap filter followed by a short one | Parallel paths in one matrix, or several instances | Medium (EDGE-22, combined offline) |
| Delays finer than a sample | Some: hundredths of a sample, changeable while playing | Whole samples, truncated | Medium (EDGE-9) |
| A real-time load figure | Some: the "real-time index", above 1.0 when processing cannot keep up | Developer benchmarks only | Medium (EDGE-23) |
| More than 8 channels in a plug-in | Strong in specialist systems | 16 × 16 in VST3 and AU, fixed LV2 layouts up to 16 × 16, 256 channels in the command line | Specialist (EDGE-8) |
| A built-in graphic equaliser | Little evidence of demand | Filters designed elsewhere | Low: [not pursued](#not-pursued) |

Two research systems show convolution as a controlled component: Parma's
3D virtual microphones synthesised seven steerable microphones from 32
capsules, preparing changes in 32 spare filters and crossfading between
positions; the Binaural Sky changed binaural room responses with the
listener's head position in one BruteFIR instance and fed 22 loudspeakers
and a subwoofer from a second. No BruteFIR performance comparison was run
for the study; EDGE-5 would publish one.

## The products compared

These are representative products, not a market-share ranking: the
reverbs come from LANDR's 2026 list of recommended reverb plug-ins (an
editorial list), and the room-correction convolvers are the ones Convolver's
[other programs](../../use/other-programs.md) page and its users' forums
name. The features come from each vendor's page or a review, as dated in
[sources](#sources), checked on 6 or 7 November 2026. Rows from a review or
news item describe the product at that date, not necessarily now (Waves,
2005; Reverberate's latency, from Reverberate 2). On 14 December 2026
every row was checked again and Hang Loose Convolver's brought up to 2.14;
the rows after X-MCFX were added that day: the players that read the same
filters (Roon, JRiver, HQPlayer, Equalizer APO) and the convolution
plug-ins that run on Linux (Fog Convolver 2, LSP Impulse Responses, x42
zconvolver). Features not stated there are left blank rather than
guessed. The algorithmic reverbs that lead
LANDR's list (Valhalla VintageVerb first) use no impulse responses, so they
are not compared here, but they set what users expect of CPU, latency and
ease of use.

| Product | What it is | Platforms and formats | Channels | Latency | Impulse-response handling | Price and licence |
| --- | --- | --- | --- | --- | --- | --- |
| Altiverb 8 (Audio Ease) | Convolution reverb with a library of sampled spaces | macOS and Windows (Windows since 8.2.3, 7 April 2025); VST3, AU (macOS), AAX | Regular: mono and stereo, up to 96 kHz; XL: up to 9.1.6, Dolby Atmos, up to 384 kHz | | Decay, three-band damping, size, attack, pre-delay, positioner, EQ; an IR tool for making responses | €499 (US$520), XL €849 (US$899); iLok licence, activated on the computer without a key |
| Reverberate 3 (LiquidSonics) | Convolution reverb with modulation and layered "Fusion-IR" responses | Windows, macOS; VST2, VST3, AU, AAX | Stereo and true stereo | Reverberate 2: zero, or up to 8192 samples to save CPU | Re-decay 0.25–1.75×, two-crossover contour, crop, envelope, resampling stretch, EQ | US$99; iLok |
| Seventh Heaven (LiquidSonics) | Fusion-IR convolution reverb | | | | | US$69 (LANDR) |
| Space Designer (Apple; Logic Pro 10.2 help) | Convolution and synthesised-IR reverb | Logic Pro only | Mono to surround | 128 samples at the original rate; delays the dry signal to match | IR start, perceived-volume compensation, synthesised responses | With Logic Pro |
| Waves IR-1, IR-L, IR-360 (2005 news item) | Convolution reverbs | IR-360 then Pro Tools HD only | IR-360: mono or stereo to 5.0, 5.1 to 5.1 | | IR-1: start, early-reflection build-up, wet and dry gain; IR-L: reverb time, start, length, low-CPU mode, up to 96 kHz | Commercial |
| Hang Loose Convolver 2.14 (Accurate Sound) | Room-correction convolver, and a standalone player | Windows, macOS, Linux (Ubuntu) and Raspberry Pi; a standalone application, which can run without a window, controlled from a web interface or its API; VST3, AU and AAX | Sources up to 7.1.4, routed by speaker position; its channel limit is not stated in the sources | Zero-latency engine, with non-uniform partitioning added in 2.14; reports the filter's own latency to the host | The `.cfg` specification, with input and output delays to 0.1 ms and channel weighting and summing; imports Acourate, Audiolense, Focus Fidelity, rePhase, DRC-FIR and REW filters; loads the `.cfg` for a new rate, otherwise resamples the filter; several filter sets switched in real time, level-matched by autogain; meters before and after convolution; the standalone application plays from CoreAudio or ASIO, UPnP, DSD up to DSD512 (converted to PCM) and WavPack | US$129, perpetual, six activations, free upgrades; 14-day trial |
| CamillaDSP 4.1 | Audio-device DSP engine, not a plug-in; a native PipeWire backend since 4.0 | Linux, macOS, Windows | Any, through mixers and, since 4.0, a mixer matrix | Set by its chunk size (segmented convolution) | WAV, raw and text filters; `$samplerate$` in a filter's path picks a file per rate; resamples the signal, not the filter; AVX+FMA and NEON convolution kernels since 4.1 | Free, GPL-3.0 |
| KlangFalter (HiFi-LoFi; checked 7 November 2026) | Open-source convolution reverb, last updated in 2019 | macOS AU, VST2, VST3; Linux via DISTRHO Ports | Mono, stereo, true stereo | Zero (two-stage partitions, tail on a thread that the audio thread waits for) | Pre-delay, start, end, attack and decay envelope, reverse, stretch, two-band EQ, energy auto gain (on by default) | Free, GPL-3.0 |
| REEV-R 1.4 (tiagolr; 22 January 2026) | Open-source convolution reverb with rhythmic modulation | Windows, Linux, macOS; VST3, LV2, AU | Stereo, true stereo | Zero (KlangFalter's engine) | Stretch, trim, reverse, attack, decay, EQ and per-frequency decay; energy normalisation always on, never boosting; replacement warmed with recent input | Free, GPL-3.0 |
| X-MCFX 1.0.4 (fork of mcfx_convolver 0.6) | Multichannel matrix convolver for ambisonics and arrays | Windows, macOS; VST2, VST3; Linux untested | Up to 128 × 128 | | Whole matrix from one multichannel WAV | Free (GPL-3.0, per its repository) |
| Roon (Roon Labs) | Music player with built-in convolution | Its server on Linux, macOS, Windows | Any the zone plays; users report stutter beyond two channels on slower servers | | A WAV, or a ZIP of WAVs and `.cfg` files with relative paths, but no `.cfg` that lists others; picks the closest rate and layout and resamples the filter when no rate matches; one user reported a level jump with resampled playback | With a Roon subscription or lifetime licence |
| JRiver Media Center | Music and video player with built-in convolution | Windows, macOS, Linux | Up to its output's channels; a single IR file holds one channel per output | A linear-phase filter's own delay; a video offset compensates it | Part of the `.cfg` format: input weights and summing, but not input delays, several outputs in one path, output weights or multi-pass convolution; picks a `.cfg` by a rate in its name (such as `_441`) since MC18 | Commercial |
| HQPlayer (Signalyst) | Upsampling player with a convolution engine | Windows, macOS, Linux | Multichannel through its pipeline matrix: a source channel, its filters and an output per path | | Mono WAV filters, scaled to any rate; the matrix saves several configurations to switch between | Commercial |
| Equalizer APO | System-wide equaliser for Windows, not a plug-in | Windows | Any | Low; a linear-phase filter's own delay plays (libHybridConv) | `Convolution:` names a WAV; reloads a changed file in its folder | Free, GPL-2.0 |
| Fog Convolver 2.4 (AudioThing) | Creative convolution reverb | Windows, macOS, Linux since 2.1; VST2, VST3, AU, AAX, CLAP | Stereo; true stereo from one quad IR or two IRs; mid/side since 2.4 | | Two IR slots in series or parallel, LFOs, filters, effects and an IR generator; 660 or more IRs included | US$69 |
| LSP Impulse Responses (Linux Studio Plugins) | Open-source convolver for cabinets, equalisation and reverb | Linux; VST, VST3, LV2 and standalone | Mono and stereo | Zero | One IR file per channel | Free, open source |
| x42 zconvolver (Robin Gareus) | Open-source convolver for Ardour | Linux; LV2 | Up to true stereo (four channels) | Zero, or one host block to save CPU | Presets, or a user-chosen IR with gain controls | Free, open source |

### Hang Loose Convolver 2.14

Checked on 14 December 2026 against Convolver 1.3.22. Since the 2022
review that the first comparison used, Hang Loose Convolver has become a
standalone player and network renderer as well as a plug-in. Where it now
leads, and the section that covers each gap:

- **Comparing filters**, level-matched, which is its main purpose: rank 1,
  [section 9](#9-compare-two-filters-level-matched).
- **A filter's own delay** reported to the host:
  [section 5](#5-report-a-filters-own-delay).
- **Resampling** a filter for a rate it was not made for: IO-2, in
  [section 1](#1-a-filter-for-every-sample-rate).
- **Meters** with RMS and peak hold, before and after convolution:
  [section 15](#15-an-outputs-panel) meters outputs only.
- **Sources up to 7.1.4**: [section 13](#13-layouts-beyond-8-channels).
- **Importing** the output of Acourate, Audiolense, Focus Fidelity,
  rePhase, DRC-FIR and REW: [section 14](#14-import-ir-collections).
- **AAX**, and playing outside a host (CoreAudio, ASIO, UPnP, DSD,
  WavPack, a web interface and an API): AAX is [not pursued](#not-pursued);
  the closest edge is [control from other applications](#16-control-from-other-applications).

Convolver keeps its lead in the edges [below](#edges-convolver-already-has):
free source, plug-ins on Linux, output checked against an independent
reference and against the command line, failing safely, explaining itself
and filters saved in the project. Its Auto-Reload, 32-bit Windows package
and Equalizer APO export have no counterpart in Hang Loose Convolver's
sources.

### What the other rows show

From the check of 14 December 2026:

- **Resampling the filter is the norm among players.** Hang Loose
  Convolver, Roon, HQPlayer and PipeWire's own convolver all fit a
  filter to a rate it was not made for; Convolver plays silence and says why. Roon's reported level jump is
  the fault IO-2 must avoid
  ([a filter for every sample rate](#1-a-filter-for-every-sample-rate)).
- **Reading the whole `.cfg` format is a real edge.** JRiver, one of the
  format's main readers, documents that it skips input delays, output
  weights and paths with several outputs, and Roon refuses a `.cfg` that
  lists others; Convolver reads all of them, and lists of lists.
- **Switching saved configurations is common.** HQPlayer's matrix saves
  several to switch between, as Hang Loose Convolver switches filter sets:
  more evidence for rank 1
  ([section 9](#9-compare-two-filters-level-matched)).
- **Linux is less empty than it was.** Fog Convolver 2 is a commercial
  plug-in there, and LSP and x42 free ones, all for stereo or true-stereo
  reverb; none plays a multichannel `.cfg` in a plug-in, which Convolver
  does in LV2 and VST3. CamillaDSP 4 now reaches PipeWire directly, as
  Convolver's [PipeWire route](../../use/pipewire.md) does through
  PipeWire's `filter-chain` module.

## Edges Convolver already has

The links give the implementation or measurement behind each claim. The
numbers describe the builds on which they were measured.

| Edge | Evidence | Who it matters to |
| --- | --- | --- |
| **Correct, and checkable.** The engine's tests compare its output with a direct double-precision convolution computed independently of it, which catches audible faults: wrong routing, a misplaced block, a lost tail or delay. Precision beyond that is not the point: the float engine's worst error, 4.4e-7 of the output peak (−127 dB), cannot be heard, and any careful float convolver should reach a similar figure. | `native.engine` on 6 November 2026 (`f6895f3`, Linux x86-64, FFTW, Release): 4.4e-7 of the peak with the AVX2+FMA kernels, 3.8e-7 with the baseline kernels. Renders reproduce their samples ([decisions](../decisions.md)). | Room correction and crossovers, where a wrong filter is worse than no filter |
| **Fails safe.** A failed first load plays silence rather than unfiltered audio (at Mix below 100% the dry share still plays); a filter with different input and output counts, such as a crossover, has no dry signal, and bypass fades it to silence. | [Adapter contract](../../develop/plugin-contract.md), lifecycle tests (PLUG-7) | Crossovers: full-range audio never reaches a tweeter |
| **Explains itself.** A read-only Status parameter and the Convolver log say why audio is silent and what to do. | [Status and log](../../use/plugin-status.md), DIAG-1 to DIAG-4 | Anyone whose host shows no error |
| **Open and everywhere, in source.** Free, GPL; VST3, Audio Unit and LV2; macOS, Windows and Linux; command line, library and an Equalizer APO export; no copy protection. The [preview status](../status.md) lists downloads and host checks by platform. CamillaDSP and X-MCFX are free too; neither is a plug-in in all three formats. REEV-R is, as a stereo reverb without a matrix or `.cfg`; LSP and x42 offer free convolution plug-ins on Linux, up to true stereo. Convolver's edge is a multichannel `.cfg` player in all three formats. | [README](../../../README.md) | Linux users (of the commercial products above, Fog Convolver 2 runs there as a plug-in and Hang Loose Convolver as a standalone application), anyone without iLok |
| **Reads the files people have.** The `.cfg` format of Roon, JRiver and Audiolense (Hang Loose Convolver reads a `.cfg` too), with matrix routing, delays and fractional gains (JRiver's wiki says it reads no input delays, output weights or paths with several outputs), up to 256 channels in the command line, 16 × 16 in VST3 and AU, and fixed layouts up to 16 × 16 in LV2. | [Configuration](../../use/configuration.md), [other programs](../../use/other-programs.md) | Room-correction users moving between players |

Two things are parity, not edges, and are kept: subnormal numbers are
flushed while processing, as is common practice (JUCE's
`ScopedNoDenormals` does the same), so a reverb tail fading to silence no
longer slows every callback (PERF-15: the longest callbacks with a 30 s
filter fell from 37–43 ms to 8–12 ms, though its replacement still misses
the 5.3 ms half-period budget on that machine,
[archived record](../../archive/todo/2026-11-06-done-entries.md)); and the
host is told the exact latency, with Mix delaying the dry signal to match
([settings](../../use/plugin-settings.md#settings)), as Space Designer does.

## Limitations users cite

jrp's rule (7 November 2026): where Convolver can remove a limitation that
users cite, that comes first. The complaints below come from public forums
and vendors' own help pages, gathered on 7 November 2026. They are
individual reports. They show recurring problems but give no estimate of how
often users encounter them. The JUCE and HISE threads describe developers’
experience. The last two columns relate each report to Convolver and the
[criteria for starting work](#before-an-item-starts).

| What users cite | Where (when) | Convolver today | Candidate edge (section) |
| --- | --- | --- | --- |
| CPU spikes or dropouts with long responses at small host buffers; only one or two instances before the host overloads | Ableton's Hybrid Reverb FAQ advises a larger buffer or a shorter decay; JUCE forum: uniform partitions are not well suited to responses over a second (April 2018), and tiny host buffers mean frequent transforms (August 2018); Vienna Suite users report a limit of two instances (undated); HISE forum dropouts (2021–22) | Long filters use non-uniform partitions, and processing idles after the tail. The [workload measurements](../../develop/fft-measurements.md#supported-workloads) give callback time by filter, host block size and machine; [host check 9](../status.md#checks-left-before-publication) covers live playback and replacement | Ranks 2 and 3 |
| Zero latency costs a lot of CPU; a Hang Loose Convolver user asked to turn its zero-latency filter switching off to save CPU | The Gear Forum (January 2023); AV NIRVANA (1 November 2023) | The default adds zero engine frames. A larger Latency setting trades monitoring delay for CPU. Delay in the IR itself still plays ([latency and tail](../../use/plugin-settings.md#latency-and-tail)) | Rank 3 |
| Bounces drop out with convolvers that use a background thread, which a faster-than-real-time render outruns | HISE forum: Cubase Direct Offline Processing and Pro Tools (2021–22) | The convolution runs on the audio thread. [Gain mode](../../use/plugin-settings.md#settings) describes when an offline render waits for Estimated gain; [host checks](../../develop/host-testing.md) compare exported samples | Rank 3's [scheduling rule](#3-long-reverbs-at-low-cpu-and-latency) for any worker thread |
| Roon recommends a filter for every sample rate, and users lack some rates; resampled responses changed level (up to +9.6 dB at 192 kHz in JUCE's convolution), and one user's upsampled filters clipped; pops when the rate changes | Roon's guidance and users (October 2021); JUCE forum (March 2021 to June 2022); Audirvana with the Audiolense and Acourate convolvers (undated) | A configuration list plays the entry for the host's rate, but a plug-in keeps only that entry; a missing rate plays silence with a clear Status; nothing is resampled | Rank 1 |
| Memory per instance: hundreds of megabytes each for Steinberg's REVerence | Steinberg forum (February–March 2011) | Paths holding the same response share one set of filter spectra within an instance (PERF-35, December 2026), though each channel keeps its own input history; a filter over the 64 MiB saved-state limit is refused | Rank 2 (identical responses held once) |
| True-stereo files must be two stereo files of equal length named Left and Right; users are unsure how to give separate left and right filters | Ableton's Hybrid Reverb FAQ; Roon forum, where a user asked for a fuller guide for newcomers (April 2024) | True stereo needed a hand-written `.cfg` until EDGE-3 (25 November 2026); two stereo files still need one | Rank 4 |
| Long linear-phase room-correction filters delay the sound far beyond lip sync: about 0.7 s for 65,536 symmetric taps at 48 kHz | WiiM forum (5 April 2024) and miniDSP forum (undated), both about players and streamers | Reports the engine's latency only, not the filter's own delay | Rank 5, in part: it helps hosts that compensate plug-in latency, not players |
| A convolver says nothing about what went wrong, and `.cfg` variations need editing by hand | AV NIRVANA, a user of Hang Loose Convolver (1 November 2023; another user said it does log errors) | Status and the log explain refusals. The [compatibility table](../../use/other-programs.md#what-convolver-accepts) distinguishes supported syntax from checks in the other programs | Already an [edge](#edges-convolver-already-has) |
| The tap count shown is not the filter's | Roon forum (May 2023 to September 2024) | `--inspect` and the window report the rate, lengths, delay and peak of what is loaded | Already an edge; EDGE-2 adds the response |

Three checks follow directly from user reports, and the reports behind
them are cited in pull request #410. Since 1 December 2026 the
`native.journeys` test checks the output part of each
([native production tests](../../develop/testing.md#native-production-tests)):
which entry plays after a rate change, the gain Estimated shows and plays
either side of its estimate, and a moved library's output, bit for bit. The
window's displayed entry, and a boosting
impulse's full-scale output against the gain the window recommends, remain
part of [HOST-17](../../../TODO.md#user-experience-and-distribution).

- **Hear the right filter after a rate change.** Roon users asked how to
  identify the active response, and an Audirvana user heard pops when the
  rate changed and changed back. Give the 44.1 and 48 kHz entries different
  echoes. Compare the rendered echoes and the displayed entry at selection,
  after a rate change and after reopening. A project currently embeds the
  selected entry. EDGE-1 covers saving several rates.
- **Know how much gain to use.** Users report both clipping and filters so
  quiet they seem silent. For a boosting impulse, compare the full-scale
  output against the gain the window recommends. For a long reverb, check
  the displayed gain while Estimated is being calculated and after it is
  applied. The [gain guide](../../use/plugin-settings.md#settings) gives the
  assumptions behind Clip-safe.
- **Reopen a session after its IR library moves.** Ableton and Cubase users
  describe changed or missing reverb after moving files. Convolver embeds
  the accepted filter. Save a project, quit, move the source folder and
  reopen. Compare the export with the original, including channel routing
  and the tail. See the [saved-filter limits](../../use/plugin-filters.md#when-a-filter-does-not-fit).

This search found nobody citing the lack of delays finer than a sample, a
response display or level-matched comparison, nor the saved-state limit,
which is Convolver's own. Those edges stay, ranked below the ones that
answer a complaint.

## Before an item starts

The complaints above show where to look. They do not show how common a
problem is among Convolver's users: an old complaint about another product
is a lead, not evidence that a fix deserves priority. So every EDGE item,
and PERF-2, starts only when it passes this gate (jrp, 7 November 2026),
as the [ranked list](#ranked-edges-to-build) describes:

1. **A reproducible Convolver limitation.** Shown with Convolver itself, by
   a test, a benchmark or a recorded host session, not only by a complaint
   about another product.
2. **An affected intended workflow.** The user journey it blocks or
   degrades, such as room correction in a player that hosts plug-ins,
   mixing with a long reverb in a DAW, or a bounce.
3. **A measurable acceptance criterion.** In the item's TODO entry, checked
   by an automated test or a stated measurement.

An item that does not pass stays listed and does not start. This keeps the
roadmap from turning into another long round of speculative hardening.

## Ranked edges to build

**Order since 12 December 2026** (jrp, [decision](../decisions.md#direction)).
His positioning review that day ([by task](#by-task-what-convolver-offers-and-what-comes-next))
put seeing and comparing filters first; his study of BruteFIR later the
same day ([what BruteFIR's users show](#what-brutefirs-users-show)) revised
that order towards controlling convolution while it runs, where two
decades of real installations give the strongest evidence of demand. It
replaces the order in force since 7 November 2026 (adjusted on
23 November and kept on 29 November), which put the limitations users
cite first; EDGE-1 and EDGE-3 from that order are done. The rank is an
order of work once an item passes the [gate](#before-an-item-starts), not
a promise to build it, and each item starts with the owner's decision its
section names ([decisions for jrp](#decisions-for-jrp)). Effort: **S**
about a pull request, **M** a few, **L** a design and several. Sections 1
to 13 keep their numbers from the earlier order so that links to them still
work; each holds the gap, the approach and jrp's question, and TODO holds
the acceptance criteria.

| Rank | Edge | Why (jrp) | Effort | TODO |
| --- | --- | --- | --- | --- |
| 1 | [Selectable filter banks, with level-matched comparison](#9-compare-two-filters-level-matched) | The strongest evidence of demand: users switching prepared corrections from the listening chair | M–L | EDGE-4, VST3-2 |
| 2 | [Each output's mute, solo, trim, delay and polarity](#15-an-outputs-panel) | Setting up and measuring a system without editing and reloading a configuration | M | EDGE-20 |
| 3 | [Show what a filter does](#8-show-what-a-filter-does), and its routing | Understanding a filter before anyone presses Play | M | EDGE-2 |
| 4 | [A filter's own delay](#5-report-a-filters-own-delay) and [delays finer than a sample](#7-delays-finer-than-a-sample) | Alignment for crossovers and correction, the applied delay shown in samples and milliseconds | S–M each | EDGE-13, EDGE-9 |
| 5 | [Publish the evidence](#10-publish-the-evidence), with real-world comparisons including BruteFIR | Turns technical claims into something users can verify | S–M | EDGE-5 |
| 6 | [Control from other applications](#16-control-from-other-applications) | Convolution as a component of a larger system | M–L | EDGE-21 |
| 7 | [Combine filters offline](#17-combine-filters-offline) | Filters in series without a more complex real-time engine | M | EDGE-22 |
| 8 | [Show whether the computer keeps up](#18-show-whether-the-computer-keeps-up) | Tells a user when to raise Latency | S–M | EDGE-23, built 17 December 2026 |
| 9 | [Filters larger than the saved-state limit](#6-filters-larger-than-the-saved-state-limit) and [layouts beyond 8 channels](#13-layouts-beyond-8-channels) | Larger filters and specialist channel layouts | M; M–L | EDGE-12, EDGE-8 |
| 10 | [Pre-delay, start, length and fades](#11-pre-delay-start-length-and-fades) | Conventional reverb editing | M | EDGE-6 |

Beside the ranks:

- **Volume-dependent correction** ([section 19](#19-volume-dependent-correction),
  EDGE-24) is served first by filter banks of externally designed
  loudness filters (rank 1); choosing one by volume needs a playback-volume
  reference that a plug-in cannot infer from its input.
- **Importing BruteFIR configurations** stays in CFG-2, starting with those
  that translate faithfully into Convolver's routing.
- **Not placed by the revision:** importing IR collections (EDGE-19, added
  by the positioning review), a reverb's loudness match (EDGE-14),
  HOST-17's host checks and the savings in today's engine (EDGE-11, ranked
  fifth by the positioning review) wait for jrp to place them; meanwhile
  EDGE-11 and EDGE-10 are tried only when a workload falls short, as their
  entries say. EDGE-15 waits for his decision; IO-2's conversion for a rate no filter was made for is still
  his decision ([a filter for every sample rate](#1-a-filter-for-every-sample-rate)).
- **Proposed on 15 December 2026, not placed:** [SOFA
  import](#20-sofa-import-for-binaural-listening) (EDGE-25) and [stereo
  width for reverb](#21-stereo-width-for-reverb) (EDGE-26) wait for jrp's
  decision on whether to support them.
- **Deferred:** [decay and damping](#12-decay-and-damping) (EDGE-7):
  elaborate decay shaping and modulation are well served by specialist
  reverbs.

Two edges already have open items and need no new one: a window that a
screen reader can use (VoiceOver, in VST3-11 and AU-6), which most
custom-drawn plug-in windows lack; and CLAP (HOST-2), on request.

### 1. A filter for every sample rate

**Order since 23 November 2026** ([decision](../decisions.md#direction)):
EDGE-1 first, with IO-2's documented route. A player that runs the
plug-in at each track's own rate, as a native-rate playlist does, needs
the right entry of a list at every rate, which no offline conversion can
give; it should also be clear which rate's entry plays. IO-2's explicit
conversion follows, for a rate no filter was made for. (From 12 November
2026 the conversion came first and EDGE-1 only if it proved inadequate.)

**Approach.** Keep each entry of a configuration list in the plug-in state
and play the one matching the host's rate; switch when the rate changes,
with the usual crossfade so there is no pop. For a rate with no filter, an
opt-in resampling of the filter when it loads (IO-2), with its level
preserved and its error stated, instead of silence.

**Gap.** Since EDGE-1 (7 December 2026) the plug-in keeps every entry of
a list and plays the one for the host's rate, so only a rate with no
entry plays silence. Hang Loose Convolver loads the matching-rate filter
when the rate changes and otherwise resamples the filter (2.14); Roon
picks the closest rate and resamples, HQPlayer scales one filter to any
rate, JRiver picks a file by the rate in its name and CamillaDSP picks a
file per rate; room-correction tools write one filter per rate.
Resampling the filter is common among the players compared. Users who lack a rate resample the filter themselves,
and the level faults reported for JUCE's resampled responses are what IO-2
must avoid. Mostly control-side work: the engine stays as it is, and
resampling changes only the filter that is prepared.

**jrp decides first.** The saved-state format (a new host state version),
with all the rates together inside the [saved-state
limit](#6-filters-larger-than-the-saved-state-limit); whether Convolver
resamples at all (today it never does; refusal stays the default).

**Steps and checks for an offline converter** (proposed on 15 December
2026, effort M if jrp approves one). This form writes a separate IR at the
chosen rate rather than resampling when the filter loads; which form, if
either, is jrp's decision. Convert 44.1 and 96 kHz IRs to 48 kHz and check
gain and physical delay with impulses and alias rejection with an
out-of-band tone. Write the result to a new file, check its length and
metadata and that the original is unchanged. Document how to select the
converted filter, and check that playback still refuses a mismatched rate.

### 2. Savings in today's engine

**Approach.** The first six candidates in the [experiments
table](#sound-aware-and-platform-aware-optimisation), four exact and two
rounding-only, each measured on PERF-3's workloads and kept only for the
gain stated there; sharing identical spectra first.

**Gap.** With a 64-frame host callback and the default 256-frame block,
every fourth callback does all the work, and that peak is what hosts and
users see. Silent input costs as much as music. A leading silence or zero
padding is multiplied like any other block. A mono reverb on both channels,
or one correction on left and right, was stored twice until PERF-35
(December 2026) shared it. True stereo reads
each input history twice and inverts four transforms for two outputs. All
of these are arithmetic estimates until PERF-3 measures them.

**jrp decides first.** Only the gains needed ([decision
4](#decisions-for-jrp)): the exact changes keep the output bit-identical,
and the rounding-only ones stay within the kernels' divergence bound.

### 3. Long reverbs at low CPU and latency

**Current position.** The non-uniform engine shipped in 0.13.2. The
[workload measurements](../../develop/fft-measurements.md#the-non-uniform-engine)
record what it achieved. The Apple silicon block-size measurements are complete.
[PERF-2](../../../TODO.md#fft-libraries-and-performance) still tracks host
check 9 and the CPU indication beside the Latency menu.

**Original approach (6 November 2026).** First measure long reverbs (10, 30 and 60 s; stereo and true
stereo; 48 and 96 kHz) in PERF-3, and take rank 2's savings. Then, in
PERF-2: non-uniform partitions (short blocks at the start for latency, ever
longer blocks for the tail); spreading the long blocks' work evenly over
callbacks, or onto a worker thread without locks, so no callback spikes;
and a cheaper replacement than running two whole engines together, for
example crossfading only the start of the filter, once what happens to the
old filter's sounding tail is specified (left to ring out, which keeps its
tail work running until it decays, or faded, which cuts it). Latency can
then be any value the partitions allow, not only a power of two, down to
zero with a direct (time-domain) head. The result passes the oracle tests
at every partition boundary, with the worst error reported, and keeps
everything `.cfg` defines (routing, delays, tail, reset).

**Scheduling rule for work off the calling thread.** It must be correct
under every way a host may call the plug-in: VST3's realtime, prefetch and
offline process modes, including a switch between them without another
`setupProcessing` call ([Steinberg's process
modes](https://steinbergmedia.github.io/vst3_doc/vstinterfaces/namespaceSteinberg_1_1Vst.html#details)),
the Audio Unit's offline render and LV2 hosts' free-wheeling. Prefetch and
offline calls can come faster than real time, so a worker's results must be
ready when their samples are needed, never assumed from elapsed wall-clock
time. Any call, flagged or not, may come faster than real time (REAPER's
anticipative FX processing does so without a flag), so a mode flag may
tune scheduling but never ensures correctness. Otherwise bounces
drop out, as reported on the HISE forum. Today's engine is synchronous, so
this is a requirement on a future design, not a defect.

**Baseline before PERF-2.** Every block of a filter was processed for every engine block: with
256-frame engine blocks, a 30 s filter at 48 kHz is about 5,600 blocks, so
each engine block costs about 1.4 million complex multiply-adds and reads
12 MB of filter spectra per path (a 512-frame host callback runs two engine
blocks); the multiply-accumulate dominates (the FFTs were a few per cent of
the work in the October FFTW measurements). These are arithmetic estimates.
With a 30 s filter the longest 512-frame callbacks took 8–12 ms of a
10.7 ms period on a cloud machine (PERF-15), and a replacement misses its
budget. Latency is a power of two from 64 to 4096 frames in VST3 and the
Audio Unit (LV2 stays at 256); Reverberate 2 offers zero, Space Designer
128 samples. That non-uniform partitions would cut this by about an order
of magnitude for filters this long is a hypothesis from the general
literature, not an established result here; PERF-3's measurements and a
prototype in the benchmark harness test it.

**Experiment (7 November 2026).** A prototype on the PERF-2 branch
([measurements](../../develop/fft-measurements.md#long-reverbs-and-zero-latency))
answers the hypothesis on a cloud VM: non-uniform partitions (blocks of 64,
256, 1024 and 4096 frames, then 8192 for the rest), with a direct sum of the
first 64 taps for zero latency, took about 15 to 35 times less CPU than
the uniform engine at Latency 256 for 30 and 60 s stereo reverbs (a 60 s filter:
2.7–4.8% of a core against 90–136%), passed the double-precision oracle
(worst −131 dB), and cost no more at zero latency than at 256. Spreading
each large block's work over the callbacks of its slack, on the calling
thread, kept the worst 64-frame callback near 0.2 ms; without spreading, or
with KlangFalter's inline tail, single callbacks took 3 to 8 ms. A worker
thread cost two to three times the CPU and did not help, so the
recommendation is no thread: the spread schedule is synchronous, so it is
correct in realtime, prefetch and offline processing without the
scheduling rule's machinery.

**Other convolvers and algorithms.** The design combines what WDL (Cockos),
LSP and zita-convolver each do, and no algorithm beyond partitioned
convolution beats it with exact output; block sizes still need tuning on
each platform ([review](#other-convolvers-and-algorithms)).

**Decided (jrp, 7 November 2026).** "I want to get to a working release
before revising the core algorithm": the experiment and these findings stay
in a draft pull request, and the engine is to adopt the new design after
the release, not before. Once it does:

- **Zero latency is the plug-ins' default**, as reverb users expect
  (KlangFalter, REEV-R, WDL and LSP are zero-latency, and Reverberate
  offers zero): no delay to compensate, nothing for Mix to align, and live
  monitoring works. The Latency setting stays ("Users will want control"),
  and shows what a larger value saves (jrp: "with an indication to the user
  of any gain from moving away from it"), as a figure measured for the
  loaded filter or a measured range, never an unmeasured claim.
- **A new filter plays as soon as possible**, as it does today (a short
  crossfade from the old filter, whose tail is faded, not left to ring
  out): jrp expects a load to take effect at once. Letting the old tail
  ring out ("spillover" on guitar and live-sound processors, for preset
  changes between songs) and warming the new filter with recent input
  (REEV-R) are not pursued: jrp expects few users to switch filters often,
  and room correction, Convolver's first use, wants the new filter at once.
- The change is a DSP change under the
  [non-negotiables](#non-negotiables), with the oracle at every partition
  boundary and the block sizes tuned on each platform.

### 4. Reverb file layouts without a `.cfg`

**Approach.** Mono on stereo, and true stereo as one four-channel file or
two stereo files, load without a hand-written configuration.

**Done (EDGE-3, PR #292, 25 November 2026).** A filter with one input and
one output plays on each channel, and a four-channel IR file on stereo plays
as true stereo in the order LL, LR, RL, RR, which REVerence, SIR3, IR.lv2 and
KlangFalter use; a file marked as Ambisonic B-format is never taken for true
stereo, and an exact match always wins
([configuration](../../use/configuration.md#mono-and-true-stereo-ir-files),
[decision](../decisions.md#configuration-and-sound)). Two stereo files as
one true-stereo filter, as Ableton takes them, still need a `.cfg`; that waits
until a user asks.

### 5. Report a filter's own delay

**Approach.** An opt-in setting adds the filter's delay to the latency
reported to the host, as linear-phase equalisers report theirs, so a host
that compensates plug-in latency keeps picture and sound in sync. The delay
is, at first, either given by the user or a common linear-phase delay that
Convolver verifies across the paths concerned: the centre of symmetry of
each symmetric path, checked to be the same for all of them. A filter's
largest coefficient is not its delay: `[1, 0, 1]` has one sample of group
delay while its peaks are at samples 0 and 2, because a symmetric filter's
group delay is its centre of symmetry ([Smith, linear-phase
filters](https://www.dsprelated.com/freebooks/filters/Filters_Preserving_Phase.html)).
Proposed handling, for jrp to confirm:

- **Each path's delay is its whole delay:** its centre of symmetry plus the
  input and output delays the configuration gives it, because a `.cfg`
  delay moves the centre.
- **Symmetry is checked within a stated tolerance**, for example every
  coefficient pair equal to within 1e-6 of the path's peak; a path outside
  it is not linear-phase, and only a user-given delay applies.
- **Paths whose delays differ:** the option adds nothing and the Status says
  why, offering a user-given delay instead.
- **A fractional delay:** an even-length symmetric filter's centre lies
  half-way between two samples, and the plug-in formats report latency in
  whole samples, so the delay is rounded down and the half sample left over
  is stated in the report. The plan's own example (65,536 taps) is such a
  filter.

The wet convolution is unchanged. Mix and bypass delay the dry signal by
the reported latency, so a Mix between 0 and 100% sounds different with the
option on, and the dry path needs a buffer as long as the reported delay
(for example about 0.7 s per channel for 65,536 symmetric taps at 48 kHz;
an example, not a maximum) instead of one block. The latency is fixed for a
processor's life ([adapter contract](../../develop/plugin-contract.md)),
so a replacement filter with a different delay needs the host to restart
processing.

**Gap.** Long linear-phase room-correction filters delay the sound far
beyond lip sync. Convolver reports its engine latency only, so the host
cannot compensate for the rest. Players that do not host plug-ins do not
benefit, so this answers the lip-sync complaint only in part.

**jrp decides first.** Whether to offer it; user-given only or also
verified linear-phase; the proposed handling above; what a replacement with
a different delay does.

### 6. Filters larger than the saved-state limit

**Approach.** Let the plug-ins accept a long filter whose samples exceed
64 MiB, by a storage the owner chooses: for example the samples compressed
without loss, or a reference to the file with its hash and a clear refusal
when the file is missing or changed.

**Gap.** A plug-in refuses a filter it cannot save, and the saved state
holds the filter's samples, up to 64 MiB ([plug-in state
format](../../develop/plugin-state-format.md#host-state)). A 60 s
true-stereo filter at 96 kHz is four responses of 5.76 million float
samples, about 88 MiB: the command line renders it, but no plug-in accepts
it. PERF-3 therefore keeps core and command-line benchmarks apart from
supported plug-in workloads and records the encoded state size beside CPU
and memory. The same budget covers every rate kept by EDGE-1 and both
filters held by EDGE-4. Nobody was found citing this limit; it is
Convolver's own, and long reverbs reach it.

**jrp decides first.** The storage, and what a project carries when it
moves to another machine.

### 7. Delays finer than a sample

**Approach.** An opt-in fractional part for each delay, baked into the
prepared filter (a band-limited fractional delay), so no separate delay
stage runs while playing. Baking may lengthen the filter and so add blocks;
the added taps, processing cost and integer delay are measured, and the
supported bandwidth and approximation error stated.

**Gap.** `.cfg` delays are truncated to whole samples, a compatibility rule
that stays. One sample at 48 kHz is about 7 mm of speaker distance, which
matters when aligning a crossover's drivers.

**jrp decides first.** How the finer delay is given (a setting or an
option, never a change to `.cfg` syntax).

### 8. Show what a filter does

**Approach.** Magnitude, phase, group delay and the decay (energy-time) of
each path, as data from `--inspect` (S) and as a plot in the window (M).

**Gap.** The report gives rate, lengths, delay and peak, not the response.
Room-correction users check filters in REW; reverb users expect to see the
decay.

**Design.** On 12 December 2026 jrp asked for a graphical area with
selectable views (impulse, frequency, phase and group delay, decay, and
routing), useful before anyone presses Play. Its
[design](2026-12-12-filter-banks-outputs-and-display.md#the-filter-display), with jrp's
decisions of the same day (the mock-up as the visual baseline, and the
acceptance in TODO's EDGE-2), is steps 5 to 7 of that plan.

### 9. Compare two filters, level-matched

**Since 12 December 2026: selectable filter banks** (jrp, rank 1, with
VST3-2). A bank holds several treatments of the same audio, each with its
own sample-rate variants; jrp's example: A the original room correction,
B a revised one, C quiet listening, D another listening position, E
cinema, F an uncorrected reference that keeps the crossover. The window,
host automation and the host's program selection switch between them,
so a host or an external controller can too, with the usual crossfade and
optional level matching. A bank is kept separate from a configuration
list: a list follows the audio's format, a bank chooses between treatments
of the same format. Comparing two filters, below, is a bank of two.

**Approach.** Hold two filters and switch between them with the existing
crossfade, at matched loudness. Preparing the second filter only when a
comparison starts keeps everyday memory as it is: a 30 s true-stereo
filter took 76 MiB playing and 165 MiB while being replaced
([measurements](../../develop/fft-measurements.md#supported-workloads)).

**Gap.** Hang Loose Convolver switches filter sets in real time, with level
matching: its autogain sets each filter's gain to unity as a starting
point for matching by ear. It is the product's main purpose. Convolver
replaces one filter with another.

**jrp's addition (12 December 2026).** When Auto-Reload replaces a file,
keep the previous version for a while so it can be compared with the
revised one: A the previous filter, B the new one, optional level
matching, an overlay of the difference (EDGE-2), an optional blind
comparison, then keep A or B. The
[design](2026-12-12-filter-banks-outputs-and-display.md#filter-banks) covers banks and
this comparison in steps 1 to 3.

**Evidence.** BruteFIR users have asked about, and scripted, switching
preloaded filter banks by remote control since 2011, and one installation
of 2019 kept
several room corrections and two loudness filters for quiet listening
([what BruteFIR's users show](#what-brutefirs-users-show)).

**jrp decided (12 December 2026).** Eight slots in a new saved-state
version within the limit together; host switching only for banks prepared
inside the load, so a render never switches late; the Filter Slot
parameter, Filter Bank program list and `filter_slot` port; matching by
EDGE-14's measure to the quietest filter, attenuation only
([jrp's decisions](2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions)). How a
bank is written in a configuration file (CFG-4) is still open.

### 10. Publish the evidence

**Approach.** The supported plug-in workloads (CPU, memory and saved-state
size), long reverbs included (from ranks 2 and 3), with CPU measured beside
open convolvers (CamillaDSP, BruteFIR, mcfx) on the same machines (M); and
a user page saying the output is correct, with a null test anyone can run
with `--compare` against a shipped reference render (S).

**Gap.** The evidence exists only in test logs; none of the products above
publishes CPU figures for stated workloads.

**jrp decides first.** Which claims the user guides make.

### 11. Pre-delay, start, length and fades

**Approach.** A reverb's pre-delay, start, length and fades, computed when
the filter loads, not on the audio thread.

**Gap.** Every reverb above has them; Convolver has delays in `.cfg` only.

**jrp decides first.** Parameter IDs and how they are saved.

### 12. Decay and damping

**Approach.** Shorten or lengthen the decay, per band, by reshaping the
response when it loads.

**Gap.** Altiverb (decay, three-band damping) and Reverberate (re-decay,
contour) have it.

**jrp decides first.** Whether to do it at all, after EDGE-6 is used.

### 13. Layouts beyond 8 channels

**Approach.** Immersive layouts such as 7.1.4, 9.1.6 and 16 × 16.

**Adapter checks.** VST3 and AU accept up to 16 channels on each bus
([channel layouts](../../develop/plugin-identities.md#channel-layouts)).
The host supplies the order. The plug-in identities, state format and
64 MiB limit stay the same. In VST3 and AU, importing a list again can
bring in more entries, as [the list guide](../../use/plugin-filters.md) explains.

**Still to check.** In a host, verify the negotiated buses, routing and
project recall at 12 and 16 channels. Reopen stereo and eight-channel
projects saved with the old limit and compare their sound and channel
counts. LV2 gained fixed 12→12 and 16→16 layouts and Ambisonics 4→4,
9→9 and 16→16 on 15 December 2026 (LV2-16); each further layout needs a
permanent identity and a decision from jrp.

### 14. Import IR collections

Added by jrp on 12 December 2026 (EDGE-19); his BruteFIR revision did not
place it, so it waits for him to.

**Approach.** Someone should be able to play a sophisticated collection
without learning the configuration language, while specialists keep all
of it. jrp's list to investigate: dropping a pair of true-stereo WAV files
(left and right halves) on the window; dropping a folder holding several
rates and being offered a configuration list built from it; showing which
rates the collection has, which are missing and which entry plays;
recognising common channel arrangements, asking where one is ambiguous;
an optional offline conversion of a reverb at an unsuitable rate (IO-2's
conversion, his decision); and exporting a complete portable preset for
another Convolver user.

**Gap.** Convolver plays a stereo, mono or four-channel true-stereo file
directly (EDGE-3), and a list chosen in the window follows the host's rate
(EDGE-1), but a collection split into several files, or a folder of rates,
needs a `.cfg` or list written by hand; the
[publishers' guide](../../use/publish-filters.md) is today's answer for
people who share filters.

**jrp decides first.** Which of these to build, what the window writes
(a list file beside the IRs, or only the saved state), and whether
conversion is offered at all.

### 15. An Outputs panel

Added by jrp on 12 December 2026, rank 2 (EDGE-20).

**Approach.** An optional panel, built on the per-output meters (PLUG-10),
with each output's level, trim, delay, polarity, mute and solo. jrp's
illustration for a three-way stereo crossover: six rows, Left bass to
Right treble, each with its level in dB, a trim such as −1.0 dB, a delay
such as 0.32 ms, polarity + or −, and Mute and Solo boxes. A user isolates
one driver, measures it, aligns it and listens again without editing and
reloading the configuration. Changes are smoothed, the crossover's
filtering stays in place throughout (solo mutes the other outputs, it
never bypasses the filter), and failure behaves as it does now.

**Gap.** Trim, delay and polarity are set only in the `.cfg`; a delay
change needs a new filter preparation.

**jrp decided (12 December 2026).** Saved with the project, beside the
filter bank; host automation deferred; Trim −24 to +12 dB, Delay 0 to
50 ms in whole samples; mute over solo; settings never applied to another
speaker layout. The [design](2026-12-12-filter-banks-outputs-and-display.md#the-outputs-panel)
is step 5 of that plan.

### 16. Control from other applications

Added by jrp on 12 December 2026, rank 6 (EDGE-21).

**Approach.** A documented control interface for the standalone engine,
local and suitable for Python and other programs: select a prepared filter,
load a replacement, apply a group of changes together at one block,
adjust channel gains, delays and mutes, and read the output peaks, the
processing status and which filter is active. Network access is left to
the controlling program. Plug-ins use the host's own control facilities
(automation, program changes) wherever they can.

**First implementation.** A streaming program reads and writes raw PCM.
A separate local channel carries newline-delimited JSON (NDJSON). A
Python client can relay the same requests from a browser. The program
uses the shared processor for replacement, gain, gain mode, mix, bypass
and output meters. A group of changes must take effect together at a
block boundary. Prepared slots and individual output settings follow
their shared implementations in EDGE-4 and EDGE-20.

**First playback check.** Stream a known signal through the running
processor. Change several settings together, read back the active
filter and output peaks, and check the samples at the boundary. Repeat
with a filter the player cannot load. The whole group must be refused
and the previous filter must keep playing. The browser may select only
files the operator named at launch. The
[first paced check](../../archive/test-results/2026-12-20-edge-21-paced-playback/README.md)
played music in real time while a browser applied seven changes; a
listening check is still owed.

### 17. Combine filters offline

Added by jrp on 12 December 2026, rank 7 (EDGE-22).

**Approach.** A tool that takes compatible filters in series, such as room
correction, then a listening-level correction, then a crossover with a
correction per driver, and writes one equivalent filter or configuration.
The real-time engine stays as simple as it is and the work is done once;
BruteFIR's own manual recommends combining filters in advance where it can.
Considered beside CFG-4's structured format, which could describe the
series.

**Gap.** A `.cfg` expresses parallel paths and mixing, not a chain of
separately designed stages.

**jrp decides first.** The tool's form and what it writes, and whether a
series ever belongs in the configuration itself (CFG-4).

**Steps and checks** (15 December 2026, effort M for the tool, fixtures and
documentation). Check that the stages' routes compose and their rates
agree, and report incompatible inputs before writing any file. Cascade a
delayed two-tap response with another delayed filter, write the result to
a new file and leave both inputs unchanged. Compare all N + M − 1 taps and
their routing with an independent double-precision cascade, cover a
crossover and mismatched rates, then document the command-line example.

### 18. Show whether the computer keeps up

Added by jrp on 12 December 2026, rank 8 (EDGE-23).

**Approach.** An optional display under Technical details: the host's
buffer and the time it allows, the average and longest processing time
seen, the share of the buffer used at the peak and how many buffers ran
over, like BruteFIR's real-time index. It measures only Convolver's own
processing: a plug-in cannot see the host's scheduling or the audio
device, so it cannot certify the whole system, and the display says so.
It would complement PERF-2's planned indication beside the Latency menu,
which would estimate the cost of each Latency before it is chosen.

**Gap.** The callback measurements exist only in developer benchmarks.

**jrp decided (12 December 2026).** A **Processing time** line under
Technical details, figures only (callback budget, average, maximum,
overruns), with no gauge or coloured indicator; the timing must not
allocate or lock on the audio thread. The
[design](2026-12-12-filter-banks-outputs-and-display.md#processing-time) is step 9 of
that plan.

**Built** 17 December 2026 (EDGE-23): the
[Processing time](../../use/plugin-window.md#what-the-window-shows) line.

### 19. Volume-dependent correction

Added by jrp on 12 December 2026 (EDGE-24), beside the ranks.

**Approach.** First through filter banks (rank 1): externally designed
loudness filters, such as corrections for listening 10 and 20 phon below a
reference level, chosen by the user or a controller. Choosing one by
volume automatically needs a playback-volume reference, which a plug-in
in a DAW cannot infer from its input; a player integration could supply
one, as Volumio's did with up to seven levels.

**Gap.** None of Convolver's level features does this: Estimated finds a
useful gain for a filter, Clip-safe bounds the output for full-scale
input, and EDGE-14 would match a reverb's perceived level; none
compensates for hearing's change in sensitivity with level.

**jrp decides first.** Whether anything beyond banks is wanted, and the
volume reference.

### 20. SOFA import for binaural listening

Proposed on 15 December 2026, after the zita-convolver comparison
(PERF-79), and not placed by jrp (EDGE-25).

**Approach.** Read a SOFA file (AES69, the standard format for measured
head-related impulse responses), let the listener choose one measured
direction and distance, and play its two ear responses as a filter for
headphones, keeping their relative delay. Optional, so builds without the
reader still work.

**Gap.** Convolver reads impulse responses only from audio files, so a
listener with a SOFA data set must first extract the pair they want with
another tool.

**jrp decides first.** Which SOFA conventions and data sets to support,
how a position is chosen, and the reader, which would be a new dependency.

**Steps and checks** (effort M, or L if the reader needs its own design,
a licence review and packaging on every platform). Choose a
redistributable fixture with known positions and unequal delays at the
two ears. Read one direction and distance and map its responses to the
two ear channels, keeping sample order and relative delay. Compare each
channel with the source samples, and check that unsupported rates and
conventions give a clear error.

### 21. Stereo width for reverb

Proposed on 15 December 2026, after the zita-convolver comparison
(PERF-79), and not placed by jrp (EDGE-26).

**Approach.** A control that narrows or widens the wet stereo image of a
stereo or true-stereo reverb while leaving the dry signal unchanged. Its
neutral setting is the default, so existing projects render as before.

**Gap.** The wet image is whatever the impulse response holds. Changing it
means editing the response, or adding a plug-in after Convolver, which
then changes the dry signal too unless Mix is fully wet.

**jrp decides first.** The true-stereo mapping, the range, and the
control's identity and saved settings, which are permanent once
published.

**Steps and checks** (effort M for the wet mix, automation, saved settings
and host checks). Define the wet mix with mono, hard-panned and four-path
true-stereo fixtures; check that the neutral setting renders bit for bit
as before and that the dry path is unchanged at every width. Smooth
width changes during playback and exercise the range under automation,
inspecting renders for clicks. Then add the host control and recall
tests: existing projects reopen at the neutral setting, and projects with
a changed width round-trip.

## Automatic gain

jrp asked on 7 November 2026 what automatic gain would bring. Reverbs that
play impulse responses scale a loaded response so the wet signal has a
consistent level: KlangFalter (energy, on by default), REEV-R (energy,
always, never boosting), quantumVerb (peak, always), VSL's Hybrid Reverb
("Auto Gain"), JUCE's `dsp::Convolution` (energy) and Space Designer
(perceived-volume compensation). Convolver plays every filter at its own
level. [`auto_gain.py`](../../../tests/native/benchmarks/auto_gain.py)
measured, from the frequency response, 20 synthetic reverbs (RT60 0.4 to
12 s, bright and dark, with and without direct sound, peak-normalised as
responses are usually distributed) and three room-correction and crossover
filters ([output](../../benchmarks/2026-11-07-auto-gain.txt)):

| Method | Wet level spread across the reverbs (bright / pink / dark input) | Loudest wet vs dry | Room correction and crossovers |
| --- | --- | --- | --- |
| None (Manual at 0 dB) | 31.5 / 30.4 / 29.5 dB | +34 dB | Unchanged, as designed |
| Peak to 0.5 (quantumVerb) | 31.5 / 30.4 / 29.5 dB | +28 dB | −5 to +28 dB |
| Energy (KlangFalter, JUCE) | 1.8 / 4.6 / 6.9 dB | +4.6 dB | +1 to +17 dB |
| Energy, never boosting (REEV-R) | 1.8 / 4.6 / 6.9 dB | +4.6 dB | Unchanged |
| K-weighted loudness (BS.1770, pink noise) | 2.8 / 0.0 / 2.6 dB | 0 dB | +2 to +7 dB |

- **For reverbs the benefit is large.** A peak-normalised long reverb at
  100% Mix and 0 dB Manual gain played up to 34 dB louder than the input in this test, a risk to ears
  and speakers when it loads. Automatic gain brings every response to
  within a few dB, so switching responses, comparing them (EDGE-4) and
  setting Mix work as users expect.
- **Loudness beats energy.** Energy normalisation weights all frequencies
  up to half the sample rate equally, so dark reverbs end up 4 to 7 dB
  louder than bright ones, and the same response resampled to 96 kHz ends
  up 2.9 dB louder than at 48 kHz (half its band is empty, so its energy
  halves): a cause of the level changes users report after resampling.
  K-weighted loudness over 20 Hz to 20 kHz is the same at every rate.
- **For room correction and crossovers it is harmful.** These filters are
  designed with a calibrated level and headroom; any automatic gain moves
  that level (a crossover leg by up to +28 dB with peak normalisation) and
  can push the response above 0 dB, so it would clip.
- **Peak normalisation does not help**: it leaves the spread unchanged.

**Decided (EDGE-14, jrp, 7 November 2026).** A "Match loudness" checkbox,
off by default ("You can add a match loudness checkbox, but leave it off";
"Users will want control"). Off is today's behaviour, and a `.cfg`
configuration always plays as designed. On, the wet signal's K-weighted
loudness is matched to the dry signal, computed when the filter loads and
applied as one fixed gain. Proposed with it, for jrp to confirm when
EDGE-14 starts: a Status warning when a loaded filter plays more than
12 dB louder than its input at 100% Mix, pointing to the checkbox or Gain,
which removes the loud surprise without changing anyone's sound.

## Other convolvers and algorithms

jrp asked on 7 November 2026 for a review of other open-source convolvers and
of algorithms beyond partitioned convolution, before choosing an approach for
[rank 3](#3-long-reverbs-at-low-cpu-and-latency). Each engine below was read
from source at the commit given.

| Engine (commit, licence) | Used in | Partitions | Latency | Long blocks' work |
| --- | --- | --- | --- | --- |
| zita-convolver 4.0.3 (GrandOrgue's mirror, `b60b4a3`, GPL-3.0) | jconvolver, Ardour's convolver, x42 convoLV2, Guitarix | Blocks from 64 to 8192 that double or quadruple, with the count per size chosen from a model of FFT and multiply-add cost | The host period at best; no direct head, so never zero | One thread per block size, with real-time priorities that fall as blocks grow. A late result is a gap in the output, flagged; a synchronous mode waits instead, for offline use |
| BruteFIR 1.x (`051e7af`, ISC since 2025, GPL before) | Linux room correction | Uniform | Twice the block | Worker threads in one process since 1.1.0 |
| CamillaDSP 3 (`05e9cfc`, GPL-3.0 or MPL-2.0) | Room correction on Linux, macOS, Windows | Uniform, one block per chunk | The chunk size | On the processing thread; 64-bit floats by default |
| PipeWire's filter-chain convolver (`convolver.c`, `46d9214`, MIT, adapted from FFTConvolver) | Linux desktop audio | Doubling stages from the block (64 to 256 by default) to the tail size (4096) | The block | Each stage runs whole at its block boundary; the thread code is there but switched off |
| JUCE `dsp::Convolution` (JUCE `d60b7a7`, AGPL-3.0 or commercial) | Many JUCE plug-ins | Uniform by default; optionally a head and one tail stage | Zero by default (a transform per call), or a fixed latency | Inline |
| WDL convolution engine (WDL `03c6e56`, zlib) | Cockos's own library (REAPER's maker) | A direct 64-tap head, then stages of three blocks each, the blocks growing fourfold (the code notes this was about 10% faster than doubling) up to 16384 | Zero | Each stage whole at its boundary, one thread |
| LSP `Convolver` (lsp-dsp-units `b7a2475`, LGPL-3.0) | LSP Impulse Reverb and Impulse Responses | A direct 128-tap head, doubling stages, then uniform tail blocks | Zero | The tail's multiply-adds are spread over the callbacks of each frame |
| OpenAL Soft convolution effect (openal-soft `2fc9933`, LGPL-2.0) | Games | Uniform 128-sample blocks, the first applied directly | Zero | Inline |
| SuperCollider `PartConv` (supercollider `97e4952`, GPL-3.0) | SuperCollider | Uniform | One block | Multiply-adds spread over the spare blocks |
| libHybridConv 0.1.1 (Christian Borss, 2009, GPL-2.0-or-later; in Equalizer APO, read in TheFireKahuna's equalizerAPO64 fork) | Equalizer APO | One, two or three uniform stages | The first stage's block | Spread over steps; Equalizer APO uses one stage at the device period |
| Steam Audio (`480dd64`, Apache-2.0) | Games | Uniform | One block | Optionally on an AMD GPU (TrueAudio Next); a "hybrid" mode replaces the late tail with a parametric reverb |
| KlangFalter's FFTConvolver (above) | KlangFalter, REEV-R | A head and one tail stage | Zero | The tail on a thread that the audio thread waits for |

**What this shows.**

- **FFTW is common to both engines.** BruteFIR defaults to single-precision
  FFTW 3, which [Convolver can also use](../../develop/fft-backends.md#selection-and-contract).
  To compare engine performance, use the same FFTW build, machine, filter,
  routing, sample rate, callback size and latency. Report CPU use and worst
  callback time.
- **The experiment combines designs from other engines.** A
  direct head for zero latency (WDL, LSP, OpenAL Soft), stages that grow
  (zita-convolver, WDL, PipeWire) and the large blocks' work spread over
  callbacks on the calling thread (LSP's tail, SuperCollider,
  libHybridConv) each appear in a maintained engine; the prototype combines
  them, in place of the two stages and tail thread that KlangFalter
  uses.
- **Threads.** zita-convolver depends on Linux real-time priorities and
  plays a gap when a thread is late; PipeWire switched its thread off; JUCE
  and WDL use none. Battenberg and Avizienis (DAFx 2011) found a
  multi-threaded scheduler faster on a desktop, but the time-distributed one
  better suited to a plug-in inside a host. The prototype's measurement
  agrees for plug-ins, and the [scheduling
  rule](#3-long-reverbs-at-low-cpu-and-latency) would make any thread
  costly to get right.
- **Block sizes are tuned, not derived.** zita-convolver picks doubling or
  quadrupling from a cost model; WDL's comment says growing fourfold was
  about 10% faster than doubling; BruteFIR's manual says only trial and error finds the
  best partitioning on given hardware; Wefers and Vorländer (DAFx 2011)
  found no closed form and recommend benchmarking on the target. So the
  sizes (64, then fourfold to 8192 in the prototype) are measured again on
  each platform before they are fixed, Apple silicon first.
- **Smaller ideas already listed.** Holding identical responses once
  (zita-convolver links them) is in [sound-aware
  optimisation](#sound-aware-and-platform-aware-optimisation); per-rate file
  choice and resampling (PipeWire, JUCE, CamillaDSP) are rank 1. BruteFIR
  can stop if the output exceeds a set level; EDGE-14's warning covers the
  common case (a loud filter), so it is not proposed.

**Algorithms beyond partitioned convolution.**

| Algorithm | What it offers | Verdict for Convolver |
| --- | --- | --- |
| Optimal non-uniform partitions by search (Garcia, AES 2002; Wefers, 2015) | The cheapest sizes and counts for a filter length and latency | A refinement of the prototype: the tuning step above |
| Optimal FFT size other than twice the block (Wefers and Vorländer, DAFx 2011) | Up to 1.65 times faster for uniform partitions with long filters and short blocks | Needs sizes that are not powers of two; Ooura has none, and Accelerate only 3, 5 and 15 times a power of two. Not pursued: the non-uniform stages already make the tail cheap |
| A time-distributed FFT (Hurchalla, AES 2010) | Splits one large transform across several callbacks | The prototype spreads whole transforms and multiply-adds instead, and its worst 64-frame callback is already about 0.2 ms; adopt only if one transform becomes the worst callback |
| Fast direct-form FIR (Winograd, Toom-Cook) for the head | Fewer multiplies for short filters | The 64-tap head is a small share of the work; not pursued |
| Number-theoretic transforms | Exact integer convolution, no rounding | Needs integer input and wide words, has no platform libraries and is slower than a SIMD float FFT; float error is already about −131 dB. Not pursued, as double precision was not |
| GPU convolution (GPU Audio; Steam Audio; an [auralisation study](https://arxiv.org/abs/2509.04390), 2025) | Up to 60 times a CPU for 32 to 128 channels on a workstation GPU | Not portable (CUDA, one vendor), transfers add latency and a plug-in shares the GPU with the host; a 60 s stereo reverb already needs under 5% of a core. Not pursued |
| Models of the late tail: a feedback-delay-network tail after a convolved head (Steam Audio's hybrid mode; Carpentier and others, DAFx 2014), velvet-noise tails (Välimäki and others, 2017), modal or IIR fits, subband tails | Much less work for long tails | They change the sound away from the response, so they are algorithmic reverb, [not pursued](#not-pursued). A lower-rate tail, lower-precision storage and stopping at the audible end are already listed as bounded approximations for jrp to judge |

No algorithm found beats non-uniform partitions with a spread schedule while
keeping the output exact. What remains is tuning the block sizes on each
platform, and the exact savings in rank 2.

## Sound-aware and platform-aware optimisation

jrp's direction: take each platform's floating-point characteristics fully
into account, as the subnormal flushing did, and use what is known about
sound to make processing cheaper; that is the value a DSP project adds over a
general convolution library. Each candidate is an experiment with
permission to stop (jrp, 7 November 2026). It is measured on PERF-3's
workloads, the long reverbs included. It is kept only if it reaches the
gain stated for it, which is what justifies its maintenance cost. One that
falls short stops: its numbers go into the dated measurements and it is set
aside, with no further tuning round unless there is a new hypothesis. The
[platform-optimisation rules](../../develop/architecture.md#platform-optimisation)
apply to every candidate.

Order: sharing identical spectra and removing unnecessary work first (rank
2's exact savings), then the other rounding-only and exact changes; worker
threads, reduced-precision storage, lower-rate tails and the other bounded
approximations only after those have been measured.

The gains needed are proposals, set before measuring so that a result
cannot move them; jrp may change them. "p99" is the 99th-percentile
callback time on the PERF-3 workload the candidate targets, and "no
regression" means no worse than the run-to-run spread of repeated
measurements.

| Candidate | Kind | What it gains | Gain needed to keep it | What it costs or risks |
| --- | --- | --- | --- | --- |
| Hold identical responses once | Exact | Halves the spectra of a mono reverb on two channels or one correction on left and right, and their memory traffic | 25% less filter memory on such a workload, with no p99 regression | A lookup at preparation |
| Skip input history that is exactly silent, and go idle once silent input has outlasted the tail | Exact | Gaps, fades and silence between tracks cost almost nothing; the engine already skips history from before a reset (PERF-5) | 50% less CPU on silent input, with no p99 regression on music | Bookkeeping per block; must stay allocation-free |
| Skip all-zero filter blocks | Exact | Leading silence and zero padding cost nothing | 10% less CPU on a 30 s reverb with 0.5 s of leading silence | The same caveat as PERF-5 for an infinite spectrum |
| Read each input history once for all the paths that use it | Exact | About a quarter less memory traffic for true stereo (an estimate) | 10% lower p99 for true stereo | A fused multiply-accumulate kernel per path count |
| Do the older blocks' work in the callbacks between engine blocks when host callbacks are smaller than the Latency block | Rounding only | Lower callback peaks at small host buffers | 30% lower maximum callback time at 64-frame callbacks with the default block | A changed summation order within `native.kernel_divergence`'s bound; bookkeeping across callbacks |
| One inverse transform per output where outputs are fewer than paths | Rounding only | Two inverse transforms instead of four for true stereo; most for short filters and many channels | 10% lower p99 on a short true-stereo or matrix workload | A changed accumulation order within the divergence bound |
| Choose the partition layout by routing density: cost each layout by its active routes, distinct input transforms and outputs, not by the matrix's size alone (PERF-80, proposed 15 December 2026 after the zita-convolver comparison) | Rounding only | A diagonal correction and a dense matrix of the same size and filter length cost very different amounts, so they may suit different layouts; the study (an 8×8 matrix at 48 kHz, 65,536 taps, 8, 16, 32 and 64 active pairs, 64- and 256-frame callbacks, with and without shared inputs) shows whether they do. Effort S for the study, M for a planner change | Set with jrp before the study; the current layout stays if the gain is inconsistent | A changed layout changes float rounding within the divergence bound; it must keep the latency and the storage limit |
| FFT sizes each backend handles well: Accelerate and Ooura round 2B up to a power of two | Exact | Choosing B (and non-uniform block sizes) so that 2B is a power of two avoids nearly doubling the transform | A constraint on PERF-2, adopted with it | Constrains PERF-2's block sizes |
| Large memory pages for the filter spectra (huge pages on Linux, superpages on macOS, large pages on Windows, which need a privilege there) | Exact | Fewer address-translation misses over spectra of 10 MB and more | 10% lower p99 on a 30 s filter | Ordinary pages where unavailable |
| Floating-point environment checks on every platform: flush mode (done, PERF-15), contraction and fused multiply-add per compiler, MSVC's floating-point model, and denormal behaviour inside FFT libraries | Exact or rounding only | No hidden slow paths or output differences between platforms | A correctness check, not a gain: kept where it finds a difference | Tests per compiler and processor in CI |
| Parallelism where it is safe: filter preparation and the command line's offline render across paths and channels; on the audio thread only through each platform's real-time mechanism (an audio workgroup joined to the host's on macOS, MMCSS on Windows), never a general thread pool such as OpenMP's, and under rank 3's [scheduling rule](#3-long-reverbs-at-low-cpu-and-latency) | Exact | Faster loads of long filters and faster multichannel renders; on the audio thread, the tail's long blocks on a second core (with PERF-2) | Offline: 30% less wall-clock time for an 8-path load or render; on the audio thread, a supported workload that fails today fits its budget | OpenMP's runtime can block, allocate and wake threads late, so it suits only the offline paths, where jrp wants it used as long as it causes no cross-platform incompatibility: optional, MSVC's OpenMP 2.0 subset only, a serial build with byte-identical output where it is missing (Apple's compiler ships none); hosts already spread tracks across cores, so extra audio threads compete with them |
| Explicit platform kernels for Apple silicon and other AArch64 processors (NEON intrinsics or Accelerate's vDSP) | Rounding only | Already tried: the [24 October 2026 vDSP experiment](../../archive/reviews/2026-10-24-apple-vdsp.md) on an M5 Max found no substantial whole-engine gain and failed the divergence gates, and showed that the baseline kernels are already compiled to NEON with FMA. Revisit only with a new workload (such as long reverbs), hardware target or implementation hypothesis, measured against that experiment. Compiler options were measured on x86-64 only (PERF-4: `-O3` is already on, AVX2 alone helped); MSVC is unmeasured | 15% whole-engine gain within the divergence bound | A second kernel set to keep within `native.kernel_divergence`'s bound |
| Stop at a filter's audible end: blocks whose whole contribution is below a stated level (for example below the output's least significant bit) are not processed | Bounded approximation | Long reverb tails often hold seconds of decay far below audibility; cost falls with them | 25% lower p99 on a 30 s reverb, within jrp's bound | Changes the output below the bound; the bound and the report of what was cut are jrp's decision |
| Stop each late block at its audible bandwidth: high frequencies decay first, so a late block keeps only the frequency bins still above the stated level | Bounded approximation | Work and memory fall along the tail, beyond what the whole-block audible end cuts | 15% beyond the whole-block cut, within jrp's bound | The bound is jrp's decision; a bin range per block |
| Store a long filter's late blocks in 16-bit floating point (F16C on x86-64, FP16 on AArch64) | Bounded approximation | Halves the storage of the late filter spectra (about 12 MB per path at 30 s), and with it their share of memory traffic; the input history and outputs stay in 32-bit floats. The late tail is already tens of dB down, so the error may land below audibility | 20% lower p99 on a 30 s reverb, within jrp's bound | Not measured: the audible error, against the oracle and scaled to the tail's level, and the conversion cost on each processor |
| Process the late tail at a lower sample rate | Bounded approximation, research | A quarter-rate tail would cost about a quarter (an estimate) | 30% lower p99 on a 30 s reverb, within jrp's bound | Resampling filters add error and latency of their own; research first |

An exact candidate keeps the output the same; a rounding-only one stays
within the kernels' existing divergence bound; a bounded approximation
changes the output by a stated amount below audibility, and needs jrp's
decision on the bound, judged as the dither defaults were, against the
threshold of hearing at a stated playback level.

## The identity these edges build

On 29 November 2026 jrp asked for the traits named in an outside analysis
of the product's direction to be recorded ("ensure that these traits are
documented"). The analysis argues that Convolver is built like
test-and-measurement software rather than a studio effect, and that this
gives it an identity few plug-ins have: a **reference convolver** that is
verifiable, transparent, light on the system and hard to surprise. It
warns against becoming a smaller Altiverb, with bundled libraries,
modulation and deep reshaping of reverbs, where Audio Ease, LiquidSonics
and Valhalla lead and Convolver has no structural advantage; that agrees
with what this plan does [not pursue](#not-pursued). This section keeps the
traits, each checked against `main` at `62bd9d3` (0.22.19). It did not
change the ranked order then; jrp's [order of 12 December 2026](#ranked-edges-to-build)
puts seeing and comparing filters near the top, as it proposed
([decision 8](#decisions-for-jrp)). The
public statement of the traits Convolver has is the README's
[what sets it apart](../../../README.md#what-sets-it-apart).

### Traits Convolver has

The [edges Convolver already has](#edges-convolver-already-has) are traits
of this identity: output checked against an independent double-precision
reference (and a host's render against the command-line tool's with
`convolver --compare`), failing safe, explaining itself, and free source
with no copy protection. Four more:

| Trait | What is true on `main` | Where |
| --- | --- | --- |
| Native windows without a GUI framework | AppKit on macOS (VST3 and the Audio Unit) and Windows' own controls (VST3); the controls carry names for VoiceOver and UI Automation, which CI checks on Windows, but nobody has tried a screen reader with either window yet, and on Linux the host shows its own controls | [Convolver's window](../../use/plugin-window.md) |
| Renders that cannot outrun the convolution | The convolution runs on the thread that calls it, with the large blocks' work spread over the callbacks in between and no worker thread, so a faster-than-real-time bounce gets every sample. Apart from the convolution, the Estimated gain figure is found on a thread of its own (the settings say when a render waits for it), and the Audio Unit prepares a new Latency on one | [Latency and tail](../../use/plugin-settings.md#latency-and-tail), [settings](../../use/plugin-settings.md#settings) |
| One filter in every format | The three plug-in formats save the same bytes for a filter, so it sounds the same in each; the plug-ins and the command-line tool read the same `.cfg` and IR files; Equalizer APO gets an export made from the same files, not a shared format | [Plug-in presets](../../use/presets.md), [Equalizer APO export](../../use/equalizer-apo.md) |
| Live work on a filter | While the window is open, Auto-Reload While Window Is Open plays a saved change to the file within a few seconds, crossfading as any new filter does, so a filter written by REW, Audiolense, Octave or Python can be heard in the host as it changes | [Convolver's window](../../use/plugin-window.md) |

The analysis also calls the window instant to open and the plug-ins tiny.
Neither has been measured, so neither is claimed.

### Three pillars and the work behind them

1. **Audibly exact, sound-aware efficiency.** This is jrp's direction of
   6 November 2026 ([decisions](../decisions.md#direction), EDGE-10). The
   analysis would first take the savings that keep the output
   bit-identical or within the kernels' rounding bound, from an audit of
   resource use that a separate pull request is recording in TODO: one copy
   of a filter's spectra for instances that play the same filter (PERF-29),
   saving and restoring without a second copy of the state, trimming
   silence at a filter's end, and callback peaks at 64-frame callbacks
   close to the average (rounding only, within `native.kernel_divergence`'s
   bound, as the [catalogue](#sound-aware-and-platform-aware-optimisation)
   classes it). Then, as an option or
   where it cannot be heard, the bounded approximations already in
   EDGE-10's catalogue:
   each late block kept only to its audible bandwidth, and late spectra in
   16-bit floating point, each tested against a stated error floor. Two
   things are new: the window would say which mode plays and what it saves
   (the analysis's illustration: "Efficient (−120 dBFS bound): 58% of late
   bins pruned, ~45% less CPU and RAM", not a measurement), and −120 dB
   relative to the peak is its example of a bound. Whether such a mode
   exists, its bound and its default stay jrp's decision
   ([non-negotiables](#non-negotiables)), and EDGE-5 publishes the
   evidence. That no other convolver offers bounded approximations is the
   analysis's claim and has not been checked.
2. **Never silently wrong.** The analysis lists five failures users meet in
   other convolvers. Two are already prevented; three are open items.

   | Failure | Convolver now | Open work |
   | --- | --- | --- |
   | A peak-normalised reverb loads far louder than its input | It does here too: the default Gain mode is Manual at 0 dB, and in this plan's [test](#automatic-gain) of 20 synthetic peak-normalised reverbs at 100% Mix, the loudest measured 34 dB above its input; Estimated and Clip-safe are chosen by the user | EDGE-14 (a Match loudness option, off by default) and the loud-filter warning, still open |
   | A rate change alters a reverb's level or silences it | Nothing is resampled, so the level never changes with the rate; a rate with no filter plays silence and the Status says why | EDGE-1, then IO-2 |
   | A long linear-phase correction breaks lip sync | Only the engine's latency is reported | EDGE-13 |
   | A crossover fails open and sends full range to a tweeter | Prevented, as the traits above say | None |
   | A faster-than-real-time bounce drops out | Prevented, as the traits above say | None |

   That no other plug-in handles all five is the analysis's claim and has
   not been checked.
3. **A live engineering tool rather than eye candy.** Reload When the File
   Changes and the native window exist. Two items would make them a daily
   tool for mixing and room correction alike: EDGE-2, showing a filter's
   magnitude, phase, group delay and decay (the analysis names the RT60
   and the Schroeder decay curve as the decay view), and EDGE-4, comparing
   two filters at matched loudness with the usual crossfade.

### What the analysis would not prioritise

Reshaping a reverb (EDGE-6, EDGE-7), layouts beyond 8 channels (EDGE-8)
and more plug-in formats (HOST-2, CLAP). It counts EDGE-6's trim, fades and
pre-delay as expected sooner or later. This matches their ranks 11 to 13
and HOST-2's "on request"; it asks only that the code keep clean boundaries
for them.

### The order it proposes after 1.0

1. The floor on resources and callback peaks: the exact savings in pillar 1.
2. Never silently wrong: EDGE-1, EDGE-14 and EDGE-5.
3. Seeing and comparing filters: EDGE-2 and EDGE-4.
4. One bounded EDGE-10 experiment: audible bandwidth per late block and
   16-bit late spectra, against a stated floor such as −120 dB.

This differs from the [ranked order](#ranked-edges-to-build): it puts
EDGE-14, EDGE-5, EDGE-2 and EDGE-4 ahead of EDGE-13, EDGE-12 and EDGE-9,
which it does not name, and puts the EDGE-10 experiment last. It was
recorded, not adopted, on 29 November 2026; jrp's order of 12 December
2026 puts EDGE-4, EDGE-2 and EDGE-5 among its first five, beside the
new Outputs panel and EDGE-13 and EDGE-9 ([decision 8](#decisions-for-jrp)).

## Not pursued

Declined by jrp on 12 December 2026 from BruteFIR's features, without
stronger evidence of demand
([what BruteFIR's users show](#what-brutefirs-users-show)):

- **User-set FFT partitioning.** Convolver keeps choosing its partitions
  itself, and keeps optimising that choice.
- **Assigning filters to processors by hand.** Considerable complexity for
  ordinary users.
- **A built-in graphic equaliser.** Plenty of good filter design tools
  exist, and Convolver plays what they make.
- **Managing the sound card directly.** That suits a dedicated standalone
  application, not a plug-in, whose host owns the device.
- **Stopping processing below a threshold.** It risks changing quiet
  audio; Convolver's idling only after exact silence for longer than the
  tail is preferable.
- **Optional double precision**, as the last entry below says; Torger
  himself considers single precision enough in practice.

The earlier entries:

- **A library of sampled spaces or hardware reverbs.** It is what Altiverb and
  LiquidSonics sell; it needs recordings and licences, not code. Convolver
  plays any response the user has.
- **Algorithmic reverb, modulation and layered responses.** They change the
  sound away from the measured response, which is the opposite of what room
  correction needs. Reverb users who want them have Valhalla, FabFilter and
  Reverberate.
- **Copying any product's look or design.** Convolver's window keeps its own
  native design ([editor plan](../../archive/plans/2026-10-24-plugin-editor.md)).
- **AAX (Pro Tools).** Not proposed: it would need a licence assessment
  against Avid's SDK and signing terms first.
- **Larger blocks during offline renders.** The reported latency must stay
  fixed for the host's compensation, so the block size cannot change when a
  host bounces.
- **Double-precision processing.** Not pursued (jrp: accuracy is not a
  priority where differences cannot be heard). The float engine's worst
  error, −127 dB relative to the peak, is far below audibility, and double
  precision would roughly double the memory and the multiply-accumulate
  cost (an estimate), which works against long reverbs.

## Non-negotiables

Every EDGE item, and PERF-2, keeps these; a change that cannot is not done.

- **Exact audio.** The direct double-precision oracle tests pass, with the
  worst error reported ([workflow](../../develop/workflow.md#definition-of-done)).
  The only exception is a bounded approximation jrp has approved
  ([sound-aware optimisation](#sound-aware-and-platform-aware-optimisation)),
  tested against its stated bound.
  Shaping a reverb's response (EDGE-6, EDGE-7) is checked against the shaped
  response computed independently, and with every control at its neutral
  value the output is the same as without the feature.
- **Real-time safety.** Nothing new on the audio thread allocates, locks or
  does I/O; reshaping and re-preparing happen when the filter loads. Work
  moved off the calling thread is correct under realtime, prefetch and
  offline scheduling and the switches between them (rank 3's
  [scheduling rule](#3-long-reverbs-at-low-cpu-and-latency)).
- **Fails safe.** A refused or failed change keeps the running filter or plays
  silence, as the [contract](../../develop/plugin-contract.md) says.
- **Clear diagnostics.** Every refusal names the problem, the cause and the
  fix, in the Status, the log and the command line.
- **Platform guidelines.** Each format follows Apple's Audio Unit, Steinberg's
  VST3 and LV2's own rules; the window stays native and accessible.
- **Saved-state budget.** Whatever a plug-in holds, every rate (EDGE-1),
  both filters (EDGE-4) or a long reverb, fits the saved-state limit or is
  refused clearly; raising the limit is a storage decision for jrp.
- **Compatibility.** `.cfg` syntax and files from released builds keep working;
  a new saved-state version is read by the builds that write it and refused
  clearly by older ones.
- **jrp decides** anything permanent or user-facing: state formats,
  parameter IDs, `.cfg` syntax, defaults that change the sound.

## Decisions for jrp

1. **Which plug-ins does the goal mean?** Answered: the reverbs that play
   impulse responses and the room-correction convolvers, leaving algorithmic
   reverb out ([decisions](../decisions.md#direction)).
2. **Adopt this order?** Re-ranked on 7 November 2026 by jrp's rule that
   limitations users cite come first ([limitations users
   cite](#limitations-users-cite)): ranks 1 to 5 answer complaints; rank 6
   (the saved-state limit) and the easy room-correction wins (ranks 7 to
   10) answer none that was found; ranks 11 to 13 are the reverb features.
   It also weighs the standing direction to favour stability and longevity
   over features ([decisions](../decisions.md#direction)): each item keeps
   the [non-negotiables](#non-negotiables), and the reverb-shaping items
   wait for users to ask. Replaced on 12 December 2026 by jrp's order from
   his positioning review and BruteFIR study
   ([ranked edges](#ranked-edges-to-build)).
3. **When can work start?** The runtime freeze ended on 10 November
   ([release decision](../decisions.md#releases)). Each item still needs
   the [gate](#before-an-item-starts), and platform- and chip-level
   micro-optimisation waits for the walkthroughs.
4. **The gains needed to keep each optimisation.** The figures in the
   [experiments table](#sound-aware-and-platform-aware-optimisation) are
   proposals, to be confirmed or changed before the measurements.
5. Each item's own question, listed in its section above, when it starts.
6. **Long reverbs and zero latency.** Decided on 7 November 2026 ([rank
   3](#3-long-reverbs-at-low-cpu-and-latency)): a working release first;
   then the engine adopts non-uniform partitions with the spread schedule,
   zero latency becomes the default with the saving of a larger Latency
   shown, and a new filter keeps playing as soon as possible.
7. **Automatic gain.** Decided on 7 November 2026 ([EDGE-14](#automatic-gain)):
   a "Match loudness" checkbox, off by default. Open: the loud-filter
   warning, when EDGE-14 starts.
8. **Which users does the identity lead with?** Answered on 29 November
   2026: the [ranked order](#ranked-edges-to-build) stays as it is in the
   absence of better evidence ([decisions](../decisions.md#direction)).
   The choice as it was put: mixing and reverb users in DAWs would put
   EDGE-2, EDGE-4 and EDGE-10 first; room-correction, audiophile and
   crossover users would put EDGE-1, EDGE-13 and CFG-2 first; bridging both
   as a [reference convolver](#the-identity-these-edges-build) would put
   first what serves both, the "never silently wrong" items. The decisions
   so far lean towards room correction: easy wins over the room-correction
   convolvers first (6 November 2026) and EDGE-1 first (23 November 2026).
   Answered again on 12 December 2026: jrp chose to bridge both, as the
   open reference player for impulse responses, and re-ranked the edges
   with filter banks and control of each output first, from BruteFIR's
   users ([ranked edges](#ranked-edges-to-build)).

## Sources

Checked on 6 November 2026 unless stated. At jrp's request (30 November
2026), the sources about other products are named without links; this
page's history in git keeps the addresses.

- Altiverb 8: Audio Ease's specifications and release history (checked
  7 November 2026: Windows since 8.2.3, 7 April 2025), a Sound On Sound
  news item and the Altiverb 8 manual
- Reverberate 3: the LiquidSonics product page
- jrp's positioning review, 12 December 2026: the vendors' own pages for
  Altiverb 8, Reverberate 3, FabFilter Pro-R 2 (IR import help), Valhalla
  VintageVerb (Valhalla's blog on its modes and algorithms, 21 October
  2022), Ableton Hybrid Reverb, Wave Arts Convology XT, SIR3 (its manual),
  Accurate Sound's Hang Loose Convolver, the kronihias/mcfx repository as
  it stood that day and Roon's DSP engine help on convolution; and a
  question on r/Reaper (post 1k1fuk0, read that day) about moving projects
  with impulse responses between machines
- jrp's BruteFIR study, 12 December 2026 (the addresses are in pull
  request #639's description):
  - Anders Torger's BruteFIR page on torger.se: the manual, its
    integration and command interface, the real-time index, and the
    release history (1.1.3, 15 November 2026)
  - The atorger/brutefir repository, issue 1 (muting single outputs on
    ten-channel MOTU and RME interfaces), as it stood that day
  - aktives-hoeren.de forum: "BruteFIR – switching filter banks by remote
    control" (thread 2112, June 2011); a working installation with
    infrared switching and loudness filters (thread 4738, post of 1 May
    2019); a configuration and optimisation discussion (thread 15128,
    January 2025)
  - Volumio's documentation for its BruteFIR plug-in, "DRC with Volumio"
    (VoBAF), in the volumio/docs repository as it stood that day
  - "3D Virtual Microphones System", University of Parma, section 5.1
    (its date not checked)
  - "The Binaural Sky: A Virtual Headphone for Binaural Room Synthesis",
    Technische Universität München (its date not checked)
- Popularity and prices: LANDR, "the 15 best reverb plugins in 2026"
- Space Designer: Logic Pro 10.2 effects help
- Waves IR series: Sound On Sound news, 17 January 2005
- Hang Loose Convolver: Archimago's review, 12 November 2022, for the
  first comparison. For 2.14, checked on 14 December 2026: Accurate
  Sound's "HLConvolver 2.14.0 macOS Release Notes and Technical Details",
  Audiophile Style's article on the 2.14 update, KVR's product page and
  AV NIRVANA's thread on REW's convolution filter support. Accurate
  Sound's own site could not be reached from the session that checked, so
  these come from the search engine's quotations of those pages; the price
  and channel limit are the least certain
- CamillaDSP: its documentation, v3.0; for 4.0 and 4.1, the release
  lists as newreleases.io mirrors them and the 4.0.x documentation,
  checked on 14 December 2026
- Checked on 14 December 2026 through search engines' quotations, since
  most vendors' sites cannot be reached from the session that checked:
  Altiverb 8's prices and licensing (Production Expert's release news);
  REEV-R's KVR timeline; the X-MCFX readme on angelofarina.it and the
  kronihias/mcfx changelog; Roon's help article "DSP Engine:
  Convolution" and its forum threads on multichannel load and resampled
  level; JRiver's wiki page "Convolution" and its Interact forum on rate
  matching; HQPlayer's manual and Roon forum threads on its pipeline
  matrix; Equalizer APO's configuration reference and project page;
  AudioThing's Fog Convolver 2.1 and 2.4 news (KVR, rekkerd.org) and
  Plugin Boutique's listing; KVR's LSP Impulse Responses listing; and the
  x42/zconvo.lv2 readme. No current price was found for Seventh Heaven or
  Reverberate 3, and no release after 8 for Altiverb or after the 10.2
  help for Space Designer
- User reports, checked on 7 November 2026, by forum and thread (titles as
  their addresses give them):
  Ableton's "Hybrid Reverb FAQ"; JUCE forum, "Convolution reverb with JUCE
  convolution class: high CPU usage, why?" (2018–21) and "dsp::Convolution
  changing level depending on the host sample rate" (2021–22); Vienna
  Symphonic Library forum, post 148419, on instances; HISE forum, posts
  49183 (dropouts) and 36269, page 2 (offline bounces) (2021–22); The Gear
  Forum, "Why isn't there a modeler allowing for usage of longer IRs?"
  (January 2023); AV NIRVANA, "Audiolense Convolver vs Hang Loose
  Convolver", post 95801 (2023); Roon forum, "How to up-sample a
  convolution filter" (October 2021), "Independent convolution filters"
  (April 2024) and "Roon adjusting convolution filter tap length", page 2
  (2023–24); Audirvana forum, "Pops after samplerate change using
  Audiolense convolver"; Steinberg forum, "REVerence RAM consumption,
  opinions welcome" (2011); WiiM forum, "Convolver for digital room
  correction and EQ FIR filters", page 2 (April 2024); miniDSP forum,
  "Latency", page 3
- Open-source reverbs, read from source on 7 November 2026: KlangFalter
  (`a91da61`) and its engine FFTConvolver (MIT, `f2cdeb0`); REEV-R
  (`e4d553a`); quantumVerb (`6801e01`); the VSL Hybrid Reverb manual
- Other open-source convolvers, read from source on 7 November 2026: the
  commits in the [table](#other-convolvers-and-algorithms); BruteFIR's
  manual (`brutefir.html` in its repository)
- Algorithms: Gardner, "Efficient convolution without input-output delay",
  JAES 43(3), 1995; Garcia, [optimal filter partition for efficient
  convolution with short input/output delay](https://www.aes.org/e-lib/browse.cfm?elib=11275),
  AES 113th Convention, 2002; Hurchalla, [a time-distributed FFT for
  efficient low-latency convolution](https://www.aes.org/e-lib/browse.cfm?elib=15679),
  AES 129th Convention, 2010; Wefers and Vorländer, [optimal filter
  partitions for uniformly-partitioned convolution](https://dafx.de/paper-archive/details/fWi-8K36aSnULRLT-W7z2A),
  DAFx 2011; Battenberg and Avizienis, [real-time partitioned convolution on
  conventional operating systems](https://dafx.de/paper-archive/details/S8X2gFWs-CsSUhrhJ7KeWQ),
  DAFx 2011; Wefers, *Partitioned convolution algorithms for real-time
  auralization*, Logos, 2015; Carpentier and others, [hybrid reverberation
  processor with perceptual control](https://dafx.de/paper-archive/details/ar34-t6tsn7TfoIpzLzu7Q),
  DAFx 2014; Välimäki and others, [late reverberation synthesis using
  filtered velvet noise](https://mdpi.com/2076-3417/7/5/483), Applied
  Sciences, 2017
- X-MCFX: its readme on Angelo Farina's site and the JB-Luke/X-MCFX
  repository
