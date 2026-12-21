<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CLAP plug-in support

For jrp, who decides whether Convolver gets a CLAP plug-in, and for whoever
then builds it (TODO [HOST-2](../../../TODO.md)). It says what a fourth
adapter would reuse, what it would add, where the risks are and what it
would cost, checked against the CLAP headers, the validator and the hosts
as they stood on 21 December 2026. It changes no code or workflow.

**In short:** CLAP would be a fourth adapter on the same shared host layer
as VST3, the Audio Unit and LV2. It reuses the engine, `HostInstance`,
`HostFilter`, `PlayingProcessor`, the saved state, the report and the
macOS window. It needs about 2,000 lines of adapter code, a small CLAP test
host, a seam that lets the Windows window serve two formats, and a
`.clap` in every package. Most of its rules are simpler than VST3's: one
object instead of a processor and a controller, a main thread and an audio
thread with every call labelled, and the rate and channels fixed at each
activation. The one rule that differs from what Convolver does today is
latency: CLAP lets a plug-in change its latency only while the host
restarts it, so a new Latency waits for that restart. The licences are no
obstacle (the headers and the validator are MIT). The case for it is
users who prefer CLAP and Bitwig's extras, not reach: no host was found
that loads CLAP but not VST3. Estimate: about the size of the LV2 work,
in six pull requests, with two or three host sessions for jrp.

Contents: [where things stand](#where-things-stand) ·
[what it would buy](#what-it-would-buy) · [what is reused](#what-is-reused) ·
[the adapter](#the-adapter) · [latency and restarts](#latency-and-restarts) ·
[parameters and state](#parameters-and-state) ·
[channel layouts](#channel-layouts) · [the window](#the-window) ·
[build and packages](#build-and-packages) · [tests and CI](#tests-and-ci) ·
[host checks](#host-checks) · [risks](#risks) · [steps](#steps) ·
[decisions for jrp](#decisions-for-jrp) · [sources](#sources)

## Where things stand

- **The direction.** On 21 October 2026 jrp made VST3, LV2 and the Audio
  Unit equal first priorities and left CLAP for a request
  ([decision](../decisions.md#direction)), because every CLAP host found
  also loaded VST3
  ([formats plan](../../archive/plans/2026-10-21-plugin-formats.md#revised-recommendations)).
  HOST-2 records that. jrp asked on 21 December 2026 what CLAP support would
  need; this plan answers that and does not start the work.
- **The standard.** CLAP 1.2.11 (5 December 2026): C headers only, MIT
  licence, nothing to link. The extensions this plan uses are all in the
  stable set (`include/clap/ext/`), not drafts.
- **The validator.** clap-validator 0.4.1 (released July 2026; master was
  last changed 5 December 2026): a headless command-line host in Rust, MIT,
  built for Linux, Windows and macOS by its own CI. It runs each test in a
  separate process and has about 45 tests (descriptor and features,
  in-place and out-of-place audio at 32 and 64 bits, denormals, varying
  rates and block sizes, reset and reactivation, the three layout
  extensions, parameter fuzzing and conversions, state reproducibility,
  transport), plus an experimental `fuzz` command.
- **Hosts** (checked 21 December 2026; see [sources](#sources)): Bitwig
  Studio, REAPER (since 6.71), FL Studio (since 2024), Studio One 7 and
  later, and Qtractor (since 0.9.27, 2022; 1.7.1 is current) load CLAP.
  All of them also load VST3. Carla's CLAP host is only on its main branch:
  2.5.10 (July 2025), the latest release and the one Ubuntu ships, has
  none. Ardour has none. Logic, GarageBand, Pro Tools, Ableton Live and
  Audacity do not load CLAP. Reports differ for Cubase; Steinberg's
  release notes for Cubase 15 were not checked.

## What it would buy

- **Users who prefer CLAP.** Bitwig is built around it, and some REAPER, FL
  Studio and Studio One users choose CLAP versions where they exist.
- **Host features VST3 lacks:** Bitwig's remote-control pages (Gain, Mix,
  Bypass on its device panel), the host's preset browser reading files
  through preset discovery, and state carried over when a host swaps a
  VST3 instance for the CLAP one (a draft factory; [optional](#the-adapter)).
- **Clearer rules.** Every CLAP call says which thread may make it, the
  rate and ports cannot change while active, and latency changes have one
  protocol. Several VST3 problems Convolver has worked around (restarts
  while a host sets up, VST3-16's latency read inside a restart, hosts
  that restore on other threads) cannot happen in a host that follows the
  rules.
- **Not reach.** No host was found that loads CLAP and not VST3, as in
  October. Every user CLAP would serve can use the VST3 plug-in today.

What it costs: a fourth format to keep in step with every later change to
the contract, the window and the release (each such pull request touches
one more adapter and runs one more workflow), more CI minutes (one more
validator and test job per platform, more on tags), one more bundle to sign
and notarize, and host checks in hosts jrp may not have (Bitwig).

## What is reused

| Shared piece | Use in CLAP |
| --- | --- |
| `Engine`, `HostProcessor`, FFT backends | As they are: `process()` hands planar 32- or 64-bit buffers to `HostProcessor`, as VST3 does |
| `HostInstance` (control lock, `HostFilter`, `PlayingProcessor`, `HostSettling`, log lines) | As VST3 and the Audio Unit use it; `activate()` is a start, `deactivate()` a stop |
| `HostFilter`, `HostLoadCheck`, `HostFailure`, `Advice` | Unchanged: the [adapter contract](../../develop/plugin-contract.md) applies as written |
| Saved state (`encode_host_state`, CNVS) | The CLAP state is the same bytes, plus the filter's name ([parameters and state](#parameters-and-state)) |
| `read_filter_file`, `read_chosen_file` | Unchanged; libsndfile on Windows and Linux, AudioToolbox on macOS, as VST3 |
| Report, Status, diagnostics, meters (`host_report`, `host_log`) | Unchanged; Status becomes a read-only parameter |
| `window_model.hpp` and the macOS window (`plugins/editor/mac/`) | The macOS window as it is, compiled with class names of its own |
| The Windows window (`plugins/vst3/editor_win*.cpp`) | Needs a seam first: it is a VST3 `EditorView` calling the VST3 controller ([the window](#the-window)) |
| `identities.json`, `ConvolverIdentities.cmake` | A new `clap` section ([decisions](#decisions-for-jrp)) |
| PLUG-2 harness, PLUG-7 lifecycle runner, fixtures | A CLAP `Adapter` and lifecycle driver, as each format has |
| Release scripts, installers, signing | Each learns one more bundle ([build and packages](#build-and-packages)) |

Nothing in `portable/` needs to change for CLAP itself. The one shared
change is the Windows window's seam, which is its own pull request.

## The adapter

`plugins/clap/`: an entry (`clap_entry`) and plug-in factory with one
plug-in, and one object per instance holding a `HostInstance`. The adapter
uses the headers directly, as the other adapters use theirs, not
clap-helpers or clap-wrapper (the
[formats plan](../../archive/plans/2026-10-21-plugin-formats.md#development-frameworks)'s
rule).

| Extension | Need | What Convolver does with it |
| --- | --- | --- |
| `audio-ports` | Required | One main input and one main output, in place allowed; 32-bit required, 64-bit supported (`CLAP_AUDIO_PORT_SUPPORTS_64BITS`), as VST3 takes both |
| `audio-ports-config` | Required | The registry's fixed layouts as a menu (mono, stereo, 1→2, 2→4, 2→6, 2→8, 5.1, 7.1, Ambisonics first to third order) |
| `configurable-audio-ports` | Required | Any 1 to 16 channels each way, counts may differ, with a surround channel map or Ambisonics; refused while active, as the header says |
| `surround`, `ambisonic` | Required | The channel map for the [speaker check](../../use/plugins.md#channels); Ambisonics in ACN order with any normalisation, which is the filter's business, as in LV2 |
| `params` | Required | Gain, Mix, Bypass, Latency, Gain mode and Status ([below](#parameters-and-state)) |
| `state` | Required | Save and restore on the main thread |
| `latency` | Required | The latency that plays; changes only on activation ([below](#latency-and-restarts)) |
| `tail` | Required | The filter's tail plus the latency, as VST3's `getTailSamples()`; `changed()` from `process()` when a new filter's processor first plays |
| `gui` | Required on macOS and Windows | The existing windows ([below](#the-window)) |
| `log` (host) | Used if offered | The Convolver log's lines also go to the host's log |
| `thread-check` (host) | Tests only | The test host checks that each call came on its labelled thread |
| `render` | Recommended | Offline rendering tells `HostProcessor` that calls are offline, as the processing-time line already distinguishes |
| `remote-controls` | Recommended, small | One page (Gain, Mix, Gain mode, Bypass) for Bitwig's device panel |
| `preset-load` and the preset-discovery factory | Optional, later | A host's browser could list `.cfg` and IR files and hand Convolver a path. This would give Linux CLAP hosts, which get no window, a way to choose a filter. Which hosts support it was not checked |
| `plugin-state-converter` factory (draft) | Optional, later | Lets a host replace the VST3 instance with the CLAP one and keep its filter. Draft, so it may change |
| `note-ports`, `voice-info`, `track-info`, `context-menu` | Not used | Convolver has no notes; the others add nothing Convolver uses |

Threads: `init`, `activate`, `deactivate`, state, parameter information,
the window and `on_main_thread` run on the main thread and take the control
lock; `start_processing`, `stop_processing`, `reset` and `process` run on
the audio thread and take no lock (atomics and `process()`'s mark in
`PlayingProcessor`, as in every adapter); `params.flush` runs on the audio
thread while active and on the main thread otherwise. Lines queued from the
audio thread are written from `on_main_thread` after `request_callback()`,
which is thread-safe. Loading a file or a state reads and prepares the
filter on the main thread, as VST3 and the Audio Unit do on the host's
thread. CLAP's thread-pool extension is not needed.

## Latency and restarts

This is the part most like the past trouble with VST3-16, and the one rule
the adapter cannot copy from VST3.

- **What CLAP says** (`ext/latency.h`): the host reads the latency on the
  main thread while the plug-in is being activated or is active; "the
  latency is only allowed to change during plugin->activate. If the plugin
  is activated, call host->request_restart()". `request_restart()` is
  thread-safe and "may be delayed by the host": the host deactivates and
  activates the plug-in when it chooses.
- **What VST3 does now** (`Processor::choose_latency`): while active, a new
  Latency plays at once, before the controller asks the host to restart,
  because REAPER 7.85 reads the latency inside that request and does not
  restart.
- **What CLAP should do:** keep playing the current processor, remember
  the chosen Latency, and call `request_restart()`. `activate()` builds the
  processor with the chosen Latency (it may allocate there) and calls the
  host's `latency.changed()`, which is allowed while being activated. The
  latency the host reads is then always the one that plays, and no
  processor is built twice. A Latency chosen while inactive plays at the
  next activation, as in every format.
- **What changes for the user:** between the choice and the host's
  restart, the old Latency plays. Hosts that restart promptly will show no
  difference. A host that delays the restart (some wait for the transport
  to stop) leaves the old Latency playing meanwhile. The Status and window
  must then say so ("Latency 1024 frames chosen; plays when the host
  restarts the plug-in"), which is new wording and a new state to test.
  Whether any host delays is the first thing to check in each host.
- **Not recommended:** switching at once as VST3 does and reporting the new
  latency only after the restart. The host would compensate for the wrong
  latency until then, which misaligns the track: worse than a short delay.

The lifecycle model gains one operation, "host restarts", and the test host
can delay it, so the runner checks both prompt and delayed restarts.

## Parameters and state

**Parameters** keep VST3's and the Audio Unit's IDs, so the registry says
each once:

| ID | Name | CLAP flags | Notes |
| --- | --- | --- | --- |
| 0 | Gain | automatable | dB, the same range and taper text as VST3 |
| 1003 | Mix | automatable | percent |
| 1000 | Bypass | `IS_BYPASS`, stepped, automatable | the host's bypass button drives it; ramps as in every format |
| 1004 | Latency | stepped, enum, not automatable | `host_latencies`; a change requests a restart |
| 1002 | Gain mode | stepped, enum, not automatable | plays at once, as in every format |
| 1001 | Status | read-only, stepped, enum | values sent to the host in `process()`'s output events |

clap-validator now fails an enum parameter that is not also stepped, so
every enum above is both. Edits from the window are not direct calls, as
VST3's `performEdit` is: the window queues a gesture begin, values and a
gesture end; the audio thread sends them as output events in `process()`
(or `params.flush` while inactive, after `request_flush()`), and applies
them itself. The queue is a fixed-size lock-free ring, filled on the main
thread, so the window never waits for audio.

**State:** one stream. The proposal is the CNVS host state exactly as
VST3's component state writes it, followed by the filter's name and
identity as VST3's controller state (CVCS) writes them, so
`convolver-preset` and the state tests read it with code they already have.
CLAP has no preset file of its own: hosts save the state in their own
presets, so the preset tool needs nothing new. The format, with its
version, is [jrp's decision](#decisions-for-jrp).

## Channel layouts

CLAP's surround channel numbers (`CLAP_SURROUND_FL` = 0 through
`CLAP_SURROUND_TBR` = 17) are the WAV channel-mask bits Convolver already
uses, in the same order, so the speaker check needs a column in the
registry and no translation table. A host that supports
`configurable-audio-ports` can ask for any layout Convolver accepts; one
that supports only `audio-ports-config` offers the fixed layouts as a menu;
one that supports neither gets stereo. Whether REAPER, Bitwig and Qtractor
support the configurable ports was not checked, so a 2→6 crossover in a
host with only the menu needs that menu entry: the fixed layouts already
include it.

## The window

- **macOS:** CLAP's `gui` extension with `CLAP_WINDOW_API_COCOA` embeds an
  `NSView` in the host's view, in logical points. The shared view
  (`plugins/editor/mac/`) is added as VST3's `editor.mm` adds it (about 280
  lines), with the CLAP class names (`ConvolverCLAPView_<version>`),
  `request_resize()` for VST3's `resizeView` and the window's blocks
  reaching the plug-in object. No floating window.
- **Windows:** `CLAP_WINDOW_API_WIN32` embeds an `HWND`, in physical
  pixels. The Windows window is a 2,566-line VST3 `EditorView` that calls
  the VST3 controller in eleven places (`report()`, `meters()`,
  `diagnostics()`, `edit_from_window()`, `load_file()`, `log()`,
  `reset_meters()`) and the SDK's `IPlugFrame` to resize. A first, separate
  pull request moves it behind a small interface, as the macOS view
  already is, so VST3 and CLAP each supply only the glue. That pull request
  changes no behaviour and runs the VST3 window's tests unchanged.
- **Linux:** none, as for VST3 (VST3-13). Hosts show their own controls,
  and a filter reaches the plug-in only in saved state, as in Linux VST3
  hosts, until preset loading (above) or a Linux window exists.

## Build and packages

- **Headers:** a release-policy entry for `free-audio/clap` at its newest
  tag, fetched and checked by `sources.py` like the VST3 SDK, marked for
  the `clap` format. Header only and MIT: its notice goes in the packages'
  NOTICE files. In cloud sessions, where codeload is blocked, a
  `git clone --depth 1 --branch 1.2.11` works.
- **CMake:** `CONVOLVER_BUILD_CLAP` and `CONVOLVER_CLAP_SDK`, like the VST3
  options; a `.clap` bundle on macOS (`Contents/MacOS/Convolver`,
  `Info.plist` with its own bundle identifier), a DLL named
  `Convolver.clap` on Windows (x64 and arm64, and x86 if jrp wants it to
  match VST3), and a `.so` named `Convolver.clap` on Linux, exporting only
  `clap_entry`.
- **Install folders** (from `entry.h`): `/Library/Audio/Plug-Ins/CLAP` or
  `~/Library/Audio/Plug-Ins/CLAP`; `%COMMONPROGRAMFILES%\CLAP` or
  `%LOCALAPPDATA%\Programs\Common\CLAP`; `~/.clap` or `/usr/lib/clap`.
- **Packages:** the macOS installer gains a CLAP component package (with
  its own package identifier), signed and notarized with the others; the
  Windows installer gains a CLAP section (and the old-copy tidy step for
  `Convolver.clap`); the Linux archive gains the `.clap`.
- **Release machinery** naming each format today, which each gain CLAP:
  `candidate.py`, `installers.py`, `macos_signing.py`,
  `verify_artifact.py`, `symbols.py`, `evidence.py`, `promotion_gate.py`,
  `tag_ci.py`, `prepare_release.py`, `contract.py`, `release.yml`,
  `publish.yml`, `Distribution.xml`, `installer.nsi`, and
  `scripts/mac_smoke.sh` (the bundle signed, loadable, and validated with
  clap-validator on jrp's Mac).
- **Docs:** [plug-ins](../../use/plugins.md), install and host pages, the
  README's format list, and the developer pages: contract format notes,
  identities, testing, build and architecture.

## Tests and CI

- **A CLAP test host,** `tests/clap/host.hpp`, loading the built `.clap`
  as `tests/lv2/host.cpp` does with lilv (no CLAP library plays that part,
  so it is written: about 700 lines). It checks every call's thread label,
  can delay `request_restart()`, and records output events.
- **PLUG-2 comparisons** (`clap.harness`): a CLAP `Adapter` over that host;
  every fixture against the double-precision oracle.
- **PLUG-7 lifecycle** (`clap.lifecycle`): a driver with CLAP's operations,
  host restart included, enumerated, fixed and seeded sequences.
- **Adapter tests** (`clap.adapter`): ports and configurations, parameter
  text and round trips, state round trips and refused states, latency and
  tail reporting, output events for Status, window edits through the
  queue, and allocation checks in `process()` as `engine_tests.cpp` does.
- **clap-validator** (`clap.validator`): `clap-validator validate` on the
  built bundle, every test, with `--only-failed`, from a release download
  or `cargo install` at a pinned tag; pedantic tests that are wrong for an
  effect go in a `clap-validator.toml` with the reason. A nightly run of
  `clap-validator fuzz` for a few minutes, beside the existing fuzz jobs.
- **Qtractor, headless** (`clap.qtractor`): Qtractor 1.7.1 built with
  CLAP, run under Xvfb and the JACK dummy driver as in the existing recipe;
  it loads the plug-in, plays and saves.
- **CI:** a `clap.yml` workflow on Linux, Windows and both Macs, a `clap`
  scope in `scripts/ci_scope.py` for `plugins/clap/` and `tests/clap/`,
  and the clap-validator download in `.claude/hooks/session-start.sh`.

## Host checks

Host steps only for what the tests above cannot show, common journeys
first, with clearly audible filters:

- **REAPER on macOS (jrp):** load, choose a filter in the window, play,
  change Latency while playing and watch the delay compensation, save and
  reopen, render.
- **Bitwig Studio (if jrp has it, or a tester):** the same, plus the
  remote-control page, the host's bypass and Bitwig's sandbox mode.
- **REAPER on Windows:** the Windows window, load, save and reopen.
- **FL Studio and Studio One:** only if a user asks.

## Risks

- **Latency restarts:** a host that never restarts after
  `request_restart()` would leave a new Latency unplayed until the project
  reopens. The Status wording above covers it; each host check tries it.
- **The Windows window's seam** touches the window jrp has qualified for
  VST3. It is a refactor with the VST3 window's tests as its guard, but
  any slip shows in a qualified window.
- **One more format in every change.** Contract, window and release
  changes become four-format changes. jrp's rule to move code into shared
  layers only when two formats need it already keeps adapters thin; CLAP
  adds a third user of the window glue.
- **Validator churn:** clap-validator's unreleased changes add checks (the
  enum rule above). A pinned tag, updated deliberately, keeps CI from
  turning red on its own.
- **Bitwig access:** without a licence the Bitwig check needs a tester;
  whether Bitwig's demo can save a project was not checked.

## Steps

Each a pull request, as HOST-2 steps (fragments `changes/HOST-2-step1.md`
and so on). Steps 2 and 3 can run in parallel.

1. **Identities and headers.** The `clap` registry section once jrp has
   decided the identities, the release-policy entry for the headers, and
   their notice. Small; its own pull request, as the registry is shared.
2. **The adapter without a window,** with the test host, harness,
   lifecycle and adapter tests, clap-validator, Qtractor, and the `clap.yml`
   workflow. Builds on all three systems. About 2,000 lines of adapter and
   3,000 of tests; the largest step.
3. **The Windows window's seam** (VST3 only, no behaviour change).
4. **The windows in CLAP** on macOS and Windows, with the editor tests.
5. **Packages:** CMake bundles, installers, signing, candidates, release
   scripts, Mac smoke, user and developer docs, README claims.
6. **Host checks** (REAPER on macOS and Windows, Bitwig), their records, and
   any fixes; HOST-2 is done when these pass.

In all, about 6,000 to 7,500 new lines (about a third adapter and window
glue, the rest tests, CI and release machinery), comparable to the 7,700
lines in `plugins/lv2/` and `tests/lv2/`.

## Decisions for jrp

1. **Whether to build it now,** given that it adds no reach
   ([what it would buy](#what-it-would-buy)), or to keep HOST-2 waiting for
   a user's request.
2. **Identities** (permanent once released): the plug-in ID (proposed
   `io.github.jrp2014.convolver`), its name "Convolver" and vendor, the
   features (proposed `audio-effect`, `reverb`, `stereo`, `surround`,
   `ambisonic`, matching VST3's `Fx|Reverb`), the macOS bundle identifier
   (`io.github.jrp2014.convolver.clap`) and installer package identifier
   (`io.github.jrp2014.convolver.pkg.clap`), and the parameter IDs (VST3's,
   above).
3. **The state format:** CNVS followed by the controller's CVCS data, as
   proposed, or another layout.
4. **The shipped dependency:** the CLAP headers (MIT) compiled into the
   packages; clap-validator is a test tool only.
5. **Latency:** the restart route and its Status wording
   ([latency and restarts](#latency-and-restarts)).
6. **Windows architectures:** x64 and arm64 only, or x86 too, as VST3.
7. **Scope:** whether the recommended remote-control page and render mode
   come in step 2, and whether preset loading for Linux hosts is wanted
   later.

## Sources

Checked on 21 December 2026:

- free-audio/clap at e065777 (tag 1.2.11, 5 December 2026): `LICENSE`
  (MIT), `include/clap/entry.h` (install folders), `host.h`
  (`request_restart`), `ext/latency.h`, `ext/tail.h`, `ext/audio-ports.h`,
  `ext/audio-ports-config.h`, `ext/configurable-audio-ports.h`,
  `ext/surround.h`, `ext/ambisonic.h`, `ext/params.h`, `ext/state.h`,
  `ext/gui.h`, `ext/preset-load.h`, `plugin-features.h`,
  `factory/draft/plugin-state-converter.h`.
- free-audio/clap-validator at 1ca4c22 (5 December 2026): `LICENSE` (MIT),
  `Cargo.toml` (0.4.1, Rust 1.95), `CHANGELOG.md` (0.4.1 of 19 July 2026;
  the unreleased enum rule), `README.md`, `.github/workflows/build.yml`
  (Linux, Windows, macOS builds), `src/tests/plugin_instance.rs` (the
  tests).
- rncbc/qtractor at ab872fe (21 December 2026): `ChangeLog` (CLAP host
  since 0.9.27, July 2022), `CMakeLists.txt` (`CONFIG_CLAP`); tag v1.7.1.
- falkTX/Carla at 97a9e07 (main, 19 March 2026) has
  `source/backend/plugin/CarlaPluginCLAP.cpp`; tag v2.5.10 (31 July 2025)
  does not.
- Ardour/ardour at 1d4d45a: no CLAP host in `libs/ardour`.
- Which commercial hosts load CLAP: vendor pages as summarised in the
  [formats plan](../../archive/plans/2026-10-21-plugin-formats.md#who-loads-which-format)
  (REAPER 6.71, FL Studio 2024, Studio One 7), and KVR Audio's forum
  thread "Tracking CLAP hosts and plugins" (read 21 December 2026).
