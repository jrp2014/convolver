<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Implementation map

[Documentation index](../README.md) · [Repository rules](../../AGENTS.md) · [Tests](testing.md)

This is a source map for contributors and coding agents. It names where each
responsibility lives in the active implementation and is updated with the code it
describes. Verify the current code before changing it; dated plans are design
context, not evidence of completion.
For the audio vocabulary, start with [concepts](../use/concepts.md).

## Components and source of truth

| Responsibility | Entry points and implementation | Dependencies / boundary |
| --- | --- | --- |
| In-memory filter graph and processing | [`engine.hpp`](../../include/convolver/engine.hpp): `Configuration`, `FilterPath`, `Route`, `Engine`; [`engine.cpp`](../../portable/engine.cpp) | `Convolver::core`; no file or SDK access |
| Validation, latency, tail and storage estimates | `validate_configuration`, `analyze_configuration`, `configuration_tail_frames` in the same files | Shared by engine construction and inspection; no FFT planning in analysis |
| Offline attenuation estimates | `estimate_attenuation` and `worst_case_peak` in [`attenuation.cpp`](../../portable/attenuation.cpp), the estimate in closed form from each output's taps and spectrum (PLUG-87); [`attenuation.hpp`](../../portable/attenuation.hpp) (private) gives `HostFilter` the worst-case peak and noise gain of one pass over the kernels (`detail::kernel_sums`, PERF-27) and the estimate given that bound; [`figure_cache.hpp`](../../portable/figure_cache.hpp) (private, `Convolver::host`) keeps those figures for the last few filters `HostFilter` accepted in the process, keyed by `configuration_identity` and a hash keyed at random per process (PERF-47) | `attenuation.cpp` is core; `figure_cache.cpp` is `Convolver::host` ([build targets](#build-targets)); `estimate_attenuation` transforms each output's response, and both allocate, so never call them from an audio callback |
| Partition multiply-accumulate kernels | [`kernels.hpp`](../../portable/kernels.hpp): `Kernels`, `kernels()`; bodies in [`kernels.inc`](../../portable/kernels.inc), compiled for the baseline in [`kernels.cpp`](../../portable/kernels.cpp) and for AVX2 with FMA in [`kernels_avx2.cpp`](../../portable/kernels_avx2.cpp) | Private to core; chosen once from the CPU's features when an engine is built; the sets differ by float rounding only (`native.kernel_divergence`) |
| Subnormal flushing while processing (PERF-15) | [`denormals.hpp`](../../portable/denormals.hpp): `ScopedFlushDenormals`, entered by `Engine::process`, `HostProcessor::process`, the `Engine` constructor and the CLI's render | Private to core; header only; x86 (64-bit, and 32-bit with SSE2) and AArch64 controls, nothing elsewhere ([numerical policy](#subnormal-numbers)) |
| Process-wide objects that outlive static destruction (ROBUST-21) | [`immortal.hpp`](../../portable/immortal.hpp): `detail::Immortal`, built on first use and never destroyed, for the figure cache, the FFT setup cache, the FFTW planner's lock in `fft_fftw.cpp`, VST3's `Bridges` table, the Convolver log's lock and own-file path, the sound-file readers' singletons, and LV2/AU descriptors, so a host's thread that logs, loads or frees a filter, or releases a plug-in, while the process exits finds them whole | Private; header only; holds no memory once every instance has closed, except the empty node some standard libraries keep in the `Bridges` map. The FFT setup cache (`fft_setup_cache.hpp`) does own memory, so a closer frees its setups at exit or unload and a library loaded many times does not leak them; a filter prepared later builds its own again. The reclaimer keeps its own never-destroyed storage and a closer that ends its thread |
| FFT contract and implementations | [`fft.hpp`](../../portable/fft.hpp): `RealFft`, `fft_storage`; [`fft_fftw.cpp`](../../portable/fft_fftw.cpp), [`fft_accelerate.cpp`](../../portable/fft_accelerate.cpp), [`fft_pffft.cpp`](../../portable/fft_pffft.cpp), [`fft_ooura.cpp`](../../portable/fft_ooura.cpp); shared planning checks in [`fft_estimate_only.cpp`](../../portable/fft_estimate_only.cpp); Ooura's transform with `RealFft`'s conventions in [`fft_ooura_transform.hpp`](../../portable/fft_ooura_transform.hpp), shared by the Ooura and PFFFT backends; vendored code in [`third_party/`](../../portable/third_party/) | One backend per build; plan/storage details stay private |
| Host buffering, bypass and filter replacement ([the wait](plugin-contract.md#replacement-and-threads), `waiting_frames()`; [two filters](plugin-contract.md#two-filters-in-one-processor), `select()`; [a bank](plugin-contract.md#a-bank-of-up-to-eight), `host_select()`) | [`host.hpp`](../../include/convolver/host.hpp): `HostProcessor`, with its output meters (PLUG-10: `HostMeters`, `meters()`, `reset_meters()`), the input's peaks beside them (EDGE-20: `HostMeters::inputs`) and processing time (EDGE-23: `HostMeters::processing`, `count_time()`, `offline_call()`); [`host_processor.cpp`](../../portable/host_processor.cpp), with the gain, Mix and dry rules it shares with `HostFilter` in [`host_common.hpp`](../../portable/host_common.hpp) | `Convolver::host` depends on core; planar/in-place host buffers; built for the plug-ins and tools, not installed (REL-19) |
| Each output's settings after the filter (EDGE-20) | [`output_stage.hpp`](../../portable/output_stage.hpp): `detail::OutputStage`, a delay and then one factor from −1 to 1 for trim, polarity, mute and solo, set through `HostProcessor::set_outputs()` | Header only, private to `HostProcessor`, which runs it on what each output would have played; the control side fills one of three preallocated sets and swaps it in atomically, so nothing waits, allocates or is freed; neutral outputs keep their samples untouched (`native.output_stage`; [design](../archive/plans/2026-12-26-outputs-panel.md#the-signal-path)) |
| Match loudness, Width and Report filter delay (EDGE-14, EDGE-26, EDGE-13; [rules](plugin-contract.md#match-loudness-width-and-report-filter-delay)) | `match_loudness_db()` and `filter_delay()` in [`host.hpp`](../../include/convolver/host.hpp), the second in [`filter_delay.cpp`](../../portable/filter_delay.cpp), both found once for an accepted filter and kept in the figure cache; `HostProcessor::set_match_loudness()`, `set_width()` and `filter_delay_frames()` | The first two on the control side, reading every tap; the settings on the audio thread, but for the delay, which a processor is built with (`native.reverb_settings`) |
| What each instance does with its outputs: the settings, solo and **Never play unfiltered sound** (EDGE-20) | `HostOutputs` in [`host.hpp`](../../include/convolver/host.hpp), held by `HostFilter`; [`output_settings.cpp`](../../portable/output_settings.cpp) checks them, applies a window's edit to them (`OutputEdit`), puts them in words and gives them to the processor | All three formats share the [rules](plugin-contract.md#output-settings) (`native.output_settings`). Projects and presets keep the settings except Solo. The [Speakers panel](../use/plugin-window.md) edits them on macOS and Windows. `convolver-stream` sets its own. |
| Those settings written into a `.cfg`, and such a file recognised (EDGE-20) | [`aligned_copy.hpp`](../../portable/aligned_copy.hpp): `aligned_text()`, which changes only the numbers of the original's text, and `save_aligned_copy()`; [`alignment.hpp`](../../portable/alignment.hpp): `is_aligned_copy()` and `take_alignment()` for `HostFilter::load()` | The first is in `convolver_chosen_file`, as only a window saves one; the second is in `convolver_host` and applies in all three formats ([rules](plugin-contract.md#output-settings), `native.aligned_copy`) |
| Ownership of the playing processor (PLUG-39 step 3) | [`playing_processor.hpp`](../../portable/playing_processor.hpp): `PlayingProcessor`, in which the control side offers a replacement and returns, each reader adopts the newest offer at its next call, and a later control call frees a replaced processor no reader's mark holds | Header only, private to the plug-ins; one mark per reader, at most one kept processor per reader, atomics only on the audio side (lock-free, not wait-free); it protects lifetime, not concurrent use; deactivation and destruction free everything (`native.playing_processor`); the rules are the [adapter contract's](plugin-contract.md#replacement-and-threads). Every format uses it with one reader: VST3's `process()` (`setProcessing()` only asks it for a reset since ROBUST-18), the Audio Unit's `Render` and LV2's `run()` (LV2-10), and every control call frees what no reader holds (`Processor::Locked`, `Effect::Locked`; LV2's `retire()`); LV2's `run()` tells a newly adopted processor by `HostProcessor::serial()` |
| Host calls that played no filter (ROBUST-16, ROBUST-17) | [`host_skipped.hpp`](../../portable/host_skipped.hpp): `detail::SkippedCalls`, counted by the audio thread for each kind of call answered without a processor to count it as a fault (audio while not running; in VST3, blocks with no input or nowhere for the output), and the shared rule for when each kind is logged | Header only, private to the plug-ins; relaxed atomic counts on the audio side, taken under the adapter's control lock; the first of a kind at once, then at most every five minutes and at each start and stop (`vst3.adapter` `skipped_blocks_logged`, `lv2.adapter` `skipped_runs_logged`, `au.adapter` `refused_renders_logged`). A call refused while a processor exists is a fault instead (`HostProcessor::refuse_call()`); the Audio Unit sees `AUBase::DoRender`'s refusals by routing the component's Render method through `Effect::render_entry()` (`EffectLookup`, `EffectFactory`), as its own render notification reaches it only after a render the SDK accepted |
| One plug-in instance's control side (PLUG-90) and its log lines (ROBUST-19) | [`host_instance.hpp`](../../portable/host_instance.hpp): `HostInstance`, which holds the filter, the playing processor, the `HostSettling` and the log lines and takes the steps every format takes with them (a start and stop, a request installed or refused, faults explained, a new Latency or Gain mode); `HostLines`, which queues log lines from any thread and drops one that cannot be built (`detail::log_text()`), so no call site needs a try block | Private to the plug-ins. VST3's `Processor` and the Audio Unit's `Effect` hold one; each keeps only its SDK's calls, threads and notifications. LV2 takes only `detail::log_text()`, as its host has its own log and its configuration is fixed. The adapter holds the control lock (`HostInstance::Locked`, or `TryLocked` for the Audio Unit's calls that do not wait) around every step except logging, and publishes the latency and tail itself (`native.host_instance`) |
| When the host has settled its rate and channels (PLUG-39 step 2) | [`host_settling.hpp`](../../portable/host_settling.hpp): `HostSettling`, fed with the host's starts, stops and played audio, answering what the host's configuration is (`known()`) and what a request that does not suit it means (`check()`, a `HostLoadCheck`) | Header only, private to the plug-ins; the same rules for VST3 and the Audio Unit since PLUG-84; `played()` is one relaxed atomic store from the audio thread, the rest runs under the adapter's control lock (`native.host_settling`); the rules are the [adapter contract's](plugin-contract.md#loading-and-failure). LV2 always knows its configuration and does not use it |
| Shared adapter contract, control side | `HostFilter`, `HostLayout`, `HostPlayback` (a filter, shared with `HostFilter` and immutable since PLUG-39 step 4a, and whether it has a dry signal), `HostLoadCheck`, `unfiltered_configuration`, `speaker_notice`, `HostFailure` in [`host.hpp`](../../include/convolver/host.hpp); messages in their parts, `Advice` in [`advice.hpp`](../../include/convolver/advice.hpp), formatted for each surface by [`portable/advice.hpp`](../../portable/advice.hpp) (DIAG-4) | Which filter a load replaces, what is saved and what plays, and why a request failed (PLUG-8); every plug-in adapter uses it under its control lock. Each part of its state is kept once (PLUG-72, PLUG-103): what it holds (the accepted filter, or the flag for a failed first load), whether a chosen file awaits validation (a flag), and how the last start left it (the start's failure record, whose kind tells a kept, unsuited filter from a start whose processor could not be built) |
| Status and the Convolver log (DIAG-1) | `HostStatus`, `host_status_value` (the one status ordering, PLUG-39 step 4), `host_status`, processing faults (`HostFaults`, `HostProcessor::faults`, `HostFilter::observe`, `fault_message`) in [`host.hpp`](../../include/convolver/host.hpp); `host_log`, `host_log_written`, `execution_line`, `loaded_line`, `rejected_line`, `started_line`, `playing_words` (what plays, shared with the editor report), `no_filter_words` (what plays with no filter: the window's words, which the log puts after "No filter."), `unfiltered_sound` (what Gain and Mix let through with no filter heard), `change_gain_mode` (a new Gain mode in every format: estimate, hand-off and log line, PLUG-64), `change_latency` (a new Latency while a processor plays, in every format: the processor built as an activation builds it, the hand-off and the log line, PLUG-71), `host_log_recent` in [`host_log.hpp`](../../portable/host_log.hpp), [`host_log.cpp`](../../portable/host_log.cpp); the editor report (PLUG-9) in three parts (PLUG-104): what it holds and how it is assembled (`host_report`) in [`host_report.hpp`](../../portable/host_report.hpp), [`host_report.cpp`](../../portable/host_report.cpp); its bytes and the meters' for the Audio Unit's window (`encode_report` and `decode_report`, the one transport codec, PLUG-39 step 5; PLUG-10's `encode_meters` and `decode_meters`) in [`host_report_codec.hpp`](../../portable/host_report_codec.hpp), [`host_report_codec.cpp`](../../portable/host_report_codec.cpp); and its text (`report_text`, `diagnostics_text`, PLUG-10's `meters_text`, EDGE-23's `processing_time_lines`) in [`host_report_text.hpp`](../../portable/host_report_text.hpp), [`host_report_text.cpp`](../../portable/host_report_text.cpp) | Part of `Convolver::host`; file I/O on the control thread only; the VST3 and AU adapters show the line as a read-only Status parameter ([contract](plugin-diagnostics.md#status-and-log)) |
| Embedded state | `HostState`, `encode_host_state`, `decode_host_state`; [`state.cpp`](../../portable/state.cpp) | Bounded wire format; control-side work |
| Sound files, RAW streams and integer conversion | [`io.hpp`](../../include/convolver/io.hpp): `AudioReader`, `AudioWriter`, `Quantizer`, `sound_file_header`; [`io.cpp`](../../portable/io.cpp) | `Convolver::io` adds libsndfile, whose detection (plus a few container markers it does not report) decides what is a sound file |
| How the loader reads filter files | [`sound_files.hpp`](../../portable/sound_files.hpp): `SoundFile`, `SoundFiles`, `libsndfile_files` (in [`io.cpp`](../../portable/io.cpp)), `audio_toolbox_files` ([`audio_toolbox.cpp`](../../portable/audio_toolbox.cpp), macOS only); the checks both readers share in [`sound_files.cpp`](../../portable/sound_files.cpp), where `inspect_header()` reads a file's header with one open and one walk over its chunks (PERF-40), so each reader opens a file twice: once for that and once to decode it | The loader links no sound-file library: the tools, inspection and LV2 hand it libsndfile; the Audio Unit hands it macOS's AudioToolbox, so the component links nothing beyond macOS. `native.audio_toolbox` compares the two readers. A WAV whose sizes were never filled in reaches AudioToolbox through callbacks that write the sizes in, since it reads such a file short by itself |
| Configuration grammar | [`config_parse.hpp`](../../portable/config_parse.hpp), [`config_parse.cpp`](../../portable/config_parse.cpp) | Private parser; retains tokens and source positions; no decoding |
| Resolution, list selection and decoding | `load_configuration`, `ConfigurationSelection`; [`config.cpp`](../../portable/config.cpp): `detail::load_configuration` (with a reader), `Resolver`, `decode_impulses`, `decode_audio_filter`, `raw_filter` | Private `convolver_configuration` library with the grammar, whose objects `Convolver::io` carries inside itself (IO-20) (the public `load_configuration` there reads with libsndfile); file access and limits shared by rendering and inspection; syntax-only inspection opens no filter (`raw_filter_name` looks at the name only) |
| Inspection API | [`inspection.hpp`](../../include/convolver/inspection.hpp): `InspectionReport`; [`inspection.cpp`](../../portable/inspection.cpp) | Reports the same grammar and selection behavior; no output audio or FFT plans. Loading and inspection take each candidate's default routing from one decision, `detail::candidate_layout()` (rate, `default_layout()`, the Ambisonics B-format exclusion), and the four true-stereo routes from one table, `detail::true_stereo_routes` in [`true_stereo.hpp`](../../portable/true_stereo.hpp), which the plug-ins' Routing line also reads (EDGE-17) |
| What a comparison needs to know of two filters (EDGE-4) | [`comparison.hpp`](../../portable/comparison.hpp): `pink_level_db()`, a filter's K-weighted loudness, and `lag_frames()`, how much later one arrives than the other | Private `convolver_analysis` library, as below. Takes seconds for the longest filters: in a load, never on the audio thread |
| Filters in series as one (EDGE-22) | [`combine.hpp`](../../portable/combine.hpp): `combine()`, one path for each input-to-output pair a route joins, its taps worked out in double precision; [`combine.cpp`](../../portable/combine.cpp) | Private `convolver_analysis` library, as below. The engine still plays one filter: a series is worked out once, offline, and never in a `.cfg` |
| What a filter does (EDGE-2) | [`response.hpp`](../../portable/response.hpp): `analyse_response()` (each input-to-output pair's impulse, 1/48-octave magnitude, phase and group delay, energy decay curves, and the decay times EDT, T20 and T30 with the check each failed when it is not given, EDGE-27), `response_summaries()` and `routing_summary()` (the plain words); [`response.cpp`](../../portable/response.cpp), with its own double-precision Ooura transform ([`fftsg_double.cpp`](../../portable/third_party/ooura/fftsg_double.cpp)); background worker [`response_worker.hpp`](../../portable/response_worker.hpp)/[`response_worker.cpp`](../../portable/response_worker.cpp), wire codec [`response_codec.hpp`](../../portable/response_codec.hpp)/[`response_codec.cpp`](../../portable/response_codec.cpp), view model [`response_view.hpp`](../../portable/response_view.hpp)/[`response_view.cpp`](../../portable/response_view.cpp) | Private `convolver_analysis` library, compiled whatever the FFT backend, so the results are the same everywhere; `convolver --inspect --response` and the plug-in windows' Response tab use it. Allocates and takes up to seconds: never on the audio thread or in a load. Cancellable between pairs and transforms |
| Streaming and local control | [Stream pump](../../portable/stream_main.cpp), [control groups](../../portable/stream_control.cpp), [browser client](../../scripts/stream_player.py) | The pump owns PCM and publishes prepared replacements outside processing. A separate thread reads the [local protocol](build.md#live-pcm-and-local-control) and prepares filters. Only the client serves HTTP. |
| CLI rendering and reports | [`main.cpp`](../../portable/main.cpp), [`inspection_cli.cpp`](../../portable/inspection_cli.cpp), [`compare_cli.cpp`](../../portable/compare_cli.cpp) (`--compare`), [`combine_cli.cpp`](../../portable/combine_cli.cpp) (`--combine`), [`cli_files.cpp`](../../portable/cli_files.cpp) (pipes and descriptors named by path), [`dither_advice.cpp`](../../portable/dither_advice.cpp) (dither defaults and the measured advice table) | Options, safe output creation, draining, report serialization and exit status |
| VST3 adapter | [`processor.hpp`](../../plugins/vst3/processor.hpp) declares both classes; [`link.hpp`](../../plugins/vst3/link.hpp): how the controller pairs with its processor and calls it (VST3-26); [`presonus.hpp`](../../plugins/vst3/presonus.hpp): PreSonus's gain reduction interface (VST3-45); [`text.hpp`](../../plugins/vst3/text.hpp): stateless UTF-8 to UTF-16 `String128` conversion cut after a whole character (VST3-39), and `is_token` for fixed SDK words such as the state type (VST3-35); [`processor.cpp`](../../plugins/vst3/processor.cpp): `Processor` and the state and settings helpers both use; [`controller.cpp`](../../plugins/vst3/controller.cpp): `Controller`, with the Gain, Mix, Latency, Bypass and Status parameters and the window's calls (VST3-3, VST3-4, VST3-14); [`factory.cpp`](../../plugins/vst3/factory.cpp) registers both classes; the window (VST3-11): [`editor.hpp`](../../plugins/vst3/editor.hpp), on macOS [`editor.mm`](../../plugins/vst3/editor.mm) (the SDK's `EditorView` showing the [shared macOS window](#the-shared-macos-window), its blocks reaching the controller), on Windows [`editor_win.cpp`](../../plugins/vst3/editor_win.cpp) (VST3-12: the same window from Win32's standard controls, an `EditorView` for HWND that reads [`window_model.hpp`](../../portable/window_model.hpp) as the macOS window does; its Response plot in [`editor_win_plot.cpp`](../../plugins/vst3/editor_win_plot.cpp), its control identifiers in [`editor_win.hpp`](../../plugins/vst3/editor_win.hpp), its Common Controls 6 manifest in `editor_win.manifest`; PLUG-105: what it tells screen readers through IAccPropServices in [`editor_win_access.cpp`](../../plugins/vst3/editor_win_access.cpp), and what it asks of the Windows shell (Choose File…'s dialog, the clipboard, File Explorer, a dropped file) in [`editor_win_shell.cpp`](../../plugins/vst3/editor_win_shell.cpp), so only those files include oleacc and UI Automation, or the shell's COM interfaces) and on Linux [`editor_none.cpp`](../../plugins/vst3/editor_none.cpp) (or [`editor_linux.cpp`](../../plugins/vst3/editor_linux.cpp) with [`plugins/window/`](../../plugins/window/) when `CONVOLVER_BUILD_LINUX_WINDOW` is enabled, PLUG-112) | SDK boundary; stream processing goes through `HostProcessor`; the window talks only to the controller |
| Audio Unit adapter | [`effect.hpp`](../../plugins/au/effect.hpp) (`convolver::au::Effect`, an `AUBase`), defined in [`effect.cpp`](../../plugins/au/effect.cpp) (initialization, cleanup, stream formats, `Render`, latency and tail), [`effect_state.cpp`](../../plugins/au/effect_state.cpp) (saved state, a chosen file, installing or refusing a filter) and [`effect_properties.cpp`](../../plugins/au/effect_properties.cpp) (parameters, properties, the window's report and Status built from one diagnostics snapshot, notifications and logging), with [`core_foundation.hpp`](../../plugins/au/core_foundation.hpp) (owned Core Foundation values); [`factory.cpp`](../../plugins/au/factory.cpp) (the bundle's only export); the window (AU-6): [`view_properties.hpp`](../../plugins/au/view_properties.hpp) (its custom properties), [`view_factory.mm`](../../plugins/au/view_factory.mm) (the `AUCocoaUIBase` factory, which shows the [shared macOS window](#the-shared-macos-window)); a new Latency is applied on a serial dispatch queue woken by a `DISPATCH_SOURCE_TYPE_DATA_OR` source (AU-12, in `effect.cpp`), and the unit's own property notifications reach listeners on the main thread through a second such source on the main queue (AU-17) | macOS only; AudioUnitSDK and adapter are C++23; bypass and reset are atomics applied in `Render`; the component is GPL-3.0-or-later ([plug-in guide](../use/plugins.md)) |
| LV2 adapter | [`plugin.cpp`](../../plugins/lv2/plugin.cpp), port numbers in [`plugin.hpp`](../../plugins/lv2/plugin.hpp); Turtle written by [`generate_ttl.py`](../../plugins/lv2/generate_ttl.py) from the identity registry; lilv test host in [`tests/lv2/host.hpp`](../../tests/lv2/host.hpp) | `lv2` headers and `Convolver::io` (libsndfile) for filter files; exports only `lv2_descriptor`; one plug-in URI per fixed layout; `HostFilter` and `HostProcessor` (two-step `prepare`/`publish` for worker loads) behind the LV2 threading rules ([guide](../use/plugins.md)) |
| Preset files for every format | [`presets.hpp`](../../portable/presets.hpp), [`presets.cpp`](../../portable/presets.cpp): `.vstpreset`, `.aupreset` and LV2 bundles around one encoded `HostState`; the tool [`preset_main.cpp`](../../portable/preset_main.cpp) (`convolver-preset`); [`vst3_controller_state.hpp`](../../portable/vst3_controller_state.hpp), the VST3 controller state (the filter's name and identity, PLUG-22, PLUG-31) that the VST3 adapter and the tool share | Private `convolver_presets` library; no plug-in SDK. The AU key and LV2 state URI are permanent ([presets guide](plugin-state-format.md#preset-files)) |
| Filter file to plug-in state (PLUG-9) | [`filter_file.hpp`](../../portable/filter_file.hpp), [`filter_file.cpp`](../../portable/filter_file.cpp): `filter_file_state` (what `convolver-preset` embeds) and `read_filter_file` (the same for a plug-in's rate and channels, classifying a refusal) | Private `convolver_filter_file` library on `Convolver::host` and `convolver_configuration`, linked by the preset tool and the LV2 plug-in (reading with libsndfile) and the Audio Unit (reading with AudioToolbox); reads files, so never on the audio thread |
| A file chosen in a plug-in window (PLUG-26) | [`chosen_file.hpp`](../../portable/chosen_file.hpp), [`chosen_file.cpp`](../../portable/chosen_file.cpp): a Convolver `.vstpreset` read through `presets::read_vst3_preset_file` (the reader `convolver-preset` uses) and anything else through `read_filter_file`; the steps the windows share (PLUG-71): `chosen_file_check` (what the read needs from the instance), `read_chosen_request` (the chosen file's request and state) | Private `convolver_chosen_file` library on `convolver_filter_file` and `convolver_presets`, linked by the VST3 plug-in and the Audio Unit, whose windows choose files; not by LV2, which has no window |
| Filters a window brings in without a `.cfg` or a list (EDGE-19) | [`file_pair.hpp`](../../portable/file_pair.hpp): which side a file's name says it is, and the one path and one name a left and a right file have together; [`filter_set.hpp`](../../portable/filter_set.hpp), [`filter_set.cpp`](../../portable/filter_set.cpp): `chosen_reader`, which reads a pair or a folder of rates through the loader's own reader (`SoundFiles::joined` and `entries`), `step_in_folder` (the previous and next filter) and `choose_filter_files` (what to ask before loading) | The names are in `convolver_host`, as the report and Recent Filters show them; the rest is in `convolver_chosen_file`, so LV2 and the command line still take one file ([rules](plugin-contract.md#pairs-and-folders), `native.filter_set`) |
| Equalizer APO export | [`equalizer_apo.hpp`](../../portable/equalizer_apo.hpp), [`equalizer_apo.cpp`](../../portable/equalizer_apo.cpp): `make_export` turns configurations into Equalizer APO commands and mono IR files; the tool [`equalizer_apo_main.cpp`](../../portable/equalizer_apo_main.cpp) (`convolver-equalizer-apo`) | Text only, no audio processing; a device no filter fits is silenced ([guide](../use/equalizer-apo.md)) |
| Convolver Doctor (DIAG-51) | [`doctor.hpp`](../../portable/doctor.hpp), [`doctor.cpp`](../../portable/doctor.cpp): `make_report`, the read-only report of Convolver on a Windows computer, from the folders hosts scan, each binary's header and import table, a `Registry` and the Convolver log; [`doctor_windows.cpp`](../../portable/doctor_windows.cpp) reads what only Windows can say (both registry views, the Windows version, the account's folders); [`doctor_main.cpp`](../../portable/doctor_main.cpp) is the program (`convolver-doctor`) with its window | Links nothing of Convolver's and its C++ runtime in, so it runs where the plug-in cannot; never writes but the file the user chooses; the report's code is portable so tests run on every system |
| Permanent plug-in identities and channel layouts | [`plugins/identities.json`](../../plugins/identities.json), read by [`ConvolverIdentities.cmake`](../../cmake/ConvolverIdentities.cmake) into `convolver::identity` | One registry for every format; adapters and release scripts never repeat its values ([guide](plugin-identities.md)) |
| Build, exports and feature switches | [`CMakeLists.txt`](../../CMakeLists.txt), [`CMakePresets.json`](../../CMakePresets.json), [`cmake/`](../../cmake/) | Static core/host/io components; see [package guide](library.md) |
| Version generation | [`VERSION`](../../VERSION), [`version_source.py`](../../scripts/version_source.py), [`ConvolverBuildVersion.cmake`](../../cmake/ConvolverBuildVersion.cmake) | One numeric version source; Git identity added to build strings |
| Shared fixtures and plug-in comparisons | [`examples/first-use/`](../../examples/first-use/README.md), [`fixtures.py`](../../tests/plugins/fixtures.py); [`harness.hpp`](../../tests/plugins/harness.hpp), [`oracle.hpp`](../../tests/native/oracle.hpp) | Test-only; each adapter's test implements `Adapter` over its own host API ([PLUG-2](plugin-testing.md#plug-in-comparisons)) |
| Plug-in distribution | [`release-policy.json`](../../packaging/release-policy.json), [`scripts/release/`](../../scripts/release/), [`ConvolverPluginPackaging.cmake`](../../cmake/ConvolverPluginPackaging.cmake), [release workflow](../../.github/workflows/release.yml), [draft release workflow](../../.github/workflows/publish.yml) (`prepare_release.py`, with the words that change between releases in [`release-notes.md`](../../packaging/release-notes.md)); `resolve.py` and `upstream.py` find each dependency's newest release and record it, `sources.py` fetches and checks the archives; `sign_candidate.py` with `macos_signing.py` and `macos_signatures.py` signs, notarizes and checks the macOS candidate (REL-1), `tag_ci.py` checks a tag's full CI before the draft (REL-24) and `evidence.py` drafts the release evidence (REL-47) (format tools are resolved in the [VST3](../../.github/workflows/vst3.yml), [LV2](../../.github/workflows/lv2.yml) and [Audio Unit](../../.github/workflows/au.yml) workflows too) | Optional (`CONVOLVER_PACKAGE_PLUGINS`); where each dependency comes from (SDKs marked with the formats that use them), staging, installers and gates; tests in `tests/release/` |

### The shared macOS window

The Audio Unit (AU-6) and VST3 on macOS (VST3-11) show the same AppKit view,
from [`plugins/editor/mac/`](../../plugins/editor/mac/): the view and its
layout in [`diagnostic_view.mm`](../../plugins/editor/mac/diagnostic_view.mm),
its Gain, Gain mode, Mix and Latency rows and what the user does with them (dragging,
reset, typing, choosing; AU-10) in
[`setting_rows.mm`](../../plugins/editor/mac/setting_rows.mm), the Response tab
and plots in [`response_workspace.mm`](../../plugins/editor/mac/response_workspace.mm),
and the fonts, labels and stack views they lay out with in
[`view_layout.h`](../../plugins/editor/mac/view_layout.h). What the window
does, apart from drawing it (PLUG-34), is shared C++ that every system's
window uses, in [`window_model.hpp`](../../portable/window_model.hpp), part
of `Convolver::host`: what to show for a report (the status's tone and
symbol, the Audio and reference lines; PLUG-102: the problems area with its
fix's button, `top_message()`, the filter in one line, `filter_description()`,
and the bar's `workspaces`), the Latency note, typed values, Gain's slider taper
(`gain_position()`), the settings' tooltips (`slider_help()`, `choice_help()`,
`value_box_help`), the collapsible message height (`message_height()`, PLUG-76),
Choose File… requests, the recent files in the Choose Filter menu, and
following the playing filter's files for Auto-Reload While Window Is Open
(AU-11), with the single-line note at the end of the description's line
(`watch_note()`). What choosing a file or Manual in the window does to Gain
(PLUG-119) is in [`gain_rules.hpp`](../../portable/gain_rules.hpp)
([contract](plugin-contract.md#gain-from-the-window)). What a window says
beside Match loudness, Width and Report filter's delay (EDGE-14, EDGE-26,
EDGE-13) comes in the report from
[`reverb_notes.hpp`](../../portable/reverb_notes.hpp). Also shared for
PLUG-119: the words of an empty window (`WindowContent::start`), the notice
of late blocks (`LateBlocks`, `late_message()`), and, in
[`response_view.hpp`](../../portable/response_view.hpp), a decay's one
sentence (`decay_finding()`) and the words under the plot
(`ResponseContent::heard`).
PLUG-73: also what both windows would otherwise write twice: the layout sizes
(`layout`) and timer periods, the buttons' and menu items' tooltips
(`choose_help()`, `log_help()` and the rest), Reload's title (`reload_title()`),
when the Gain row shows what the Gain mode plays (`gain_moded()`) and the whole
file check, which reads the report again before reloading
(`FileWatch::reload_due()`). PLUG-93: also the settings' edits
(`SettingEdits`: one host edit open at a time, the box typed in, a reset, a
setting held while a Gain mode plays, typed text set or refused) and the
labels both windows write (`words`); each window keeps only how its controls
report a drag, a click or typing. EDGE-20: what Speakers shows and what an
action there sends is in [`outputs_view.hpp`](../../portable/outputs_view.hpp):
the rows, the Adjust box, the values typed, the questions asked first, the
notices, the line under them and the bar's button. Its controls on macOS are in
[`outputs_workspace.mm`](../../plugins/editor/mac/outputs_workspace.mm) and on
Windows in
[`editor_win_outputs.cpp`](../../plugins/vst3/editor_win_outputs.cpp).
EDGE-4: so is what the window shows of two filters compared, in
[`comparison_view.hpp`](../../portable/comparison_view.hpp), and what an action
there does to them, in
[`comparison_edit.hpp`](../../portable/comparison_edit.hpp). The controls are in
[`comparison_row.mm`](../../plugins/editor/mac/comparison_row.mm) on macOS and in
the window itself on Windows.
PLUG-105: also what both windows decide as a report changes: whether a new
problem is announced
(`message_announced()`), the problem's kind in words (`kind_word()`), the
fix's button (`fix_title()`) and the workspace the next window opens on
(`chosen_workspace()`). It knows no plug-in
format: each format hands it blocks that read the report, the diagnostics
and the settings, change a setting (with `begin` and `end` around each
edit: VST3's `beginEdit` and `endEdit`, the Audio Unit's change gestures),
optionally a bypass (VST3's Bypass checkbox), and load a file. Reload and
reloading when the file changes use the report's `filter path` and
`filter files` (from `HostRequest::files`, which `read_filter_file()`
fills); the Choose Filter menu reads and writes the per-user recent list in
[`recent_files.hpp`](../../portable/recent_files.hpp), part of
`Convolver::host`. Each format compiles these files into its own bundle with
class names of its own, version included (`ConvolverDiagnosticView_<version>`
in the Audio Unit, `ConvolverVST3View_<version>` in VST3), because Objective-C
classes share one namespace per process. `scripts/check_repository.py` treats
`plugins/editor/` as shared code, not a format, and a change there runs every
workflow.

## Build targets

The libraries and programs [`CMakeLists.txt`](../../CMakeLists.txt) and
the format folders build, from the bottom up. Each links the ones named in
its row; of the libraries only `Convolver::core` and `Convolver::io` are installed
([package guide](library.md)), the rest stay in the build (REL-19).

Each arrow points to a library the target links, except that
`Convolver::io` compiles the configuration objects in rather than linking
`convolver_configuration`. An arrow that another path of arrows already
implies is left out (every plug-in links `Convolver::host` too, and
`Convolver::io` links `Convolver::core`). Test targets and
`convolver-moduleinfo-reader` are left out, `convolver_au` stands for the
Audio Unit's adapter library too (whose other file reader, libsndfile, links
`Convolver::io`), and the [shared macOS window](#the-shared-macos-window) is
compiled into each bundle rather than linked.

```mermaid
flowchart TD
    cli["convolver"]
    apo["convolver-equalizer-apo"]
    stream["convolver-stream"]
    analysis["convolver_analysis"]
    presettool["convolver-preset"]
    lv2["convolver_lv2"]
    vst3["convolver_vst3"]
    au["convolver_au"]
    chosen["convolver_chosen_file"]
    filterfile["convolver_filter_file"]
    presets["convolver_presets"]
    toolbox["convolver_audio_toolbox<br/>(macOS)"]
    io["Convolver::io<br/>(with libsndfile)"]
    config["convolver_configuration"]
    host["Convolver::host"]
    core["Convolver::core<br/>(with the build's FFT backend)"]
    cli --> io & analysis
    apo --> io
    stream --> io & host
    presettool --> io & filterfile & presets
    lv2 --> io & filterfile & presets
    vst3 -->|"Linux, Windows"| io
    vst3 --> chosen
    vst3 -->|macOS| toolbox
    au --> chosen
    au -->|by default| toolbox
    chosen --> filterfile & presets
    filterfile --> config & host
    presets --> host
    toolbox --> config
    io -->|"carries its objects"| config
    config --> core
    host --> analysis
    analysis --> core
```

| Target | Sources | Links | Used by |
| --- | --- | --- | --- |
| `convolver_core` (`Convolver::core`, installed) | `engine.cpp`, `partitions.cpp`, the kernels, `attenuation.cpp`, the build's one FFT backend | The FFT library, threads | Everything below |
| `convolver_analysis` | Filter combination, comparison and Response, including its worker, codec and double-precision Ooura transform | core, threads | host and `convolver` |
| `convolver_host` (`Convolver::host`) | Host lifecycle and processing, state, diagnostics and shared window models (see [components](#components-and-source-of-truth)) | core, analysis | Every plug-in, `convolver-preset`, `convolver-stream` and native host tests |
| `convolver_presets` | `presets.cpp` | host | `convolver-preset`, `convolver_chosen_file`, LV2, and tests |
| `convolver_configuration_objects` and `convolver_configuration` | `config.cpp`, `config_parse.cpp`, `sound_files.cpp`, compiled once as objects (IO-20) | core | `Convolver::io` carries the objects inside itself; `convolver_configuration` is the same objects as a library for this build's own targets |
| `convolver_io` (`Convolver::io`, installed when `CONVOLVER_BUILD_IO`) | `io.cpp`, `inspection.cpp` and the configuration objects | core; libsndfile, privately | The CLI, the Equalizer APO tool, LV2, the VST3 plug-in on Linux and Windows |
| `convolver_audio_toolbox` (macOS) | `audio_toolbox.cpp` | `convolver_configuration`, AudioToolbox | The Audio Unit, the VST3 plug-in on macOS |
| `convolver_filter_file` | `filter_file.cpp` | host, `convolver_configuration` | `convolver-preset`, LV2, `convolver_chosen_file` |
| `convolver_chosen_file` | `chosen_file.cpp`, `aligned_copy.cpp`, `filter_set.cpp` | `convolver_filter_file`, `convolver_presets` | The VST3 plug-in and the Audio Unit, whose windows choose files |
| `convolver_cli`, `convolver_preset_tool`, `convolver_equalizer_apo` | `main.cpp` and the CLI files; `preset_main.cpp`; `equalizer_apo*.cpp` | All link io. The CLI also links core and analysis. The preset tool links presets and filter file. | Installed with `CONVOLVER_BUILD_CLI` as `convolver`, `convolver-preset` and `convolver-equalizer-apo` |
| `convolver_stream` | `cli_entry.cpp`, `stream_main.cpp`, `stream_control.cpp` and the platform's control channel | host, io, threads, Winsock on Windows | [Live PCM and local control](build.md#live-pcm-and-local-control), built with the CLI and excluded from installation |
| `convolver_doctor` (Windows) | `doctor.cpp`, `doctor_windows.cpp`, `doctor_main.cpp`, with its manifest | Windows' own libraries only; the C++ runtime linked in (`/MT`, or `-static` with MinGW) | `convolver-doctor.exe`, in Windows packages' `bin`; the 32-bit build is also a release file of its own |
| `convolver_vst3` | `plugins/vst3/` | host, the VST3 SDK, `convolver_chosen_file` with AudioToolbox (macOS) or io (Linux, Windows), the window's system libraries | The VST3 bundle; configure fails on Linux and Windows without `CONVOLVER_BUILD_IO` |
| `convolver_window_qt6`, `convolver_window_gtk4` (Linux, with `CONVOLVER_BUILD_LINUX_WINDOW`) | `plugins/window/` (`qt6/main.cpp`, `gtk4/main.cpp`, `face.cpp`, `protocol.cpp`) | Qt 6 Widgets / GTK 4 and X11; neither toolkit is linked into `convolver_vst3` | `convolver-window-qt6` and `convolver-window-gtk4`, copied beside `Convolver.so` in the Linux VST3 bundle (VST3-13) |
| `convolver_vst3_moduleinfo_reader` (`convolver-moduleinfo-reader`) | `plugins/vst3/moduleinfo_reader.cpp` and the SDK's `moduleinfoparser.cpp` | The VST3 SDK's headers | The Windows installers, which run it on a per-user copy's `moduleinfo.json` (REL-31); `vst3.moduleinfo_reader` |
| `convolver_vst3_install_probe` (`convolver-install-probe`) | `plugins/vst3/install_probe.cpp` | The C++ standard library alone | The Windows installers, which run it before an upgrade changes anything, to find a file another program holds (REL-55); `vst3.install_probe` |
| `convolver_vst3_test_adapter` (with `CONVOLVER_BUILD_TESTS`) | The VST3 processor, controller and window, and the SDK's `memorystream.cpp`, compiled once (CI-61) | As `convolver_vst3` | Every VST3 test, probe and benchmark program that links the adapter, each adding the window's Windows resources; instrumented in sanitizer builds, where the bundle is not |
| `convolver_au_adapter`, `convolver_au` (macOS) | `plugins/au/effect*.cpp`; `factory.cpp` and the window | AudioUnitSDK (`convolver_ausdk`), host, `convolver_chosen_file`, the reader `CONVOLVER_AU_FILE_READER` names (AudioToolbox by default) | The `.component` bundle and the Audio Unit's tests |
| `convolver_lv2` | `plugins/lv2/plugin.cpp` | host, io, `convolver_filter_file`, `convolver_presets`, the LV2 headers | The LV2 bundle |

Test programs link what they test; `convolver_native_test()` in
`CMakeLists.txt` declares the native ones
([adding a native test](#change-and-test-map)).

## Processing data flow

1. `load_configuration` resolves a sound file, configuration or list into an
   in-memory `Configuration`. No path lookup is needed during processing.
   `decode_impulses` opens and decodes each filter file once, however many
   paths name it (PERF-6), and keeps no cache between loads.
2. `Engine` validates that graph, divides the IRs (`portable/partitions.hpp`,
   PERF-2), prepares FFTs and allocates all buffers. Filter spectra receive
   their `1/N` normalization here. The engine's latency L (the CLI's
   `--block-size`, the plug-ins' Latency) may be 0. The first taps, up to
   the first block's output time, are summed directly (the `direct` kernel);
   the rest is covered by stages of uniform blocks that grow from 64 to 16384
   frames, chosen by an operation-count model for the longest active path.
   A filter whose stages would then pass the storage limit gets blocks of at
   most 8192 frames, the default before PERF-49, when those fit
   (`fit()` in `engine.cpp`); inspection, validation and construction all
   choose through it.
   Trailing exact zeros of either sign contribute to the declared tail and
   storage limit. The engine sizes each path to its last nonzero tap, including
   subnormals. A shorter FFT layout can round differently. Each stage is a
   uniformly partitioned overlap-add convolution whose output starts at a
   fixed offset after its input block.

   **Cancelling routes (ROBUST-77).** For input i, output o and tap k,
   let H be the sum of input gain × impulse[k] × output gain over all
   routes joining them. The channel delays are common to those terms.
   For inputs bounded by one, the largest possible absolute output is
   the sum of |H| over i and k. Input samples with the signs of the
   time-reversed H attain it. This is the ideal `worst_case_peak()`.

   [The kernel traversal](../../portable/routed_kernels.hpp) retains the
   low parts of products and sums through cancellation. On a shared pair,
   a 24-bit tap times a gain of at most 29 significant bits fits exactly in
   a 53-bit double. Two such products need just one rounded addition.
   Equal gains up to sign can also be factored out of the sum. If an
   intermediate addition loses a bit or the products cannot be made
   exact this way, the traversal uses the full expansion for that tap.
   The first pass records each output's absolute sum and largest absolute
   tap. The routing decision and Auto reuse those figures.

   An output is a candidate for reduction when its gross sum of absolute contributions
   exceeds 64 times its net sum (about 36 dB). This is a conditioning
   threshold. Unaffected outputs keep their original routes. Preparing one
   response per pair rounds the residual to float only after combining
   paths. A power-of-two scale keeps the taps near unity. This also applies
   to Manual and Auto because the host can change gain mode during playback.
   The original configuration determines saved state, admission, tail and
   partition counts per declared path. The effective plan determines the FFT
   size. No reduction or allocation runs in a callback.

   [The routing decision](../../portable/attenuation.cpp) matches each
   combined path to a distinct declared path at least as long. If that
   fails, the static gain uses the triangle inequality before cancellation.
   Each path contributes the product of its absolute input gain sum, tap
   sum in absolute values and absolute gain sum to this output. This
   avoids expanding a short routing list into a large matrix. If the
   bound rises from B to A, Auto estimates the noise peak N from H as
   usual but chooses its gain for A × (N/B). Both automatic modes
   therefore turn down by 20 log₁₀(A/B) dB. A zero estimate gets no
   boost. The peak fields in `AttenuationEstimate` describe the ideal
   filter, while the gain fields account for the rendering plan. Both plans
   account for the accumulation of routing errors. With unit roundoff u,
   n successive rounded additions can inflate a sum of magnitudes by
   at most a factor (1 + u)ⁿ in the normal range. Also combine when
   ((1 + u)ⁿ − 1) times the gross sum exceeds 2⁻¹⁶ of the net sum.
   This covers long sums even with little or no cancellation.
   FFT and convolution rounding still depend on the backend.
   For bounded input the CLI checks the quantizer headroom on the
   computed samples as well.

   **How to check a plan.** Tap `k` must play at frame `t + L + k` for
   input frame `t`, plus the route's input and output delays. The direct
   sum and the FFT partitions must cover each path's taps exactly once.
   For a block of `n` input frames and a partition of at most `n` taps,
   the linear convolution has at most `2n − 1` samples. Padding both to
   `2n` therefore avoids circular wrap. A whole block needs an offset of
   at least `n` to collect its inputs, a spread block at least `2n` to
   finish its work too. `partition_contract` in `native.engine` checks the
   coverage, deadlines and ring sizes independently of the planner's cost
   estimates. The [direct reference](../../tests/native/oracle.hpp) then
   checks the samples without using the partition plan.
3. `Engine::process` accepts interleaved float frames, applies input delays,
   and works in chunks up to the next 64-frame boundary. At each boundary the
   64-frame stage runs whole, and so does any stage the layout marks whole: at
   a latency of 64 or more, a block no larger than the latency whose offset
   (one to two blocks) is too short to spread it, as the uniform engine
   computed every block. Any other larger stage's block (n frames) is started
   and its transforms and multiply-adds are spread over the n/64 boundaries
   that follow, by cost, so no callback carries a whole large block. Both
   kinds take the same steps in the same order: every forward transform, then
   each path's partitions in increasing order, with one inverse transform
   per output group (PERF-89, step 4). A whole block takes them all at its
   boundary. A spread block takes those its share allows, summing each run
   of partitions with one `accumulate` call. So the output does not depend on
   how a block is split. The
   layout leaves each spread stage a block period of slack (an offset of at
   least 2n). Every spectrum within a stage uses one bin order, so for these
   pointwise products the [PFFFT adapter](fft-backends.md#pffft-on-linux-and-windows)
   skips the conversion to frequency order (FFT-10).
   The largest stage may do a transform due on the next boundary one
   boundary early (PERF-68), only when that lowers the larger of the two
   boundaries' work in the engine's cost weights: the other stages' work
   repeats every block of the second-largest stage, so the engine records it
   for a cycle, and `next_share()` predicts the largest stage's own share of
   the next boundary. An early forward transform goes straight to history.
   Each stage stores the real and imaginary parts of its output sum in
   2(n + 1) aligned floats. An early inverse writes its 2n samples over
   that sum, leaving the shared FFT scratch free for smaller stages. The
   original boundary adds the result to the output in one call, so the
   order of additions and the samples stay the same for every split of a
   host block. A new job clears the pending flag, so a
   reset or a skip cannot replay a discarded inverse; a reset or an idle
   chunk also restarts the record. Moves happen only in host calls of at
   most one first block, where each boundary is a callback of its own.
4. `same_mix` groups identical **ordered** input routes, including gain bits.
   Each `Mix` owns, per stage, one forward-transform history shared by its
   paths, plus the mixed input and the direct sum's history. Paths whose
   impulses hold the same bits up to their last nonzero tap, such as a mono
   filter on each channel (`on_each_channel`), share one prepared `Filter`:
   its partition spectra and direct taps (PERF-35). During preparation,
   binary search finds matches in a temporary list sorted by active tap
   count and then by sample bytes. The filters stay in first-use order
   ([PERF-78 measurements](fft-measurements.md#finding-shared-filters)).
   Sharing filter storage changes no output bit. The storage limit counts
   every path's spectra, and `detail::disable_filter_sharing` lets tests
   compare the two preparations.

   **Sharing an inverse** (PERF-89) uses linearity. In each stage,
   `plan_outputs` groups active paths feeding the same single output at
   unity gain, even when paths to other speakers intervene. If a scaled
   or multi-output path touches a speaker in this stage, all paths to
   that speaker keep separate inverses. This keeps their additions in
   path order without rounding a partial group before cancellation.

   Each path finishes its partition sum separately. The stage adds the
   completed spectra in double precision to retain quiet contributions
   through cancellation. It divides the sum by the smallest power of two
   at least as large as the group, then runs one float inverse. Restoring
   the scale in double as the samples enter the output ring avoids overflow
   when the group alone exceeds float range but the result fits. Rounding
   can differ from transforming each path separately.

   This needs one extra spectrum of 2(n + 1) doubles per stage, reused by
   all its groups. The engine and host bank already budget for a separate
   input history per path. Only stages where shared inputs save at least
   two float spectra use the extra array. Others keep separate inverses.
5. Every stage and the direct sum add their results into one output ring per
   output channel, ahead of the frame being produced, in path/route order; the
   ring then passes through the output delays. Caller chunk sizes do not
   change the stream.
6. `reset` invalidates processing history: each `Mix` counts, per stage, the
   spectra written since construction or reset, and paths multiply only those
   partitions (PERF-5), so neither reset nor the blocks after it pay for
   history known to be silence. It does not rebuild plans or read files.
7. Once the input has been exactly silent (every sample zero, or an empty
   span) for longer than anything can stay in the engine, `Engine::process`
   writes zeros for each further silent chunk and does no other work
   (EDGE-11). The bound is structural: the delays, the mixed input ring, and
   for each stage its offset plus its partitions and two blocks, because the
   transforms' rounding leaves tiny values up to a block beyond the filter's
   last tap. By then every buffer that reaches the output holds zeros, so
   the output is bit-identical to processing the silence; the next nonzero
   sample resumes at the same block phase. Work a larger stage had begun on
   the silence is dropped, since it would only add zeros. A zero's sign was
   the one thing it could change (sound that cancels to a subnormal in the
   output ring is flushed to -0, and a later +0 makes it +0), so frames
   leave the ring as their value plus +0 and the engine never outputs -0. `native.engine`'s
   `idle_after_tail` compares an idling engine with one built under
   `detail::disable_idle`. A filter whose spectrum overflows to infinity
   never idles.
8. A spread block's last units, an inverse transform among them, run on the
   boundary before its next block, and every block size's last boundary
   falls on the same callback, the one before each largest-block boundary;
   instances a host starts or resets together would all do it in the same
   callback. So each `HostProcessor` staggers its engines
   (`detail::EngineAccess::stagger_schedule`, PERF-55): the engine's schedule starts
   part of the way through its largest block, as if after that much
   silence, chosen from the processor's number by the golden ratio. A
   processor takes the lowest number no living processor of the same
   loaded library holds, and keeps it when its filter is replaced, so a
   fresh lone instance is number 0, unshifted, and plays exactly as the
   CLI's engine does, which is never staggered. Instances living together
   play alike only to float rounding, and so does a lone instance after a
   Latency change, whose new processor is built while the old one still
   plays and so takes another number. `native.engine`'s `staggered_schedule`
   compares a staggered engine with one fed that much silence first (bit
   for bit with one path; with several, the silent blocks count in the
   reference's history and move where spread work falls, so within 1e-6 of
   the peak), and `native.host`'s `staggered_instances` checks the
   numbering, including after a replacement.
9. `HostProcessor` checks the host's samples once, converts them to float
   in one buffer for each channel, and hands its engines those buffers
   through `detail::EngineAccess::process_checked` (PERF-7), which skips
   `Engine::process`'s checks and interleaving and cannot throw; a channel
   the host leaves null reaches the engine as null, which it reads as
   silence without scanning. Outside a ramp or crossfade, each callback's
   mixing shares are computed once rather than for every frame, and the
   processor notes which outputs it wrote only zeros to
   (`HostProcessor::silent_outputs()`), which the VST3 and Audio Unit
   adapters report to the host as silent without reading their output
   again. `native.engine`'s `planar_entry` compares the two entry points
   bit for bit, and `native.host`'s `unequal_channels` checks the silent
   outputs.

### Subnormal numbers

Numbers below the smallest normal float (`FLT_MIN`, about 1.2e-38, or -758
dBFS) are flushed to zero while Convolver processes (PERF-15; see the
[decisions log](../project/decisions.md#configuration-and-sound)). A long filter, or a tail fading to silence, produces them,
and arithmetic on them is many times slower on most processors: on the Linux
cloud VM the LV2 plug-in's longest callbacks with a 30-second filter at full
history took 37 to 43 ms with them and 8 to 12 ms without. Most hosts flush on their audio threads, but not all, and the
CLI's thread never does, so Convolver does not rely on the caller.

- `Engine::process`, `detail::EngineAccess::process_checked` and `HostProcessor::process` each hold a
  `ScopedFlushDenormals` for the whole call: in `HostProcessor` that covers
  the sample conversion, gain, mixing and crossfades as well as the engines.
  The CLI holds one for its whole render, so `--gain-db` and quantization
  are covered too. The `Engine` constructor holds one while it prepares
  (so `HostProcessor`'s construction and `prepare` do): transforming a long
  filter's subnormal tail was slow too, and with it the LV2 plug-in held a
  load of the 30-second filter for 170 to 200 ms, against 63 to 93 ms
  flushed (Linux cloud VM, Release, Ooura).
  It sets the thread's flush mode and restores the caller's on return,
  early return or exception; only the flush bits change, and a caller that
  already flushes keeps doing so. Nested scopes write nothing.
- x86-64 sets MXCSR's flush-to-zero and denormals-are-zero bits, and so
  does 32-bit x86 whose float arithmetic is compiled for SSE2, as Visual
  Studio's `cl.exe` compiles 32-bit Windows code by default (PERF-58; GCC
  needs `-msse2 -mfpmath=sse`, since `-msse2` alone keeps the x87 unit); AArch64 (Apple Silicon, Arm
  Linux and Windows) sets FPCR.FZ. Other processors, and 32-bit x86 compiled for the x87
  unit, keep IEEE gradual underflow; none is a supported release target.
  `native.denormals` fails on an x86 or AArch64 build without the control.
- The result is not bit-identical to IEEE gradual underflow. Subnormal inputs
  read as zero (a signal wholly below `FLT_MIN` gives silence), and a float
  product or sum below `FLT_MIN` becomes zero, so float output never holds a
  subnormal value. (`HostProcessor`'s double path does its gain and mix in
  double, so a double output can still hold a normal double below
  `FLT_MIN`; only double subnormals are flushed there.) The absolute error
  this adds is of the order of a few hundred `FLT_MIN` (4.7e-36, about 400
  times `FLT_MIN`, in `native.kernel_divergence`'s 1e-35 case, whose limit
  is 1000 times `FLT_MIN`, about -699 dBFS), so results are unchanged except
  within that distance of zero, and the oracle tests still pass:
  `native.denormals` checks the restoration rules, a subnormal input and a
  tail decaying through the subnormal range, and
  `native.kernel_divergence` checks its 1e-35 case with that absolute limit.
- Work outside these calls that transforms audio, such as
  `estimate_attenuation`'s spectra, flushes too (`ScopedFlushDenormals`);
  code that calls the FFT or kernels directly (their tests) does not.
- Loading, which checks each tap for infinity or NaN several times, and the
  checks on every sample the engine takes in or `AudioReader` and
  `AudioWriter` pass, use `detail::finite_sample()`, which tests the
  exponent bits, rather than `std::isfinite`: in a 32-bit Windows build on
  an Intel Xeon Platinum 8573C, `std::isfinite` took about 100 ns for each
  subnormal sample, flushing or not (PERF-59,
  [32-bit Windows](load-timing.md#32-bit-windows)).

The FFT interface's `frequency()` buffer holds interleaved
real/imaginary bins. The engine stores its partition spectra in separate real
and imaginary arrays for multiply-accumulate loops, and transforms through
`forward_split` and `inverse_split`, which read and write that split form
directly (PERF-8). Do not confuse these two layouts when changing a backend. All backends
expose an unscaled forward DFT and an inverse returning N times the real signal.
See [FFT contracts](fft-backends.md#selection-and-contract).

## Invariants to preserve

| Area | Contract | Evidence location |
| --- | --- | --- |
| Audio callback | No allocation, locking, file I/O or FFT planning in `Engine::process` or its callees | `native.engine`; inspect callees as well as the heap guard |
| Timing | B-frame core latency; tail excludes latency; arbitrary caller chunks and reset preserve defined behavior | `native.engine`, `native.host`, `native.cli` |
| Numeric changes | Independent direct DFT and double-precision convolution references; backend agreement alone is insufficient | `fft_tests.cpp`, `engine_tests.cpp`, backend comparison script |
| Subnormals | Flushed to zero for the whole of `Engine::process`, `HostProcessor::process` and engine preparation; the caller's floating-point mode restored on every exit | `native.denormals`, `native.kernel_divergence` |
| Routes | Preserve order, repeated-route addition, fractional gains and signed zero | Parser, engine, I/O and compatibility corpus tests |
| Selection | First matching list entry; relative paths beside their owner; no implicit resampling or guessed drive mapping | `config.cpp`, `native.inspection`, `compatibility.corpus` |
| Errors | Expected input errors become located diagnostics; resource exhaustion propagates; all-entry validation can continue | `native.inspection_cli`, `native.limits` |
| Integer output | Seeded draw order and per-channel shaping state are independent of caller chunking | `native.io`, `native.cli` |
| State | Bounded transactional decoding; no partial application of invalid state. `HostFilter::load` builds everything it keeps before its install callback publishes, so what plays is what is saved even when memory runs out | `native.state`, `native.host` (`allocation_failures`), `vst3.adapter`, `lv2.adapter` |
| Failure reasons | Every failed request, and every reason an instance plays silence, is kept as a `HostFailure` on the control side; never touched by the audio thread; a request overtaken by a newer one (`SupersededRequest`) records nothing | `native.host` (`failure_reasons`), `vst3.adapter` (`failure_records`), `lv2.adapter`, `au.adapter` |
| Identities and old presets | Released plug-in identities never change; version-1 state loads on any arrangement with matching counts | `identities`, `vst3.identities`, `vst3.adapter` (`version1_presets`) |
| Output files | Protect inputs, IRs and configurations, including aliases; do not claim transactional writes | `native.utilities`, `native.cli` |
| Numbers in text | Numbers written for people, or read back from such text, go through [`portable/decimal_text.hpp`](../../portable/decimal_text.hpp), never `snprintf`'s `%f`/`%g`, `strtod` or `std::to_string` of a double, which follow the `LC_NUMERIC` a plug-in shares with its host (PLUG-55) | `native.host_settings`, `native.host_report`, `native.window_model` in a decimal-comma locale, run on macOS and Windows by CI |
| File names in text | Paths become text, and text becomes paths, only through [`portable/utf8.hpp`](../../portable/utf8.hpp), never `path::string()` or `path(std::string)`, which use the Windows ANSI code page (DIAG-7) | `native.filter_file` (`non_ansi_names`), run on Windows by CI |

The host thread contract is in [`host.hpp`](../../include/convolver/host.hpp): one
audio thread calls `process`, `reset`, `set_bypass`, `mute` and `publications`; control calls are
serialized. Only `replace`, `prepare`, `publish` and `collect` may overlap audio
processing (`prepare` and `publish` are `replace` in two steps, for an adapter
that checks for a newer request in between). Construction,
reconfiguration and destruction require stopped audio. The audio thread
never frees a replaced engine, so FFT destruction cannot enter the callback;
it only links the engine onto a list of retired ones. Since PERF-50, one
thread for the loaded library (`HostProcessor::Reclaimer`) frees what a
replacement published while audio plays retires, within about 25 ms of the
crossfade's end, with no control call needed. It takes the retired engines
under its lock and frees them outside it, so a publication, or the
destruction of any processor but the last (which joins the thread), never
waits for the freeing. It watches a processor until the processor has
nothing left to retire, or until the processor is reset (`reset()`, which
retires a crossfade's outgoing engine at once), or until it goes. LV2
drops its processors at `deactivate()`, but VST3 and the Audio Unit reset
only at the first callback after the host starts audio again, so while such a host is
stopped with a crossfade unfinished or a filter still pending, the
reclaimer keeps looking every 25 ms until audio resumes or the processor
goes. It returns when it watches none; the last processor to go joins it,
and at exit or unload it ends for good, even with processors still alive.
A filter replaced before the first callback, or after a reset, is retired
at the next first callback and freed by the next publication or the
adapter's control calls (`collect()`), as before. On Windows the
Microsoft C runtime's thread start, under `std::thread`, holds the library
until the thread's function returns, so a host that unloads the library
while it has leaked a watched processor leaves it loaded while the thread
keeps looking; `vst3.unload` unloads the bundle with such a processor and
waits for the library to unload on the thread as it ends. The
closer, which then runs under the loader lock on that thread as it lets the
library go, at exit, or on another thread while it ends, never waits for it
there (ROBUST-20): a join would throw on the thread itself and wait for the
loader lock elsewhere. A MinGW build, which no package uses, has no such
hold, so there it is still waited for. At exit, where the system has already ended the
thread (perhaps holding the reclaimer's lock), it is not waited for. FFTW's planner lock is never
destroyed either, so an engine the thread frees at exit still finds it. `native.host`'s `retired_filters_freed`
checks these, and `native.host.exit` quits with a filter still to free.
The [plug-in adapter contract](plugin-contract.md#replacement-and-threads) records adapter transition timing.

Keep release binaries compatible with the declared CPU baseline. Do not enable
blanket fast-math or machine-specific compilation flags without an explicit
compatibility decision and numerical tests. Benchmark a separate optimized build
when evaluating such changes.

## Threads and locks

What each plug-in adapter runs on which thread, the locks it takes and the
order it ends things in. The behaviour these protect is the
[adapter contract's](plugin-contract.md#replacement-and-threads): no audio
thread takes a lock, the control side never waits for audio, and the calls
that only try a lock are
[listed there](plugin-contract.md#calls-that-do-not-wait-for-the-control-lock).
The comments beside each member say the same in the code.

### Threads of each adapter

| Adapter | Thread | Calls | Locks |
| --- | --- | --- | --- |
| VST3 | Audio | `process()`; `setProcessing()`, which hosts may call on the audio thread or another and which only stores a reset request that `process()` carries out before its next block (ROBUST-18) | None: atomics and `process()`'s mark in `PlayingProcessor` |
| VST3 | The host's control threads (hosts may restore off the UI thread) | The processor's other calls: `setActive`, `setupProcessing`, `setBusArrangements`, `setState`, `getState`, `connect`, `notify` | The control lock (`Processor::Locked`, `HostInstance::Locked`), which first frees replaced processors no reader holds |
| VST3 | The controller's UI thread (the one that initialized it), and any thread a host restores or pairs it on (`setState`, `setComponentState`, `notify`) | Parameters, the window, `refresh()`; the processor through `Bridge::call` | `bridge_lock_` and `status_lock_` briefly, never across a call to the processor; the processor's calls take its control lock |
| Audio Unit | Render | `Render` | None: atomics and a mark |
| Audio Unit | The host's threads | Properties, state, a chosen file (`Effect::Locked`); parameters, which may arrive on any thread, an audio thread included | The control lock; the window's report, the host's bypass property and every status notification but the Latency work's only try it (`HostInstance::TryLocked`), leaving to the Latency queue what they could not do (AU-23). `SetParameter` takes no lock: it stores the value and wakes the Latency queue. AUBase stores the stream formats unguarded, so `ChangeStreamFormat` copies them under the lock, and Convolver reads only that copy off the host's thread (AU-23) |
| Audio Unit | The Latency work's serial dispatch queue (AU-12) | A new Latency, Gain mode or bypass, or a Status a notification could not update (AU-23), woken by a `DISPATCH_SOURCE_TYPE_DATA_OR` source | The control lock, waiting for it, its own notification included |
| Audio Unit | The main queue (AU-17) | The unit's own property notifications to listeners (`MainNotices`) | `MainNotices`' lock, held while the listeners run; a listener that calls back into the unit takes the control lock under it |
| LV2 | Audio | `run()`, `connect_port()`, `work_response()` | None: atomics and a mark in `PlayingProcessor` |
| LV2 | The host's worker | `work()`: a chosen file, a new Latency or Gain mode, a fault report | `control` |
| LV2 | The host's other threads | `activate()`, `deactivate()` (tries first, then waits), `save()`, `restore()`, `cleanup()` | `control` |
| Every format | The reclaimer (PERF-50), one in each plug-in binary, running only while a replaced engine waits to be freed | Frees the engines replacements retired (`HostProcessor::Reclaimer`) | The reclaimer's lock, only to take the engines; they are freed outside it |

### Locks and their order

| Lock | Guards | Order |
| --- | --- | --- |
| VST3 control lock (`HostInstance`'s, `Processor::Locked`) | The processor's `HostFilter`, `HostSettling` and the processors it offers | The outermost lock of the processor. The Convolver log is written after it is released (`write_log()`), and the controller told (`signal_change()`) |
| VST3 `Bridge::mutex_` (`link.hpp`) | The processor a controller calls and the calls in progress | Held only to count a call, which runs outside it; `detach()` waits for calls in progress |
| VST3 `Bridges` table (`link.hpp`) | The process-wide map from key to `Bridge` | A leaf |
| VST3 `Controller::bridge_lock_` | The `Bridge`, the connection number, an unfinished pairing | A leaf: copied out before the processor is called |
| VST3 `Controller::status_lock_` | The report, the restored name and identity, a restore made off the UI thread | A leaf, the same way |
| Audio Unit control lock (`HostInstance`'s, `Effect::Locked`) | As VST3's | Outermost apart from `MainNotices`' lock; listeners are told after it is released (`notify_status()`), as they may call back into the unit |
| Audio Unit `MainNotices::Shared::lock` (`effect.cpp`) | Whether the unit is still open, while the main queue delivers notices | Taken before the control lock (a listener's call back), never under it; `~MainNotices` takes it to wait for a delivery in progress, from `~Effect`, which holds no lock |
| Audio Unit `Effect::diagnostics_lock_` | Only the pointer to the diagnostics snapshot (`Effect::Diagnostics`) | A leaf: published under the control lock, read without it |
| `HostLines`' lock (VST3 and the Audio Unit) | The queued log lines and the line queued last | A leaf: taken under the control lock or without it, and never held while the log is written |
| `HostLines`' writing lock (CI-87) | One `write()` at a time, from taking the queued lines to writing the last of them, so a call that returns has its own lines in the file | Never under the control lock; it takes `HostLines`' lock briefly, then the log's own lock |
| The Convolver log's lock (`host_log.cpp`, process-wide) | Writing the log file | A leaf; it may be taken under LV2's control lock or `HostLines`' writing lock |
| LV2 `Instance::control` | The `HostFilter`, the processors it offers (`processors`), the request records | The outermost |
| `HostProcessor::Reclaimer::mutex_` (`host_processor.cpp`, one in each plug-in binary) | The processors it watches, how many live, its thread | A leaf: taken under an adapter's control lock when a processor publishes, is built or goes, and the engines it takes are freed after it is released |
| The figure cache's lock (`figure_cache.cpp`, one in each plug-in binary) | The figures of the last `figure_cache_size` filters | A leaf: the figures are found outside it |

### Teardown

| Adapter | Order |
| --- | --- |
| VST3 | At `terminate()` and in the destructor: detach the `Bridge`, which waits for a controller call in progress, then drop it |
| Audio Unit | Destructor: end the Latency queue, waiting for work already running; then end the main-queue notices, which that work may have posted |
| LV2 | `cleanup()`: under `control`, mark the instance closing and drop its processors; without it, wait for the requests `run()` queued by itself: as long as a `work()` call runs, and up to 100 ms for a request no call has taken (JUCE's host works queued requests even after it has freed the instance; a mitigation, not a guarantee); then free the instance |

## Change and test map

Use these as focused checks while developing, then run the full applicable CTest
configuration before reporting success. [Testing](testing.md) gives commands.

| If changing… | Inspect together | Focused verification |
| --- | --- | --- |
| Convolution, routes or delays | `engine.cpp`, `partitions.cpp` (the stage layout), `kernels.inc` (the direct sum), analysis/tail functions, host assumptions | `native.engine`, `native.engine_stress`, `native.host`, `native.cli`, `native.torture`; report worst oracle error |
| FFT backend | `fft.hpp`, all four adapters, CMake discovery/exports | `native.fft`, `native.engine`, `native.fft_planning`, `native.pffft_allocation`, external consumer, cross-backend comparison |
| Configuration syntax or selection | Parser, resolver, inspection, CLI and preset selectors | `native.config_parse`, `native.inspection`, `native.inspection_cli`, corpus, config fuzz replays |
| The response analysis (`--inspect --response`) | `portable/response.*`, `inspection_cli.cpp`, the [design](../project/plans/2026-12-12-filter-banks-outputs-and-display.md#computing-the-analysis) | `native.response` (the direct-DFT oracle; report its worst magnitude error), `native.decay_times` (the acceptance suite for when a decay time is given, with its own long-double fit; a change to a threshold needs jrp and the [research record](../archive/test-results/2026-12-20-edge-27-decay-times/README.md)'s measures again), `native.inspection_cli`; for cost, time `--inspect` and `--inspect --response` on PERF-3's workloads in a Release build |
| Filters combined in series | `portable/combine.*`, `portable/combine_cli.*`, the loader's default layouts, `detail::delay_token` | `native.combine`, `native.combine_cli` |
| Decoder or quantizer | I/O API, CLI validation, direct-audio decoding, IR fuzz caller | `native.io`, `native.cli`, `native.limits`, `fuzz.replay.ir_file` |
| Host lifecycle or state | Host/state implementation, `host_instance.hpp`, `playing_processor.hpp`, `host_settling.hpp`, VST3, AU and LV2 adapters, [threads and locks](#threads-and-locks) | `native.host`, `native.host_lifecycle`, `native.host_instance`, `native.replacement` and `native.pair` (changes of filter against uninterrupted processors), `native.saved_pair` (two filters restored, chosen and saved), `native.comparison_edit` (what a window does to them), `native.blind_comparison` (rounds that hide which plays), `native.aligned_copy` (a copy with the outputs' settings in it, saved and chosen), `native.transition_stress` (loads against a running audio thread), `fuzz.replay.host_transitions`, `native.playing_processor`, `native.host_settling`, `native.state`, `vst3.sync` (the processor and controller agreeing over generated sequences), host-state fuzz replay, all VST3 tests including `vst3.harness`, `vst3.lifecycle` and `vst3.upgrade`, `ctest -L lv2` (`lv2.upgrade` included), and on macOS `au.harness`, `au.adapter`, `au.lifecycle` and `run_upgrade.py --au-render` with the unit installed |
| Settings, Gain mode or estimates | `host_common.hpp`, `attenuation.cpp`, `figure_cache.cpp`, each adapter's `choose_gain_mode()` | `native.engine` (`estimate_against_noise`: the estimate against noise runs), `native.host_settings` (gain and Mix against the oracle), `native.host` (the figure cache), each adapter's tests, `lv2.upgrade` (states saved in Estimated) |
| Plug-in identities or layouts | [Plug-in identities](plugin-identities.md); never change a released value | `identities` (also pre-commit), `vst3.identities`, `vst3.adapter` |
| Preset files or the preset tool | [Presets guide](../use/presets.md); version-1 state must keep loading | `native.presets`, `plugins.presets`, `upgrade.cli`, and with the SDK `vst3.preset_format`, `vst3.preset` and `vst3.upgrade` (presets from releases) |
| The PipeWire configuration (`--pipewire-config`) | [PipeWire guide](../use/pipewire.md), `inspection_cli.cpp`, the LV2 layouts in [plug-in identities](plugin-identities.md) | `native.pipewire_config`; a change to what PipeWire is given needs a run in PipeWire 1.6.2 or later ([LV2 hosts](host-testing.md#pipewire-filter-chain)) |
| The Equalizer APO export | [Equalizer APO guide](../use/equalizer-apo.md); the model in the test must follow Equalizer APO's sources | `export.equalizer_apo`, and `export.equalizer_apo.runtime` in Equalizer APO itself on Windows CI; report their worst errors |
| Convolver Doctor (DIAG-51) | `portable/doctor*.cpp`; what the Windows installers write (`packaging/windows/installer.nsi`, `scripts/release/installers.py`) and where the plug-in logs (`portable/host_log.cpp`) | `native.doctor` everywhere; on Windows `native.doctor_program` and the 32-bit build in the regression workflow; in candidates `package_smoke.py`, `promotion_gate.py`'s check of the attached copy and `windows_side_by_side.py` |
| A plug-in adapter | Its format folder, the [shared adapter contract](plugin-contract.md) | Its `Adapter` driver for the [PLUG-2 harness](plugin-testing.md#plug-in-comparisons), its validator, pluginval where it applies |
| A plug-in window | What it does in `portable/window_model.*` (PLUG-34), Response in `portable/response_view.*` and the outputs' settings in `portable/outputs_view.*` (EDGE-20), how two filters differ in `portable/response_comparison.*`, the filters compared in `portable/comparison_view.*`, `portable/comparison_edit.*` and `portable/blind_comparison.cpp` (EDGE-4); the macOS window in `plugins/editor/mac/` and both formats that show it; the Windows window in `plugins/vst3/editor_win*`; the Linux window in `plugins/vst3/editor_linux.cpp` (the view, which starts a window program) and `plugins/window/` (the programs, their messages and the [plan](../project/plans/2026-12-22-linux-plugin-window.md#how-the-window-fits-together) they follow) | `native.window_model`, `native.response_view`, `native.outputs_view`, `native.comparison_view`, `native.comparison_edit`, `native.file_versions`, `native.comparison_model`, `native.blind_comparison` and `native.recent_files` (the Recent Filters list, its folder and the one-time move) everywhere; on macOS `au.editor` and `vst3.editor`; on Windows `vst3.editor` and `vst3.pluginval` (its editor tests); on Linux `ctest -L window` in a build with [`CONVOLVER_BUILD_LINUX_WINDOW`](build.md#the-linux-window-prototype) |
| Live PCM and local control (EDGE-21) | `portable/stream_main.cpp`, `portable/stream_control.*`, `portable/stream_channel*` (the control socket, one file for Windows and one for the others), `scripts/stream_player.py`, the [protocol](build.md#live-pcm-and-local-control) | `native.stream`; for timing, the [paced check](../archive/test-results/2026-12-20-edge-21-paced-playback/README.md)'s script |
| First-use examples or their generator | `examples/first-use/`, `tests/plugins/fixtures.py`, marked commands in the READMEs | `examples.fixtures`, `examples.first_use`, then every adapter's harness test |
| The null test and its reference files (EDGE-5) | `examples/null-test/`, the target in `cmake/ConvolverPluginPackaging.cmake`, [its page](../use/null-test.md) | `native.null_test`; its marked commands run on the staged package |
| Try an Example filters or their generator (PLUG-45) | `examples/try/generate.py`, its README, `view::try_examples` in `portable/window_model.hpp`, `cmake/ConvolverTryExamples.cmake` | `native.try_examples` (the entry each layout plays, exact Identity and Echo taps, each list's saved size); on macOS and Windows `vst3.editor`, on macOS `au.editor` |
| Adding a native test | `convolver_native_test` in [`CMakeLists.txt`](../../CMakeLists.txt) | The new test is built by `cmake --build build --target check` from a fresh build directory, and is listed by `ctest -N -L native` |
| Package/dependencies | Top-level CMake, `cmake/`, presets and workflow matrix | Full build plus `core-only` and `packaging.consumer.*` |
| Versioning | `SOURCE_PATHS`, build-version CMake and version workflow | `python3 tests/versioning_tests.py`; do not run the mutating helper as a dry run |
| Documentation | [Page ownership and maintenance](documentation.md) | Markdown/link checks; run changed examples; preserve historical hashes |

A private helper signature can have callers in `tests/fuzz/`; search all callers
and build all enabled targets, not only the nearby test executable. A callback
heap guard does not prove that every external library is allocation-free or that
callbacks meet deadlines. Report the actual checks and their limits.

## Dependency choices

[Which libraries each build uses](build.md#which-libraries-each-build-uses)
lists the FFT and sound-file library of every build and how to change them.
The reasons: on macOS every build prefers what macOS includes (Accelerate), so
nothing extra is installed or shipped, and the other platforms' libraries stay
build options. Plug-in builds never default to FFTW, because other code in the
host process may call the same FFTW, whose planner Convolver cannot lock
([plug-in builds](fft-backends.md#plug-in-builds)); on Linux and Windows they
use the built-in PFFFT. The [FFT guide](fft-backends.md) has the numerical
contract and dated measurements; none is asserted to be fastest for every
workload.

[libsndfile](https://libsndfile.github.io/libsndfile/) remains the file
decoding and encoding boundary. The core and host libraries can omit it, and
the Audio Unit reads filter files with macOS's AudioToolbox instead, so that
the component needs nothing beyond macOS. It is
neither an audio-device layer nor a resampler. Replacing it would need a
concrete format, packaging or correctness benefit and matching real-file tests;
macOS's AudioToolbox, considered for the tools, did not offer one
([sound files](build.md#which-libraries-each-build-uses)).

One exception (IO-12): libsndfile 1.2.2 decodes every subtype of a Wave64
file whose header uses `WAVE_FORMAT_EXTENSIBLE` as integer PCM, so 32-bit
float 1.0 reads as 0.49609375 (0.5 as 0.492), A-law and µ-law come out as
8-bit PCM noise, and 64-bit float does not open. Whether a tool writes such a
file depends on its version: FFmpeg 6.1.1 wrote extensible 32-bit float at
48 kHz mono, while FFmpeg 9.0 wrote an ordinary header there and an
extensible one at 96 kHz. `inspect_header()` in
[`sound_files.cpp`](../../portable/sound_files.cpp) finds them as it reads
the header, and both readers decode the float samples themselves
(`open_stored_samples()`); other non-PCM extensible subtypes are refused.
From a pipe the header cannot be read first, so `AudioReader` refuses a
Wave64 file that libsndfile reports as PCM there. The upstream report is
drafted for jrp to post; drop the exception once a libsndfile release we
require decodes these files.

Plug-in adapters use each format's own headers (VST3 SDK, AudioUnitSDK, `lv2`)
rather than a framework; builds take each one's newest release
([build from source](build.md#supporting-libraries)). Keep standard C++20
facilities where suitable (the Audio Unit target alone is C++23, for
AudioUnitSDK, which has needed it since 1.4.0) and platform-specific operations at the I/O, FFT or host
boundary. A new library or language standard should earn its deployment cost.
C++23 has not yet earned it for the rest (API-3, December 2026): the GCC 12.3
that builds the Linux packages has no `<format>`, `std::ranges::to` or the
`zip` and `enumerate` views. Within C++20, build a struct whose fields could be
swapped unnoticed, such as `Advice`, with designated initializers
(`{.problem = ..., .fix = ...}`), and pass whole ranges to algorithms
(`std::ranges::find(list, x)`).
Alternative FFT implementations are investigations in
[TODO](../../TODO.md#fft-libraries-and-performance), not implicit fallbacks.

### Platform optimisation

Make full use of each platform's built-in optimisation methods for audio
processing, while keeping every platform building and behaving alike
([decided](../project/decisions.md#direction) by jrp). In use now:
Accelerate's FFT on macOS, AVX2 and FMA kernels chosen at run time on
x86-64 (PERF-4), and the processor's flush-to-zero controls while
processing (PERF-15). EDGE-10 lists candidates, each investigated only when
a measured limitation justifies it ([decided](../project/decisions.md#direction)): real-time
helper threads through Apple's audio workgroups and Windows MMCSS, Grand
Central Dispatch, OpenMP where it causes no cross-platform incompatibility,
and AArch64 kernels. Each platform-specific path:

- sits behind a portable interface at the FFT, kernel, thread or host
  boundary, with a portable fallback that builds and passes the tests on
  every platform;
- gives the same output as the fallback, or stays within the stated bound
  (the oracle tolerance, `native.kernel_divergence`);
- is adopted only for a measured gain on a stated workload: a native path
  is not automatically faster (the
  [24 October 2026 vDSP experiment](../archive/reviews/2026-10-24-apple-vdsp.md)
  found none);
- adds no shipped dependency without jrp's decision.

### Threads and cores

Convolver does not spread one instance's work over several cores, and does
not plan to unless a measurement shows it is needed ([decided](../project/decisions.md#direction)
by jrp, 8 November 2026). Machines with many cores are used as follows:

- **Real-time processing** runs on the host's audio thread for the track.
  Hosts such as REAPER, Logic and GarageBand already spread separate tracks
  and instances over their cores. With the non-uniform engine (PERF-2) one
  instance needs little: a 30 s stereo reverb at Latency 0 takes under 2% of
  one core on the Linux cloud VM
  ([measurements](fft-measurements.md#the-non-uniform-engine)). In the
  7 November experiment a worker thread used 2 to 3.5 times more processor
  time in total and did not shorten the worst callback
  ([long reverbs](fft-measurements.md#long-reverbs-and-zero-latency)), and
  it would add the scheduling rules a worker needs (results ready when their
  samples are due, in real-time, prefetch and offline modes).
- **Loading a filter** runs on one control thread and already meets the
  [loading limits](load-timing.md); spreading it over cores would save tens
  of milliseconds at most.
- **The command line** renders one file per run; several runs at once use
  every core with no change ([file rendering](../use/command-line.md#file-rendering)).

Revisit only if a workload users need shows one instance needing a large
share of a core on a named machine, and then with Apple's audio workgroups
or Windows MMCSS for any helper thread, as EDGE-10 lists. PERF-3's
[measurements](fft-measurements.md#supported-workloads) found that only for
a full 7.1 matrix at 96 kHz (up to half a core).

## Where future work belongs

Keep this page about implemented structure. Put open work in [TODO](../../TODO.md),
substantial designs in a dated plan in [`project/plans/`](../project/plans/),
and jrp's decisions in the [decisions log](../project/decisions.md). Prefer a
focused change at the existing boundary over reorganizing files merely to
shorten them. Move code into a shared layer only when two formats need the
same behaviour, as `HostFilter` was.

A new plug-in format follows the VST3 layout: the adapter in
`plugins/<format>/`, its tests in `tests/<format>/`, and a column for it in
[how the plug-ins behave](../use/plugins.md). The
[repository checks](workflow.md#automated-checks) require all three once the
adapter folder exists, and `scripts/check_format.py` covers the new sources
without a file list to update.

The old Windows applications and extracted regression harnesses are explained in
[history](../project/history.md); they are not an alternate implementation of the current API.

### Where a script goes

A new script goes where its job puts it:

| The script… | Goes in | Examples |
| --- | --- | --- |
| Builds, tests, checks, versions or releases Convolver, or runs in CI | [`scripts/`](../../scripts/README.md); release and packaging steps in [`scripts/release/`](../../scripts/release/) | `check_repository.py`, `ci_scope.py`, `reaper_check.py`, `release/candidate.py` |
| Looks after a copy of the repository, the developer's own computer or the repository's settings, such as its signing secrets, and is not itself a step of building, testing or releasing Convolver | [`scripts/maintenance/`](../../scripts/maintenance/README.md) | `delete_merged_branches.py`, `workspace.sh`, `signing_secrets.py` |
| Is a build step of one component | Beside that component | `plugins/lv2/generate_ttl.py` |
| Belongs to one test, example or dated record | Beside it | `tests/upgrade/capture.py`, `examples/host-audio/generate.py`, `docs/benchmarks/2026-11-22-macos-stereo/kit/` |
| Sits where a tool looks for it | That place | `.claude/hooks/session-start.sh`, `.github/actions/` |

"Host" in plug-in work means the program that loads a plug-in, so a script
that drives REAPER or Audacity to test Convolver is a test script and goes
in `scripts/`, even though it runs on the developer's computer. Each script
directly in `scripts/` or in `scripts/maintenance/` has a test under
`tests/` and a line in its folder's README; give a new one both (the
[repository checks](workflow.md#automated-checks) look for the line). A
helper that a second script needs moves to
[`scripts/helpers.py`](../../scripts/helpers.py) rather than being copied
(CI-93), unless the script must run on its own, as `reaper_check.py` does
with only the files `mac_smoke.sh` downloads.
A script written for one investigation or one session in a host is not kept in the
repository; when it becomes a check worth repeating, it moves here under
these rules, with a test.
