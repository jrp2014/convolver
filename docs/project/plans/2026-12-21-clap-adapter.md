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
`.clap` in every package. One instance handles processing and editing.
CLAP fixes the sample rate, ports and latency for each activation. A new
Latency waits for reactivation, even when it comes from saved state.
The headers and validator are MIT licensed. The main case is user
preference and host integration. The CLAP DAWs in the October comparison
also support VST3, but that comparison does not cover every CLAP host.
Estimate: six pull requests and two or three host sessions for jrp.

jrp decided on 21 December 2026 ([his decisions](#jrps-decisions)): the
design below stands, but CLAP is built and merged only after EDGE-2 and
EDGE-4, and only to be carried through the windows, the packages and the
REAPER checks; no Linux package until Linux users have a verified way to
load a filter.

Contents: [where things stand](#where-things-stand) ·
[what it would buy](#what-it-would-buy) · [what is reused](#what-is-reused) ·
[the adapter](#the-adapter) · [latency and restarts](#latency-and-restarts) ·
[parameters and state](#parameters-and-state) ·
[channel layouts](#channel-layouts) · [the window](#the-window) ·
[build and packages](#build-and-packages) · [tests and CI](#tests-and-ci) ·
[host checks](#host-checks) · [risks](#risks) · [steps](#steps) ·
[jrp's decisions](#jrps-decisions) · [sources](#sources)

## Where things stand

- **The direction.** On 21 October 2026 jrp made VST3, LV2 and the Audio
  Unit equal first priorities and left CLAP for a request
  ([decision](../decisions.md#direction)), because every CLAP host found
  also loaded VST3
  ([formats plan](../../archive/plans/2026-10-21-plugin-formats.md#revised-recommendations)).
  HOST-2 records that. jrp asked on 21 December 2026 what CLAP support would
  need; this plan answers that and does not start the work.
- **The standard.** CLAP 1.2.11 (5 December 2026): C headers only, MIT
  licence, nothing to link. The proposed first release uses stable
  interfaces. The optional state converter is a draft.
- **The validator.** clap-validator 0.4.1 (July 2026) is a headless Rust
  command-line host, MIT licensed, for Linux, Windows and macOS. By default
  it isolates tests in separate processes. Its suite covers descriptor and features,
  in-place and out-of-place audio at 32 and 64 bits, denormals, varying
  rates and block sizes, reset and reactivation, port activation, fixed
  and configurable layouts, parameter fuzzing and conversions, state reproducibility,
  and transport. A separate `fuzz` command is experimental.
- **Hosts.** The [formats plan](../../archive/plans/2026-10-21-plugin-formats.md#who-loads-which-format)
  records Bitwig Studio, REAPER (6.71+), FL Studio (2024+) and Studio One
  (7+) among the DAWs that load both formats. Qtractor added CLAP in 0.9.27
  and can build each format separately. Wikipedia also names MultitrackStudio.
  A directory listing alone does not establish support in a particular
  release. For example, Carla has CLAP code at 97a9e07 but lacks that
  adapter at v2.5.10. Confirm the host build and enabled formats in each test.

## What it would buy

- **Choice.** Users could choose CLAP in hosts offering both formats.
- **Host integration.** Try a Gain, Mix, Gain mode and Bypass page in
  Bitwig. Native preset discovery and VST3 state conversion are separate,
  optional projects. Both need host support.
- **Clearer rules.** State calls run on the main thread. The sample rate,
  port configuration and latency stay fixed while active. Hosts still
  control restart timing and can call back into the plug-in.
- **Reach.** The October comparison established no additional target DAW.
  It did not establish that every CLAP user can run Convolver's VST3.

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
| `HostFilter`, `HostLoadCheck`, `HostFailure`, `Advice` | Reuse the [adapter contract](../../develop/plugin-contract.md) and add CLAP notes for restarts, resets and restore |
| Saved state (`encode_host_state`, CNVS) | Reuse the payload and frame it for [one CLAP stream](#parameters-and-state) |
| `read_filter_file`, `read_chosen_file` | Unchanged; libsndfile on Windows and Linux, AudioToolbox on macOS, as VST3 |
| Report, Status, diagnostics, meters (`host_report`, `host_log`) | Unchanged; Status becomes a read-only parameter |
| `window_model.hpp` and the macOS window (`plugins/editor/mac/`) | The macOS window as it is, compiled with class names of its own |
| The Windows window (`plugins/vst3/editor_win*.cpp`) | Needs a seam first: it is a VST3 `EditorView` calling the VST3 controller ([the window](#the-window)) |
| `identities.json`, `ConvolverIdentities.cmake` | A new `clap` section ([decisions](#jrps-decisions)) |
| PLUG-2 harness, PLUG-7 lifecycle runner, fixtures | A CLAP `Adapter` and lifecycle driver, as each format has |
| Release scripts, installers, signing | Each learns one more bundle ([build and packages](#build-and-packages)) |

No engine change is expected. Keep CLAP framing in the adapter. Test
whether the shared reporting code needs an additional pending-latency
message. The Windows window refactor has its own pull request.

## The adapter

`plugins/clap/`: an entry (`clap_entry`) and plug-in factory with one
plug-in, and one object per instance holding a `HostInstance`. The adapter
uses the headers directly, as the other adapters use theirs, not
clap-helpers or clap-wrapper (the
[formats plan](../../archive/plans/2026-10-21-plugin-formats.md#development-frameworks)'s
rule).

“Required” below means required by this proposal. CLAP extensions are
negotiated. Check each host interface before use and return null for
unsupported extensions.

| Extension | Need | What Convolver does with it |
| --- | --- | --- |
| `audio-ports` | Required | One main input and output at index 0, stable port IDs, 32- and 64-bit audio with a common sample size |
| `audio-ports-config` | Required | Offer the registry's 15 fixed layouts, defaulting to stereo |
| `configurable-audio-ports` | Required | Negotiate 1–16 channels each way, including unequal counts, while deactivated |
| `surround`, `ambisonic` | Required | Check ordered speaker maps and report supported Ambisonic configurations ([channel layouts](#channel-layouts)) |
| `params` | Required | Gain, Mix, Bypass, Latency, Gain mode and Status ([below](#parameters-and-state)) |
| `state` | Required | Save and restore on the main thread |
| `latency` | Required | The latency that plays; changes only on activation ([below](#latency-and-restarts)) |
| `tail` | Required | Filter tail plus playing latency, using the shared published timing. Allow main- and audio-thread reads. Notify `host_tail.changed()` on the audio thread when the value changes. Values ≥ `INT32_MAX` mean infinite, so cap finite totals below that threshold |
| `gui` | Required on macOS and Windows | The existing windows ([below](#the-window)) |
| `log` (host) | Used if offered | The Convolver log's lines also go to the host's log |
| `thread-check` (host) | Tests only | The test host exposes thread queries and independently checks callback context |
| `render` | Conditional | Implement only if mode changes processing, e.g. skipping real-time timing via `offline_call()` during offline renders. No hard real-time requirement. Keep real-time safety by default |
| `remote-controls` | Recommended, small | One page (Gain, Mix, Gain mode, Bypass) for Bitwig's device panel |
| `preset-load` and the preset-discovery factory | Optional, later | A host's browser could list `.cfg` and IR files and hand Convolver a path. This would give Linux CLAP hosts, which get no window, a way to choose a filter. Which hosts support it was not checked |
| `plugin-state-converter` factory (draft) | Optional, later | Offer a host explicit state and plain and normalized automation conversions between identified plug-ins. Matching parameter IDs alone cannot migrate a project |
| `note-ports`, `voice-info`, `track-info`, `context-menu` | Not used | Convolver has no notes; the others add nothing Convolver uses |

### Lifecycle and threads

- Support repeated matched entry `init` and `deinit` calls. Keep the
  factory thread-safe, check host compatibility and the requested ID,
  and use no host callbacks in `create_plugin`. Discover host extensions
  in instance `init`. Keep `get_extension` thread-safe.
- Run instance initialization, activation, deactivation, state, parameter
  queries, GUI work, `on_main_thread` and destruction on the main thread.
  Protect shared control data, then release the lock before calling out.
  A main-thread `request_callback()` may re-enter immediately. Queue audio
  diagnostics for the main thread. Move expensive file reads off the UI
  thread where possible and complete synchronous state calls before returning.
- Prepare for the advertised block range on activation. Audio calls are
  serialized per instance but can move between OS threads. Keep
  `start_processing`, `stop_processing`, `reset`, `process` and active
  `params.flush` free of allocation, blocking, file I/O and control locks.
  Pair sleep and wake without losing the filter history. Explicit `reset`
  clears processing history and retains parameters. Deactivation cannot
  race audio calls and may arrive without a prior `stop_processing`.
- Initially return `CLAP_PROCESS_CONTINUE` for successful processing.
  Fill all output frames including constant channels, clear the output
  constant mask unless known and avoid sleeping through delayed output.

## Latency and restarts

VST3-16 explains why the two adapters need different latency handling.

- **What CLAP says** (`ext/latency.h`): the host reads the latency on the
  main thread while the plug-in is being activated or is active; "the
  latency is only allowed to change during plugin->activate. If the plugin
  is activated, call host->request_restart()". `request_restart()` is
  thread-safe and "may be delayed by the host": the host deactivates and
  activates the plug-in when it chooses.
- **What VST3 does now** (`Processor::choose_latency`): while active, a new
  Latency is published before the controller asks for a restart. The
  next block takes the replacement processor. REAPER 7.85 reads the
  latency inside that request without restarting.
- **What CLAP should do.** Keep chosen and playing latency separate.
  While active, retain the current processor and coalesce changes into
  one outstanding `request_restart()`. Save the latest choice. Keep any
  newly prepared audio at the playing latency until reactivation, or
  defer an inseparable restore until then. Never take VST3's live
  `change_latency()` path. An inactive choice needs no restart.
  During `activate()`, build for the latest choice and publish the actual
  latency before notifying `clap_host_latency.changed()` if available and
  changed. A re-entrant `get()` must see that value. If activation fails,
  return false without advertising an unbuilt processor.
- **What changes for the user:** between the choice and the host's
  restart, the old Latency plays. Hosts that restart promptly will show no
  difference. If a host delays, show the pending choice in the window
  and detailed status line, for example “Latency 1024 frames chosen.
  Takes effect when the host restarts the plug-in.” Preserve the existing
  Status enum and fault priority. Check the delay in each host.
- **Not recommended:** switching on the next block as VST3 does and reporting the new
  latency only after the restart. The host would compensate for the wrong
  latency until then, which misaligns the track: worse than a short delay.

The lifecycle model gains one operation, "host restarts", and the test host
can delay it, so the runner checks both prompt and delayed restarts.

## Parameters and state

**Parameters.** Propose VST3's IDs. The AU shares five of them and uses
its system bypass property. The registry stores IDs by format. Check
agreement in tests. CLAP values below are plain values.

| ID | Name | CLAP flags | Notes |
| --- | --- | --- | --- |
| 0 | Gain | automatable | −100 to +24 dB, default 0 |
| 1003 | Mix | automatable | 0–100%, default 100, convert to 0–1 for the engine |
| 1000 | Bypass | `CLAP_PARAM_IS_BYPASS`, stepped, automatable | 0 off by default, 1 on, shared ramp |
| 1004 | Latency | stepped, enum, not automatable | indices 0–7 into `host_latencies`, default 0, display frames |
| 1002 | Gain mode | stepped, enum, not automatable | 0 Manual (default), 1 Auto (Estimated), 2 Clip-safe (Static) |
| 1001 | Status | read-only, stepped, enum | `HostStatus` 0–7, default 1 (No filter), publish changes without gestures |

The SDK requires stepped enums with nonblank text for every integer in
range. Round-trip the labels and test the rule locally. Validator 0.4.1
predates the new error for an enum without the stepped flag.

**Events.** Accept live host edits to writable parameters even when
automation is disabled. Use the same value handling in `process` and
`params.flush`. In `process`, honor sample offsets for Gain, Mix and
Bypass by processing spans between events. Check IDs even with null
cookies. Keep the latest values visible to main-thread queries. Apply Gain
mode from the prepared figures and defer its log work to the main thread.

Queue window gestures and values in a bounded ring. From the GUI call
`host_params.request_flush()` if offered, otherwise `request_process()`.
Never request a flush from the audio thread. Drain in either `process`
or `flush`, including when active but stopped. Flush runs on the audio
thread while active and the main thread otherwise, never alongside
`process`. Send sample-ordered output, bracket user gestures and avoid
echoing host edits. Coalesce intermediate values under pressure, reserve
space for gesture ends and retry refused output without blocking.

**State.** As [jrp decided](#jrps-decisions), reuse the
[VST3 component framing](../../develop/plugin-state-format.md#preset-files)
in a single stream. Write a little-endian 32-bit CNVS byte count, then
exactly that many CNVS bytes, including settings and bypass. Append CVCS
v1 with the filter file's base name and identity. Only display a matching
name. Validate sizes before allocation and pass only the CNVS slice to
`decode_host_state`. Loop on short transfers. Fail on I/O errors, premature
EOF within required data or a write making no progress. Test absent and
invalid optional name data separately from damaged filter state.

Reuse the codecs. A raw stream lacks the VST3 preset container that
`convolver-preset` reads. The first release proposes host-managed state
only. Direct import or export needs a separate reader or writer.
After restore, rescan changed parameter values on the main thread via
`CLAP_PARAM_RESCAN_VALUES` when supported. A filter chosen in the window
can change state without a parameter edit, so call `host_state.mark_dirty()`
if offered. Keep the saved choice of Latency separate from the active
value throughout a deferred restart.

## Channel layouts

Set `CLAP_AUDIO_PORT_IS_MAIN`, `CLAP_AUDIO_PORT_SUPPORTS_64BITS` and
`CLAP_AUDIO_PORT_REQUIRES_COMMON_SAMPLE_SIZE` on both ports. Advertise
reciprocal `in_place_pair` IDs only for tested compatible layouts.
Use `CLAP_INVALID_ID` for unequal counts and other unpaired ports.

- **Menu.** [The registry](../../../plugins/identities.json) has discrete
  equal counts 1, 2, 4, 6, 8, 9, 12 and 16, unequal 1→2, 2→4, 2→6 and
  2→8, and separate Ambisonic 4, 9 and 16. Six or eight discrete channels
  do not imply 5.1 or 7.1. Publish named surround only with a defined map.
  Give configurations stable IDs. Select only while deactivated, then let
  the host rescan ports. Hosts using neither layout extension get stereo.
- **Requests.** On the main thread while deactivated, validate the entire
  batch in both `can_apply_configuration` and `apply_configuration`.
  Apply all changes together or leave the layout untouched. Copy details
  needed later. Unspecified audio has no speaker assignments.
- **Speakers.** CLAP identifiers 0–17 match WAV bit positions. CLAP also
  defines TSL (18) and TSR (19), absent from the registry. Reject unsupported
  positions and duplicates. Check the ordered byte map as well as the
  64-bit mask. If order differs, remap buffers or refuse the configuration
  before the [speaker check](../../use/plugins.md#channels).
- **Ambisonics.** Propose ACN ordering for first to third order with SN3D
  or N3D. Report the actual ordering and normalization per port. Require a
  matching filter and reject unsupported combinations, including FuMa.
  Confirm this scope with jrp. Test each advertised configuration.

Qtractor v1.7.1 queries `audio-ports` but its CLAP adapter does not query
the two layout selection extensions. Use the test host for the menu and
custom maps. Check REAPER and Bitwig separately.

## The window

- **macOS:** CLAP's `gui` extension with `CLAP_WINDOW_API_COCOA` embeds an
  `NSView` in the host's view, in logical points. The shared view
  (`plugins/editor/mac/`) is added as VST3's `editor.mm` adds it (about 280
  lines), with the CLAP class names (`ConvolverCLAPView_<version>`),
  `request_resize()` for VST3's `resizeView` and the window's blocks
  reaching the plug-in object. No Cocoa `set_scale` call or floating window.
  Test create, parent, show, hide, refused resize and destroy on both systems.
- **Windows:** `CLAP_WINDOW_API_WIN32` embeds an `HWND`, in physical
  pixels. The main VST3 `EditorView` in `editor_win.cpp` also depends
  on SDK parameter objects, normalized values, gesture callbacks and
  `IPlugFrame` resizing. Isolate those along with reports, meters,
  diagnostics, file loading, logging and edits. A separate pull request
  moves the window behind a small interface, as the macOS view
  already is, so VST3 and CLAP each supply only the glue. That pull request
  changes no behaviour and runs the VST3 window's tests unchanged.
- **Linux:** no GUI in this scope. Generic controls cannot select a file.
  A new user needs compatible saved state or a separate loading route to
  hear a filter. The Linux `.clap` is built and tested in CI but not
  packaged until Linux users have a verified way to load a filter in real
  CLAP hosts ([jrp's decisions](#jrps-decisions)).

## Build and packages

- **Headers:** pin `free-audio/clap` 1.2.11 and its digest in release
  policy. Fetch and verify it through `sources.py` for the `clap` format.
  Include the MIT notice in the packages. Review later SDK updates separately.
- **CMake:** `CONVOLVER_BUILD_CLAP` and `CONVOLVER_CLAP_SDK`, like the VST3
  options; a `.clap` bundle on macOS (`Contents/MacOS/Convolver`,
  `Info.plist` with its own bundle identifier), a DLL named
  `Convolver.clap` on Windows (x64 and arm64; no x86), and a `.so` named
  `Convolver.clap` on Linux, exporting only `clap_entry`.
- **Install folders** (from `entry.h`): `/Library/Audio/Plug-Ins/CLAP` or
  `~/Library/Audio/Plug-Ins/CLAP`; `%COMMONPROGRAMFILES%\CLAP` or
  `%LOCALAPPDATA%\Programs\Common\CLAP`; `~/.clap` or `/usr/lib/clap`.
  Hosts must also search `CLAP_PATH`. Use a private search directory for
  tests where supported.
- **Packages:** the macOS installer gains a CLAP component package (with
  its own package identifier), signed and notarized with the others; the
  Windows installer gains a CLAP section (and the old-copy tidy step for
  `Convolver.clap`). The Linux archive gains the `.clap` only once Linux
  users can load a filter (above).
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
  through the entry and factory (about 700 lines). It checks thread rules,
  can delay `request_restart()`, and records output events.
- **PLUG-2 comparisons** (`clap.harness`): a CLAP `Adapter` over that host;
  every fixture against the double-precision oracle.
- **PLUG-7 lifecycle** (`clap.lifecycle`): a driver with CLAP's operations,
  host restart included, enumerated, fixed and seeded sequences.
- **Adapter tests** (`clap.adapter`): ports and configurations, parameter
  text and round trips, state round trips and refused states, latency and
  tail reporting, output events for Status, window edits through the
  queue, and allocation checks across all real-time calls. Exercise
  repeated entry initialization, active flush without processing, failed
  event pushes, callback re-entry, explicit reset versus sleep, short
  streams, active restore with a pending restart, absent optional host
  extensions, common sample size flags, permuted maps and rejected batches.
- **clap-validator** (`clap.validator`): pin 0.4.1 and run
  `clap-validator validate /path/to/Convolver.clap --only-failed`.
  Keep unfiltered results for coverage, including skips such as optional
  port activation. Investigate failures before allowing any documented
  exception in `clap-validator.toml`. Run experimental
  `clap-validator fuzz -d5m /path/to/Convolver.clap` nightly and retain seeds.
- **Qtractor, headless** (`clap.qtractor`): Qtractor 1.7.1 built with
  CLAP, run under Xvfb and the JACK dummy driver as in the existing recipe;
  load a stereo session seeded with a known CLAP state from the test
  host (`qCompress` then Base64 for the session’s `state` key), check
  filtered output, save and reopen. The existing VST3 recipe
  supplies the environment only. Test restart and compensation separately.
  Qtractor queues restarts but its latency-changed handler is empty.
- **CI:** a `clap.yml` workflow on Linux, Windows and both Macs, a `clap`
  scope in `scripts/ci_scope.py` for `plugins/clap/` and `tests/clap/`,
  and the clap-validator download in `.claude/hooks/session-start.sh`.

## Host checks

Host steps only for what the tests above cannot show, common journeys
first, with clearly audible filters:

- **REAPER on macOS (jrp):** load, choose a filter in the window, play,
  change Latency while playing and watch the delay compensation, save and
  reopen, render.
- **Bitwig Studio (a tester; jrp does not gate on it):** the same, plus the
  remote-control page, host bypass and sandbox mode.
- **REAPER on Windows:** repeat the macOS journey in the Windows window.
- **FL Studio and Studio One:** only if a user asks.

## Risks

- **Latency restarts:** a host that never restarts after
  `request_restart()` leaves the previous latency until the next activation.
  Test repeated changes, cancellation and a save during the wait.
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
   workflow. Build the loadable CMake targets on all three systems here.
   Estimate 2,000 lines of adapter code and 3,000 lines of tests.
3. **The Windows window's seam** (VST3 only, no behaviour change).
4. **The windows in CLAP** on macOS and Windows, with the editor tests.
5. **Packages:** installers, signing, candidates, release scripts, Mac
   smoke, user and developer docs, README claims.
6. **Host checks** and fixes. HOST-2 requires the harness, lifecycle,
   validator, packages and REAPER checks on macOS and Windows. Record
   Bitwig separately when available.

In all, about 6,000 to 7,500 new lines (about a third adapter and window
glue, the rest tests, CI and release machinery), comparable to the 7,700
lines in `plugins/lv2/` and `tests/lv2/`.

## jrp's decisions

Taken on 21 December 2026 and recorded in the
[decisions log](../decisions.md) through this plan's change fragment:

1. **When.** Not now. CLAP is built and merged only after EDGE-2 and EDGE-4,
   so a fourth format does not multiply the window and saved-state work in
   between, and only when it is to be carried through the windows, the
   packages and the REAPER checks: no unshipped fourth adapter on `main`.
   It then stays out of the packages until REAPER passes on macOS and
   Windows.
2. **Identities** (permanent once released): plug-in ID
   `io.github.jrp2014.convolver` (the prefix of the AU and VST3 bundle
   identifiers), name "Convolver" and the registry's vendor, features
   `audio-effect`, `reverb`, `stereo`, `surround` and `ambisonic`, macOS
   bundle identifier `io.github.jrp2014.convolver.clap`, installer package
   identifier `io.github.jrp2014.convolver.pkg.clap`, and VST3's parameter
   IDs.
3. **State:** length-prefixed CNVS, then CVCS v1, as
   [proposed](#parameters-and-state).
4. **Dependency:** the MIT-licensed CLAP 1.2.11 headers, compiled in, with
   their licence in the packages; clap-validator is a test tool only.
5. **Latency:** the restart route, with the old Latency playing until the
   host restarts the plug-in and Status saying so
   ([latency and restarts](#latency-and-restarts)).
6. **Windows:** x64 and arm64 only; no x86.
7. **Linux:** built and tested in CI (sanitizers and clap-validator), but no
   Linux `.clap` in the packages until Linux users have a verified way to
   load a filter in real CLAP hosts.
8. **Ambisonics:** ACN order with SN3D or N3D; FuMa refused.
9. **Hosts:** REAPER on macOS and Windows qualify it; Bitwig waits for a
   tester and does not gate it; other hosts only on a user's request.
10. **Extras:** keep Bitwig's remote-control page (Gain, Mix, Gain mode,
    Bypass) and offline renders skipping the real-time timing.

## Sources

Checked on 21 December 2026:

- [CLAP 1.2.11 headers](https://github.com/free-audio/clap/tree/e0657772aac32bb40ab383d9bc2e342ee77aab6a/include/clap).
  See `entry.h`, `factory/plugin-factory.h`, `plugin.h`, `host.h`,
  `process.h`, `events.h`, `stream.h`, `plugin-features.h`, the extension
  headers named in the table and `factory/draft/plugin-state-converter.h`.
- [Validator 0.4.1](https://github.com/free-audio/clap-validator/tree/0.4.1)
  for CI commands and test cases. The [later changelog](https://github.com/free-audio/clap-validator/blob/1ca4c22/CHANGELOG.md)
  distinguishes unreleased checks.
- [Qtractor v1.7.1](https://github.com/rncbc/qtractor/blob/v1.7.1/src/qtractorClapPlugin.cpp)
  for extension lookups, restart and latency callbacks. See also its
  `CMakeLists.txt` and `ChangeLog`.
- [Carla CLAP adapter](https://github.com/falkTX/Carla/blob/97a9e07/source/backend/plugin/CarlaPluginCLAP.cpp)
  and [v2.5.10 plug-ins](https://github.com/falkTX/Carla/tree/v2.5.10/source/backend/plugin).
- [CLAP on Wikipedia](https://en.wikipedia.org/w/index.php?title=CLever_Audio_Plug-in&oldid=1392340586)
  and [CLAP DB](https://clapdb.tech/category/hostsdaws) for host examples.
  The [October comparison](../../archive/plans/2026-10-21-plugin-formats.md#who-loads-which-format)
  records the earlier host survey.
- Convolver [settings and status](../../../include/convolver/host.hpp),
  [VST3 processor](../../../plugins/vst3/processor.cpp),
  [controller state](../../../portable/vst3_controller_state.hpp),
  [preset tool](../../../portable/presets.cpp) and
  [Windows editor](../../../plugins/vst3/editor_win.cpp).
