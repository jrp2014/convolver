<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Tests and their boundaries

[Documentation index](../README.md) · [Implementation map](architecture.md#change-and-test-map)

**In short:**

- `ctest --test-dir BUILD --output-on-failure` runs everything your build
  configured; `ctest --test-dir BUILD -N` lists it. The total depends on the
  enabled options, so do not quote a fixed count.
- The `native.*` tests check the real portable code against independent
  references (a direct double-precision convolution and a direct DFT), real
  libsndfile files and real CLI processes.
- With Clang on macOS or Linux, `regression.*` tests also compile slices of the
  historical Windows source under ASan/UBSan. They preserve old behaviour; they
  are not tests of the portable code.
- Tests and CI workflows describe coverage. Only an actual run on a stated
  revision shows a pass, and no test here proves compatibility with a named DAW
  or hard real-time deadlines.

Use the native tests for changes to the active implementation. Historical
extraction tests are additional preservation checks and are described separately
below. A test list is coverage information; a pass claim needs an actual run.

Contents: [native tests](#native-production-tests),
[Equalizer APO export](#equalizer-apo-export-tests),
[configuration corpus](#configuration-corpus-cases),
[historical tests](#historical-tests-run-with-cmakectest) and
[their coverage](#historical-coverage), [limits](#validation-limits-and-release-work),
[documentation checks](#documentation-checks), [fuzzing](#fuzz-smoke-tests-and-longer-campaigns)
and [overnight](#overnight-fuzzing), [overnight soaks](#overnight-soaks),
[plug-in candidate checks](#plug-in-candidate-checks).
The plug-in comparisons, lifecycle sequences and each format's tests are in
[plug-in tests](plugin-testing.md); failed and intermittent CI runs and
when CI runs what are in [CI](ci.md).

## Native production tests

The native build compiles production C++20 translation units against the
selected real FFT library and libsndfile. Build with the
[sanitizer build](build.md#sanitizer-build-for-changes), then run CTest in its
build folder.

The default Clang build on macOS/Linux also enables historical extraction tests.
GCC/MSVC builds omit those extraction tests. The core-only configuration omits
file I/O, CLI, Python and historical tests. Optional components change the total;
list the tests in your actual build rather than relying on a copied count:

```sh
ctest --test-dir build -N
```

Register each native test executable with `convolver_native_test` in the
top-level `CMakeLists.txt`. It adds the executable and the CTest entry, the
`native` and `real-libraries` labels and the timeout, and puts the executable
in the list that receives the shared warning and sanitizer flags and that the
`check` target builds. A test added with `add_executable` and `add_test` alone
misses all of that. Plug-in tests are built in their format's folder under
`plugins/`; list each there in `convolver_sanitize()`, so that the sanitizer
build compiles it, and the adapter code it holds, with ASan and UBSan.

Write a test program's checks as cases, one function each, and run them
with `run_cases()` from [`tests/native/cases.hpp`](../../tests/native/cases.hpp)
(CI-37). A failed `require()` then fails its case, the runner prints the
case's name and reason and goes on, and the program fails at the end, so one
failure does not hide the next. Give `run_cases()` a function to undo what a
failed case can leave set, such as an allocation guard. `native.engine`,
`native.host`, `native.host_settings`, `native.output_stage`, `native.output_settings`, `native.reverb_settings`, `native.replacement`, `native.pair`, `native.saved_pair`, `native.comparison_edit`, `native.file_versions`, `native.comparison_model`, `native.blind_comparison`, `native.aligned_copy`, `native.combine`, `native.host_settling`,
`native.host_instance`, `native.playing_processor`,
`native.host_report`, `native.outputs_view`, `native.comparison_view`,
`native.denormals`, `native.io`, `native.utilities`, `native.filter_file`, `native.filter_set`,
`native.journeys`, `native.try_examples`,
`vst3.adapter`, `au.adapter` and `lv2.adapter` use it. To run a long case as a CTest test
of its own, beside the others, pass the program's arguments through
`select_cases()` in the same header: names run those cases, `--except` and
names run the rest, and an unknown name fails the program (CI-74;
`native.journeys` does this, and `native.engine` (PERF-49), whose
default-layout `idle_after_tail` cases run as `native.engine.idle_selected`
and, when built with AVX2 kernels, `native.engine.idle_baseline`). `run_selected()` does both steps.
The lifecycle tests count their failed sequences themselves, and
`lv2.adapter` its failed checks; the other programs
still stop at their first failure, which goes when one is next split into
cases.

To run a failed case again alone, name it after the program's own
arguments (TEST-4). The large programs take names this way:
`native.host`, `vst3.adapter`, `au.adapter` and `lv2.adapter`
(`convolver_host_tests` in the build folder, and `convolver_vst3_tests`,
`convolver_au_tests` and `convolver_lv2_adapter` in the `plugins/vst3`,
`plugins/au` and `plugins/lv2` folders under it), and `native.cli`, whose cases are named
after the `*_tests` functions of
[`cli_tests.py`](../../tests/native/cli_tests.py) without `_tests`. `lv2.adapter`'s cases
for each example filter are named after it, such as `presets/stereo`, and
the command CTest runs shows its four arguments
(`ctest -R lv2.adapter -N -V`). `vst3.adapter` takes a preset as
`--preset PRESET FILTER_NAME` first, as `vst3.preset` does. For example:

```sh
build/convolver_host_tests long_callbacks_chunked
python3 tests/native/cli_tests.py build/convolver dither option_error
```

- `native.comparison`: what comparing two filters needs to know of them
  (EDGE-4). The loudness against a direct pink-noise power integral for a
  comb filter, with signed routes, silent filters, one filter on each of
  several channels, a comb at the end of a 30 s response, and 96 kHz combs
  whose taps are a whole or a quarter FFT buffer apart, against the exact
  repeating sequence of bin powers. The difference in time between filters
  whose arrival is known by construction: later, inverted and quieter copies
  at three rates, up to 2.5 s apart, channel delays, crossovers whose
  drivers change in level, the far end of a long reverb, and a click in a
  slow swell that only K weighting ignores.
- `native.fft`: independent direct DFT, canonical spectrum layout, DC/Nyquist,
  forward/inverse normalization and each distinct transform length and
  planning option in the test matrix. At lengths 16 and 32
  it also inverts the exact spectrum of a delayed impulse, independently
  of the forward FFT ([Windows ARM64](fft-backends.md#windows-arm64-and-msvc-1952)).
- `native.pffft_allocation` (PFFFT builds): fails each of PFFFT's
  allocations in turn while a transform is prepared, through a copy of PFFFT
  whose `malloc` the test controls, and checks that each throws
  `std::bad_alloc` and none crashes.
- `native.engine`: independent double time-domain oracle, real FFT backend, seeded
  matrix routing/delays, awkward blocks and IR lengths, normalization, exact
  latency/tail, chunk invariance, reset, multiple instances, invalid spans,
  nonfinite data and a C++ heap-allocation guard during processing/reset.
  `partition_contract` checks the [plan](architecture.md#processing-data-flow)
  at lengths and latencies around block boundaries, including shorter paths
  sharing a longer path's plan. For shared inverses (PERF-89),
  `shared_outputs` checks interleaved paths of unequal lengths and resets
  against the oracle. `inverse_count` checks the work scheduled and estimated
  with and without spare input history. `inverse_cancellation` checks
  opposite paths, quiet bins and attenuation. `shared_inverse_overflow`
  checks that a shared result too large for a float can still be added
  to an earlier stage's contribution when their sum fits.
  Resets at five points of the history ring's cycle, at B = 1, 5, 64, 255 and
  257 with callback sizes unrelated to B, must match the oracle and a fresh
  engine bit for bit, which fails if a reset leaves stale history in use
  (PERF-5). Paths whose impulses share their bits (a mono filter on each
  channel, copies with other padding) must give output bit-identical to an
  engine that prepares each path on its own, as must near-copies (one tap a
  signed zero or a step away, or shorter), and a mono
  filter on eight channels must allocate under 70% of the unshared engine
  (PERF-35). A staggered engine must match an unstaggered one fed as much
  silence as its shift first, from construction and after a reset, bit for
  bit with one path and within 1e-6 of the peak with several, and the first
  eight instances' shifts must differ (PERF-55). The
  oracle cases run with the processing kernels the CPU selects (AVX2+FMA on
  most x86-64 machines). Builds that include AVX2 kernels repeat them
  with the baseline set. Baseline-only builds run them once. A separate case checks
  each set's multiply-accumulate against the standard floating-point error bound
  of a double-precision sum, requires the layout functions to agree bit for bit,
  and requires a whole engine's output with the two sets to differ by at most
  1e-6 of its peak (PERF-4). The two sets' direct sums of a filter's first
  taps must agree bit for bit, and a full 64-frame chunk, which every set
  sums in registers, must match two 32-frame chunks (PERF-81, PERF-82).
  At the end it prints, for each group of oracle cases and each kernel set,
  the worst error relative to that case's output peak (also in float
  epsilons, 1.19e-7), with its absolute size, the peak and B; then the
  overall worst, and where the largest absolute error came from. Compare the
  relative figures between versions: float rounding grows with the signal, so
  a new, louder case raises the absolute figure without any loss of accuracy
  (CI-4). On 24 October 2026, at the CI-4 change on top of 0.4.43 (b559c52),
  Linux x86-64, Clang 18 Release: with FFTW, the worst was 4.4e-7 of peak
  (3.7 epsilons) in `history_validity` at B = 257 with the AVX2+FMA kernels,
  where the peak is 7.6 and the absolute error 3.4e-6 (3.8e-7 of peak with the
  baseline kernels); with Ooura, 2.8e-7 of peak in `history_validity` at B = 5,
  and the largest absolute error 1.5e-6, at peak 7.6.
- `native.engine_stress` (PERF-2): the production partition layout with real
  filter lengths, which `native.engine`'s small forced layouts stand in for.
  It first checks that the large blocks' work is spread, which keeps the
  worst callback short but leaves the output unchanged when it breaks (the
  independent review found nothing else would notice): through a test-only
  probe of the engine, in its cost weights, each boundary does no more of a
  block than its even share plus one unit of work, each block's shares add
  up to its total, and only blocks no larger than the latency are computed
  whole. Seven cases at latencies 0, 32, 256 and 4096, with the production
  layout and forced small ones; no timing. Doing all of a block at its first
  or last boundary, or computing it whole, fails. Then the stress trials.
  Each filter is sparse apart from a dense start, with a tap at and beside
  every block boundary the engine plans for its longest path, so a direct double-precision
  sum over the nonzero taps checks every output frame of filters up to
  hundreds of thousands of taps. Random latencies (0 to 40000, including
  every Latency choice and both sides of the planned limit, 32768), routing, delays,
  filter lengths at and beside block boundaries, and host callback patterns
  from 1 to 16384 frames; each trial also requires two callback patterns to
  give identical samples after a reset part-way through, and a reset engine
  to be silent. The limit is 1e-5 of the output's peak or, where it is
  higher, the peak of the largest part one route gave it: routes can nearly
  cancel, and 32-bit rounding follows what was added up, not the little that
  is left (TEST-35). Three fixed cases before the trials, at latency 0 and
  2048, cancel at least a hundredfold: one path twice into an output, one
  input twice into a path, and two paths into an output. CTest runs 12 trials up to 40,000 taps;
  `convolver_engine_stress --trials N --seed S --longest TAPS` runs more,
  as the [overnight soaks](#overnight-soaks) do.
  In Linux CI's Debug sanitizer build the CTest run took 63 to 120 seconds
  with Ooura and 45 to 90 with FFTW in the last six runs on `main` on 26
  November 2026; some runners are about twice as slow as others, and the
  next run timed out at 120 (run 45909298883). Alone on the cloud machine,
  the Ooura build takes 55 seconds, 15 of them checking the spreading. So it
  has 300 seconds rather than the usual 120 (CI-55).
  `--soak SECONDS` runs one true-stereo engine with 480,000-tap filters, at
  latency 0 and then 256, through loud, quiet, tiny (subnormal products)
  and silent passages with a dense start that decays into subnormal
  coefficients. It checks sampled callbacks against the reference and
  requires exact silence once a silent passage outlasts the filter by two of
  the largest blocks (until then the largest blocks' transforms leave rounding
  residue, about 1e-9). It also prints callback-time percentiles, as a report
  rather than a check. On 8 November 2026, on the Linux cloud VM, Clang 18
  Release, at the commit that added it: 360 trials (seeds 21 and 22,
  filters up to 500,000 and 1,500,000 taps) passed, worst error 1.9e-6 of
  the peak; an hour of audio at each latency passed, worst sampled error
  3.4e-6 of the callback's peak (or of -20 dBFS when quieter), about 30
  million frames of exact silence, largest residue before it 1.1e-8. A
  deliberately dropped final partition failed the stress run at once (error
  0.087 of the peak).
- `native.transition_stress` (ROBUST-1): filter changes repeated while
  audio plays, through the layer every plug-in format shares. A control
  thread loads stereo filters of 1 tap to 5 s into a `HostFilter`, which
  publishes each to the `HostProcessor`, back to back so that pending
  changes coalesce, the same filter again so that it plays on, with
  collections and pauses of up to 5 ms; an audio thread meanwhile calls
  `process()` with noise in callbacks of every length up to the block, at
  64 and 512 frames, resets now and then and changes bypass, Gain, Mix and
  Gain mode (Manual and Clip-safe; Estimated may raise a filter and is
  `native.host_settings`') while the control thread also changes each output's
  settings (EDGE-20), under an allocation guard. Every callback must
  succeed, and every output sample be finite and within the filters'
  largest bound times the input's peak, plus the dry share. Each block
  size's callback times (median, 99.9th percentile, worst) are printed,
  not judged. CTest runs it for 4 seconds with seed 1;
  `convolver_transition_stress --seconds 600 --seed 7` runs longer, as the
  [overnight soaks](#overnight-soaks) do, and a failure prints the seed and
  block size that reproduce it.
- `native.kernel_divergence`: the AVX2+FMA kernels against the baseline set and
  against a direct double-precision convolution on room-correction workloads
  at B = 256 (64k stereo with white noise, a full-scale sine, noise at
  -120 dBFS and near `FLT_MIN`, a 64k 2→6 crossover; Release builds add
  128k-512k filters). It prints a table and fails if the sets differ by more
  than 1e-6 of the output's peak or -120 dBFS, if either leaves the oracle
  tolerance, or if the FMA set's oracle error exceeds 1.5 times the
  baseline's ([measurements](fft-backends.md#avx2-kernels-chosen-at-run-time)).
  Do not widen these limits to make it pass: a failure is a divergence to
  investigate. Where the engine flushes subnormals (PERF-15: x86-64, 32-bit x86 with
  SSE2 and AArch64) the case near `FLT_MIN` is held instead to 1000 `FLT_MIN`
  (1.2e-35) between the sets and from the oracle, with no subnormal output
  from either set and each keeping at least a quarter of the oracle's peak
  ([subnormal numbers](architecture.md#subnormal-numbers)).
- `native.denormals`: the PERF-15 flushing. An x86 or AArch64 build must
  have the flush control (PERF-58: 32-bit x86 had lost it). `ScopedFlushDenormals` on its
  own, from a thread that does not flush and from one that does: flushing
  inside (checked by arithmetic, both results and operands), and the
  caller's mode back after a normal return, an early return, an exception
  and nested scopes, with the rounding direction untouched. Engine
  construction restores the mode, also when it refuses a configuration;
  `Engine::process` after a call and after its exception for nonfinite
  input; `HostProcessor::process` (float and double) after a call and after
  refusing too many frames, and `prepare` and a replacement too. A signal wholly below `FLT_MIN` gives exact
  silence from the engine and from `HostProcessor` with gain and a dry mix,
  and so does double input below `FLT_MIN` through `HostProcessor`'s double
  path (its conversion to float flushes).
  A 4096-tap filter decaying to about 1e-60, after a burst of noise, matches
  the double oracle (printing the worst error relative to the peak), with
  no subnormal output from the engine or `HostProcessor` (float or double,
  with gain and mix). That check fails for `HostProcessor`'s float path
  without its flushing; the engine's tail stays normal or zero here even
  unflushed, so the engine's own flushing is shown by the subnormal input
  and by `native.kernel_divergence`. On a processor with no flush control the restoration
  checks still run and the others expect gradual underflow.
  `detail::finite_sample()` (PERF-59) gives `std::isfinite`'s answer for
  both signs, every exponent and 66 mantissas each, flushing on and off.
- `native.io`: real libsndfile float/PCM8/16/24/32 round trips, valid-bit headers, clipping, seeded dither
  and noise-shaping behavior,
  legacy parser/config lists, Windows/POSIX/mixed relative paths, signed zero, malformed input,
  truncation, RAW alignment, and which files libsndfile recognises as sound
  files (`sound_file_header`). A WAV whose last odd chunk lacks its padding
  byte gives every frame as a sound file and as a filter; a RIFF size that
  counts the missing byte and an even chunk past the RIFF size are refused
  (IO-10). A WAV whose RIFF and `data` sizes were left at `0xFFFFFFFF`, or
  its RIFF size alone, gives every frame up to the end of the file, also
  when the file stops between two frames as an interrupted write leaves it;
  an odd number of bytes of audio is read like an even one. Such a file is
  refused when it stops inside a frame, when (a sparse file, not made on
  Windows) it is 4 GiB or longer, with a message that names the cause and
  the fix, and when that size is on another chunk or under a RIFF size that
  was filled in. The sizes the check returns for such a file, written over
  the unfilled ones in pieces of 1, 3 and 4096 bytes, give byte for byte
  the file with its sizes, which is what macOS's reader is shown
  (IO-11). POSIX-specific tests also exercise fragmented
  descriptors, borrowed descriptor ownership, broken pipes and injected WAV
  header-finalization errors. For integer output they check rounding and
  clipping endpoints for 8 to 32 bits, reproducibility and chunk independence,
  the measured dither error's mean, variance and correlation, that each noise
  shaper's output error equals a bounded rounding residual through the
  historical coefficients and that its measured error spectrum follows
  1 - Σ c_k z^-k within 15%, recovery after clipping, and the exact stored
  samples and header fields for every container and valid-bit combination.
  Paths that name one file get their own channels from a single decode, and a
  named pipe, which can be read only once, shows that the file is opened once
  (PERF-6).
- `native.config_parse`: the private configuration parser on its own: physical
  line/column locations after BOM, comments, blank lines and CRLF, original
  tokens with effective signed-zero/fractional routes and truncated delays, list
  detection and include-chain formatting. The shared message shape (DIAG-2)
  and PLUG-39 step 5b's typed advice: an advised exception keeps its parts
  under its standard type with the same text, one that is not advised is all
  problem, and a configuration error's parts carry its location and the
  lists that include it.
- `native.cli`: subprocess file renders compared with independent expected
  output; empty, exact and partial last blocks, gain/matrix routing, both latency
  modes, real RAW pipelines, protection against overwriting inputs/IRs/configs,
  the dither default by resolution, the advice on pointless or beaten dither and
  shaping choices, and the errors for removed options. A mono 24-bit WAV of
  five frames written by Python's `wave` module, which leaves out the final
  padding byte (the test checks that it did), renders as a filter and as an
  input (IO-10). The `python_assertions` case checks that `native.fft_planning`
  and `native.pipewire_config` refuse to run when Python would skip their
  assertions. Run them without `-O` or `-OO` and with `PYTHONOPTIMIZE` unset.
- `native.stream`: `convolver-stream` and its browser launcher as
  subprocesses. Change groups apply together at one block or not at all,
  each output's settings and a mute lifted with a new filter included, a
  second filter is matched, switched to, waited for and removed without a
  click or a louder sample,
  two browser pages at once never undo what the other changed (ROBUST-65; the
  page's own script, run by `stream_page.mjs`, which needs Node.js: without it
  the two page cases are skipped),
  NDJSON framing and limits, stereo PCM, ten seconds of audio under 160
  queued groups ending bit-exact, a controller, browser or launcher that
  goes away while audio keeps playing, a partial last frame, 100 exits
  straight after start-up, an exit while replies wait unread, the channel
  closing at the end while a load waits on a named pipe, and the
  launcher's refusals (missing token, foreign origin or host, non-JSON).
  Windows skips the three cases that need Ctrl-C sent to one process or a
  named pipe in the file system.
- `native.inspection`: the inspection API's selection traversal, located and
  chained diagnostics, syntax-only null fields, all-entry validation after
  failures, raw filters (including AU files named `.raw` and `.pcm`, read
  through their header, and a named pipe called `.raw` that syntax-only
  inspection must not open), and agreement of `analyze_configuration` with Engine latency/tail at
  odd block sizes; it also checks that inspection changes no FFTW wisdom and
  creates no files, and that the filters it hands back beside its entries
  (for `convolver-equalizer-apo`) are those loading each gives, with none
  kept for a list that will be refused or stopped at its limit, or under
  syntax-only inspection.
- `native.inspection_cli`: `--inspect`/`--validate` modes, exit codes 0/1/2,
  rejected render options, deterministic JSON, escaping of quotes, backslashes,
  tabs and Unicode in names, invalid UTF-8 filenames on Linux, the
  `portable-paths` profile with `--warnings-as-errors`, and diagnosis of every
  bundled historical sample in `historical/configs/`.
- `native.pipewire_config`: `--pipewire-config` prints a balanced PipeWire
  filter-chain configuration naming the absolute filter path, the LV2 layout
  that plays it (a mono filter on 2→2) and its speaker positions (the
  `.cfg`'s mask, else the WAVE order for the count), escapes names, keeps a
  newline in a name inside its comment line, labels a list from the entry
  the LV2 plug-in plays, and refuses a list with an unreadable entry and
  a filter with no layout, another rate, a missing file and options that do
  not apply, writing nothing.
- `native.compare_cli`: `--compare` matches the CLI's float and dithered
  16-bit renders of the stereo example, a dithered 16-bit render of the
  quieter crossover and a longer silent tail; explains a render 256 frames
  late, one 10 frames early, one both late and short, a missing tail, empty
  and silent output, a -6 dB level and reversed polarity; finds swapped
  channels different with no simpler cause; refuses another rate or channel
  count; exit codes 0/1/2.
- `native.combine` (EDGE-22): filters combined in series against a cascade
  worked out in double precision by direct summation, written independently
  of `portable/combine.cpp`: a delayed two-tap filter and another delayed
  filter over every N + M − 1 taps, a crossover, matrices with fractional
  gains, filters long enough for the FFT, and two long routes that meet at
  one output; the output of one engine with
  the combined filter against two engines in series; and what is refused. The
  worst error is printed relative to the cascade's peak and held to 32-bit
  float rounding.
- `native.combine_cli`: `--combine` writes a `.cfg` and WAV whose decoded
  taps and routes match a cascade computed in Python and whose render
  matches rendering through both filters in turn; it leaves the filters
  unchanged, never replaces a file, keeps neither file when one cannot be
  written, chooses a list's entry by rate, and refuses filters whose rates
  or channels do not fit; exit codes 0/1/2.
- `native.null_test` (EDGE-5): the [null test](../use/null-test.md)'s
  reference script, `examples/null-test/reference.py`. Its whole-number
  convolution matches direct sums on small cases and at spot frames of the
  real files, its check of the files catches one changed bit, the reverb is
  split as the page says (four paths, the largest block), renders at three
  latencies match the reference within 1e-5 of the output's peak, and one
  0.01 dB too quiet does not.
- ROBUST-77. The CLI case `no_clip_cancellation` renders the same residual
  in both path orders to float and 24-bit PCM. The `gain_modes` case in
  `native.host_settings` also checks duplicate input and output routes,
  unequal channel delays, direct and FFT taps, a residual too small to
  survive ordinary double summation, many positive routes and the
  conservative gain of a matrix that stays factored. The engine case
  `cancelling_paths` checks both orders for 1, 48 and 5,000 taps, with
  residuals down to 2⁻⁴⁵ and the input that reaches the bound. It checks
  the 64:1 threshold separately for each output and the effect of
  reordering routes at that boundary. The `shared_tap_precision` case
  checks the final bit with common and unequal gains, a sum that loses
  precision without cancellation and per-output figures across a silent
  channel. The stream test switches to Clip-safe during playback and
  checks the output level.
- `native.torture` (ROBUST-10): filters that real IRs rarely reach, generated
  by the test rather than kept as files. A 60 s noise tail (2,880,000 taps)
  under three impulses reproduces every frame of the shifted filter, its last
  tap included, within 1e-5 of the output peak (about 4e-7 measured). A unit
  impulse at the first tap, alone or padded to 65,536 or 1,048,577 taps (the
  65,536-tap one also at zero and 37-frame latencies), passes float audio
  through unchanged sample for sample, and its padding adds exact silence;
  24-bit audio, and 16-bit with `--dither none`, comes back bit-identical. An
  impulse at tap 40,000 or as the last tap of a 10 s filter is a pure delay
  within 1e-5 of the peak (under 7e-7 measured with FFTW and Ooura). A filter
  of 9,600 taps of 1.0 under full-scale DC of both signs keeps every float
  sample (+79.65 dBFS, reported); `no-clip` brings it within 2^−16 of full
  scale, any overshoot reported as rounding rather than as input beyond full
  scale, and clips nothing in 24- or 16-bit output. A tail decaying through
  the subnormal range gives no subnormal output where processing flushes
  (x86-64 and AArch64) and matches its normal part. Speed
  with subnormal coefficients is not timed here: `native.denormals` checks
  that flushing is in force, by its effect on arithmetic.
- `native.ffmpeg_pipe`: the [FFmpeg pipe](../use/command-line.md#with-ffmpeg)
  as the guide writes it, with its 2-in/6-out change, on a short film made
  by FFmpeg (test-pattern video, a tone, then the crossover example's input
  as a second audio track): `-map 0:a:1` chooses the second track; the
  result has the video copied and six channels at 48 kHz, every frame of
  the expected output with the filter's tail, and matches it within 1e-6
  after FLAC's 24 bits; audio that starts 0.5 s into the film starts at
  time zero afterwards, as the guide warns (FFMPEG-1). The video packets'
  checksums are unchanged. Registered only when CMake finds `ffmpeg` and
  `ffprobe`; CI installs FFmpeg in the native g++ Release job on Linux,
  which fails if the test is missing. A WAV that FFmpeg wrote to a pipe,
  whose sizes the test first checks are `0xFFFFFFFF`, renders as `--input`
  to the same bytes as the file it was copied from, with every frame
  (IO-11).
- `compatibility.corpus`: [generated configuration fixtures](../../tests/compatibility/README.md)
  rendered at block sizes 1, 3, 17 and 256 in both latency modes against an
  independent direct-convolution reference, then inspected to check the reported
  selection, routes, delays and tail, and the `portable-paths` warnings, against
  the same expectations: routes, signed zero, delays, BOM/CRLF,
  relative/Windows/mixed/UTF-8 paths, list selection and diagnostics.
- `upgrade.cli`: the [files kept from published releases](../../tests/upgrade/README.md)
  (COMPAT-1), each filter rendered by this build's CLI at each recorded block
  size and compared with the audio that release's own CLI rendered: within
  1e-5 (times the peak for a file louder than full scale). It also fails if a
  retained file changed.
- `native.filter_file`: a filter file chosen in a plug-in and refused, through
  `read_filter_file()` and `HostFilter::reject()` as the Audio Unit and LV2
  use them. The short status text gives the refused file's own channels
  ("the filter has 1 in, 1 out, the host 2 in, 2 out") or rate, never
  "0 in, 0 out" or "0 Hz", also when no filter was carried. A list's status
  names the host's channels or rate rather than one entry's, and is refused
  for the rate only when no entry has the host's rate. The full explanation
  advises on the host's settings and loading the file in Convolver, with no
  command-line options and no window (the LV2 plug-in has none), for a mono
  WAV, a 48 kHz WAV, a 2-in 6-out `.cfg` and a list; the command line keeps
  `--output-channels` advice. An accepted `.cfg` gives the files it was read
  from (itself first, then its WAV) for the window's watch; a refused file
  gives none. With the host's channels settled, a single filter file is
  opened once (PERF-63), counted through the sound-file reader: a stereo IR
  on a stereo track, a mono one kept to play on each channel, a
  four-channel one as true stereo, a mono one on a 2-in, 1-out bus
  (PLUG-33's fewer inputs), and a file refused for its channels, its rate
  or as B-format, with the explanation it had; a 1-in, 2-out `.cfg` on a
  stereo track is visited once, and at a fractional rate refused for its
  rate before its IR is read. A list with a default-routing entry and a
  PLUG-33 entry still plays the PLUG-33 entry, named, from its input to
  both outputs, opening its files no more times than before.
- `native.filter_set` (EDGE-19): a left and a right file as one filter, a
  folder of sample rates as one list, and stepping through a folder, as a
  window loads them. A pair must give the same saved bytes as its channels
  in one file, for two mono files and for two stereo ones of different
  lengths, and a folder the same bytes as a list that names its files. It
  also covers which names say a side, the files Auto-Reload watches, each
  refusal, the order, the files passed over and their reasons, what is
  asked before loading, and pairs and folders in Recent Filters.
- `native.journeys` (HOST-17): what reverb users report going wrong, through
  the layer every plug-in format shares: a filter file read as a window reads
  it, accepted by `HostFilter`, played by `HostProcessor` and saved and
  restored as the formats save it. Filters with a few taps at known frames
  and an impulse on each input give the exact output, so a swapped channel,
  crossfeed, a missing path or a cut tail fails at a known frame, and so
  does a NaN or infinite sample anywhere in the compared range. Each of a
  30 s stereo filter's taps arrives, the last included, at 64 and 128-frame
  callbacks, and after another 30 s filter replaces it while it rings
  (`native.journeys.long_reverb_64` and `native.journeys.long_reverb_128`,
  tests of their own so that CTest runs them side by side, CI-74); a
  configuration list with different left and right echoes at 44.1 and
  48 kHz plays its 48 kHz entry, its 44.1 kHz entry when the host switches
  to 44.1 kHz, silence naming both entries at 96 kHz, and its 48 kHz entry
  again, and when reopened without the list's files plays each entry at its
  rate (the state keeps the whole list, EDGE-1), with the window's List
  entry naming the entry that plays each time; reading that list again
  after an edit to the entry that does not play keeps the playing entry's
  history and saves the edit, which plays when reopened at its rate
  (`list_reload`); Estimated on a 2 s diffuse
  reverb plays Clip-safe's output sample for sample until the estimate is
  found, then Clip-safe's times the difference of the two figures, history
  kept; a project saved with a `.cfg` and its WAVs plays the same output,
  bit for bit, after the folder is moved; and a mono file on each channel, a
  four-channel true-stereo file and a 2-in, 3-out matrix with gains and
  delays give each output exactly its own paths. A boosting room-correction
  filter (a 12 dB boost at 60 Hz on the left, 9 dB at 3 kHz on the right,
  16,384 taps) played with the worst full-scale input, the signs of its
  taps time-reversed, stays within full scale up to float rounding (1e-5)
  at the Manual gain the window recommends, with Mix at half and in
  Clip-safe, and clips 0.1 dB above that gain (`boosting_impulse`, which
  prints each peak and a full-scale 60 Hz sine's). How late callbacks are at
  64 and 128 frames while a 30 s filter loads is for the load-timing tests'
  `--small-blocks` entries ([load timing](load-timing.md)); deadlines
  while a full-history 30 s filter plays and a host's exported tail remain
  HOST-17's.
- `native.limits`: every resource limit accepted at its value and rejected just
  beyond it, using the production constants: 1 MiB per text file, 16 nesting
  levels, 4096 list visits, 16 MiB of configuration text per resolution (shared
  sublists counted per read), 16 Mi frames per delay and 64 Mi delay frames in
  total, 64 Mi decoded IR samples (an oversized file is rejected from its header
  without decoding; a file named by two paths counts twice, although it is
  decoded once), 256 diagnostics plus a truncation marker, and 64 MiB of host
  state. A text file of each size around a 64 KiB read piece and the 1 MiB
  limit reads as it is, and a binary file read only to refuse it as a list
  stops after its first piece.
- `native.audio_toolbox` (macOS only, as the reader is): the Audio Unit's
  filter-file reader, macOS's AudioToolbox, against libsndfile's. WAV (16, 24 and 32-bit
  integer, float and double), AIFF, CAF, W64, RF64 and (when libsndfile has it) FLAC filters of three
  channels, a `.cfg` naming a WAV, a headerless `.pcm` and a WAV named
  `.pcm`, and a configuration list must load to the same configuration from
  both, sample for sample (the test prints the largest difference, in units
  of the last place; 32-bit integers may differ by one); a missing,
  truncated, damaged, incomplete raw or wrong-rate filter, a float WAV holding
  a NaN, a double WAV holding 1e300 (infinite as a float), and a headerless
  `.pcm` chosen directly (starting like an MPEG frame) must be refused with
  the same diagnostic code by both. For IO-10 and IO-11, the test builds
  its mono 24-bit layouts with the same hand-written builder as `native.io`
  (`tests/native/riff_wave.hpp`, CI-66), which does not use Convolver's
  writer, so a newly found layout can be tried on both readers from the same
  bytes. It first prints what each reader makes of every layout, then
  requires the same frames from both, to the last one, for a mono 24-bit
  WAV whose last odd chunk lacks its padding byte, for sizes left at `0xFFFFFFFF` over 12, 15
  and 18 bytes of audio, for a RIFF size left so over a real `data` size
  (even and odd), and for a stereo float file with the header FFmpeg writes
  to a pipe, of 7 frames and of 100,000 (the only one long enough that
  AudioToolbox reads it in more than one piece); and the same refusal code
  for a RIFF size that counts the missing padding byte, for an unsized file
  that stops inside a frame, and for two unsized files that pass
  Convolver's own check and no reader can decode (an unknown format tag,
  and no format chunk; on 10 November 2026 at f0a82fe, on macOS 15.8.2 and
  macOS 26, AudioToolbox refused the first itself, as `'fmt?'`, and opened
  the second with a rate of 0, which the reader's own check then refused:
  [job 129784936532](https://github.com/jrp2014/convolver/actions/runs/42802940716/job/129784936532)).
  The reader shows AudioToolbox an unsized file with its sizes filled in
  (`AudioFileOpenWithCallbacks`), because of what AudioToolbox did when left
  to open one itself, in PR #176: on 9 November 2026 at b1597a0 (macOS
  15.8.2 and macOS 26) it read 15 bytes of mono 24-bit audio as four frames
  where libsndfile read five
  ([run 42715853793](https://github.com/jrp2014/convolver/actions/runs/42715853793)),
  and on 10 November 2026 at 7b33360 it read 18 bytes as five frames for
  six, while reading 12 bytes and the 56 bytes under the FFmpeg header
  whole ([job 129764301771](https://github.com/jrp2014/convolver/actions/runs/42796865380/job/129764301771)).
  A WAV whose header claims 800 kHz,
  which the reader opens and then refuses, is refused 20 times, with and
  without its sizes, as is the unsized file that AudioToolbox itself
  refuses, and an unsized file is read 20 times, without
  leaving a file descriptor open (counted in `/dev/fd`).
- `fuzz.replay.config_text`, `fuzz.replay.config_list`, `fuzz.replay.host_state`,
  `fuzz.replay.host_transitions`, `fuzz.replay.ir_file`, `fuzz.replay.vst3_preset`: every committed [fuzz seed and regression input](../../tests/fuzz/README.md)
  run once through its harness on every compiler, without libFuzzer.
- `native.fft_planning`: measured/patient planning, saved wisdom reused in fresh
  CLI processes against direct convolution, missing-plan failure before output
  creation, malformed/oversized caches, Unicode filenames and source protection;
  Accelerate rejects FFTW-only options. FFT and engine oracle suites also exercise
  measured/patient plans and cached matrix processing with FFTW. These FFTW
  checks run only in FFTW builds. Since the default on macOS is Accelerate
  (FFT-3), the native macOS CI job selects FFTW for its main build, and a second
  build there checks the default: it must choose Accelerate without FFTW.

- `native.host`: a second processor living beside the first is staggered,
  within rounding of it, keeps its place when its filter is replaced, and
  one built after the first has gone is not staggered (PERF-55);
  a replaced filter is freed without `collect()`, also after a reset
  mid-crossfade, and closing straight after a replacement does not wait
  (PERF-50, `retired_filters_freed`); `native.host.exit` quits with a
  processor alive and a filter still to free, writes to the Convolver log
  after static destruction (ROBUST-64), and must exit cleanly;
  planar/in-place float and double buffers, invalid samples, bypass/reset, concurrent and queued filter replacements, with a callback heap guard;
  the shared adapter contract's `HostFilter`, including the failure record
  (PLUG-8): its kind, request number and silence for each failure, kept across
  activations until a later request succeeds, and an activation that never
  plays (`activation()` without `activate()`, ROBUST-8) leaving the fault
  count, the filter's notice and that failure as they were, and a failed start
  recorded from an advised exception with its problem alone as the reason
  (PLUG-39 step 5b); `mute()` (its 1.33 ms ramp,
  bypass, reset, a crossfade, and a replacement fading in from silence);
  `silence()` (ROBUST-3: no allocation, exact silence from the first frame
  before any audio, the ramp while audio plays, and which publications it
  covers); allocation failure at every step of `HostFilter::load`, checking
  that what plays is what is saved; what an accepted load hands back
  (`request_changes`, PLUG-39 step 1b: restored state's bypass, a session
  that replaces even the filter already playing, a chosen preset's settings
  without its bypass, the settings' Gain mode deciding the estimate only
  once accepted, the tail while no processor plays) and that a failed
  request silences the processor only while no filter is accepted; the one
  status ordering (`status_ordering`, PLUG-39 step 4: every status with and
  without bypass, `host_status()` agreeing with `host_status_value()`); a
  saved name shown only while its filter plays (`filter_names`, PLUG-22 and
  PLUG-39 step 4: offered before or after its state, a refused preset's
  name leaving the playing one, a file's name for the state saved from it,
  a state's own name standing); the accepted filter shared, not copied
  (`shared_filter`, PLUG-39 step 4a: the processor and activation get the
  same object, a copy of the `HostFilter` keeps the old filter whole and
  its record after a replacement, a refused replacement and the same filter
  restored again keep the accepted object, the last owner frees it, and a
  playback with no filter is refused); and the
  saved-state limit (PLUG-12): the
  size counted without encoding matches the encoding, a filter that leaves
  exactly the settings' room (PLUG-13) loads, saves with and without
  settings and reads back, a state that already holds settings is accepted
  at that limit and refused one sample over, and one sample more is refused,
  keeping the previous filter's saved bytes, or failing an empty instance's
  first load; PLUG-70: the largest accepted filter saves with the longest
  preset name, the settings and a Gain mode, reopens and loads again, and a
  state an earlier version (up to 0.19) could save, 960 samples over that limit,
  decodes but is refused on load with the explanation, keeping the playing
  filter. A live replacement, once its wait is over, and a reset, at B = 257,
  255 and 64 with callbacks of 1, 64, 100 and 1000 frames, are compared with
  the oracle of the input, all of it or from the reset on (PERF-5).
- `native.pair`: two filters side by side in one processor (EDGE-4), against
  uninterrupted processors as `native.replacement` is; it prints the worst
  error. Switches at once and back at callbacks of 1 to 4096 frames, during
  the music and in its tail; the whole tail waited for, past 3 seconds too;
  requests that cancel or replace a waiting switch, or arrive during a
  crossfade; filling, replacing and removing the slot that does not play
  leaving the other bit-identical; a restored pair; Match levels in every
  Gain mode, with own offsets and for mono, wider and no filters on 1, 2 and
  6 channels; and random orders of changes against a small model.
  `blind_return` checks both draws with a partner still catching up and
  speaker delays of 0, 10 and 50 ms. `blind_new_pair` checks a new pair
  with a tail over three seconds. `pause_during_fade` requests a round
  from another thread during playback. `native.blind_comparison` starts
  rounds through the window model at 48 kHz with a cold partner
  (`cold_start`) and when enabling Match (`match_on_entry`).
- `native.bank`: a [bank of up to eight](plugin-contract.md#a-bank-of-up-to-eight)
  and the host's choice in it (EDGE-4), against uninterrupted processors as
  `native.pair` is; it prints the worst error. Every idle filter in turn, one
  of 64 paths and one of 128 too (PERF-87). A frame-by-frame model checks
  the audio when requests interrupt waits and fades (`as_modelled`).
  For two idle filters, check each turn against uninterrupted playback,
  including a longer history arriving during a switch. Check the first
  audible sample for both blind draws during either turn, after silence,
  at the end of a fade and when a new speaker delay arrives with a late
  draw. `reset_during_draw` checks the return frame for two idle filters
  in either order after a host reset. `reset_blind_pause` checks repeated
  resets before and during the pause, including cancellation.
  `overlapping_pauses` checks that only the blind pause survives a reset
  and that half a second rounds up to a whole frame (PLUG-140).
  The window repeats the comparison through `native.blind_comparison`
  (`draw_while_busy`, PERF-88).
  The tests also cover requests at random during waits and crossfades, giving
  the same output at every callback size; what the host may choose and what it
  may not, in the log, the report and the saved state; a choice made while
  nothing plays; every filter matched, removed and timed; and a bank too large
  for the host, which the window still switches.
- `native.saved_pair`: a pair of filters through `HostInstance`, as the
  plug-ins use it ([rules](plugin-contract.md#restoring-and-saving-a-pair),
  EDGE-4): every field back byte for byte; the two within 0.1 dB of each other
  from the first block in each Gain mode, by a project, a preset during
  playback and a start of the host; a restore of the running pair publishing
  nothing; what plays unchanged until the filter that brings a Gain, output
  settings or another level is heard, whether that one was ready, still
  warming up or left alone; a file chosen, reloaded and refused beside
  another; a filter left alone with its offset of −106 dB and its delay; one
  or both not suiting the track, and its partner heard once it has gone; lists at another rate; Match timing; the size limit for the two
  together; figures past what is measured; and the words in the log and report.
- `native.comparison_edit`: what a window does to the two filters
  ([rules](plugin-contract.md#comparing-from-the-window), EDGE-4), through
  `HostInstance` and by the sound it leaves: adding, switching, matching,
  naming, marking and removing, in each Gain mode; the level kept when one goes,
  and Put Back; No filter; every refusal, which changes nothing; and the edits
  as bytes.
- `native.file_versions`: a filter whose file is saved again while a window
  follows it ([rules](plugin-contract.md#comparing-from-the-window), EDGE-4),
  through `HostInstance` and by the sound it leaves: the version before kept
  beside the new one, later saves while either plays, keeping one, Reload after
  Keep Before, what a project saves and an undo restores, lists, and when a
  file is only reloaded.
- `native.comparison_model`: what a user, the host and Auto-Reload may do to up
  to eight filters (EDGE-4), in random orders that are the same every time: six
  seeds of 45 steps at 48 and 96 kHz. After each step every filter that the step
  did not name must be as it was, and the sound, a project saved and opened
  again and what the window offers must agree with what is held. A failure
  prints its seed and steps. Each seed was chosen because it reached a fault
  that was then fixed; a change to the items of the comparison's menu, or to
  their order, gives the seeds other steps, so after one try a few hundred seeds
  once (`run()` in the test).
- `native.blind_comparison`: rounds that hide which of two filters plays
  ([rules](plugin-contract.md#comparing-from-the-window), EDGE-4). For pairs that
  differ in level, length, routing, name and kind, in each Gain mode and at three
  Mix settings, the encoded report must be the same whichever filter is called 1.
  4000 draws must be even and independent of the one before, to six standard
  deviations; the silence between rounds must be as long whether or not the side
  changes; the meters, the faults and what the host is told must begin alike in
  every round; and the settings, what a project saves meanwhile, the tally, a
  refused file, trouble during a test and what ends one.
- `native.replacement`: a filter replaced during playback (EDGE-4), against
  processors that were never interrupted, one for each filter, joined by the
  crossfade where the design puts it; it prints the worst error. The wait's
  length at three latencies and callbacks of 1 to 4096 frames, and one frame
  each side of 3 seconds; a filter replaced by itself, a linear-phase one
  included, changing nothing; the newest of several winning during a wait and
  a crossfade, the others freed; no wait for a project being opened or in
  silence; a preset's settings, whenever they arrive, left to its own filter,
  the user's changes heard at once, and no Gain mode making what plays louder;
  bypass, `silence()` and a reset during the wait; an overflowing filter not
  disturbing what plays; and the wait and meters reported. The audio thread
  is checked for allocation throughout.
  To replay the same events at fixed frame numbers with callbacks of 1, 61,
  64, 512 and 4096 frames and an irregular sequence, run
  `ctest --test-dir build -R '^native[.](replacement|pair)$' --output-on-failure`.
  The [shared harness](../../tests/native/uninterrupted.hpp) checks samples
  and the silence flags sent to the host. `bursts` uses eight fixed seeds
  and computes the expected fades directly from one-tap gains.
  `stereo_timeline` compares overlapping automation, replacements, bypass,
  a pause and a reset against the one-frame run, with either input falling
  silent first.
- `native.host_settings`: the [settings](plugin-contract.md#settings)
  (PLUG-10). Default settings give output bit-identical to a processor built
  without them, through bypass and a replacement; gain and mix from the first
  frame against the oracle at each latency the plug-ins offer (blocks of 64
  to 4096 frames) and callbacks of 1 to 4096, printing the worst error
  relative to the output peak; that a Gain and Mix change while a long
  filter plays keeps its history, latency and tail
  ([scope of each change](plugin-contract.md#scope-of-each-change),
  PLUG-37); each offered latency used and any other
  refused; the 64-frame ramps sample by sample at 48 kHz, and that the
  ramps, bypass and the crossfade last the same time at 44.1, 48 and 96 kHz
  (PLUG-17); clamping; the mix with
  unequal counts; the log's settings words, also in a locale that
  writes a decimal comma (PLUG-55); and the Gain mode's words, box and note,
  with Clip-safe's note and log sentence for a bound far above what music
  makes (DIAG-31).
  The audio thread is checked for allocation throughout.
- `native.output_stage`: each output's trim, polarity, mute, solo and delay
  after the filter, and **Never play unfiltered sound** (EDGE-20), against a
  double-precision model written from the design, which prints its worst
  error. Nothing adjusted is bit-identical through bypass, a replacement and
  Mix; each setting at 44.1 to 192 kHz and callbacks of 1 to 4096 frames, in
  float and double; random changes, many inside the ramp or crossfade before,
  with the same bits at every callback size; a first delay set while audio
  plays, with no gap; every pair of settings at full
  scale, never louder than the louder of the two and with no step above the
  ramp's own slope; bass kept from a crossover's tweeters under bypass, Mix,
  a replacement and a reset; one output's settings leaving the others
  bit-identical in every Gain mode; the meters, silence flags and tail; a
  set published while audio plays, taken whole; a missing buffer; and values
  out of range. The audio thread is checked for allocation throughout.
- `native.reverb_settings`: Match loudness, Width and Report filter delay
  (EDGE-14, EDGE-26, EDGE-13;
  [rules](plugin-contract.md#match-loudness-width-and-report-filter-delay)):
  which filters each acts on; Width with Gain and Mix against a direct
  double-precision convolution; no bit changed at the defaults or on a
  filter a setting leaves alone; small changes of Gain, Mix and Width against
  the ideal line at five rates (`small_ramps`); the dry signal as late
  as a linear-phase filter's middle in Mix and Bypass; and an instance that
  starts its engine again when, and only when, the delay it reports changes.
  During a blind restart, check both processors for silence through the
  handover (`blind_restart`).
  A filter's own delay is the same whatever the order of its channels and
  paths, however the same filter is written and whatever quiet routes stand
  beside it (`delay_decided_by_the_filter`). Rotate the other inputs of a
  matrix with its own input at the −40 dB threshold and check both the
  delay and the dry signal (`delay_feed_threshold`). Check the common delay
  against a direct sum of squared differences between mirrored taps at
  every half sample, including the zero padding (`delay_against_direct`).
- `native.output_settings`: what an instance does with those settings
  ([rules](plugin-contract.md#output-settings), EDGE-20): what each load
  keeps, replaces or lifts and what its note says, that every processor plays
  them from its first frame, that a load lifts nothing until the filter
  before has gone, from its delay too (every frame, at several latencies,
  delays and callback sizes),
  what a project saves, the refusals, what
  Status, the log and the report say, and a window's edits.
- `native.aligned_copy`: those settings written into a `.cfg` and that file
  chosen (EDGE-20). Only the numbers that must change do, comments, line
  endings and a byte order mark included; every trim, delay and polarity at 44.1 to
  192 kHz reads back exactly or is refused, with the worst gain error printed;
  no file is ever replaced; the copy sounds as the settings did in each Gain
  mode, never aligned twice nor out of alignment for a frame while it takes
  over, also when another choice interrupts it; and each refusal leaves what plays.
- `native.outputs_view`: what every system's window shows of them and what an
  action there sends (EDGE-20): each row's name, adjustments and label for a
  screen reader, more outputs than the levels list, values as people type
  them and why one is refused, the questions asked first, and the notices for
  a solo and for what a load did.
- `native.comparison_view`: what every system's window shows of two filters
  compared (EDGE-4): each side's words, help and spoken text in every state,
  the menu's items and why one is dimmed, the note under the pair and when it
  goes, and a typed name.
- `native.playing_processor`: the playing processor's ownership
  (`PlayingProcessor`, PLUG-39 step 3) with a probe that records its own
  destruction: a reader adopts the newest offer; the control side returns
  while a reader holds the old processor, which stays alive until that
  reader lets go and a later control call frees it; an offer no reader
  adopted is freed by the next offer; two readers holding different
  generations each keep their own; no more processors stay alive than the
  newest and one for each reader; deactivation frees everything, waiting
  for a reader a host still runs. A 0.4 s stress test offers continuously,
  sometimes none, while two readers adopt under an allocation guard,
  checking that each sees generations only increase and never uses a freed
  processor (AddressSanitizer checks that too in the sanitizer build).
- `native.host_settling`: when the host has settled its rate and channels
  (`HostSettling`, PLUG-39 step 2), for each binding and the host's order
  that made its rule. VST3: unknown before a start; known while started and
  while stopped with the same buses; a chosen file refused at once,
  restored state kept until audio has played with the configuration (a
  restart with it still counts, a new one does not) and a project the host
  opens never refused. Audio Unit: an unrendered 44.1 kHz probe binds
  nothing; formats that rendered stay known while they match, and every
  request is then refused if it does not suit them.
- `native.host_instance`: the instance core shared by VST3 and the Audio Unit
  (`HostInstance`, PLUG-90) and its log lines (`HostLines`, ROBUST-19).
  Which lines are queued (a repeat left out, a problem also under another
  request number, news each time and line by line, anything after an
  accepted load); a line whose builder throws or that memory runs out for,
  while it is built or queued, dropped without a throw, and logging going
  on after; the lines written to the Convolver log in order under the tag; a
  start that offers a processor and logs what plays, and a stop that frees
  it and binds the configuration audio played; an accepted request's line
  each time and a refused one's as a problem; a start that cannot build its
  processor recorded as failed; a fault explained once, and the window's
  look held to every ten seconds unless asked now.
- `native.host_report`: PERF-64's `report_count`: `HostReportCount` stays
  the same, building no report, over the reads an open window makes
  (confirming the same host, observing no new faults, no list to read
  again), and moves at once for a first confirmation, a load, Gain, bypass,
  a host rate, new faults and a refusal; a copy of the filter keeps the
  count, and another instance never gives it. The editor report (PLUG-9), one case per state a
  window shows (no filter, before and after the host starts; Gain −20 dB
  with no filter; a stereo filter on a mono track; a wrong rate; a failed
  first load at Mix 50%; a refused replacement; playing; not checked yet; a
  fault; a fault and a refused replacement with bypass on, PLUG-39 step 4,
  for equal and unequal channel counts and before the host starts; a fault
  once the host has stopped, with bypass off), and DIAG-39's
  `window_warnings` (a silent filter in the warning colour, a filter that
  plays still green, and a Gain mode with no gain explained in the box),
  checking the status, the facts in each message field, their order in the
  explanation, misleading advice that must stay out, the plain text, and
  that each case's report reads back equal
  through the transport codec (PLUG-39 step 5); the Audio facts in order with
  their values, notes and help (a refused rate and a mono track's channels
  marked as problems, the Routing of a filter that is not playing, what is
  known before the host starts, one Host line when the host suits the
  filter, Tail only where it differs from Length), the Theoretical peak and the Gain that rules
  out clipping (the same at any Mix above 0; nothing clips at Mix 0), the message's parts and
  the window's action for each kind (DIAG-2: choose filter only where the window chooses
  files, none for a preparation failure, other faults in its note), the filter's name and
  reference lines for a saved and a refused file, the filter path and
  files the window reloads and watches (an accepted file's, never a refused
  one's or saved state's), and the Latency that waits; and the Copy
  diagnostics text, which keeps only this process's lines for the instance
  from a log written by several. PLUG-22: the filter's own facts under its
  name (also before the host starts, and the speakers it names); PLUG-53:
  a named preset's own name as the heading, restored or chosen, with the
  filter file's name first in the file line, the kept filter named the
  same way after a refusal, a file chosen afterwards shown by its own
  name, and a name the state could not save again not kept; the
  Bypassed message for each dry-signal case, and the filter identity (16
  hex digits, the same for the same filter, different for another or for
  one changed sample, also in the middle of a 1024-tap filter), cached
  when the filter is accepted. The codec (`encoding`): a full report and
  an empty one read back equal, and nothing is read from a report cut
  short at any byte, one with a byte left over, another encoding version,
  a status out of range, a list count larger than the bytes left or a gain
  played that is not a finite number. PLUG-55: the gain played as a number
  (`gain_played_db`) beside its text in Clip-safe, absent in Manual, and
  every case's text again in a locale that writes a decimal comma.
  PLUG-52: a long reverb's Theoretical peak note (rarely reached by music,
  naming Gain mode Estimated and its figure once found; DIAG-31: in
  Clip-safe too, with the note under the Gain row), refused files
  named by their name in every part of the message with the path only in
  the reference lines, Host block size as a reference line, and Audio
  ending with Theoretical peak. PLUG-51 (`output_routes`): a reference line
  for every output, in order, for a 2-in, 6-out crossover (input and output
  delays, inverted and half-gain routes, a summed subwoofer path, an
  output nothing feeds, silent in bypass too), a 3-in, 3-out matrix with
  crossfeed (two paths to one output, and an unfed output, silent in bypass
  too; with an output delay, the two paths bracketed), a filter that does not
  play (the host could not start it, or kept for other channels or another rate: every line marked
  not playing, nothing said about what plays), a one-channel filter on each
  of two channels (with its delays and gain) and before the host starts,
  and none without a filter; then all of it again in a locale with a
  decimal comma, so a gain reads ×0.5 there too.
- `native.recent_files`: the windows' recent filter files (VST3-11) beside
  the log: newest first, no repeats, ten kept, paths with spaces and
  accents, no path with a line break, nothing left beside the list after
  it is replaced, a list with Windows line ends, Clear Recent Filters, and no list
  with the log turned off.
- `native.try_examples` (PLUG-45): the Try an Example lists the build
  generates, loaded as the window loads them: the entry each plays at each
  rate for one, two and six channels and for a mono input to stereo outputs
  (Reservoir on stereo only, and refused elsewhere), a refusal at 192 kHz,
  Identity's single sample of exactly 1 and Echo's exact taps, each whole
  list's saved size within the 64 MiB state limit (half of it for all but
  Reservoir), the menu table against the generator's `examples.json`, and
  the submenu's entries.
- `native.window_model`: what every system's window does (PLUG-34), from
  a typed report: the content for each status (tone, symbol, message,
  box, the fix's button with and without loading, no drop hint under the
  name (PLUG-44), the filter's facts, Audio and reference lines) and with no report; the
  Latency note; typed values (decimal comma, minus sign, a unit after the
  number, clamping, refusing text that is not a finite number); PLUG-93: the
  settings' edits (one host edit open at a time and closed before the host
  hears, typed text set, refused or dropped, a reset, a held Gain); Choose File…
  requests replaced, answered once and forgotten when the window closes;
  the recent files' entries without missing files; and reloading when files
  change only once a change has settled, not after `settle()`, and never
  for a deleted file. PLUG-52: the Gain slider's taper (its points, both
  ways, the ends and NaN), the collapsible message height (`message_height()`,
  PLUG-76), the reload note (`watch_note()`), each status word's help, the
  sliders' help, the warning tone for Mismatch, Silent (with the warning symbol, DIAG-40) and for Waiting for host or Active with a problem (Active then with the warning symbol, DIAG-39) and "No added delay"
  at 0 frames. PLUG-73: Choose Filter's and Show Log's tooltips for each
  system, Reload's title, the Gain mode rule and a file check that reloads only
  while the report, read again, still names the file. PLUG-51: a crossover's report gives the window a line for every
  output, in order, the unfed one included, in a comma locale too. PLUG-105:
  what both windows decide as Speakers or the problems area changes (no
  change for the same content; a window opening lays Speakers out and
  announces nothing; levels alone never lay the rows out again and wait
  while the rows are selected, then show; new outputs lay out even then;
  samples newly over full scale said once, not again nor when cleared; a new
  problem said, the same one or a notice not), the bar's tooltip naming
  Speakers or Outputs, the kind words, the fix's button and the workspace a
  window opens on. PLUG-55: the gain played copied
  as text and as a number, and
  the content and Latency checks again in a locale that writes a decimal
  comma. These three tests use the first German or French locale the
  system has (`tests/native/comma_locale.hpp`) and print which; GitHub's
  Linux runners have none, so there the checks run in the C locale and say
  so, and the macOS and Windows jobs test the comma.
- `native.state`: fixed version-1 wire fixture, the version-2 failed-load
  marker (and that every other state without settings is still written as
  version 1), a
  version-3 fixture with settings, its round trips with a filter and a
  failed load, default settings written as version 3 and round-tripped
  (PLUG-35) while a state without settings stays version 1 or 2, and
  out-of-range settings refused, the version-5 preset name (PLUG-53: a
  wire fixture, round trips with and without settings and a filter, a
  200-byte name, every older version still written without one, and
  unstorable names, nonzero padding, flag 8 before version 5 and cut-short
  names refused), state
  from a newer version told apart from damaged state, embedded configuration round trips, truncation, corrupt headers,
  invalid coefficients and bounded decoding. [Version 7](plugin-state-format.md#version-7)
  (EDGE-4, EDGE-20, EDGE-12) has its own cases: a wire fixture written word by
  word that uses every field, the names read from the start alone, the
  plug-ins' reader refusing a bank it cannot play as newer, every truncation refused and every
  changed bit refused or read back as itself, each rule of the slots and
  outputs broken in turn, every field at its ends and figures past them,
  impulses packed bit for bit (every 16-bit value, random 24-bit ones, and
  samples no integer holds) and the size limit with every name at its longest.
- `native.utilities`: little-endian byte order and bounds, exclusive binary file
  creation, Unicode paths, link/overwrite protection and competing creators.
- `native.presets`: the [preset containers](plugin-state-format.md#preset-files) without any SDK: base64
  against RFC 4648's vectors, the `.vstpreset` layout field by field, reading
  presets as hosts save them (extra chunks, lower-case class IDs, padding),
  version-1 states with any channel mask, every truncation and damaged chunk
  list, another plug-in's preset, AU keys and XML escaping, one LV2 plug-in URI
  per fixed layout, Turtle escaping, and the explained refusals (channel limits,
  layouts without an LV2 plug-in, unusable preset names), and the filter's
  name in a `.vstpreset` (PLUG-31): the `Cont` chunk's place, its identity
  after the state is decoded, names left out rather than stored badly, and
  damaged or truncated name chunks read as no name. PLUG-26's file reader,
  `read_vst3_preset_file()`, which `convolver-preset` and the plug-in
  windows share: a preset's state and kept name, another filter's name not
  kept, a missing file explained with a Fix, and a damaged file refused.
- `plugins.presets`: `convolver-preset` writes the 2→6 crossover fixture as all
  three formats in one run and reads each back without Convolver's code: the
  `.vstpreset` by its documented layout, the `.aupreset` with Python's
  `plistlib`, and the LV2 bundle's Turtle (also with `serdi`, a Turtle parser,
  when installed). All three must hold the same encoded state, which a separate
  version-1 and version-5 decoder checks against the fixture's WAV samples, routes, gains and
  delays, and the preset's own name (PLUG-53: `--name`, or the file's). It also converts a `.vstpreset` after its source files are deleted,
  and checks that refused requests write nothing, and that `--bank` writes the same two filters, or eight, in every format (EDGE-4), read by a version 7 decoder of the test's own. Each `.vstpreset` names its
  source file (not `--name`), each `.aupreset` names it under
  `convolver-filter-name`, a conversion keeps the filter and its name and
  takes the new preset's own name, and a name whose identity does not match
  the filter is dropped. A `--name` the state cannot hold is refused for
  every format with nothing written (PLUG-54), while a file name that long
  gives a preset without a name. PERF-41: each `.aupreset` and LV2
  `preset.ttl` must match, byte for byte, the form Python's `plistlib` and
  lilv write; a folder named `.vstpreset` is refused with advice; and a
  named pipe holding exactly the size limit is read and judged as a preset,
  while one holding more is refused without being read to its end.

- `export.equalizer_apo`: `convolver-equalizer-apo` exports the first-use
  examples and a configuration list, and a model of Equalizer APO 1.4.2 (written
  from its sources: line splitting, channel names, `Copy:` from the channels as
  they were before the line, created channels, `If:`/`Eval:`, `Preamp:`,
  `Delay:`, `Convolution:` and `Include:`; an IR at the wrong rate fails the
  model) runs the commands. The
  output must match the double-precision oracle within 1e-5 on devices with the
  filter's channels and with more (the extra ones silent); routes with gains and
  inversions, input and output delays, shared IRs, the choice between list
  entries (the largest that fits a larger device) and the export included from
  a `config.txt` are covered, and other sample rates and devices over 32
  channels must be silent. It also checks that existing folders and folder
  names too long for Equalizer APO are refused, that file names cannot add
  commands, and that failed exports leave nothing. See the
  [Equalizer APO export tests](#equalizer-apo-export-tests).

- `export.equalizer_apo.runtime` (Windows CI, or a Windows build configured
  with `CONVOLVER_EQUALIZER_APO_BENCHMARK` and `CONVOLVER_EQUALIZER_APO_CONFIG`
  on a computer whose devices do not use Equalizer APO):
  the same cases also run in Equalizer APO 1.4.2's `Benchmark.exe`, which
  applies a `config.txt` to a WAV file with Equalizer APO's own filter code.
  The output must match the oracle within half a 16-bit step (its rounding) plus 1e-5, because
  `Benchmark.exe` writes 16-bit files, and silence must be exactly zero. A real audio device and exclusive-mode
  bypass are checked by hand
  ([steps](host-testing.md#equalizer-apo-on-a-real-device)).

The optional [VST3 build](build.md#vst3) adds these tests: actual SDK-interface lifecycle
and audio tests, embedded preset generation/loading after deleting the source IR
(`vst3.preset`, with presets from `convolver-preset`, which also checks
that each holds its own name and the filter file's, and that the plug-in's
window shows the filter's name after `PresetFile::loadPreset`, PLUG-31 and
PLUG-53), `vst3.preset_format` (our
`.vstpreset` writer is byte-identical to Steinberg's `PresetFile::savePreset`,
with and without the filter's name, the SDK reads our presets, and we read
the SDK's, including controller and metadata chunks),
plus the SDK validator loading the built plug-in in its default and extensive
modes (the preset test requires I/O). `vst3.fft_symbols` inspects the plug-in
binary with `nm`/`readelf`, `otool` or `dumpbin` (on Windows found on PATH or,
failing that, in the newest Visual Studio through `vswhere`, CI-23): it must
export no FFTW symbols and, unless FFTW was chosen, import none (skipped where
no tool is found).
`identities` (in every build with the CLI, and in pre-commit) checks the
[identity registry](plugin-identities.md#changing-the-registry): each format's
rules, its frozen values, the installer files, and that no file keeps its own
copy of an identity. `vst3.identities` checks that the bundle's `moduleinfo.json` (and, on macOS,
`Info.plist`) carries the class IDs, vendor and bundle identifier from
[`plugins/identities.json`](../../plugins/identities.json), and that each VST3
speaker constant in the SDK is the same bit as its WAV channel-mask bit.
`vst3.moduleinfo_reader` runs the Windows installer's `moduleinfo.json`
reader (REL-31), the SDK's own parser, on files in the layouts
`moduleinfotool` and people write (trailing commas, one line, classes first,
JSON5 comments), on another product's, on missing, malformed and unreadable
versions and files, a lower-case class ID, through a folder outside the
ANSI code page, and, where
the build ran `moduleinfotool`, on the bundle's own file.
`vst3.install_probe` runs the Windows installer's check for files in use
(REL-55) on a bundle-like folder, missing paths and wrong command lines, and,
elsewhere than on Windows, on paths that cannot be examined; on
Windows it also holds a file as a reader does, sharing everything, and mapped
as a running program, holds a folder as a program working in it does, and
makes a file read-only, and checks which of these stop an upgrade.
On macOS, `vst3.signature` checks the bundle's ad-hoc seal. These cover preactivation tail
queries, a tail that ends exactly at the reported length (latency included),
input flagged silent that is still read, the Bypass parameter's text
conversions, automation offsets and failed state restore rollback.
`vst3.harness` runs the [PLUG-2 comparisons](plugin-testing.md#plug-in-comparisons).
Given `-DCONVOLVER_PLUGINVAL=/path/to/pluginval`, more tests load the bundle in
[pluginval](plugin-testing.md#pluginval), a host that does not share
the SDK's hosting code. None of these establishes compatibility in a particular
commercial DAW.

The `packaging.consumer.*` tests install and relocate the package
(`packaging.consumer.install`, a CTest fixture), then build and run external
core and I/O consumers and verify components and source-tree use with and
without a parent CTest setup, one consumer per test so CTest can run them in
parallel. REL-19: the installed consumers build from the installed headers
alone (`installed-core`, `installed-io`: none of the package's include
directories is in the source tree, and neither `convolver/host.hpp` nor
`convolver/advice.hpp` may be found). `stale-io` (IO-19)
requires that I/O files left by an earlier full installation do not satisfy a
core-only package's request for `io`. A case that asks for a missing component
(`missing-io`, `missing-component`, `stale-io`) ends once
configuration has refused it and checked a message naming that component,
since such a consumer defines nothing to build. `source-no-ctest` ends once
configuration has checked that Convolver enabled no tests and left
`BUILD_TESTING` undefined in a parent without CTest, since its build would
repeat `source-core`'s (CI-78); every other consumer is built
and its CTest run uses `--no-tests=error`, so losing `consumer.convolution`
fails the case (CI-65). A core-only configuration runs the native C++ tests and the package
consumers without Python or libsndfile. See [package tests](library.md#what-verifies-the-package).
Where the command-line tools are built, `packaging.consumer.installed-tools`
runs the installed `convolver -h`, `convolver-preset --version` and
`convolver-preset -h` and checks their output (IO-18).

`backend_equivalence.py` separately compares a pair of actual CLIs over 16 matrix/delay
cases, including odd block sizes and both latency modes. See
[measurements and reproduction commands](fft-backends.md). The
[18 October validation record](../review-2026-10/current-validation.md) preserves
results for its older baseline `5df874e`; it is not current validation evidence.
Consult the [native workflow](../../.github/workflows/regression.yml) and
[VST3 workflow](../../.github/workflows/vst3.yml) for the configured matrix; a workflow
file alone is not evidence that a job passed. The VST3 workflow also runs the
VST3 tests in a Debug build with ASan and UBSan and `vst3.adapter` under
ThreadSanitizer ([VST3 tests](plugin-testing.md#vst3-tests)). The [LV2](../../.github/workflows/lv2.yml)
workflow installs the newest
[format tools](build.md#supporting-libraries) and checks
them on LV2's example plug-ins, then builds Convolver's bundle and runs the
LV2 tests under ASan and UBSan, `lv2.adapter` under ThreadSanitizer, and
`lv2lint` on every plug-in ([LV2 tests](plugin-testing.md#lv2-tests)). The
[Audio Unit](../../.github/workflows/au.yml) workflow builds the AU component
against the newest AudioUnitSDK, runs its CTest tests and `auval -strict` on
it, and runs the AU tests again in a Debug build with ASan and UBSan and
`au.adapter` under ThreadSanitizer
([Audio Unit tests](plugin-testing.md#audio-unit-tests)). Not every job runs every CTest
entry: see [which configurations run which tests](ci.md#which-configurations-run-which-tests). These
workflows and the candidate workflow also run every Monday, so a new upstream
release of an SDK or tool is tested within a week even when Convolver has not
changed; each job's summary lists the versions it used.

## Equalizer APO export tests

`export.equalizer_apo` runs the exported commands through a model of Equalizer
APO written from its 1.4.2 sources (see [native tests](#native-production-tests)
for what it covers). On Windows CI the same cases also run in Equalizer APO
itself, as `export.equalizer_apo.runtime`. Equalizer APO's installer contains
`Benchmark.exe`, which applies the configuration named in the registry
(`ConfigPath` under `HKEY_LOCAL_MACHINE\SOFTWARE\EqualizerAPO`) to a WAV file
with Equalizer APO's own filter code, using the file's channel count as the
device's. The test has it process 480-frame blocks, the audio engine's 10 ms
period at 48 kHz. CI downloads Equalizer APO 1.4.2 (pinned by its SHA-256),
unpacks it without installing, points `ConfigPath` at an empty folder, and the
test writes `config.txt` there with an `Include:` of each export (one case
copies the export into that folder and uses the relative `Include:` line, as
installed). Every case passed in Equalizer APO 1.4.2 on 22 October 2026.

Running the fixtures there found one difference, in Equalizer APO rather than
in the export: the convolution in its x86 and x64 builds (1.4.2; not ARM64)
multiplies the spectrum four frequency bins at a time, so when a block of audio
is not a multiple of four frames, up to three bins just below half the sample
rate are missing from the output. With 10 ms blocks at 44.1 kHz (441 frames)
it would drop the bin at about 22 kHz. That is above hearing, so the export
does not work around it; the user guide mentions it under
[differences from the CLI](../use/equalizer-apo.md#differences-from-the-cli).

To run the runtime test yourself, use a Windows computer or virtual machine
**without** Equalizer APO installed on an audio device: the test replaces the
configuration in the folder `ConfigPath` names, which an installed Equalizer APO
would apply to everything the device plays. Unpack the installer with 7-Zip,
set `ConfigPath` to an empty folder (this needs administrator rights), and
configure with `-DCONVOLVER_EQUALIZER_APO_BENCHMARK=PATH\Benchmark.exe` and
`-DCONVOLVER_EQUALIZER_APO_CONFIG=FOLDER`. The test refuses to run when
`ConfigPath` names another folder or the folder holds a `config.txt` it did not
write, and it leaves a `config.txt` holding only its own comment line behind.

`Benchmark.exe` bypasses the Windows audio service, so CI does not check that
Equalizer APO is installed on the device, that Windows passes the device's rate
and channel count, or that exclusive mode bypasses it. Those are checked by
hand: see [host testing](host-testing.md#equalizer-apo-on-a-real-device).

## Configuration corpus cases

`compatibility.corpus` renders each case in
[`tests/compatibility/cases.json`](../../tests/compatibility/cases.json). The
[other programs](../use/other-programs.md#what-convolver-accepts) page lists the
features for users; these are the cases behind each row:

| Feature | Corpus cases |
| --- | --- |
| Sound file as the filter, diagonal channels | `wav-identity`, `wav-stereo-diagonal` |
| Header, delay lines, four-line paths (3.0 and later) | `cfg-identity` |
| Format before 3.0 (no delay lines), rejected | `pre-3.0-format` |
| `-0` inversion, fractional weights, repeated routes | `signed-zero-inversion`, `fractional-repeated-routes` |
| Cross-channel matrices, summed outputs | `cross-channel-mixing` |
| Selected IR channel | `ir-channel-select` |
| Delays, truncated to frames | `integer-frame-delays`, `truncated-delays`, `delay-float-precision` |
| Unequal IR lengths | `unequal-ir-lengths` |
| Hex channel mask | `hex-channel-mask` |
| `//` comments and blank lines | `comments-blank-lines` |
| UTF-8 BOM, CRLF line endings | `bom-crlf` |
| Relative paths beside the configuration | `relative-posix-parent`, `cwd-relative-filter` |
| `\` and mixed separators in relative paths | `relative-windows-separators`, `relative-mixed-separators` |
| UTF-8 names with spaces | `unicode-and-spaces` |
| Native absolute paths | `absolute-native-path` |
| Windows drive and UNC paths on macOS and Linux, rejected | `drive-letter-path`, `unc-path` |
| Lists: first entry matching rate and channels | `list-first-match`, `list-of-sound-files` |
| Lists naming lists | `nested-list-windows-separators` |
| Missing IR in an unselected list entry | `list-missing-unselected-asset` |

Use the `consumer-verified` corpus label only for cases that were run in the
named program. Before adding a named profile for another program, record its
specification or version, add fixtures for its documented differences, and
test them in that program.

## Historical tests: run with CMake/CTest

Requirements: CMake 3.20+, Python 3.8+, Clang/AppleClang with AddressSanitizer and
UndefinedBehaviorSanitizer, and a native macOS or Linux environment. No Python
third-party packages, old Windows SDKs, `homes.zip`, or network access are needed
to run these tests once the toolchain is installed.

From the repository root:

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=clang++ -DCONVOLVER_BUILD_NATIVE=OFF
ctest --test-dir build --output-on-failure --parallel 2
```

Alternatively, `cmake --build build --target check` runs the same suite.
Each C++ regression script compiles its own temporary harness during the test;
these extraction tests are separate from the native build targets. CMake checks
the compiler and sanitizer link support during configuration. CTest runs the
scripts using that selected compiler, overriding an inherited `CXX` variable.
Pass compiler options through the harnesses when changing them deliberately;
these scripts do not inherit arbitrary CMake build-type or compiler flags.

To run just the DSP tests or the documentation check:

```sh
ctest --test-dir build --output-on-failure -L dsp
ctest --test-dir build --output-on-failure -L docs
```

The direct runner remains available:

```sh
python3 tests/regression/run_all.py
```

It uses `clang++` by default; `CXX` may name a Clang executable (not a command
with flags). For documentation only, run
`python3 tests/regression/documentation_regressions.py`; no compiler is needed.

The native workflow's Linux Clang job (its `fftw` part) runs the CMake/CTest entry point; the
macOS job leaves it out, as the suites test only `historical/` (CI-86), so
only a local Mac build runs the harness's Xcode `SDKROOT` setting.
Adding a workflow file does not establish that its remote jobs have passed.

## Historical coverage

The tests below use the canonical `historical/` source tree. Earlier local
`tests/*.py` experiments aimed at a separate source snapshot are not the gate.

| Suite | What it establishes | Boundary |
| --- | --- | --- |
| Core | 444 checks against independent double time-domain convolution; partition padding, routing/delays, chunks/reset, complex arithmetic | Actual DSP bodies with portable DFT and platform/file stubs; not real FFTW |
| Host adapters | 44 debug/release cases covering narrow PCM, aliases, additive/double output, disconnected inputs, delay history and output delay across wrap | Actual extracted sample adapters; Boost conversion boundary substituted; not a loaded plug-in |
| Gain | Two unequal route-count cases | Extracted gain routines |
| Branch regressions | Route signs, list display, dither constants, bundled Ooura full/tail round trips | Serial Ooura arithmetic, not the full alternate-backend engine |
| Historical diagnostics | Eight stream-state cases | Extracted diagnostic clauses; the portable parser is fuzzed separately |
| Historical I/O | 32 debug/release cases plus legacy syntax/disabled-library checks | Actual wrapper/table code with mocked libsndfile; no codec or real file-descriptor integration |
| Pipe | 460 checks of arguments, partition selection, failures and EOF accounting | Actual entry point/helpers with stream/engine stubs |
| Pipe DSP | 100 end-of-stream cases against direct convolution | Actual convolution bodies with DFT adapter; not real stdin/codecs |
| Documentation | 99 archived file sizes/hashes, 18-page inventory, local links/fragments, saved audit consistency | Offline preservation check; does not re-fetch the live website or external URLs |

All eight C++ suites enable ASan and UBSan with sanitizer failures fatal.
Some extraction adapters repair old compiler syntax or replace platform
boundaries. These are useful regression checks for reviewed behaviour, not proof
that unmodified production translation units compile on a modern toolchain.

The documentation checker also exercises seven failure cases on temporary
fixtures: changed bytes, changed size, missing file, missing link target, missing
fragment, and escaping manifest/link paths. Original archived bytes remain
unchanged. The independently enumerated pages and saved manifest detect loss;
the live-site comparison is a dated provenance record, not a network CI test.

## Validation limits and release work

Every FFT backend must pass the same independent DFT and convolution references.
Agreement between two implementations is useful but cannot replace an oracle.
Statistical dither/shaping tests assess quantization separately from convolution.

Native tests do not establish a full build of the old Windows applications,
universal host compatibility or hard real-time deadlines. The historical
extraction tests also leave old full-width PCM32, nonzero noise shaping, CMD
tail handling and full host negotiation outside their coverage. Preserve these
limits when quoting a result. [TODO](../../TODO.md#documented-limitations) gathers
open validation gaps and intentional constraints. Tie LLVM, SDK and library
results to the revision actually tested; the October 2026 local dependency
versions are [archived](../archive/reviews/2026-11-08-testing-guide-evidence.md#local-dependency-versions-october-2026).

## Documentation checks

Run the pinned [pre-commit checks](../../CONTRIBUTING.md#lint-checks)
for C++ formatting, ShellCheck, Markdown, YAML, workflow and maintained local-link validation.
The `documentation` CTest entry checks the archived website's hashes and links;
it is not a check of all maintained Markdown. Run changed CLI/build examples
against the current program as well as checking links.

## Fuzz smoke tests and longer campaigns

[The fuzz guide](../../tests/fuzz/README.md) describes the six harnesses and corpus
replay. CI runs each libFuzzer target for 60 seconds on `main` and on pull
requests that change what the targets are built from
([when](ci.md#when-pull-requests-run-the-fuzz-targets)), and for 600 seconds each
Monday, with ASan/UBSan and resource bounds. The campaigns run side by side,
at most one per physical core, so each keeps a core to itself for its whole
budget; each log ends with the campaign's `Done N runs` count. The Linux
runner's 4 CPUs are 2 cores with 2 hardware threads each, so two campaigns
run at a time: the step took about 3 minutes for five targets, and
the weekly run about 30 (four at once
gave each campaign about half its executions; the
[27 October 2026 counts](../archive/reviews/2026-11-08-testing-guide-evidence.md#fuzz-campaigns-side-by-side-27-october-2026)
are archived). A manual workflow run defaults to
600 seconds per target; set its `seconds` input to `60` to reproduce the
smoke-test budget. The job stops after 45 minutes, so a hang does not run
for GitHub's six hours; a manual run keeps the six hours, since its `seconds`
input sets its length (CI-52). Keep crashes
as committed regression inputs after investigating them.

[`fuzz_campaigns.sh`](../../scripts/fuzz_campaigns.sh) is the scheduler: it
copies the seeds, starts the campaigns, waits whenever as many run as the
limit (`--jobs`; by default the physical cores that `lscpu` or, on macOS,
`sysctl` reports, else the CPU count, and it prints which), and then
prints each campaign's exit status and last log lines. The step fails if any
campaign fails, or if one leaves no status file because it was killed
before it could write one; a status file left by an earlier run in the same
output folder is removed first. It needs bash 4.3 or later (for `wait -n`).
[`scheduler_tests.py`](../../tests/fuzz/scheduler_tests.py) runs it with
stand-in fuzzers (shell scripts, nothing compiled) and checks a failing
campaign, a missing status file, a missing fuzzer and seed folder, the
default limit's sources, and that no more campaigns than the limit run at
once (CI-15); pre-commit runs it
when either file changes, so Lint runs it on every pull request.

The scheduler, and the overnight corpus merge below, set ASan's quarantine
(the freed memory ASan holds back to catch use after free) to 64 MB instead
of its default 256 MB. ASan counts only the bytes each freed block asked
for, so a full quarantine of small blocks costs far more: on 25 December
2026 the overnight `config_list` campaign stopped at the 512 MB limit on an
input that peaks at 53 MB on its own, and running that input over and over
settled at 469 MB with the default quarantine and 157 MB with 64 MB
(CI-137). Options in your own `ASAN_OPTIONS` come after it, so they win.

## Overnight fuzzing

The [overnight full CI](ci.md#overnight-full-ci) adds longer campaigns to
the 60-second smoke run (CI-109, jrp 15 December 2026): each target runs
for 900 seconds, two to a runner on three runners, so the step takes about
as long as one campaign. Each campaign starts from the corpus the last night
kept, as well as the seeds and the regression inputs, so coverage builds up
from night to night instead of starting again. After a pass,
[`fuzz_keep_corpus.sh`](../../scripts/fuzz_keep_corpus.sh) merges each
target's corpus with its own fuzzer (libFuzzer's `-merge=1`, the
campaigns' limits) into the smallest set that reaches the same coverage,
and bounds it at 8 MiB: when the set is larger, the largest inputs are
dropped until it fits, and the job warns. The kept corpus is a cache
saved only by runs on `main`, one for each pair of targets; a run elsewhere
starts from `main`'s and keeps nothing. A night whose campaign fails keeps
the corpus it started from, its findings and logs as the
`overnight-fuzz-findings-GROUP` artifact for 30 days, and lists in the job
summary the command that replays each finding from its input, which needs
nothing else. Before treating a timeout as a slow input, read its stack:
one whose top frames are in the harness's own file writing, as ROBUST-23's
were, is a stall of the runner, not a finding. Keep each finding as a
committed regression input once it is investigated. [`scheduler_tests.py`](../../tests/fuzz/scheduler_tests.py)
runs the merge and the bound with stand-in fuzzers.

## Overnight soaks

The [overnight full CI](ci.md#overnight-full-ci) runs the stress programs
for far longer than CTest does (CI-108, jrp 15 December 2026), each in a
Linux Debug build with Clang and the backend the Linux and Windows plug-ins
ship with (PFFFT, which the job names: `AUTO` is FFTW in a build without a
plug-in), with a new seed each night: the run's ID, modulo 2^32. The job
summary gives the seed and the commands that replay it, and the step runs
every command even after one fails.

| Job | Commands | About |
| --- | --- | --- |
| Engine (ASan and UBSan) | `convolver_engine_stress --trials 60 --longest 400000`, then `--soak 180` | About 3 minutes of trials and 5.5 of soak (trial run, 15 December 2026) |
| Filter changes while playing (ASan and UBSan) | `convolver_transition_stress --seconds 900` | 15 minutes |
| Filter changes while playing (ThreadSanitizer) | `convolver_playing_processor_tests`, `convolver_host_settling_tests`, then `convolver_transition_stress --seconds 900` | 15 minutes |

No other native job uses ThreadSanitizer, which sees races between the
control and audio threads that the other sanitizers cannot. Its runtime
defines `operator new` itself, so under it
[`audio_thread_allocation.hpp`](../../tests/native/audio_thread_allocation.hpp)
leaves the allocation check to the other builds.

## Plug-in candidate checks

The read-only candidate workflow builds native preview archives for
[each platform](releasing.md#candidates). It checks runtime dependency closure,
source inventories, final ZIP relocation, the packaged guide's executable
examples (`convolver`, `convolver-preset` and `convolver-equalizer-apo` from a
relocated copy, never replacing existing outputs), a render of each packaged
first-use example by the packaged `convolver` that `--compare` must match with
its `expected.wav`, the [host smoke test](host-testing.md#smoke-test-for-a-release)'s
audible list validated and rendered at 48 and 96 kHz against separate
renders of the echo and repeat filters respectively, and the six peaks from
the 48 kHz transient clip through the crossover in `formats.txt` (within
0.1 dB of the reference levels, including the two quieter tweeters).
It also checks the shipped first-use presets against the converter's
output, the VST trademark materials (Steinberg's logo file, the block in each
packaged guide that mentions VST, the VST3 bundle's `NOTICE.txt`), and real
SDK validation. The macOS candidates also build and package the Audio Unit:
`package_smoke.py` runs `au.bundle`'s checks on the packaged component, and
`macos_installer.py` installs the `.pkg` on the runner, compares every
installed file with the ZIP, verifies both installed bundles' signatures,
runs `auval -strict` on the installed component, checks that an
installation for all users moves the runner account's own copies to its Trash
and removes its own tools with nothing left behind (REL-30), and uninstalls it
([what a package holds](releasing.md#what-a-package-holds)). The Linux
candidate also builds the LV2 plug-in against the lv2 headers in the
archive, runs the `lv2.*` tests with the runner's lilv, and
`package_smoke.py` loads the packaged LV2 library and checks that its plug-ins
are those its Turtle files list, each declaring the package's version once
([`lv2_bundle.py`](../../tests/release/lv2_bundle.py)). The programs in
`tests/release/` that check a package with `assert` stop at once when Python
runs with `-O` or `PYTHONOPTIMIZE`, which would leave those checks out
([`needs_assertions.py`](../../tests/release/needs_assertions.py), REL-66).
Windows also compiles a fixture installer and exercises
changed-directory upgrades, locked-file uninstall recovery, the replacement
of a copied bundle, and the move of an older per-user copy, whole, out of
the hosts' way, while a newer one, another product's, one that also serves
the other architecture and one of unknown version stay (REL-30). The Linux
candidate is built with networking disabled (a network namespace with only
its own loopback, which the stream tests use), from the archive alone, with
CMake's default generator (Unix Makefiles); the
[earlier build](../archive/reviews/2026-11-08-testing-guide-evidence.md#how-the-candidates-were-built-before-november-2026)
is archived. The macOS candidates use Ninja and Windows Visual Studio
(CI-10). Both macOS candidates build on macOS 26 runners (`macos-26` for
arm64, `macos-26-intel` for x86-64) with the newest Xcode there
([compilers and CI machines](build.md#compilers-and-ci-machines), CI-43)
and a macOS 15 deployment target. The draft release's clean-machine jobs install
each package on macOS 15 on its own architecture. `verify_artifact.py` fails
a binary whose `minos` is newer than 15.0, but it cannot see a newer macOS
API used without an availability check. See the
[qualification record](releasing.md) for external gates.

When a package is due, the candidate workflow's `scope` job runs the release scripts' contract tests: every
`tests/release/*_tests.py`, found by
`python -m unittest discover -s tests/release -p '*_tests.py'` (CI-64), so a
new file matching that pattern runs without a change to the workflow, and a
run that finds no test fails. CTest, in a build with
`CONVOLVER_BUILD_TESTS` and `CONVOLVER_PACKAGE_PLUGINS`, runs only seven of
these modules, as the tests `release.manifest`, `release.source` and five
more; to run every module as CI does, run the same command from the
repository root:

```sh
python3 -m unittest discover -s tests/release -p '*_tests.py'
```

The same job then assembles the corresponding source from a
clean checkout on Linux with `build_sources.py --latest`, and each candidate
checks that archive against its own manifest and the dependency archives it
builds against their records (no candidate builds FFTW, so only `build_sources.py`
itself checks that archive). `tests/release/source_tests.py` covers what those
runs cannot reach (REL-18): the archive holds only the committed tree, with
the line endings `.gitattributes` sets whatever the local Git settings; a
release policy or `VERSION` that differs from the commit is refused; and with
`--lock` the archive holds exactly the recorded releases. `fetch_nsis.py` has
no test of its own, because no failure of it can lead to an installer:
`resolve_tests.py` checks which NSIS release it picks; NSIS publishes no
checksum, so the first download is trusted and a later change to the cached
copy is refused (`resolve_tests.py`); `source_tests.py` checks its ZIP
extraction; the script itself exits when the archive has no
`makensis.exe`; and `candidate.py` refuses an NSIS that is not NSIS 3 (from
`makensis /VERSION`) before it makes the installer.

Local macOS builds may use `CONVOLVER_VST3_RUNTIME_VALIDATION=OFF` when system
policy rejects ad-hoc code. These runs retain signature-integrity and standalone
adapter checks but omit all dynamic SDK bundle loading; they are not release
qualification. Never bypass system security to turn those checks green.

### Draft release rehearsal

The "Draft preview release" workflow ([`publish.yml`](../../.github/workflows/publish.yml),
REL-8) rehearses changes to the publication workflow, policy, evidence and
release checks. Its `pull_request.paths` list names the triggering files. It takes the newest
passed candidate run started by hand on a `vX.Y.Z` tag, downloads its
`complete-preview-candidate`, checks it against the tag
(`prepare_release.py`), runs every platform's files on clean machines
(REL-9 and REL-11, [publishing](releasing.md#publishing-an-unsigned-preview)) and shows
the release notes in the run's summary. A missing or unsuccessful latest tag CI
run produces a warning in a pull request rehearsal so the package checks can
continue. An error reading workflow history fails the job. A manual publication
run requires all six latest tag CI results to pass before it can create a draft.
The rehearsal also runs
the production checks on the same candidate (REL-1,
[production gates](releasing.md#production-gates)) and lists every gate not
yet met, with the production notes; it runs too when the release policy or
an evidence file changes.
`tests/release/prepare_release_tests.py`, `gate_tests.py`,
`evidence_tests.py` (the drafted evidence, REL-47) and
`clean_machine_tests.py`, in the
candidate workflow's contract checks, cover the refusals on a made-up
candidate, and `candidate_tests.py` that the package phase takes only its
own build phase's work. In the dry run the clean-machine jobs use the pull request's
scripts on the files an earlier tag built; jrp's run uses the tag's own. Only
jrp's manual run from `main` creates a draft
([publishing](releasing.md#publishing-an-unsigned-preview)).
