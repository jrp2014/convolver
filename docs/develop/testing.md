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
[plug-in comparisons](#plug-in-comparisons-plug-2),
[lifecycle sequences](#lifecycle-sequences-plug-7),
[load timing](#load-timing-perf-9),
[historical tests](#historical-tests-run-with-cmakectest) and
[their coverage](#historical-coverage), [limits](#validation-limits-and-release-work),
[documentation checks](#documentation-checks), [fuzzing](#fuzz-smoke-tests-and-longer-campaigns),
[evidence from failed CI runs](#evidence-from-failed-ci-runs),
[intermittent failures](#intermittent-failures) and
[when CI runs](#ci-triggers).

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
`native.host`, `native.host_settings`, `native.host_settling`,
`native.playing_processor`,
`native.host_report`,
`native.denormals`, `native.io`, `native.utilities`, `native.filter_file`,
`vst3.adapter` and `au.adapter` use it. The lifecycle tests and
`lv2.adapter` count their failed sequences themselves; the other programs
still stop at their first failure, which goes when one is next split into
cases.

- `native.fft`: independent direct DFT, canonical spectrum layout, DC/Nyquist,
  forward/inverse normalization and padded lengths.
- `native.pffft_allocation` (PFFFT builds): fails each of PFFFT's
  allocations in turn while a transform is prepared, through a copy of PFFFT
  whose `malloc` the test controls, and checks that each throws
  `std::bad_alloc` and none crashes.
- `native.engine`: independent double time-domain oracle, real FFT backend, seeded
  matrix routing/delays, awkward blocks and IR lengths, normalization, exact
  latency/tail, chunk invariance, reset, multiple instances, invalid spans,
  nonfinite data and a C++ heap-allocation guard during processing/reset.
  Resets at five points of the history ring's cycle, at B = 1, 5, 64, 255 and
  257 with callback sizes unrelated to B, must match the oracle and a fresh
  engine bit for bit, which fails if a reset leaves stale history in use
  (PERF-5). The
  oracle cases run with the processing kernels the CPU selects (AVX2+FMA on
  most x86-64 machines) and again with the baseline set. A separate case checks
  each set's multiply-accumulate against the standard floating-point error bound
  of a double-precision sum, requires the layout functions to agree bit for bit,
  and requires a whole engine's output with the two sets to differ by at most
  1e-6 of its peak (PERF-4).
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
  hundreds of thousands of taps. Random latencies (0 to 20000, including
  every Latency choice and both sides of the planned limit), routing, delays,
  filter lengths at and beside block boundaries, and host callback patterns
  from 1 to 16384 frames; each trial also requires two callback patterns to
  give identical samples after a reset part-way through, and a reset engine
  to be silent. CTest runs 12 trials up to 40,000 taps;
  `convolver_engine_stress --trials N --seed S --longest TAPS` runs more.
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
  input (IO-10).
- `native.inspection`: the inspection API's selection traversal, located and
  chained diagnostics, syntax-only null fields, all-entry validation after
  failures, raw filters (including AU files named `.raw` and `.pcm`, read
  through their header, and a named pipe called `.raw` that syntax-only
  inspection must not open), and agreement of `analyze_configuration` with Engine latency/tail at
  odd block sizes; it also checks that inspection changes no FFTW wisdom and
  creates no files.
- `native.inspection_cli`: `--inspect`/`--validate` modes, exit codes 0/1/2,
  rejected render options, deterministic JSON, escaping of quotes, backslashes,
  tabs and Unicode in names, invalid UTF-8 filenames on Linux, the
  `portable-paths` profile with `--warnings-as-errors`, and diagnosis of every
  bundled historical sample in `historical/configs/`.
- `native.compare_cli`: `--compare` matches the CLI's float and dithered
  16-bit renders of the stereo example, a dithered 16-bit render of the
  quieter crossover and a longer silent tail; explains a render 256 frames
  late, one 10 frames early, one both late and short, a missing tail, empty
  and silent output, a -6 dB level and reversed polarity; finds swapped
  channels different with no simpler cause; refuses another rate or channel
  count; exit codes 0/1/2.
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
  (x86-64, and AArch64 except with MSVC) and matches its normal part. Speed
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
  1e-5 (times the peak for a file louder than full scale), and identical when
  the compiler and its version, configuration, flags, FFT backend and CPU
  kernels match the capture's. It also fails if a retained file changed.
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
  gives none.
- `native.limits`: every resource limit accepted at its value and rejected just
  beyond it, using the production constants: 1 MiB per text file, 16 nesting
  levels, 4096 list visits, 16 MiB of configuration text per resolution (shared
  sublists counted per read), 16 Mi frames per delay and 64 Mi delay frames in
  total, 64 Mi decoded IR samples (an oversized file is rejected from its header
  without decoding; a file named by two paths counts twice, although it is
  decoded once), 256 diagnostics plus a truncation marker, and 64 MiB of host
  state.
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
  `fuzz.replay.ir_file`: every committed [fuzz seed and regression input](../../tests/fuzz/README.md)
  run once through its harness on every compiler, without libFuzzer.
- `native.fft_planning`: measured/patient planning, saved wisdom reused in fresh
  CLI processes against direct convolution, missing-plan failure before output
  creation, malformed/oversized caches, Unicode filenames and source protection;
  Accelerate rejects FFTW-only options. FFT and engine oracle suites also exercise
  measured/patient plans and cached matrix processing with FFTW. These FFTW
  checks run only in FFTW builds. Since the default on macOS is Accelerate
  (FFT-3), the native macOS CI job selects FFTW for its main build, and a second
  build there checks the default: it must choose Accelerate without FFTW.

- `native.host`: planar/in-place float and double buffers, invalid samples,
  bypass/reset, concurrent and queued filter replacements, with a callback heap guard;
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
  filter. A live replacement and a reset, at B = 257, 255 and
  64 with callbacks of 1, 64, 100 and 1000 frames, are compared with the
  oracle of the input from that moment on (PERF-5).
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
  unequal counts; and the log's settings words, also in a locale that
  writes a decimal comma (PLUG-55).
  The audio thread is checked for allocation throughout.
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
- `native.host_report`: the editor report (PLUG-9), one case per state a
  window shows (no filter, before and after the host starts; Gain −20 dB
  with no filter; a stereo filter on a mono track; a wrong rate; a failed
  first load at Mix 50%; a refused replacement; playing; not checked yet; a
  fault; a fault and a refused replacement with bypass on, PLUG-39 step 4,
  for equal and unequal channel counts and before the host starts; a fault
  once the host has stopped, with bypass off),
  checking the status, the explanation's wording and what it must
  not say, the plain text, and that each case's report reads back equal
  through the transport codec (PLUG-39 step 5); the Audio facts in order with
  their values, notes and help (a refused rate and a mono track's channels
  marked as problems, the Routing of a filter that is not playing, what is
  known before the host starts, one Host line when the host suits the
  filter, Ring-out only where it differs from Length), the Worst-case peak and the Gain that rules
  out clipping (the same at any Mix above 0; nothing clips at Mix 0), the message's parts and
  the window's action for each kind (DIAG-2: choose filter only where the window chooses
  files, none for a preparation failure, Copy Diagnostics for a processing failure, other
  faults in its note), the filter's name and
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
  PLUG-52: a long reverb's Worst-case peak note (rarely reached by music,
  naming Gain mode Estimated and its figure once found), refused files
  named by their name in every part of the message with the path only in
  the reference lines, Host block size as a reference line, and Audio
  ending with Worst-case peak. PLUG-51 (`output_routes`): a reference line
  for every output, in order, for a 2-in, 6-out crossover (input and output
  delays, inverted and half-gain routes, a summed subwoofer path, an
  output nothing feeds, silent in bypass too), a 3-in, 3-out matrix with
  crossfeed (two paths to one output, and an unfed output where its own
  input plays as Mix's dry share and in bypass; with an output delay, the
  two paths bracketed), a filter that does not play (the host could not
  start it, or kept for other channels or another rate: every line marked
  not playing, nothing said about what plays), a one-channel filter on each
  of two channels (with its delays and gain) and before the host starts,
  and none without a filter; then all of it again in a locale with a
  decimal comma, so a gain reads ×0.5 there too.
- `native.recent_files`: the windows' recent filter files (VST3-11) beside
  the log: newest first, no repeats, ten kept, paths with spaces and
  accents, no path with a line break, nothing left beside the list after
  it is replaced, a list with Windows line ends, Clear Recent, and no list
  with the log turned off.
- `native.window_model`: what every system's window does (PLUG-34), from
  a typed report: the content for each status (tone, symbol, message,
  box, the fix's button with and without loading, no drop hint under the
  name (PLUG-44), the filter's facts, Audio and reference lines) and with no report; the
  Latency note; typed values (decimal comma, minus sign, a unit after the
  number, clamping, refusing text that is not a finite number); Choose File…
  requests replaced, answered once and forgotten when the window closes;
  the recent files' entries without missing files; and reloading when files
  change only once a change has settled, not after `settle()`, and never
  for a deleted file. PLUG-52: the Gain slider's taper (its points, both
  ways, the ends and NaN), the collapsible message height (`message_height()`,
  PLUG-76), the reload note (`watch_note()`), each status word's help, the
  sliders' help, the warning tone for Waiting with a problem and "No added delay"
  at 0 frames. PLUG-73: Choose Filter's and Show Log's tooltips for each
  system, Reload's title, the Gain mode rule and a file check that reloads only
  while the report, read again, still names the file. PLUG-51: a crossover's report gives the window a line for every
  output, in order, the unfed one included, in a comma locale too. PLUG-55: the gain played copied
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
  invalid coefficients and bounded decoding.
- `native.utilities`: little-endian byte order and bounds, exclusive binary file
  creation, Unicode paths, link/overwrite protection and competing creators.
- `native.presets`: the [preset containers](plugin-contract.md#preset-files) without any SDK: base64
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
  and checks that refused requests write nothing. Each `.vstpreset` names its
  source file (not `--name`), each `.aupreset` names it under
  `convolver-filter-name`, a conversion keeps the filter and its name and
  takes the new preset's own name, and a name whose identity does not match
  the filter is dropped. A `--name` the state cannot hold is refused for
  every format with nothing written (PLUG-54), while a file name that long
  gives a preset without a name.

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
On macOS, `vst3.signature` checks the bundle's ad-hoc seal. These cover preactivation tail
queries, a tail that ends exactly at the reported length (latency included),
input flagged silent that is still read, the Bypass parameter's text
conversions, automation offsets and failed state restore rollback.
`vst3.harness` runs the [PLUG-2 comparisons](#plug-in-comparisons-plug-2).
Given `-DCONVOLVER_PLUGINVAL=/path/to/pluginval`, two more load the bundle in
[pluginval](#pluginval), a host that does not share
the SDK's hosting code. None of these establishes compatibility in a particular
commercial DAW.

The `packaging.consumer.*` tests install and relocate the package
(`packaging.consumer.install`, a CTest fixture), then build and run external
core and I/O consumers and verify components and source-tree use with and
without a parent CTest setup, one consumer per test so CTest can run them in
parallel. REL-19: the installed consumers build from the installed headers
alone (`installed-core`, `installed-io`: none of the package's include
directories is in the source tree, and neither `convolver/host.hpp` nor
`convolver/advice.hpp` may be found), and `missing-host` requires that asking for the `host` component
fails with a message saying it is no longer installed. `stale-io` (IO-19)
requires that I/O files left by an earlier full installation do not satisfy a
core-only package's request for `io`. A case that asks for a missing component
(`missing-host`, `missing-io`, `missing-component`, `stale-io`) ends once
configuration has refused it and checked a message naming that component,
since such a consumer defines nothing to build; every other consumer is built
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
ThreadSanitizer ([VST3 tests](#vst3-tests)). The [LV2](../../.github/workflows/lv2.yml)
workflow installs the newest
[format tools](build.md#supporting-libraries) and checks
them on LV2's example plug-ins, then builds Convolver's bundle and runs the
LV2 tests under ASan and UBSan, `lv2.adapter` under ThreadSanitizer, and
`lv2lint` on every plug-in ([LV2 tests](#lv2-tests)). The
[Audio Unit](../../.github/workflows/au.yml) workflow builds the AU component
against the newest AudioUnitSDK, runs its CTest tests and `auval -strict` on
it, and runs the AU tests again in a Debug build with ASan and UBSan and
`au.adapter` under ThreadSanitizer
([Audio Unit tests](#audio-unit-tests)). Not every job runs every CTest
entry: see [which configurations run which tests](#which-configurations-run-which-tests). These
workflows and the candidate workflow also run every Monday, so a new upstream
release of an SDK or tool is tested within a week even when Convolver has not
changed; each job's summary lists the versions it used.

## Plug-in comparisons (PLUG-2)

Every plug-in adapter is held to the same rules by one harness,
[`tests/plugins/harness.hpp`](../../tests/plugins/harness.hpp). Each format's test
implements its small `Adapter` interface by driving the format's own host API
(VST3 in [`tests/vst3/harness_tests.cpp`](../../tests/vst3/harness_tests.cpp), LV2 hosted
by lilv in [`tests/lv2/harness_tests.cpp`](../../tests/lv2/harness_tests.cpp));
the harness owns the cases and the criteria.

**Fixtures.** The [first-use examples](../../examples/first-use/README.md) are the
shared fixtures: a mono IR file, a stereo `.cfg` with cross-feed, a fractional
route gain and an output delay, and a 2→6 crossover with level trims and
delays. Every route has a different response, so a swapped channel fails.
[`tests/plugins/fixtures.py`](../../tests/plugins/fixtures.py) writes them from
integer arithmetic and a seeded generator, and holds the Python WAV, noise and
oracle helpers that the pluginval acceptance test and the release example
generator also use.

- `examples.fixtures`: the committed fixtures are byte for byte what the
  generator writes. After changing the generator, regenerate them with
  `python3 tests/plugins/fixtures.py write examples/first-use`.
- `examples.first_use`: runs the commands marked `<!-- first-use-example -->` in
  the README, the examples README and
  [your first filter](../use/first-filter.md) exactly as written, with the CLI just
  built, and compares every render with the fixture's `expected.wav` (the
  oracle) within 1e-5. Every fixture must have a documented render. The renders
  stay in `BUILD/first-use/` as the CLI reference for the adapters.

**Two references.** The independent double-precision oracle
([`tests/native/oracle.hpp`](../../tests/native/oracle.hpp), shared with
`native.engine`) is the authority: at most 1e-5 absolute. The CLI render shows
that the adapter is wired to the engine as the CLI is: a fresh instance must
reproduce it exactly, sample for sample, once the 256-frame latency is allowed
for. Both run the same engine, so the CLI alone could hide a shared defect.

**Cases**, for each fixture (case names as printed, for example
`bypass[crossover]`):

| Case | Requirement |
| --- | --- |
| `initial` | A filter loaded before activation: latency exactly 256, the exact tail, oracle and CLI agreement from the first frame; blocks of 1, 61, 300 and the host maximum (1024), each with separate and shared (in-place) buffers, and a variable block pattern |
| `restore-after-activation` | A filter loaded after activation but before audio is installed directly, without a crossfade |
| `restore-before-setup` | State restored before the host negotiates rate and layout (VST3, AU) is installed directly at activation; skipped for formats that always know their configuration first (LV2) |
| `restore-before-setup-mismatch` | Well-formed state for another rate, restored before setup, is kept as the saved state; activation plays exact silence; correcting the rate brings the filter back |
| `live-replacement` | A replacement starts with fresh history; the old filter plays on for 256 frames, then a 5.33 ms linear crossfade (256 frames at 48 kHz, the fixtures' rate); two loads before the next callback coalesce to the newest |
| `tail-after-replacement` | Replacing long with short keeps reporting the long tail; reactivation reports the short tail exactly and plays the short filter afresh; replacing short with long raises it again |
| `same-filter-restore` | During playback, state holding the filter already playing (made 2000 frames longer, so the tail outlasts the crossfade) is restored after the input stops: the tail rings on as if nothing arrived, at the same latency ([scope of each change](plugin-contract.md#scope-of-each-change)); after a reset, the same filter arriving again plays silence. A known deviation in every format from 12 to 13 November 2026, until PLUG-38 |
| `same-filter-new-latency` | During playback, state holding the filter already playing (lengthened as above) with Latency 256 and Gain −6 dB builds a new processor, as the Latency row of the [scope of each change](plugin-contract.md#scope-of-each-change) says: the host is told 256 frames at once, the tail is the filter's, and from the next frame the filter plays at the new latency and the state's Gain with fresh history, nothing of the earlier audio or its tail (PLUG-39 step 0). Skipped where restored settings are not applied within the restore: the Audio Unit applies a restored Latency later, on its own queue (`au.adapter`'s `latency_parameter` checks the reported latency and the delay for this case), and LV2's host sets its ports |
| `failed-replacement` | A filter at the wrong rate, input count or output count is rejected while active; the running filter plays on uninterrupted and stays the saved state |
| `failed-replacement-inactive` | The same while inactive: rejected at once, and reactivation plays the last valid filter |
| `failed-initial-load` | A first filter that cannot be used is rejected, nothing is saved, and the instance plays exact silence, never its input; a valid filter loads afterwards. VST3 and the Audio Unit keep a wrong-rate first filter instead (PLUG-42: nothing plays that a refusal would protect), save it as the filter, and play the same silence |
| `empty-instance` | Nothing loaded: identity for equal counts, exact silence for unequal counts |
| `bypass` | A 1.33 ms ramp (64 frames at 48 kHz) to the input delayed by 256 frames (input *c* to output *c*), and back. With unequal counts the ramp goes to silence on every output instead |
| `reset` | Exact silence after a reset, then the filter plays as if fresh |
| `silence-flags` | Input flagged silent does not cut the tail short; outputs flagged silent are silent |
| `nonfinite-input` | NaN and infinite input samples count as silence; output stays finite |

Every render continues two blocks past the end of the filter tail, where the
output must be within tolerance of zero.

These follow the [shared adapter contract](plugin-contract.md).
A format that does not yet meet part of it lists those cases as **known
deviations**, each with the text its failure must contain and the TODO item
that fixes it. The run prints them and still passes, but a listed case that
fails in any other way, or starts passing, fails the run, so the list can
neither hide a new defect nor go stale. A listed case stops at its first
failure, so its later checks run only once it is fixed. No format lists
any now: PLUG-38 removed the last, `same-filter-restore` for each format's
three fixtures (listed from 12 to 13 November 2026), and VST3's earlier 13
were removed by [VST3-7](../../TODO.md#done). Its driver
counts an instance as configured once it has been activated with the setup,
because a VST3 host commits to its rate and buses at activation (JUCE-based
hosts call `setupProcessing` with placeholder values before restoring state).
The harness prints the worst error against the oracle; 1.8e-7 with Ooura on
Linux on 22 October 2026.

LV2 lists none either. Its two restore-before-setup cases are skipped (LV2
knows its rate and channels from instantiation), and the tail checks are
skipped because LV2 core cannot report a tail: its driver's
`Adapter::reports_tail()` returns false, and every other check of those cases,
the audio included, still runs. LV2 has no separate reset, so the driver's
reset is deactivate and activate, and it reads the latency port after a
zero-frame `run()`, as hosts do before audio. [LV2 tests](#lv2-tests)
lists its other tests.

`au.harness` (macOS, `CONVOLVER_BUILD_AU=ON`) drives the Audio Unit through the
Audio Unit API with the unit registered in the test process; it loads filters
as `.aupreset` dictionaries, converts latency and tail from seconds, and lists
no known deviations.

`vst3.harness`, `lv2.harness` and `au.harness` need their plug-in builds, the
CLI and the native targets; CTest runs `examples.first_use` first. A new format adds a driver beside its other tests
and a CTest entry with `FIXTURES_REQUIRED first_use_renders`, as in
[`plugins/vst3/CMakeLists.txt`](../../plugins/vst3/CMakeLists.txt). Status ports
and host error messages are format-specific; LV2 and AU check them in their
own tests.

## Lifecycle sequences (PLUG-7)

A host does many things to an instance in turn: it loads filters, plays,
resets, bypasses, stops and starts it, changes the rate or the channels, saves
and reopens the session. Each is tested on its own above; the defects found in
jrp's reviews of 0.4.19 and 0.4.30 came from combinations. The runner in
[`tests/plugins/lifecycle.hpp`](../../tests/plugins/lifecycle.hpp) holds a small
reference model of the [shared adapter contract](plugin-contract.md): plain
data and one function per operation, each rule citing the contract clause or
the format's specification it comes from, never the implementation.

**Sequences.** Each format's driver says which operations it supports. The
runner enumerates every allowed sequence up to a length after each start:
a negotiated empty instance, one already playing filter A, and one created
before the host negotiated anything (LV2, which fixes the rate and channels at
instantiation, starts instead with filter A's file queued for the worker).
Then it runs fixed sequences (the defects found so far) and eight seeded
sequences of 40 operations. Every
sequence starts on a new instance.

**Checks.** After the last operation of an enumerated sequence, and after every
operation of a fixed or seeded one, it compares with the model:

- the saved filter, the "load failed" flag and (VST3) the saved bypass;
- the failure record: its kind, its request number and whether it is silent;
- LV2's saved filter path and status port;
- the Gain and Latency the instance would save (VST3's state, the Audio
  Unit's parameters) and the latency it reports to the host, which is the
  one that plays, or the chosen one while inactive (PLUG-39 step 0);
- what is audible. A burst of noise must come out as the double-precision
  oracle of the filter the model says plays, at the model's Gain and
  Latency, or as the dry input delayed by the latency, or as exact silence.
  After a new Latency while active the model does not describe the new
  processor's first frames, so it listens once they have settled. With no
  audio since the last activation or reset, the filter must play from the
  first frame (direct installation); otherwise silence is played first until
  every ramp and crossfade is over. Every prefix of an enumerated sequence is
  enumerated too, so this covers the audible filter after every operation
  without listening in between, which would change the sequence;
- that no audio-thread call allocates, frees or locks: each callback, and since PLUG-39 step 0 also the
  audio-thread calls each operation makes outside them (a VST3 callback
  with only parameter changes, `setProcessing`, LV2's `run()` that
  delivers a chosen file). The guard counts `operator new` and `delete`
  (aligned forms included) and, on Linux, `pthread_mutex_lock`.
  [`tests/plugins/audio_guard.hpp`](../../tests/plugins/audio_guard.hpp)
  replaces them in the test executable and checks at start that it sees
  allocations and locks, including the LV2 plug-in library's own (linked
  with `ENABLE_EXPORTS`). It does not see `malloc`, `fftwf_malloc`, try-locks
  or read-write locks.

**Running out of memory.** As `native.host` does for `HostFilter` alone
(`allocation_failures`), fixed sequences load filter B with the plug-in's
allocations failing from the first onwards, then from the second, and so on
until it loads (`state-B-starved`), and again with only one allocation failing
each time (`state-B-shortage`). After each failed attempt the saved filter
must be unchanged and, while active, what plays must still be what the model
expects. `state-malformed-starved` (ROBUST-3) restores malformed state with
the allocations failing from each one in turn until the failure is recorded:
an empty active instance must play silence from the attempt that records it,
which caught LV2 playing the input and VST3 letting an exception escape when
memory ran out just after the record. Only allocations made during the plug-in's own call fail: for Audio
Units that call goes through the Audio Unit SDK's dispatch, whose C++
allocations fail too, while Core Foundation's never do (they do not go
through `operator new`).
These are fixed sequences only, at the start of a session, as a replacement,
while inactive and before the host is configured, because each one restores
the state some fifty times.

**Settings.** `gain` toggles Gain between 0 and −6 dB while active, as host
automation does; `latency` toggles Latency between 0 and 64 frames, at any
time; `state-A-settings` restores filter A with Gain −12 dB and Latency 128
frames in the state. Accepted VST3 state sets the settings it holds, or the
defaults when it holds none; in the other formats a restore leaves them as
the host set them, and a reopen brings them back in every format. The host
layer's driver and VST3 take all three operations. LV2 and the Audio Unit
take `gain` only: both apply a new Latency on queues of their own (LV2's
worker, the Audio Unit's Latency queue), which the model does not follow, so
their Latency is covered by `lv2.adapter` (`settings_ports`) and
`au.adapter` (`latency_parameter`, which also restores the playing filter
with another Latency). Output ports are read after one refresh per check,
LV2's two `run()` calls of no frames while active, so that reading the
status and the latency adds no processing to the sequence. VST3's saved
settings are read from the state the check has already saved.

A failure prints the sequence, for example
`start state-A play state-empty file-refused listen`, and the check that
failed; `lifecycle::parse` turns it into a fixed regression.

| Test | Driver | Operations beyond loading state, playing, bypass, reset, stop, start and reopen |
| --- | --- | --- |
| `native.host_lifecycle` | `HostFilter` and `HostProcessor` with only what the contract asks of an adapter ([`host_lifecycle_tests.cpp`](../../tests/native/host_lifecycle_tests.cpp)) | Rate and layout changes, negotiation after restoring, Gain and Latency |
| `vst3.lifecycle` | The processor through its SDK interfaces ([`lifecycle_tests.cpp`](../../tests/vst3/lifecycle_tests.cpp)) | The same, bypass and the settings saved with the state, and state holding settings |
| `au.lifecycle` | The unit through the Audio Unit API, macOS only ([`lifecycle_tests.cpp`](../../tests/au/lifecycle_tests.cpp)) | Rate and layout changes, negotiation after restoring, and Gain; formats bind once the unit has rendered |
| `lv2.lifecycle` | The plug-in through lilv ([`lifecycle_tests.cpp`](../../tests/lv2/lifecycle_tests.cpp)) | Gain; the empty state map; filter files queued for a worker that runs only when a sequence says, so a request can be outstanding across any other operation, teardown included; a full worker queue; a request overtaking one the worker is preparing; a host with no worker |

**Length.** `CONVOLVER_LIFECYCLE_LENGTH` sets how many operations are enumerated
after each start: 4, or 3 in sanitizer builds, where a sequence is ten to
twenty times slower. LV2, with about twice as many operations, uses one fewer
(`CONVOLVER_LV2_LIFECYCLE_LENGTH`). Each executable also takes the length as
its last argument. On one machine in October 2026, `vst3.lifecycle` (Debug,
no sanitizers) ran 31,170 sequences per layout (31,152 enumerated, the rest
fixed and seeded), for both layouts in about 30 seconds. Sequences holding a
settings operation (PLUG-39 step 0, November 2026) are enumerated up to
three operations only (`Options::settings_length`), so builds without
sanitizers enumerate them no further than sanitizer builds do. At every
length they made 73,065 sequences per layout, and Windows CI's
`vst3.lifecycle` went from 84 seconds to its 300-second timeout. Limited,
`vst3.lifecycle` runs 33,877 sequences per layout against 31,174 just
before step 0: 10.8 seconds for both layouts in a Release build on the
cloud machine, against 10 seconds. The Intel macOS candidate's Release run
took 124 to 221 seconds in ten passing runs on 20 and 21 November 2026 and
exceeded its 300-second limit on a slow runner, so `vst3.lifecycle` has the
600 seconds `au.lifecycle` and `lv2.lifecycle` have (CI-50).

## Load timing (PERF-9)

`vst3.load_timing`, `au.load_timing` and `lv2.load_timing` (label `timing`)
measure how long each format's load entry points hold the caller's thread
while a filter of 1, 10 or 30 seconds loads, is replaced and is reset, and
whether audio callbacks on another thread finish in time meanwhile. They
judge only optimised builds without sanitizers; elsewhere, or when a quiet
baseline shows the machine was busy, they report "not qualified" and CTest
shows them as skipped, never as passed. `native.load_timing_harness` tests
the verdict rules without timing. The method, the limits, the verdict rules
and the JSON records are on [load timing](load-timing.md).

## Plug-in format tests

What each plug-in format's own tests cover, beyond the shared
[comparisons](#plug-in-comparisons-plug-2). How the plug-ins behave for users
is in [how the plug-ins behave](../use/plugins.md).

### VST3 tests

Tests cover direct numerical results, planar and in-place float and double
buffers, callback sizes crossing partition boundaries, silence and tails,
output silence flags with 32- and 64-bit buffers (set exactly when a call left
a channel all zero, so never during a tail; VST3-10), bypass automation, reset, concurrent replacement, C++ allocation and
deallocation guards, corrupted state, and presets after their source files are
deleted. The SDK validator loads the actual bundle; separate tests call the
real processor and controller SDK interfaces. `vst3.harness` runs the PLUG-2
comparisons; the adapter lists no known deviations (VST3-7 and PLUG-38
removed them).
`vst3.upgrade` restores each preset kept from a published release
(COMPAT-1) in the bundle, loaded from its file as a host loads it, and
compares the render with the audio that release rendered, by the rule
`upgrade.cli` uses; it runs where `vst3.validator` runs.

`vst3.adapter` also checks the settings (VST3-4): the parameters' order,
flags, ranges, value text and `kDryWetMix`, Gain and Mix in the audio,
saving them as host state version 3 (at the defaults too, PLUG-35) and
restoring them in a second instance, an older state resetting them to
their defaults, 0 dB from a host that
keeps normalized values as float, and the Latency (VST3-16): a choice
while active is the one `getLatencySamples()` reports when the host is asked
to restart (the test reads it then, as REAPER does) and delays an impulse by
exactly the chosen frames at once, in both directions, after quick
successive choices and after a restart; a choice whose processor cannot be
built (a test hook) keeps the running latency, is logged and is built at
the next activation, and one made after a load has cleared a fault leaves
Status Active (ROBUST-8, in `status_and_log()`); a choice while inactive waits for the activation; and
a restored state with another Latency plays it at once.
`bypassed_log_lines()` (PLUG-39 step 4) checks that with bypass on the log
says what bypass plays: a refused replacement, a start, and restored state
saved bypassed and kept until it suits the host.
`latency_while_playing()` changes the Latency 24 times and replaces the
filter 8 times while another thread calls `process()`, waiting for a block
between changes, then checks the last filter at the last Latency; the
sanitizer build reports a use after free if the control side frees a
processor `process()` is still using. `latency_handover_does_not_wait()`
does the same step by step (PLUG-39 step 3): it holds `process()` inside a
block through a test hook while another thread chooses a Latency, and
checks that the choice returns while the block is held, that the new
latency is reported at once, that the old processor is not freed while the
block holds it, even after `setProcessing()`, the other reader, has held and
let go of the new one, or by a later control call
(`freeing_processor_for_tests`, with AddressSanitizer as a second check),
that the next control call frees it, and that the next blocks play the new
processor (an impulse comes out 1024 frames later). And a filter at the
saved-state limit (PLUG-13) that is restored, given Gain −6 dB, saved and
restored in a second instance, with one sample more refused. And the window's messages
(VST3-3): the decoded report, a fresh report on request after a Gain
change, no request for the host to reread the parameters while the
Status line stays the same, a chosen WAV accepted (the project marked changed, the status
Active, the filter named and saved) or refused for its rate, and an empty
path. PLUG-26's `chosen_preset()`, with a host that offers `setDirty` and one
that does not (Audacity 4.0.2): a chosen `.vstpreset` plays its filter and
its Gain, Mix and Latency, the controller's parameters agree, each changed
setting is reported as one `beginEdit`/`performEdit`/`endEdit` gesture with
one latency restart, the saved state is the preset's, and the values the host
hands back change nothing; choosing it again reports no settings edit (only
VST3-17's Latency edit for a host without `setDirty`); a preset without
settings leaves them; one a processor saved at the default settings resets
them, reporting each as an edit, with a latency restart (PLUG-35); another plug-in's preset, a damaged one, one with no
filter, a missing file and a preset for another rate are refused, changing
neither the filter nor the settings. `chosen_preset_before_activation()`
chooses one before the host activates the plug-in: the settings are stored
and reported, and the first activation plays its Latency. The components also connect
through a forwarding proxy and a deferring one, as a host may connect them
(VST3-15), which only delays pairing (VST3-26): the report, a new Latency
(the host asked to restart only once the processor has it, and three quick
changes each read as it plays) and a chosen file accepted and refused (the
project marked changed only for the accepted one, and the refusal answered
at once). `pairing_follows_connection()` (VST3-27, jrp's review of
`33971caf`) moves one controller from processor A to processor B through
delaying proxies and delivers A's answer late, while the controller is
connected to nothing, before B's answer and after it. A's halves connect
processor first, controller first, or controller first with the request
dropped (A then asks for it again); the controller has either paired with
A, and A's answer is delivered a second time, or not yet received it. In
each of the 18 variants at least one late answer from A arrives, the
controller keeps showing B's Latency, a later choice reaches B, and A saves
what it had. Last, one pair is disconnected and connected again controller
first, with the request dropped: it pairs again.
`pending_choice_follows_connection()` (VST3-28, jrp's review of `777299f3`)
chooses a Latency or a Gain mode while the controller is connected to A but
A's answer is held, then moves the controller to B: B saves and shows its
own setting, and A saves its own too, also once A's held answer arrives. A
choice made before any connection, or while the controller is connected to
nothing, reaches B. Reconnected to A itself, the controller drops the
choice and shows A's Latency. `edits_follow_connection()` (VST3-29, jrp's
review of `main` since `v0.18.16`) does the same with Gain, Mix and Bypass
set by the host: set on A's connection, the controller shows B's value after
pairing; set before any connection or between two, the host's value stays.
`component_state_off_ui_thread()` restores the controller 200 times on
another thread, unpaired and paired, while the UI thread edits, reads and
reports; under ThreadSanitizer nothing races, and the UI thread then shows
the last restore. `restore_elsewhere_before_pairing()` (VST3-29's
independent review) chooses a Latency or sets Gain while the processor's
answer is held, restores the controller on another thread, then delivers
the answer: the processor keeps its restored Latency and the controller
shows the restore. The plug-in reads the files with AudioToolbox on
macOS and libsndfile on Linux and Windows (VST3-12). PLUG-22's
`saved_filter_name()` checks the controller state: its format read back,
and damaged, newer, over-long or empty-field states read as no name; an
instance with no file saving an empty state; a file's name saved,
restored in a second instance in host order (component state, then the
controller's) and shown with no file path, in the Copy Diagnostics text
too, kept when saved again, and dropped for a preset of another filter.
PLUG-53's `preset_name_heading()`: a named preset chosen in the window
heads it with its own name and keeps the filter file's name in the file
line, after reopening and saving again too; a WAV chosen afterwards shows
its own name and saves no preset name; the same preset from the host's
menu (`PresetFile::loadPreset`) shows its name, and an older preset its
file's or "Restored filter";
and Bypass set through the controller reading Bypassed, then Active, at
once.

On macOS `vst3.editor` opens the window (VST3-11) as a host does:
`createView("editor")` (and nothing for another name), NSView only, not
resizable, its size, attached to an off-screen window's content view, the
shared view with VST3's own class name, the status and title, the two
sliders and the Latency menu, a Gain the host set shown in the window, a
reset that is one `beginEdit`, `performEdit`, `endEdit`, a Latency choice
that is one edit, plays at once and asks the host to restart (the row
showing the time it adds), and one whose processor cannot be built (the row
saying it is not in use yet until the next activation), the Bypass checkbox (one
edit per click, and following the host), a chosen WAV loaded and the
project marked changed, the Gain mode menu leading the Gain row (the Gain
slider and box disabled outside Manual, with the note under the row), the
Choose Filter menu's items with the file under Recent, its Reload (named
for the file), a change to the file reloaded on the second check (not with
Reload When the File Changes unticked, and not when the file is gone), Copy Diagnostics, a resize request when the folded
lines open, and `removed()`. With a 2→6 crossover on a six-channel bus
(PLUG-22 and PLUG-23) it checks that Mix is dimmed with the mix note under
it over three refreshes, while Gain stays enabled, and that Host channels
names the ignored inputs. Both windows' tests take that case's host side,
the six-channel track with the saved crossover restored and activated, from
`SurroundCrossover` in `tests/vst3/view_host.hpp` (CI-67); each attaches its
own view and checks its own controls and note. PLUG-67: the secondary text
follows the appearance it is drawn in rather than the one it was made in,
and the filter facts' headings have tooltips only while a filter is loaded.

On Windows `vst3.editor` (`tests/vst3/editor_win_tests.cpp`, VST3-12) opens
the Win32 window the same way, attached to a host window on the desktop, and
works it through its controls as a user would: HWND only, not resizable,
twice the width at a content scale of 2, the status and title, the trackbars
and the Latency list, a Gain the host set, a typed value with a decimal
comma and a key on the trackbar each one edit, the Gain mode list leading
the Gain row (Gain's trackbar and box disabled outside Manual, with the note
under the row), a Latency choice, Bypass, a dropped WAV loaded and the
project marked changed, the Choose Filter menu's commands (sent as
`WM_COMMAND`, so the menu need not open): Reload, a change reloaded on the
second check (not with the automatic reload unticked, nor afterwards) and a
recent file loaded, Copy
Diagnostics on the clipboard, the names UI Automation gives the controls
(what Narrator and NVDA read), Tab from control to control, a resize request
when the folded lines open, a refused file shown in its box with Choose
Filter drawn as the fix, the tooltips of the filter's name, its length (the
taps) and an Audio fact (PLUG-73), and `removed()`; then the same mix-note
check as on macOS.
PLUG-52: the Gain trackbar follows the taper, a key moves it one step of
it, Ctrl-click puts the default back as one edit, the window keeps its
height and Choose Filter its place after a shorter message, and the reload
note shows after the window is attached again. PLUG-67: the status word's
tooltip follows the status; Ctrl-click resets with one edit while a value
typed in the box was not set; and a window closed on a refusal whose filter
was fixed meanwhile opens without the refusal's height. PLUG-68: a plain
click on the Gain track after typing without Return sets nothing for the
typing: the only edit is the click's own, when the trackbar pages for a sent
click, and the box then shows the setting.
It keeps two pictures of the window, `vst3-editor.bmp` and
`vst3-editor-refused.bmp` in the build's `plugins/vst3` folder, which the VST3
workflow keeps with the run. Under Wine, where a Linux session can run it
cross-compiled with MinGW, it skips the UI Automation names, which Wine does
not give.

The SDK validator runs in default and extensive (`-e`) modes. Extensive mode
pairs 15 speaker arrangements (the adapter must accept or refuse each cleanly)
and adds automation patterns. The validator does not create three tests that
its suite contains: Check Tail processing, Process Input Overwriting and
Parameter Function Name. Patched in by hand during the
[VST3 audit](../review-2026-10/vst3-api-audit-2026-10-23.md), the last two
pass; since VST3-8 Check Tail fails only on FFT rounding residue just after
the reported tail (up to 1.9e-7 for ±1 noise, against its absolute 1e-7
limit, about −134 dB), not on a cut tail. `vst3.adapter` checks the tail with
a margin instead. The validator, the adapter tests and the plug-in
all use Steinberg's SDK code, so CI also loads the bundle in an independent
host, pluginval.

`vst3.sync` (VST3-25, [`sync_tests.cpp`](../../tests/vst3/sync_tests.cpp))
generates sequences of what a host and a user do to one processor and
controller pair: Latency and Gain mode choices, Gain, Mix and Bypass
automation, a preset and a missing file chosen in the window, and an
accepted and a refused restore. It runs every sequence of one and two steps
in every variant, and 300 seeded random sequences of three to five steps,
which may also choose a preset without settings, Latency 64 (the refused
state's) and a second accepted restore, and a host without `setDirty` that
hands every edit straight back to `setParamNormalized` (Audacity 4.0.2,
VST3-17). It also runs the 44 rows of pull request #281's
`latest_action_wins`, the sequences jrp's reviews since VST3-19
found, in every variant with both hosts.
The variants are the connection (direct, a proxy that forwards at once, one
that delivers later, with what it delivers after each step and whether it
delivers between the two calls of a restore), the restore order, whether
the host plays a block after each step, and, for a stopped host without
the delaying proxy, whether automation queued before a restore reaches the
processor before it or after it (only in sequences whose restores are
refused: late automation over an accepted restore is the host's mistake).
Once the host has
delivered everything, one oracle judges each sequence: the controller's
parameters, the host's view of them, the window's settings line, what the
processor plays (its settings, its latency and its impulse response
against a fresh processor restored from the expected state), the latency
the host last read, the saved state and what a processor restored from it
plays must all match the latest step that succeeded, and every host
callback must come on the UI thread, none inside another
`restartComponent`. Gain, Mix and Bypass are judged only
after the host has delivered them in `process()`. Named cases cover two
instances at once and closing one, a processor with no controller, a
restore on another thread in an offline render, a save between a Gain
edit and its delivery, a Latency or Gain mode chosen before the halves
pair, and a host that holds values as float and passes them back to the
controller when it reads them (Ardour 8 and 9). A failure prints the sequence and its variant, for
example `delaying proxy, processor first, playing: W [none] G`;
`--tsv FILE` writes every result, and `--random`, `--seed` and `--length`
change the random part (run `build/plugins/vst3/convolver_vst3_sync` with
them). Before VST3-26 the messages between the halves failed 722 of the
6,248 sequences.

The [VST3 workflow](../../.github/workflows/vst3.yml) runs these tests in
Release builds on Linux (PFFFT), macOS and Windows, with the validator and
pluginval. A second Windows job (CI-71) builds everything for 32-bit x86
(`-A Win32`, vcpkg's `x86-windows-static-md`) and runs the same tests
without pluginval, whose Windows release is a 64-bit program that cannot
load a 32-bit plug-in; no package is built for 32-bit Windows. The
workflow's `sanitizers` job (CI-36) runs two Debug builds with Clang on
Linux side by side: every `vst3.*` test the build can run with ASan and
UBSan and the FFTW backend (the validator and pluginval cannot load an
instrumented bundle, so they do not run there, and `vst3.load_timing` skips
itself; no job loads an FFTW bundle in them, since FFTW plug-ins are not
distributed), and `vst3.adapter` alone under ThreadSanitizer with the shipped
PFFFT backend, where `latency_while_playing()` and
`latency_handover_does_not_wait()` replace the processor while another
thread calls `process()`. Every report is printed and any report fails the test; a step
first checks that the test program links the ThreadSanitizer runtime and
that the adapter's compiled code calls into it, so an uninstrumented build
cannot pass.

### pluginval

[pluginval](https://github.com/Tracktion/pluginval) (Tracktion, GPL-3.0) is a
JUCE-based host that runs headless. It is downloaded separately, never linked
into Convolver. Configure with `-DCONVOLVER_PLUGINVAL=/path/to/pluginval` to
add:

- `vst3.pluginval`: pluginval's validation at `--strictness-level 10`
  (`pluginval validate` in pluginval 2, `--validate` in pluginval 1). Open
  and close, state save and restore, bus layouts, parameter fuzzing and
  thread safety, allocations during processing and oversized blocks, at
  several sample rates and block sizes. On macOS and Windows its editor
  tests also open Convolver's window (VST3-11, VST3-12) and change
  parameters while it is open; on Linux, with no window yet, the test passes
  `--skip-gui-tests`. `CONVOLVER_PLUGINVAL_ARGS`
  adds options; CI adds `--rtcheck;relaxed` on macOS with pluginval 2, which
  can flag real-time-unsafe calls in process callbacks.
- `vst3.pluginval.acceptance`: makes presets from a stereo impulse WAV (block
  size 300) and a cross-feed `.cfg` (block size 61), loads each through the
  host's state call, renders noise with `pluginval test`, and compares the
  output with a direct double-precision convolution delayed by 256 samples
  (tolerance 1e-5). A second render must match the first exactly. It needs
  pluginval 2's `test` command and skips itself with pluginval 1.

[`tests/vst3/pluginval_tests.py`](../../tests/vst3/pluginval_tests.py) runs
both. On Linux it uses `xvfb-run` when there is no display (JUCE needs an X
server). JUCE's host only accepts state in its own wrapper (an XML document
holding the component state in JUCE's base64 variant), so the script converts
the preset's component chunk; given raw component state, JUCE leaves the
plug-in empty and it passes delayed dry audio, which the acceptance comparison
would catch. CI's formal run uses the newest full pluginval release (1.0.4 in
October 2026) and records its version and checksum in the job summary. A
newer pre-release (2.0.0-beta3) then runs both tests again: its validation
findings are warnings, but the acceptance test must pass, because no full
release can run it yet
([pre-releases](build.md#pre-releases-and-newer-upstream-versions)). A pull
request runs only that acceptance test with the pre-release; the advisory
validation runs on pushes to `main`, the weekly and manual runs (CI-38). The VST3 CI matrix runs
on Linux, Windows and macOS. None of this proves hard real-time deadlines or
compatibility with every DAW; see [host testing](host-testing.md).

The Audio Unit and LV2 plug-ins get the same validation at the same
strictness, 10, the highest, as steps of their workflows rather than CTest
tests, because pluginval must load a Release build: the Audio Unit as
installed for the runner's user (AU-3), and every LV2 plug-in in the
Release bundle (LV2-3). Both go through
[`tests/plugins/pluginval.py`](../../tests/plugins/pluginval.py), which
holds the shared command line; the VST3 script uses it too. Given a bundle,
pluginval tests only the first LV2 plug-in it lists, so
[`tests/lv2/pluginval_tests.py`](../../tests/lv2/pluginval_tests.py) copies
each plug-in into a bundle of its own and validates each. To run them
locally:

```sh
python3 tests/lv2/pluginval_tests.py /path/to/pluginval build/lv2/convolver.lv2
python3 tests/plugins/pluginval.py validate /path/to/pluginval \
  ~/Library/Audio/Plug-Ins/Components/Convolver.component
```

Both workflows use the newest full release for the formal result and run
the newest pre-release afterwards as a warning only, on pushes to `main`,
the weekly and manual runs but not for pull requests (CI-38); on macOS the
pre-release adds `--rtcheck relaxed`. These runs load the plug-ins without a
filter; audio with a filter loaded is checked by the PLUG-2 harnesses, the
VST3 acceptance test and the Audio Unit's [AVAudioEngine render](#avaudioengine-render).

### Audio Unit tests

Five CTest tests run when the adapter is built (label `au`):

- `au.harness`: the PLUG-2 comparisons through the Audio Unit API, with
  filters loaded as `.aupreset` dictionaries and latency and tail converted
  from seconds.
- `au.adapter`: what is specific to Audio Units: the channel pairs offered,
  rejected formats, latency and tail in seconds with change notifications, the
  `ClassInfo` keys, foreign, damaged, newer and failed presets with the failure
  record each leaves (read through a custom property, 64800, that exists for
  the tests only), an initialization that cannot build its processor, the
  log with bypass on (a refused replacement and a start say what bypass
  plays, `bypassed_log_lines`, PLUG-39 step 4), bypass
  switched from another thread while rendering, the output silence flag, no
  C++ allocation while rendering, and the settings (AU-7): parameter info,
  defaults and clamping, Gain and Mix in the audio, and saving and restoring
  them with `ClassInfo`, including a preset without settings, one whose
  Convolver state carries a VST3 state's settings (ignored, PLUG-39 step
  1b), malformed parameter data and a rejected preset, and the Status text and start line
  with them (no filter at Gain −20 dB, a refused first load at Mix 50%).
  Latency (PLUG-10): its parameter info and value names, rounding and
  clamping, the reported latency and its notification when chosen
  uninitialized, an impulse delayed by exactly the chosen frames, a choice
  made while initialized applied with its notification and log line, one
  set from a pre-render notification on a new audio thread (no allocation
  on that thread) and one set from the input callback during a render on
  the main thread (no deadlock), a choice applied while a render waits in
  its input callback (PLUG-39 step 3c: the new latency is reported without
  waiting for the render, the old processor is not freed while the render
  holds it, even by a save meanwhile, the next save frees it
  (`freeing_processor_for_tests`), and an impulse after it comes out 1024
  frames later), choices from two threads at once while
  rendering (afterwards the reported latency is the last choice and the
  audio has it; the sanitizer job runs it under ASan and UBSan, which catch
  a freed processor only if the timing hits it), out of memory at each
  allocation the worker makes for a change (the reported latency always
  matches the audio, and a change that plays is never logged as failed),
  a change whose processor cannot be built after a load has cleared a fault
  (ROBUST-8: `latency_preparation_for_tests` makes it fail; the latency,
  the log line and Status, still Active, show it changed nothing else),
  and saving and restoring it, also after the unit has started
  (GarageBand's order). PLUG-26's `chosen_preset()`: a `.vstpreset` chosen
  through the window's property 64002 sets its filter and its Gain, Mix and
  Latency, one without settings leaves them, and another plug-in's preset, a
  damaged one and one with no filter are refused with a Fix, changing
  neither. PLUG-53's `preset_name_heading()`: a named `.aupreset` from the
  menu heads the window with its own name and the filter file's name in
  the file details, `ClassInfo` keeps both and a second unit restores
  them, a WAV chosen afterwards shows its own name and clears the preset
  name, a named `.vstpreset` from Choose Filter shows its name and an older
  one its file's, and an older `.aupreset` its saved name. Where a check needs the Latency work to have
  finished (no second notification for an unchanged choice; the log line
  after an allocation failure), it waits for a completion witness rather
  than a fixed time (AU-14, from jrp's reviews of `db54160` and `5f47ecb`):
  each unit numbers its requests, and each run of its work, once it has
  logged and told the host, reports the number it had seen when it began,
  with the unit (`latency_progress_for_tests` in `plugins/au/effect.hpp`;
  a lock-free increment per request in the component). The test waits for
  the unit it changed; a second unit's finished work does not count, which
  a two-unit case checks with the first unit's run held. The wait's 10 s
  deadline only catches a deadlock. Closing the unit is also tested at
  chosen stages (PLUG-21): a run of the Latency work is held at its start
  through `latency_started_for_tests`, alone and with another change queued
  behind it, while another thread closes the unit; the run is released only
  once closing has cancelled the work and is about to wait for it
  (`latency_closing_for_tests`), so closing must wait and the queued run
  never starts. A 60 s watchdog names a step that does not finish. A run
  is also held at the end of the part that holds the control lock, after
  it has looked for a bypass change (`latency_locked_for_tests`), while the
  host switches bypass on and then off: the setter must return without
  waiting, and only a later run, which the setter must ask for, can show
  the change, so the check needs both halves of the fix (AU-16, the
  intermittent "bypass not shown" failure made deterministic). The same
  hold with no filter, behind a Gain mode run that has nothing of its own to
  tell, must still notify the report listener and leave the Status text
  saying whether bypass is on, though the Status value stays No filter
  (`bypass_without_filter_while_latency_work_holds_lock`, AU-20). With a run
  held the same way after a load, the report must come back within 10 s
  saying Active at 48000 Hz, and Bypassed once the host switches bypass on,
  without waiting for the lock (`report_while_latency_work_holds_lock`,
  PLUG-30: the report is built from the diagnostics snapshot). The test
  sets these hooks once, before any unit exists, and publishes each hold
  through an atomic pointer only once the hold is complete (AU-3); leaving
  a test, even on a failed check, releases a held run, so that closing the
  unit then cannot wait for it for ever.
  ThreadSanitizer does not treat the dispatch source's wake-up
  (`dispatch_source_merge_data`) as ordering the waker's writes before the
  run, so a hook or hold set just before a wake was reported as a race
  (four reports at `3c57325`, all in the test). The component does not rely
  on that ordering: the Latency work reads what the host thread wrote under
  the control lock or from atomics. A new test that hands data to the
  Latency work must do the same.
- `au.log_evidence`: the adapter test's Convolver log, the file CTest
  names in the build folder (`convolver-adapter-tests.log`), reaches the
  [CI evidence](#evidence-from-failed-ci-runs) after the test aborts, as a
  sanitizer report does, and after it is killed (CI-27). Each run starts
  with a log past 1 MiB, so the line it writes rotates the earlier text to
  `.old`, and both files must be collected.
- `au.editor`: the window (AU-6). The report and diagnostics properties
  (types, read-only, change notifications; the report decodes whole) for a stereo preset on a mono
  track (and a preset restored again and again, whose identical failure is
  logged once), then the view the factory makes, attached to an off-screen
  window: its size fitted to the content whatever size the host offers
  (between 300 and 680 points high), the message (problem, what plays, and
  the Cause and Fix rows), Choose Filter highlighted as the fix's button (no
  second button in the message), the note's row, the Audio facts, and Copy Diagnostics and
  Show Log at the right of the disclosure row, in that order, the view
  ending just under that row, the folded file, software and log lines making it taller
  when opened and closing back to the same height, the Audio facts (the mono track's Channels line marked
  as a problem in words), the heading (the filter's name and status), the Gain and Mix sliders (ranges,
  a slider setting its parameter, a value typed through the field editor
  setting it and keeping the box's focus after Return, clamped at the
  range's end, text that is not a number changing nothing, the reset that
  Option-click does, a reset or a slider move dropping a value half typed
  in its own field so that leaving it changes nothing, while the other
  slider leaves it alone, typing again after Return, a box left unchanged
  setting nothing (neither its rounded text nor a value older than a host
  change), a host change moving the slider), the window following the
  host window's light and dark appearance, the Gain mode menu leading the
  Gain row (a choice setting the parameter, the Gain slider dimmed while
  its box or the note under the row says what plays, Manual and a host change
  bringing Gain back), the Latency menu
  (its choices, the time it adds, a choice setting the parameter and the
  Latency row showing the new latency in use, a host change moving
  the menu), its status and
  text before and after the fix, Copy Diagnostics (onto a
  private pasteboard), the accessibility names (AppKit sets the buttons'
  roles itself and need not report them on a runner), and that a closed
  window stops reading the unit. Then filter files: the Choose Filter
  pull-down is shown with Choose File… and a dimmed Reload, and the window
  accepts dropped file URLs (neither the
  file dialog nor a drag is driven: a headless runner has no user to answer
  them), then the view's load step, which both use: a stereo WAV plays, the
  heading, the reference lines and the load property name it, and the saved state equals
  `filter_file_state()`'s with the same reader; the accepted file sends
  `ClassInfo` and `PresentPreset` notifications and becomes the present
  preset, whose name the saved state carries and a restore in another unit
  brings back; a mono WAV and a missing file are refused with the file
  named (the note under the heading names the refused file), the stereo filter still playing and saved and the preset name
  kept; on an empty unit a refused first file leaves it silent. PLUG-52:
  a slider drag, a typed value and Option-click each send one begin and
  one end change gesture, the Gain slider follows the taper, the window
  keeps its height and Choose Filter its place after a shorter message,
  the reload note names the watched file, the refusal names the file in
  the message and its path in the reference lines, Host block size is a
  reference line, and the Latency row says "No added delay" at 0 frames. The
  dialog's answer is driven in two steps (`startChoosing`,
  `finishChoosing:URL:`), without a dialog or the mouse: only the pending
  request loads, once, while the view is in an open window; a request
  replaced by a newer one, a cancelled dialog, and an answer arriving after
  the host closed the window (keeping the view in it) load nothing. Then
  responsiveness, without timing: a restore on another thread is held open
  while it holds the control lock (the adapter's `load_started_for_tests`
  hook, null in the component), and a report read must return within 10 s
  with the report of what plays until then, from the diagnostics snapshot
  ("No filter"); once the load is released the report
  says Active within 10 s (the restore also wakes the Latency worker, which
  may hold the lock a moment longer). A file chosen in the window is read on
  the main thread, so this does not cover it. Then faults: invalid input rendered, the
  report says Fault and keeps Render's Fault value, and repeated reads, as an
  open window makes, log the faults once. The AU workflow's `auval -strict`
  step also requires `Cocoa Views Available: 1`.
- `au.bundle`: the bundle's codes and version against the
  [identity registry](plugin-identities.md), a single exported symbol
  (`ConvolverAUFactory`), only macOS's own libraries linked (`otool -L`; a
  sanitizer build's runtime aside; a build with a fallback library only
  lists them), the licence files and the signature.

The tests register the unit inside the test process with
`AudioComponentRegister`, so they need no installation. The
[Audio Unit workflow](../../.github/workflows/au.yml) runs them on macOS, then
installs the component for the runner's user and runs `auval -strict` and
[pluginval](#pluginval). The same job then runs two Debug builds, each in a
folder of its own and even when a Release step failed (CI-51; they were two
more macOS jobs): the AU tests again with ASan and UBSan, built with the fallbacks
(`CONVOLVER_AU_FILE_READER=LIBSNDFILE`, `CONVOLVER_FFT_BACKEND=FFTW`) so that
they keep working, and `au.adapter` alone under ThreadSanitizer (AU-3), built
with the defaults the packages use. There it switches bypass from another
thread while rendering, sets the Latency from audio threads and holds the
Latency work's lock while bypass changes. Every report is printed and any
report fails the test; a step first checks that the test program links the
ThreadSanitizer runtime, so an uninstrumented build cannot pass. Last, a
Release build with `-DCONVOLVER_FFT_BACKEND=PFFFT`, the Mac's alternative to
Accelerate (FFT-7), runs every AU test except load timing, among them
`au.bundle`, which checks that PFFFT's and Ooura's notices are inside the
component. Named host results (Logic, GarageBand, SoundSource, Live, REAPER, FL Studio) are
AU-4.

### AVAudioEngine render

After installing the component, the Audio Unit workflow plays the
[first-use fixtures](#plug-in-comparisons-plug-2) through it with Apple's own
hosting stack (AU-15): AVAudioEngine in offline manual rendering mode, with
the unit as an `AVAudioUnitEffect`. This shares no code with Convolver's
tests or with pluginval. It is a workflow step, not a CTest test, because it
needs the component installed for the runner's user, as pluginval does.
[`tests/au/avaudioengine_render.swift`](../../tests/au/avaudioengine_render.swift)
applies an `.aupreset` from `convolver-preset` through `ClassInfo`, then
feeds the input through the engine's input node and renders. Each case uses
a block size that is not a multiple of the engine's 64-frame first block.
The first three restore the preset before the engine starts, as a host
restores a project, at the default Latency (AU-15): mono (1 in, 1 out) at
61 frames, the stereo cross-feed (2 in, 2 out) at 300 and the crossover
(2 in, 6 out, discrete channels) at 1000. The others follow the hosts'
other orders of events (AU-18):

| Case | Order of events | Latency |
| --- | --- | --- |
| Mono at 44.1 kHz, 509-frame blocks | GarageBand's: the engine starts the unit at its defaults and renders, then the preset is restored on the running unit, at GarageBand's fixed rate on a mono track (the fixture's samples, filter included, labelled 44.1 kHz) | 0 |
| Stereo, 300 | GarageBand's, then Latency chosen through its parameter while the engine runs | 1024 |
| Crossover, 1000 | Restored before starting, then Latency chosen while the engine runs | 256 |
| Stereo, 250 | A project's round trip: one unit takes the preset and Latency, and a second, restored from the first one's `ClassInfo`, plays | 512 |

After a change made while the engine runs, the renderer renders silence and
runs the main queue until the Status parameter reads Active and the unit
reports the new latency, at most 30 seconds. Both change when the
replacement is accepted, before the audio thread has filled its latency and
finished the 5.33 ms crossfade of a
[live replacement](plugin-contract.md#initial-restoration-and-live-replacement),
so silence renders on for the latency and 50 ms more before the input
starts: the test checks the filter that plays after the change, not the
crossfade, which `tests/plugins/lifecycle.cpp` and
`native.host_settings` check against the oracle.
[`tests/au/avaudioengine_tests.py`](../../tests/au/avaudioengine_tests.py)
checks that the unit reports the case's latency and that nothing comes out
before it; for a Latency chosen while running, that the host's property
listener was called after the change while the unit reported the new
latency (AU-17's notices on the main thread), not just at initialization. After the
latency, the output must match the fixture's `expected.wav` from the direct
double-precision oracle within 1e-5. It prints the worst error: on CI's
macOS 26 runner at `07ad81f` (21 November 2026), 5.96e-8 to 8.94e-8 for the
AU-15 cases and 7.45e-8 (GarageBand's order), 1.79e-7 (then Latency 1024),
5.96e-8 (Latency 256) and 1.94e-7 (round trip) for AU-18's. To run it on
a Mac with the component installed and Xcode's command-line tools:

```sh
python3 tests/au/avaudioengine_tests.py build-au/convolver-preset
```

The next step restores, with the same renderer, the `ClassInfo` each
published preview's Audio Unit saved (COMPAT-1,
[files kept from releases](../../tests/upgrade/README.md)):
`run_upgrade.py --au-render` gives each kept state to the renderer as its
preset, in blocks of the size `au.json` records, and requires the latency
the release reported, silence before it (every sample finite and within
the bound) and the expected audio within `upgrade.cli`'s bound after it.
[`harness_tests.py`](../../tests/upgrade/harness_tests.py) (in pre-commit)
checks, without macOS, that a NaN, an infinity or sound before the latency
fails that comparison. The renderer's `--parameter ID=VALUE` and
`--save PATH`, with `--round-trip`, are what
[`capture_au.py`](../../tests/upgrade/capture_au.py) used to make those
states from the release's own unit.

### LV2 tests

`ctest -L lv2` runs:

- `lv2.harness`: the PLUG-2 comparisons with the plug-in hosted by lilv. All
  cases pass; the restore-before-setup cases and the tail checks are skipped,
  as described above.
- `lv2.adapter`: the bundle's plug-ins and ports through lilv; instantiation
  refusals; the status port, log messages, saved state and failure record after
  good and bad loads (a refused replacement with bypass on is logged as
  what bypass plays, PLUG-39 step 4; the record through an unadvertised
  extension that exists
  for the tests only); presets written by `convolver-preset` and lilv's own
  state round trip; long `run()` calls; filter files through the worker, run
  on a thread, synchronously (as when a host free-wheels) and with answers
  delivered inside `run()`, without a worker, and with scheduling that fails;
  failed files of every kind; a file chosen again while its filter plays,
  whose tail rings on exactly as without it, and the same name with changed
  contents, which loads, and state carrying a VST3 state's settings, which
  plays exactly as state without them (PLUG-39 step 1b); a filter file too large to save (PLUG-12: two
  paths of 8,388,608 samples, refused with the original kept, playing and
  saved, or as a silent failed first load); rapid choices; the two preparation-window cases,
  with `work()` paused (through a second test-only extension) after
  preparation and after its last check while a newer request arrives, and a
  failed read overtaken the same way; restore with an answer outstanding;
  teardown with work queued; the Gain, Mix and Latency ports (LV2-7: their
  ranges, the sound at each, a new Latency through each kind of worker and
  without one, one Latency request queued at a time, a value chosen again
  after the worker read a newer one, a first load refused while a new
  Latency is built, and teardown before a worker that, like JUCE's, still
  runs a queued Latency or Gain mode request, or fault report: LV2-9);
  deactivation and teardown at each pause point
  (PLUG-21: `work()` held after reading, after preparation and after its
  last check while another thread deactivates, and released only once
  `deactivate()` has signalled, through the same test-only extension, that
  it found `work()` holding the lock and is waiting; reactivated,
  the new filter plays and is reported and saved; closed, with a newer
  request queued, nothing is used after it is freed; a 60 s watchdog names
  a stage that never finishes); a request a host drops at deactivation;
  state with a path (mapped, PipeWire's bare value,
  an unusable embedded copy, lilv's own state files); and lifecycle
  sequences, one scripted and several seeded (loads, file loads, failed
  loads, audio, bypass, reset, reopening a saved session, an empty state
  map). Cases taken from the shared contract and the LV2 specification
  rather than from the implementation: a first file refused by `run()` is
  silent within 64 frames with no control call, and an empty state map resets
  to an empty instance (over a filter, a file, a failure, and with loads
  outstanding). PLUG-53 (`preset_name_state`): a restored state's preset
  name is saved again, also after a restart, and a file chosen afterwards
  saves none. A small model checks the saved state, status, latency and
  failure record after every step, and the exact output at every reset and at
  the end; the transitions during audio (crossfades, a rejection while
  playing) are the harness's cases.
- `lv2.upgrade`: each LV2 state kept from a published release (COMPAT-1)
  restored through lilv, ports included, as a host reopens a session, in the
  bundle loaded from its folder ([`lv2_render.cpp`](../../tests/upgrade/lv2_render.cpp));
  the latency port must report what the release reported, and the render
  must match the release's own by the rule `upgrade.cli` uses.
- `lv2.exports` and `lv2.fft_symbols`: the library exports only
  `lv2_descriptor` and does not use a shared FFTW.

The [LV2 workflow](../../.github/workflows/lv2.yml) runs these under ASan and
UBSan, runs `lv2.adapter` again under ThreadSanitizer for the worker's threads,
and runs `lv2lint` and [pluginval](#pluginval) on every plug-in in the
Release bundle, with the newest [packages](build.md#supporting-libraries). The three run as
separate jobs side by side; the sanitizer jobs build only what their tests run
(the `convolver_lv2_tests` target, or the adapter test and the preset tool).
lilv's `lv2apply` cannot host Convolver: it offers plug-ins no features, and
Convolver needs `urid:map` for its state (lv2apply 0.24.22 then crashes rather
than reporting the refusal).

### Ardour, headless

A job of the LV2 workflow and one of the VST3 workflow play the plug-in in
Ardour, a full DAW whose LV2 and VST3 hosts are its own code rather than
lilv's, Steinberg's or JUCE's (HOST-5, HOST-9). Each is a job of its own,
not a CTest test, because it needs Ardour, a large package that the other
jobs do not install.
[`tests/plugins/ardour_tests.py`](../../tests/plugins/ardour_tests.py) uses Ardour's
headless tools from Ubuntu's `ardour` package (Ardour 9 on Ubuntu 26.04
in CI; it also finds Ardour 8's tools, which CI used until 20 November
2026); the bundle it is given, `convolver.lv2` or `Convolver.vst3`, chooses
the format. Its cases are [first-use fixtures](#plug-in-comparisons-plug-2)
at a Latency:

| Format | Cases |
| --- | --- |
| LV2 | Mono (1 in, 1 out) at Latency 0 on both kinds of track; the stereo cross-feed (2 in, 2 out) at Latency 0 on a Strict-I/O track; the crossover (2 in, 6 out) at Latency 0; the stereo cross-feed at 1024 and the crossover at 256 |
| VST3 | The stereo cross-feed at Latency 0 on a Strict-I/O track and at 1024; mono at Latency 0 on a Strict-I/O track, on a Flexible-I/O track as Ardour sets it up (Convolver's 2 in, 2 out, the mono filter on each channel; EDGE-3), and with the plug-in's channels set by hand, outputs only and outputs with input pins |

A track the script adds is Flexible-I/O unless the case asks for
Strict-I/O (`Route::set_strict_io`), which is what Ardour's window gives a
new track by default (the `strict-io` preference) and which keeps the
track's channel count through its plug-ins. On a Strict-I/O track, both
formats play mono and stereo as they are: for the VST3, Ardour then gives
the plug-in as many outputs as the track has channels (`enable_io`, which
does not mask the request). On a mono track the Convolver log said 1 in,
1 out on Ardour 8.4. On 9.0 it first said "Refused the host's channel
layout: it has 0 input and 0 output channels", from the masked
`request_bus_layout` described below, which 9.0 makes on every kind of
track before `enable_io`; then 2 in, 1 out, the second input ignored
([run 44931897154](https://github.com/jrp2014/convolver/actions/runs/44931897154)
at `28dec71`, which prints those lines for every case). The Strict-I/O cases played on
Ardour 8.4 locally and on 9.0 in the Ardour jobs at `3627960` on
21 November 2026: the VST3's stereo within 2.6e-8 and mono within 2.05e-8
of the oracle ([run 44928692792](https://github.com/jrp2014/convolver/actions/runs/44928692792)),
the LV2's stereo within 2.9e-8 and mono within 2.06e-8
([run 44928692781](https://github.com/jrp2014/convolver/actions/runs/44928692781)).
A crossover cannot play on one in
either format, since the insert keeps 2 outputs (tried on Ardour 8.4: both
exports differed from the oracle by about the output peak), so the
crossover cases run on Flexible-I/O tracks. On a Flexible-I/O track, with
its automatic pin configuration, Ardour runs Convolver's VST3 with 2 in
and 2 out (HOST-10): on a mono track it feeds the one input to both, so a
crossover filter plays silence, and a mono filter plays on each of the two
channels (EDGE-3; the `mono` case without a Pin Mode checks it). Ardour 8 keeps a VST3 plug-in's
default buses. Ardour 9 asks for the track's inputs and, unless they are set
by hand, as many outputs (`request_bus_layout` in its `vst3_plugin.cc`, which
8.12 lacks), but 9.0 masks each request with the bus's default width, 2 for
Convolver (the function is unchanged in 9.1, 9.5 and 9.10 and on Ardour's
master branch, read on 21 November 2026): a mono request (`kMono`, bit 19) arrives as an arrangement with
no channels, which Convolver refuses, and a wider one as stereo. The Ardour
job showed the mono case so at `4a7d4f0` on 21 November 2026
([run 44910071468](https://github.com/jrp2014/convolver/actions/runs/44910071468)):
"it has 0 input and 0 output channels" in the Convolver log, then 2 in, 2 out
and silence. Set by hand, as the Pin Connections window's Manual Config
does (`Route::customize_plugin_insert`, which the script calls for the two
mono VST3 cases), Ardour gives the plug-in a mono output and the mono
example plays. Ardour 8's window can set only the outputs for a VST3 (its
"Audio Input Pins" setting is for plug-ins whose inputs can change, which
9.0 extends to VST3), so one case sets the outputs to 1 and leaves the
input pins as Ardour has them (2), and the other sets the input pins to 1
as well. Ardour 8.4 restarts the plug-in with the new outputs a little
after `customize_plugin_insert` returns, and runs it with the old ones
meanwhile. Until PLUG-42, a preset loaded in between was judged against
2 in, 2 out and refused (the log said "Not loaded"); it was not tried again
when the plug-in restarted at 2 in, 1 out, so the session saved the refusal
and the export was silent. Before the script waited for the restart, this
happened locally on 21 November 2026:

- in 5 of 9 runs with the input pins set as well;
- in 2 of 3 runs with the outputs only, on this branch at `d7a217b`
  (main at `e71e77f` merged in);
- in 2 of 4 runs with the outputs only, with #252's changes (`4ba9673`).

A user sees the change in the window before choosing a filter. So the
script now waits, after setting the channels, until the Convolver log says
the plug-in started with the new outputs (by the first 50 ms poll each
time on 8.4). With the
wait, both cases played within 2.6e-8 of the oracle, locally on 8.4:

- in five runs on `d7a217b`'s VST3;
- in three runs of every VST3 case with #252's changes (`4ba9673`).

The log said 2 in, 1 out with the second input ignored (outputs only), or
1 in, 1 out. The guide asks only for the outputs: that is all Ardour 8's
window can set for a VST3, and on Ardour 9 the input pins make no
difference to what plays. On Ardour 9.0 both played, within 2.1e-8 (outputs only)
and 1.9e-8 (input pins as well) in the Ardour job at `75b615b`
([run 44915756335](https://github.com/jrp2014/convolver/actions/runs/44915756335))
and within 2.14e-8 and 2.05e-8 at `3627960`
([run 44928692792](https://github.com/jrp2014/convolver/actions/runs/44928692792)),
and again at `28dec71`
([run 44931897154](https://github.com/jrp2014/convolver/actions/runs/44931897154)),
whose log lines show, in both, the refused request, then 2 in, 2 out, then
1 in, 1 out.

PLUG-42 keeps such a preset when no other filter plays, and plays it at
the restart. To check that, the wait was switched off in a local copy of
the script and the whole VST3 test run four times on 8.4 with PLUG-42's
VST3 (`42c2f2a`, 21 November 2026): every case of every run matched the
oracle (worst 5.96e-8; the two hand-set mono cases within 2.75e-8). In
one run the outputs-only case met the race: the log says "Request 1:
Loaded a filter for 48000 Hz, 1 in, 1 out. It does not suit the host's
present configuration, so it is kept until it does", then "Started at
48000 Hz, 2 in, 1 out ... Playing a filter for 48000 Hz, 1 in, 1 out",
and the export matched within 2.17e-8. The script keeps the wait, since a
user sees the change before choosing a filter.
The crossover set by hand (2 in, 6 out) still got 2 outputs on Ardour 8.4
and played silence, so the VST3 crossover is not run; for Ardour 9 that
it gets 2 outputs too comes from reading `request_bus_layout`, not from a
run. The script prints
Ardour's natural streams, its count of the plug-in's pins (2 in, 2 out in
every VST3 case, even when the plug-in runs 2 in, 1 out), and the insert's
channels on the track side, for the record; the export, checked against
the oracle, is what the test asserts. For every case it prints the layout
lines the Convolver log gained while recording and while exporting (`Started at`, and any
declined offer, `The host offered ...`), which say what the plug-in was given, and the whole log
when the export fails. Ardour, 8.4 and 9.0 alike, names every VST3
parameter that cannot be automated (Gain mode and Latency) "hidden" and
leaves it out of its generic controls, while its LV2 host lists all four
settings by name; the script prints each input parameter's name, and finds
the VST3 Latency parameter by its shape: the one input with as many entries
as the Latency menu. For each case:

1. `convolver-preset` makes a preset from the fixture's filter: an LV2
   preset bundle on `LV2_PATH`, or a `.vstpreset` in
   `~/.vst3/presets/Convolver/Convolver/`, where Ardour lists VST3 presets
   (`HOME` is a temporary folder). For VST3, Ardour's
   `ardour-vst3-scanner` first indexes the bundle in `~/.vst3`, as Ardour's
   window does when it finds a new one; the headless tools list only
   indexed plug-ins, and only while the module is older than the index in
   whole seconds, so the test dates its copy of the bundle a minute back
   (a bundle built in the same second as the scan was listed as nothing,
   intermittently, in CI). `ardour9-new_session` makes a session whose master bus
   has one channel per plug-in output.
2. [`ardour_session.lua`](../../tests/plugins/ardour_session.lua), run by
   `ardour9-lua` on Ardour's Dummy backend, adds a track with the plug-in,
   loads the preset from Ardour's preset list and sets the case's Latency
   through Ardour's parameter; within 10 seconds Ardour must report that
   latency for the plug-in, without the session being reopened. It records
   the backend's white noise onto the track, turns off the region's fades
   and bypasses the panners. It then starts the take 9600 frames into the
   session, after the ramp Ardour's gain stages make at the start of an
   export (0.3 % low after 1000 frames), and saves the session.
3. [`ardour_reopen.lua`](../../tests/plugins/ardour_reopen.lua), a second
   `ardour9-lua` process, reopens the session: the restored plug-in must
   report the Latency the session was saved with. At Latency 0, the
   default, this shows nothing; the 256 and 1024 cases test the restore.
4. `ardour9-export`, a third process, restores the session, plug-in state
   and Latency included, and exports it offline with Ardour's latency
   compensation.
5. The export must match the direct double-precision oracle applied to the
   recorded take within 1e-5, with no offset (Ardour compensates the latency
   the restored plug-in reports, so a session saved at Latency 1024 plays in
   time) and with the whole tail.

The worst error was 4.7e-8 when the test was written (Linux, Ardour 8.4)
and at most 3.42e-8 in three runs with Ardour 9.0 on 20 November 2026. With
the Latency cases and the VST3, in CI with Ardour 9.0 on 21 November 2026
(`9fe6333`), it was 5.05e-8 for LV2 and 4.68e-8 for VST3.

Ardour 9 takes the new track's route group as an empty `ARDOUR.RouteGroup()`,
as its own scripts pass, where Ardour 8 took `nil`; given `nil`, Ardour 9's
Lua tool crashed (HOST-7), so the script passes each version its form. Ardour
9.0's `new_session` writes the session and then aborts as it exits ("FATAL:
exception not rethrown") before Convolver is loaded: for 7 of 11 sessions
in five CI runs on 20 November 2026. The test accepts that abort, with a
warning, only on Ardour 9.0 (from `ardourN-lua --version`), with exactly
that message after `new_session` has said it created the session, and with
the session file present; any other abort fails. The Lua script then opens
the session, so a damaged one fails there.
[`ardour_harness_tests.py`](../../tests/plugins/ardour_harness_tests.py) (in
pre-commit) checks that rule both ways. HOST-8 drops it once a fixed Ardour
ships.

Ardour 8.4's export sometimes corrupts its heap and aborts at the end
("double free or corruption") when a track has a plug-in, whichever plug-in
it is. On 2026-11-06, with the mono session, this happened in 4 of 40
exports with Convolver, 3 of 30 with Ardour's own a-delay plug-in instead
and 3 of 30 with Convolver and no filter loaded, and in none of 40 with no
plug-in; valgrind found no error in Convolver. The corrupted heap can also
leave the export hung (once in about 100 exports). So an export that Ardour
kills by a signal, or that has not finished after 2 minutes, is tried again,
up to three attempts in all, and each retry is a warning in the log and, in
CI, an annotation on the run. Any other failure, and any difference from the
oracle, fails at once. A failing comparison prints the shift at which the
export matches best and the region's position in the session file; one
local export came out 16 frames early, unexplained so far (HOST-6).

Ardour's configuration and home folder go to a temporary folder;
`CONVOLVER_ARDOUR_KEEP=DIR` keeps the sessions and exports in `DIR`, a new
or empty folder, to inspect. To run it on the LV2 bundle, then on the VST3
bundle of a [VST3 build](build.md#vst3):

```sh
sudo apt-get install --no-install-recommends ardour
python3 tests/plugins/ardour_tests.py build/lv2/convolver.lv2 build/convolver-preset
python3 tests/plugins/ardour_tests.py build-vst3/VST3/Release/Convolver.vst3 build-vst3/convolver-preset
```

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

The GitHub Actions workflow runs the CMake/CTest entry point on macOS and Linux.
Adding a workflow file does not establish that its remote jobs have passed.

## Historical coverage

The tests below use the canonical `historical/` source tree. Earlier local
`tests/*.py` experiments aimed at a separate source snapshot are not the gate.

| Suite | What it establishes | Boundary |
| --- | --- | --- |
| Core | 444 checks against independent double time-domain convolution; partition padding, routing/delays, chunks/reset, complex arithmetic | Actual DSP bodies with portable DFT and platform/file stubs; not real FFTW |
| Host adapters | 44 debug/release cases; narrow PCM, aliases, additive/double output, disconnected inputs/delay history | Actual extracted sample adapters; Boost conversion boundary substituted; not a loaded plug-in |
| Gain | Two unequal route-count cases | Extracted gain routines |
| Branch regressions | Route signs, list display, dither constants, bundled Ooura full/tail round trips | Serial Ooura arithmetic, not the full alternate-backend engine |
| Historical diagnostics | Eight stream-state cases | Extracted diagnostic clauses; the portable parser is fuzzed separately |
| Historical I/O | 32 debug/release cases plus legacy syntax/disabled-library checks | Actual wrapper/table code with mocked libsndfile; no codec or real file-descriptor integration |
| Pipe | 274 argument, failure and EOF accounting checks | Actual entry point/helpers with stream/engine stubs |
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

[The fuzz guide](../../tests/fuzz/README.md) describes the four harnesses and corpus
replay. CI runs each libFuzzer target for 60 seconds on `main` and on pull
requests that change what the targets are built from
([when](#when-pull-requests-run-the-fuzz-targets)), and for 600 seconds each
Monday, with ASan/UBSan and resource bounds. The campaigns run side by side,
at most one per physical core, so each keeps a core to itself for its whole
budget; each log ends with the campaign's `Done N runs` count. The Linux
runner's 4 CPUs are 2 cores with 2 hardware threads each, so two campaigns
run at a time and the step takes about 2 minutes instead of 4 (four at once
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

## Plug-in candidate checks

The read-only candidate workflow builds native preview archives on Windows x64,
Linux x64 and both macOS architectures. It checks runtime dependency closure,
source inventories, final ZIP relocation, the packaged guide's executable
examples (`convolver`, `convolver-preset` and `convolver-equalizer-apo` from a
relocated copy, never replacing existing outputs), a render of each packaged
first-use example by the packaged `convolver` that `--compare` must match with
its `expected.wav`, the shipped first-use presets against the converter's
output, the VST trademark materials (Steinberg's logo file, the block in each
packaged guide that mentions VST, the VST3 bundle's `NOTICE.txt`), and real
SDK validation. The macOS candidates also build and package the Audio Unit:
`package_smoke.py` runs `au.bundle`'s checks on the packaged component, and
`macos_installer.py` installs the `.pkg` on the runner, compares every
installed file with the ZIP, verifies both installed bundles' signatures,
runs `auval -strict` on the installed component and uninstalls it
([what a package holds](releasing.md#what-a-package-holds)). The Linux
candidate also builds the LV2 plug-in against the lv2 headers in the
archive, runs the `lv2.*` tests with the runner's lilv, and
`package_smoke.py` loads the packaged LV2 library and checks its plug-ins
and version against its Turtle files
([`lv2_bundle.py`](../../tests/release/lv2_bundle.py)). Windows also compiles a fixture installer and exercises
changed-directory upgrades and locked-file uninstall recovery. The Linux
candidate is built with networking disabled, from the archive alone, with
CMake's default generator (Unix Makefiles); the
[earlier build](../archive/reviews/2026-11-08-testing-guide-evidence.md#how-the-candidates-were-built-before-november-2026)
is archived. The macOS candidates use Ninja and Windows Visual Studio
(CI-10). Both macOS candidates build on macOS 26 runners (`macos-26` for
arm64, `macos-26-intel` for x86-64) with the newest Xcode there
([compilers and CI machines](build.md#compilers-and-ci-machines), CI-43)
and a macOS 14 deployment target, the
[proposed minimum system](releasing.md#candidates). No CI job runs a
candidate on macOS 14 (GitHub retired that image; CI-19), though the draft
release's clean-machine jobs install the macOS packages on macOS 15, the oldest GitHub has
(REL-11): `verify_artifact.py` fails
any binary whose `minos` is newer than 14.0, but it cannot see a newer macOS
API used without an availability check. See the
[qualification record](releasing.md) for external gates.

The `sources` job first runs the release scripts' contract tests: every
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

The `sources` job then assembles the corresponding source from a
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
`tests/release/prepare_release_tests.py`, `gate_tests.py` and
`clean_machine_tests.py`, in the
candidate workflow's contract checks, cover the refusals on a made-up
candidate, and `candidate_tests.py` that the package phase takes only its
own build phase's work. In the dry run the clean-machine jobs use the pull request's
scripts on the files an earlier tag built; jrp's run uses the tag's own. Only
jrp's manual run from `main` creates a draft
([publishing](releasing.md#publishing-an-unsigned-preview)).

## Evidence from failed CI runs

When a test job fails, the native, VST3, LV2 and Audio Unit workflows keep an
artifact named `test-evidence-<job>-<index>-attempt-<n>` for 14 days (DIAG-1, jrp's review
of 24 October 2026), collected by
[`ci_evidence.py`](../../scripts/ci_evidence.py) from each build folder the job
made: CTest's full output (`Testing/Temporary/LastTest.log`, which holds every
test's output, including sanitizer reports and the failing operation
sequences of the [lifecycle tests](#lifecycle-sequences-plug-7)), the JUnit
report every `ctest` run writes (`--output-junit junit.xml`), the plug-in
tests' Convolver logs (`convolver-*tests.log`, with the `.old` file each
rotates to past 1 MiB), `CMakeCache.txt`, and `identity.txt` (commit, runner
image, compiler and build type). The candidate workflow keeps its own
`diagnostics-<platform>` artifact and the
[debugging symbols](releasing.md#debugging-symbols); the fuzz workflow keeps
its findings.

Advisory checks warn instead of failing, so their jobs pass. When the newest
pluginval pre-release reports problems (`vst3.pluginval` or the acceptance
test) or the LV2 tests fail against the newest upstream lilv, the same
collector runs with `--advisory` and the job keeps an artifact named
`advisory-evidence-<job>-…-attempt-<n>` for 14 days (the VST3 jobs keep a
folder for each pluginval run that reported problems; CI-8, from jrp's
review of 0.5.2). The job summary lists the
tests under "Advisory problem on attempt n". Failed downloads and builds in
those checks leave no test output; their step log is the evidence.

A test's Convolver log should be the file CTest names in the build folder
(`convolver-*tests.log`), written there from the start and never moved or
deleted, so a crash, a sanitizer abort or a timeout that kills the test
leaves it for the collector; a test that copied its log at exit would lose
it then (CI-27, from jrp's review of `f2dc691`). The Audio Unit adapter and
window tests and `vst3.adapter` work this way (CI-28), set `CONVOLVER_LOG`
once, only when run by hand without it, and read what each case added from
an offset (`LogSince` in `tests/plugins/test_log.hpp`). `au.log_evidence`
checks the adapter test's log after an abort and a kill, and
`tests/ci_evidence_tests.py` (in pre-commit) what the collector takes.

## Intermittent failures

A test that fails on one run and passes on the next has a cause, usually a
race or a time limit that a busy runner exceeds; find and fix it rather than
re-running until green. CI does not repeat failed tests automatically, as
that would hide real races like the Audio Unit's lost stop. For a
recognised flake, a failure signature that an open TODO item or an upstream
issue already names as unfixed, the failed job may be re-run once, on the
current commit; if the signature differs or the failure recurs, investigate
it instead ([full CI runs](workflow.md#full-ci-runs), rule 4). The causes found
so far, from CI-22's survey of 1 November 2026 onwards, each with its fix, are
[archived](../archive/reviews/2026-11-08-testing-guide-evidence.md#causes-of-intermittent-failures-found-to-6-november-2026).
Three still apply to new work:

- A Windows build that fails now and then with "The process cannot access
  the file because it is being used by another process" (exit 32) in
  vcpkg's app-local DLL step: an older vcpkg's metrics upload
  ([microsoft/vcpkg-tool#2163](https://github.com/microsoft/vcpkg-tool/issues/2163)).
  The Windows jobs set `VCPKG_DISABLE_METRICS=1`; do the same for local
  parallel builds. If the error comes back with metrics off, it has another
  cause.
- A test that changes an environment variable (`setenv`) while a plug-in's
  worker may read it (`getenv`) races: set such variables once, before any
  unit exists, as the Audio Unit tests do with `CONVOLVER_LOG`.
- A check that the reported value has arrived does not mean the plug-in's
  queued work has finished: the Audio Unit reports a Latency before every
  queued run is done. Before a step that depends on what runs next (a forced
  allocation failure, a count of notifications), wait for the queue to
  finish (`latency_settled()` in `tests/au/adapter_tests.cpp`).
- A forced allocation failure must land only in the code under test: the
  Audio Unit tests fail allocations only on the thread running the Latency
  work's locked part. A failure forced in AudioToolbox, which the work then
  calls and which allocates now and then, most likely ended `au.adapter`
  once with an uncaught `std::bad_alloc` (FFT-7).

To check that two renders hold the same audio, compare the sample data
exactly as stored and check the format, sample rate, channel count and frame count one
by one (`same_audio` in `tests/native/cli_tests.py`), and on failure report
the first differing sample and the largest difference. Compare file bytes,
or any other metadata, only where a requirement says what it must contain.

The package consumer tests each build with `--parallel 2`, so CTest counts
two CPUs for each (`PROCESSORS 2`) and runs fewer other tests beside them.

Every job but the few-second `scope` jobs has a time limit
(`timeout-minutes`): 10 to 30 minutes for most; 45 for the Audio Unit job,
which runs its Release, both sanitizer and PFFFT builds in turn (CI-51), and for
the fuzz job, whose manual runs, lasting as long as asked, keep GitHub's 360
(CI-52); 60 for the native Windows job, the VST3 matrix (which has a
Windows leg), the VST3 sanitizer builds and the release candidates, whose
build-and-verify steps have 40; and 90 for the manual workload
measurements. That is a few
times the longest successful job of the 60 most recent runs (13 minutes, a
candidate). A process that CTest
cannot end then fails the job instead of holding a runner for GitHub's
default of six hours.

When a test job fails, its summary lists the failed tests (or that another
step failed) with the run attempt, and its evidence artifact's name ends in
`-attempt-<n>` ([evidence](#evidence-from-failed-ci-runs)). When a job
passes on a re-run, it says so in its summary and with a "Passed on retry"
warning linking the earlier attempt (`.github/actions/note-retry`). A pass on
re-run means the cause is unresolved, not that there was none.

CTest lists a skipped test under "The following tests did not run"; that
is not a failure. `vst3.pluginval.acceptance` skips itself with pluginval 1
([pluginval](#pluginval)).

## CI triggers

The test workflows run for every pull request, for every push to `main` and
when started by hand; a pull request that changes only documentation skips
their builds and tests ([below](#documentation-only-pull-requests)). The
candidate workflow runs for a pull request only when it changes what the
packages are built from or hold
([below](#when-pull-requests-build-the-candidates)), and the fuzz workflow
only when it changes what the fuzz targets are built from
([below](#when-pull-requests-run-the-fuzz-targets)). The workload
measurement workflow runs only when started by hand, as on each preview's
tag for [the everyday budget](fft-measurements.md#the-everyday-budget)
([supported workloads](fft-measurements.md#supported-workloads)). A commit pushed to a branch that has a pull request runs
once, as part of that pull request; a branch without one gets no automatic
run, so open the draft pull request early ([workflow](workflow.md#before-you-start))
or use Actions, then "Run workflow" on the branch. A draft pull request runs
Lint and the Linux jobs only, and a later push runs only what changed since
the last full run that passed
([drafts and later pushes](#drafts-and-later-pushes)). A new commit on a pull request
cancels the runs still going for the commit it replaces. Runs on `main` and
manual runs are never cancelled this way. Re-run only the latest commit's runs:
re-running an older commit's run cancels the current one.

This keeps the queue short. On the owner's Free plan GitHub runs at most 20
jobs at once across the account's repositories, and only 5 on macOS, and one
commit starts 28 jobs, 6 of them on macOS (27 October 2026). So more macOS
jobs do not shorten the wait, and the native macOS job's FFT backends stay in
one job: splitting them (CI-11, not done) would only make the candidates queue
longer. For the same reason the Audio Unit workflow runs its Release, ASan and
UBSan, and ThreadSanitizer builds in one job (CI-51), so a pull request that
changes the core takes three macOS runners, or five with the candidates,
instead of five or seven.
When the same commit also ran for the branch push, and older
commits kept running, jobs on 22 October 2026 waited a median of 10 minutes for
a macOS runner (up to an hour) while taking about 3 minutes to run.

### Drafts and later pushes

Two rules keep a pull request from rebuilding everything for every push
(jrp, 21 November 2026; measured on that day's pull requests, where 13 of 60
follow-up pushes changed only prose or hand-run scripts and 9 merged `main`,
yet each ran every workflow the pull request needed).

**A draft runs Lint and the Linux jobs** (CI-54). Each gated workflow's
`scope` job answers `full=false` for a draft: the macOS and Windows jobs are
gated on `full`, the matrices that mix platforms (the native `unix` job, the
`vst3` job and the candidates) are listed in the `scope` job and keep only
their Linux entries, and the complete-candidate `collect` job and the Audio
Unit workflow are skipped. Marking the pull request ready
(`ready_for_review`) runs every platform. To see macOS or Windows sooner,
start the workflows by hand on the branch (Actions, then "Run workflow", or
`gh workflow run vst3.yml --ref BRANCH`): a manual run tests the branch head
on every platform.

**A later push carries a passed result forward** (CI-53). Each gated
workflow looks up its own newest run on the same branch that passed and ran
in full, which its `scope` job marks with the step "Full run: later pushes
compare with this commit", and lists the files changed between that run's
commit and this one ([`ci_scope.py`](../../scripts/ci_scope.py),
`carried_from()`). On a pull request, when none of those files needs the
workflow (by the same rules as below), its jobs are skipped, and the
`scope` job's log and summary name the run whose result stands. A page
whose first-use commands a test runs counts as code here, whatever changed
in it. A guide in `docs/use/` changed since then needs the candidates when
it has a marked command or shows an image now or at the commits whose
results stand (that run's commit, and on a pull request the `main` commit
it was merged into), read from GitHub because CI checks out only the last
two commits; when those texts cannot be read, the candidates run (CI-69).
Comparing with the commit before this one instead let a result carry past
a commit that removed an image. On `main`, any change other than
documentation runs every workflow in full as before, so every merge that changes code or tests gets the full
post-merge run; a merge of documentation alone (packaged pages included,
unless the candidates need them) runs Lint. The version bot's `VERSION`
commit after each merge starts no run, so it is left out of that
comparison; the runs started by hand on a release's tag test it. Nothing is carried, and the
workflow runs as before, when no such run exists (a draft's runs do not
count, nor do runs before CI-53), when a newer run of the workflow on the
branch failed (jrp, 23 November 2026: CI fetches tools and SDKs as it runs,
so a failure can be real although no file changed; a cancelled run does not
count, and the next full pass ends it), when the earlier commit is not an
ancestor (a rebase), when 300 or more files changed, when the lookup fails,
for a re-run (attempt 2 or later) and for scheduled and manual runs.

A pull request run tests the branch merged into `main` as it was then (jrp,
23 November 2026, after a docs-only push carried a result tested against an
earlier `main`). A full pull request run records the `main` commit it was
merged into as a notice titled "CI-53 base" on its `scope` job. When `main`
has moved since, a later run also counts as changed every file that landed
on `main` between that commit and the first parent of its own merge, except
the version bot's `VERSION`; so a shared header merged to `main` runs the
workflows, and a page of documentation does not. When the earlier run
recorded no `main` commit, or `main`'s changes cannot be listed (rewritten,
or 300 files or more), nothing is carried. Merging `main` into the branch
changes its code, so it runs again. Each `scope` job makes few API
calls with the run's token (a list of runs, the jobs of the passed runs
among the last ten, the notices of one job, two comparisons, and the
earlier text of any changed guide). Every release and
preview also passes every workflow started by hand on its tag
([publishing](releasing.md#publishing-an-unsigned-preview)).

### Documentation-only pull requests

A pull request that changes only documentation runs Lint, which has every
documentation check: Markdown, links and anchors, the repository rules and the
plug-in identity check. The workflows that build or package start with a short
`scope` job on Linux, which runs [`ci_scope.py`](../../scripts/ci_scope.py) on
the files the pull request changes; their other jobs then show as skipped.
Manual and scheduled runs always run everything; pushes to `main` run
everything unless only documentation changed since the last full run
([above](#drafts-and-later-pushes)).
The `scope` jobs add six short Linux jobs to every commit (a full run was 18
jobs before them); a documentation-only commit starts 7, none on macOS, and one
that changes a packaged page that builds the candidates starts 13, two of them
on macOS.

Documentation here means Markdown files anywhere and everything under `docs/`,
except:

- pages the build's tests read, which run everything: the archived website
  with its two records in `docs/review-2026-10/` (`documentation`), and the
  top-level `README.md`, `examples/first-use/README.md` and
  `docs/use/first-filter.md` when a command marked
  `<!-- first-use-example -->` changes (`examples.first_use` runs those
  commands; CI-35). Other edits to those three pages count as the
  documentation or packaged page each otherwise is;
- Markdown under `tests/upgrade/`, which `upgrade.cli`, `vst3.upgrade`,
  `lv2.upgrade` and the Audio Unit state check read: the version folders
  hash their files, Markdown included (COMPAT-1). It counts with the rest of
  that folder, which runs the native, VST3, LV2 and Audio Unit workflows
  ([below](#pull-requests-for-one-plug-in-format));
- pages copied into the preview packages, which also run the
  [candidate workflow](#plug-in-candidate-checks): everything under `docs/use/`,
  `examples/plugin-presets/README.md` and the Ooura `README.md` (PFFFT's
  `NOTICE.txt` is shipped too, and any change under `portable/third_party/`
  builds the candidates). A page in
  `docs/use/` runs it only when it has a command marked
  `<!-- executable-example -->` or `<!-- refused-example -->`, or shows an
  image, before or after the change: the candidates run those commands from a
  package and check where its images come from. A change to a guide with
  neither is left to Lint
  ([below](#when-pull-requests-build-the-candidates)).

When a test starts reading another page, or the packages gain one, add it to
the lists in `ci_scope.py`. `tests/ci_scope_tests.py` (in pre-commit) checks the
lists against the test and packaging sources and checks that every workflow
run for pull requests, other than Lint, either starts with the `scope` job or
filters its own paths, and that no job in them overrides a skip with
`always()` or `cancelled()`. A job that needs `scope` runs on exactly its
gate; only the advisory jobs the test lists, now the upstream lilv check,
also leave out pull requests, so a required job cannot skip them unnoticed
(CI-49).

No status check is required on `main` at present. If one is made required,
require a job that always reports: a skipped matrix job shows under its
unexpanded name, so a required `ubuntu-latest / clang++ / Debug` would wait
forever on a documentation-only pull request.

### Pull requests for one plug-in format

A pull request that changes only one format's own files, apart from
documentation, runs Lint and that format's workflows; the `scope` job of every
other workflow skips it (CI-13). A change to one workflow file alone runs that
workflow. Anything else in the same pull request runs every workflow, apart
from the [candidates](#when-pull-requests-build-the-candidates) and the
[fuzz targets](#when-pull-requests-run-the-fuzz-targets), which have lists
of their own.

| Files changed | Workflows that build and test |
| --- | --- |
| `plugins/vst3/`, `tests/vst3/` | VST3, and the candidates for the files listed [below](#when-pull-requests-build-the-candidates) |
| `plugins/au/`, `tests/au/` | Audio Unit, and the candidates for the files listed [below](#when-pull-requests-build-the-candidates) |
| `plugins/lv2/`, `tests/lv2/` | LV2 |
| `plugins/editor/mac/` (the macOS window, CI-26) | VST3, Audio Unit and the candidates: only those builds compile it, and their `editor_tests.mm` test it |
| `scripts/release/`, `tests/release/`, `packaging/`, apart from the files other workflows use (CI-34) | the [candidates](#plug-in-candidate-checks) |
| `tests/upgrade/`, the [files kept from releases](../../tests/upgrade/README.md) and their checks (CI-42) | native, VST3, LV2 and Audio Unit, whose `upgrade.cli`, `vst3.upgrade`, `lv2.upgrade` and Audio Unit state check read them |
| `tests/plugins/ardour_*`, the [headless Ardour test](#ardour-headless) (HOST-9) | VST3 and LV2, the only workflows that run it (`ARDOUR_WORKFLOWS`); the fixtures it imports count as shared |
| `scripts/reaper_check.py` and its tests, the [REAPER check](host-testing.md#reaper-from-one-command) jrp runs by hand (HOST-11) | none: Lint's pre-commit runs `tests/reaper_check_tests.py` (`MANUAL`) |
| `scripts/maintenance/`, the [maintenance scripts](../../scripts/maintenance/README.md) jrp runs by hand, and `tests/maintenance_tests.py` (CI-56, CI-57) | none: Lint's pre-commit runs `tests/maintenance_tests.py` (`MANUAL`) |
| `scripts/maintenance/host_doctor.py`, the [host doctor](../../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test) jrp runs before a host test, and `tests/host_doctor_tests.py` (HOST-14) | none: Lint's pre-commit runs `tests/host_doctor_tests.py`, and `tests/maintenance_tests.py` too for a change under `scripts/maintenance/` (`MANUAL`) |
| `scripts/maintenance/signing_secrets.py`, the [signing secrets](../../scripts/maintenance/README.md#the-macos-signing-secrets) script jrp runs on his Mac, and `tests/signing_secrets_tests.py` (REL-25) | none: Lint's pre-commit runs `tests/signing_secrets_tests.py` (also when `scripts/release/macos_signing.py` changes, whose secret names it shares), and `tests/maintenance_tests.py` (`MANUAL`) |
| `scripts/check_repository.py`, `scripts/check_doc_links.py`, `scripts/fold_changes.py` and their tests, the record checks and the [change fragment](workflow.md#change-fragments) folder (DOC-20) | none: only Lint runs them (`RECORD_CHECKS`), through pre-commit and its large-file step (CI-58) |
| `scripts/version_source.py` and `tests/versioning_tests.py`, the [version helper](versioning.md) (DOC-20) | native, whose CTest entry `versioning` runs the tests (`VERSIONING`); pre-commit and the version workflow on `main` run them too |
| `.github/workflows/NAME.yml` | that workflow |

The shared parts are not a format's files: the PLUG-2 harness in
`tests/plugins/`, `plugins/identities.json` (Lint checks the identities on
every pull request) and `tests/vst3/fft_symbols.py`, which the LV2 tests run
too. `tests/ci_scope_tests.py` keeps the map honest: outside a format's
folders and its workflow, only the files it lists, each with its reason, may
name that format's files or its `CONVOLVER_BUILD_` option, and CI may use no
CMake preset but `core-only`. When another build starts using a format's file,
add the file to `SHARED` in `ci_scope.py` or the workflow to
`FORMAT_WORKFLOWS`.

The candidates build and package the VST3 plug-in and the Audio Unit, but a
pull request that changes only their code does not build them unless one of
the files [below](#when-pull-requests-build-the-candidates) changes too.
Release files that other workflows use count as code: `resolve.py`,
`sources.py`, `upstream.py` and `contract.py` in `scripts/release/`, with
which the format workflows fetch their SDKs and tools, `release-policy.json`
and the VST trademark wording that the VST3 build reads. Only the files
`tests/ci_scope_tests.py` lists, each with its reason, may name another
release file, so a new use outside the candidates fails pre-commit; add that
file to `RELEASE_SHARED` in `ci_scope.py`.

The files kept from releases are read only by `upgrade.cli`, registered
wherever the CLI is built, `vst3.upgrade`, registered by the VST3 build,
`lv2.upgrade`, registered by the LV2 build with tests, which the LV2
workflow's sanitizer job runs, and the Audio Unit workflow's Release job,
whose suite includes `upgrade.cli` and whose
[AVAudioEngine step](#avaudioengine-render) restores the Audio Unit state.
`tests/ci_scope_tests.py` lists, each with its reason, the only files
outside `tests/upgrade/` that may name them, and checks that those three
are the only CTest entries that run the checker; when another build starts
reading them, add its workflow to `UPGRADE_WORKFLOWS`
in `ci_scope.py`.

### When pull requests build the candidates

The candidate workflow is the longest: the 13 pull-request runs that built it
on 8 November 2026 took 8 to 24 minutes (median 13; the tag run 42437291088
took 24), with 12 more cancelled by a newer commit, and its two macOS builds hold two of the account's five
macOS runners. So a pull request builds the candidates only when it changes
what they are built from or hold (CI-34, approved by jrp on 8 November 2026):

- release files: `scripts/release/`, `tests/release/`, `packaging/` and the
  candidate workflow itself;
- packaged pages ([above](#documentation-only-pull-requests); a guide in
  `docs/use/` only when it has a marked command or shows an image, before or
  after the change, as jrp chose on 8 November 2026) and the rest of the
  package: `examples/`, `COPYING`, the bundles' `Info.plist.in` and
  notices, `plugins/identities.json`, `tests/plugins/fixtures.py` (it writes
  the packaged examples' audio) and `.gitattributes` (the source archive is
  written with `git archive`);
- files only the candidates' checks run or compile: `scripts/trademarks.py`,
  `tests/au/bundle_tests.py` and `tests/vst3/package_probe.cpp`;
- the macOS window, `plugins/editor/`;
- the build configuration: the top-level `CMakeLists.txt`, `cmake/`, the
  VST3, Audio Unit and LV2 `CMakeLists.txt`, the LV2 bundle's
  `generate_ttl.py` and `VERSION`;
- shipped dependencies: `portable/third_party/`, and `release-policy.json`,
  which names every other one.

Markdown in these folders is still documentation and builds nothing, apart
from the packaged pages. The list is `CANDIDATES` and `RELEASE` in
`ci_scope.py`, and the scope job prints which kind each changed file is.
`tests/ci_scope_tests.py` checks that it covers every source file that only a
`CONVOLVER_PACKAGE_PLUGINS` build reads and every repository file the release
scripts name.

The scope job reads both sides of the merge for a guide: the page as merged
and as it was on the base branch (`git show HEAD^1:PAGE`), so removing a
page's last marked command, or deleting a marked page, still builds the
candidates. A page that exists but cannot be read as UTF-8 on either side
counts as marked. Only `docs/use/*.md` are guides; Markdown in a subfolder
builds the candidates whatever it holds.

Any other change, ordinary code included, can still break a package, so the
candidates keep building for every push to `main` that changes anything but
documentation ([later pushes](#drafts-and-later-pushes)), each Monday and when
started by hand. When a pull request needs them anyway (before jrp tests it
in a host, or when a change might affect what is packaged in a way the list
misses), start "Plug-in distribution candidates" by hand on its branch:
Actions, then "Run workflow", or
`gh workflow run release.yml --ref BRANCH`. That run is not shown among the
pull request's checks; link it in the pull request. A pull request whose
changed files cannot be listed still builds everything.

### When pull requests run the fuzz targets

The fuzz workflow builds four libFuzzer targets and runs each for 60
seconds, about 3 minutes on one Linux runner. Many code pull requests change
nothing the targets read (about a third of the runs measured below), so a
pull request runs them only when it changes what they are built from (CI-34,
chosen by jrp on 18 November 2026):

- the harnesses, seeds and regression inputs in `tests/fuzz/`, and the
  files the workflow runs: `fuzz_campaigns.sh`, `ci_scope.py` and the
  `use-every-cpu` action;
- the sources compiled into the targets: the configuration and list parsers
  (`config.cpp`, `config_parse.cpp`), the audio reader (`sound_files.cpp`,
  `io.cpp`), the state decoder (`state.cpp`) and the headers they include,
  among them `convolver/host.hpp`, and the engine, kernels and FFTW backend,
  which the state decoder's call to `validate_configuration()` brings in;
- the build configuration: the top-level `CMakeLists.txt` and `cmake/`;
- the fuzz workflow itself.

The list is `FUZZED` in `ci_scope.py`. Every run of the workflow checks it
against the targets themselves: `llvm-dwarfdump --show-sources` lists every
file compiled into them, and `ci_scope.py --fuzz-sources` fails if a
repository file among them is missing from `FUZZED`, if a file the build
wrote (a generated header, made from files `FUZZED` may not name) is among
them without its name in `FUZZED_GENERATED`, or if any of the four harnesses
is missing from the list. A new dependency has to be added in a file already
compiled in, so the pull request that adds it runs the workflow and fails
there. `tests/ci_scope_tests.py` (in pre-commit)
checks that every entry exists and that the listed sources include no
unlisted header.

| Event | Fuzz targets | Seconds per target |
| --- | --- | --- |
| Pull request that changes a file in `FUZZED` or `fuzz.yml` | Run | 60 |
| Other pull request | Skipped; the `scope` job says why | — |
| Pull request whose changed files cannot be listed, or that changes nothing | Run | 60 |
| Later push to a pull request, when nothing it needs changed since the last full run that passed | Skipped; the `scope` job names that run ([CI-53](#drafts-and-later-pushes)) | — |
| Push to `main` that changes anything but documentation since the last full run | Run | 60 |
| Each Monday at 06:23 UTC | Run | 600 |
| Started by hand ("Run workflow" on any branch) | Run | the `seconds` input, 600 by default |

The committed seeds and regression inputs still replay through each harness,
without libFuzzer, in every native build (`fuzz.replay.*`,
[below](#which-configurations-run-which-tests)), so every code pull request
still checks the inputs fuzzing has found. Before this change the
pull-request runs of 10 to 18 November 2026 included 37 complete fuzz runs
(median 180 seconds); counting each branch's files as merged, 11 of them, 35
of their 118 runner-minutes, would have been skipped. The job was never the
last to finish, so the saving is in Linux runners and jobs, not in the time
to a result.

### Which configurations run which tests

A local build runs every CTest entry. CI runs each kind of test only where
something that can change its result differs from every other job: the
compiler or its version, build type and flags, architecture, FFT backend,
sanitizer, CMake generator, linked libraries or the package's shape. Plug-in builds compile the core exactly
as native builds do, so a plug-in job whose compiler, flags and backend match
another job runs only its own format's tests. The CTest labels select them.

| Tests | Run in | Not run in |
| --- | --- | --- |
| `repository` label: `versioning`, `identities`, `examples.fixtures`, `documentation` (no build option changes them) | Native full builds with Clang on Linux and macOS and with MSVC on Windows; the release candidates | Native g++, PFFFT, Ooura and Accelerate builds; VST3; Audio Unit |
| `backend-independent` label: `native.load_timing_harness` (the load-timing harness's self-test on made-up records and a mock adapter; no FFT backend, file library or core-only shape changes it, and it takes 20 to 24 s on the macOS runner) | The full build of each native job, and the core-only (Release) build of the Clang jobs on Linux and macOS, whose full build is Debug with sanitizers; Audio Unit; VST3 on macOS and Windows; the candidates | The Accelerate, PFFFT and Ooura builds, and the core-only builds of native g++ and MSVC, whose full build is already Release with the same compiler (CI-41) |
| `consumer` label: `packaging.consumer.*` (the CMake development package) | Every native build | VST3, Audio Unit and the release candidates (none of them ships that package; the candidates' ZIP has its own relocation and smoke tests) |
| Core and CLI suite (`native.*`, `compatibility.corpus`, `upgrade.cli`, `export.*`, `plugins.presets`, `examples.first_use`, `fuzz.replay.*`) | Every native build (except the `backend-independent` label, above), Audio Unit (Release Accelerate, the newest Xcode on `macos-26`), VST3 on macOS (the same on `macos-latest`, which GitHub moves to a newer macOS first; it also covers pull requests that run only the VST3 workflow), VST3 on Windows (Release MSVC with PFFFT and I/O, for x64 and for 32-bit x86), the candidates; `native.ffmpeg_pipe` only in native g++ Release on Linux, the one job that installs FFmpeg | VST3 on Linux (Release with PFFFT has the compiler, flags and image of native g++ Release's PFFFT build; Debug with sanitizers and FFTW those of native Clang Debug) |
| Format and release tests (`vst3.*`, `au.*`, `lv2.*`, `release.*`) | Their format's jobs and the candidates | — |

CTest still runs a fixture's setup when a selected test needs it, so
`ctest -L vst3` runs `examples.first_use` before `vst3.harness`. A new CI
configuration starts from this table: add it where it changes a result, and
give a new build-independent check the `repository` label. Give the
`backend-independent` label only to a test that neither the FFT backend, the
file library nor the core-only shape can change; each job still runs it once
for each build type it has.

### Build targets and test order

Some jobs build only what their tests run. These three targets cover a
format's whole test label, with the CLI for the `examples.first_use` fixture:

| Target | Built by | Tests |
| --- | --- | --- |
| `convolver_vst3_suite` | VST3 on Linux (Release, and Debug with ASan and UBSan) | `ctest -L vst3` (with `CONVOLVER_PACKAGE_PLUGINS`, also what `release.stage` installs) |
| `convolver_au_suite` | Audio Unit with sanitizers | `ctest -L au` |
| `convolver_lv2_tests` | LV2 with ASan and UBSan, and the upstream lilv check | `examples.first_use` and `lv2.*` |

The LV2 and VST3 ThreadSanitizer jobs, the Audio Unit job's ThreadSanitizer build, the lv2lint bundle and the fuzz
workflow name their few targets directly in the workflow; the other jobs build everything.
A test whose program the target does not build fails (CTest reports "Could
not find executable", a Python-driven test its own error), so a new plug-in
test's target goes into its format's target (`au_test_targets` for the Audio
Unit).

Every build and test job uses all the runner's CPUs: the local
[`use-every-cpu`](../../.github/actions/use-every-cpu/action.yml) action sets
`CMAKE_BUILD_PARALLEL_LEVEL` and `CTEST_PARALLEL_LEVEL` to the CPU count
(4 on GitHub's Linux and Windows runners for public repositories, 3 on
`macos-latest`), so the workflows call `cmake --build` and `ctest` without a
count. The LV2 jobs build with Ninja and a bare `--parallel`, which uses
Ninja's own default, also every CPU. The release scripts (`candidate.py`, `build_dependencies.py`,
`source_build.py`) pass the machine's CPU count themselves, unless their
`--jobs` option sets a lower limit for a local build (CI-16,
[preview recipe](build.md#preview-recipe)); `tests/release/jobs_tests.py`
checks the option. The CMake presets
keep `jobs: 2` for local builds; CI passes the count to the core-only preset.

Under `ctest --parallel`, CTest starts the tests that others need first (a
fixture's setup), then the ready tests in decreasing `COST`. The long tests
carry a `COST` of about their longest CI time in seconds, so they start at
once instead of last. Plug-in tests set it where they are defined; the core's
are one list in the top-level `CMakeLists.txt`, before the `check` target,
which skips a name no longer defined, so rename a test there too. Static
analysis runs LLVM's `run-clang-tidy.py` on every portable source the build
compiles, one file per CPU, and fails if any file did
([lint checks](../../CONTRIBUTING.md#formatting-and-analysis)).

### Compiler cache

The Linux and macOS jobs of the native, VST3, Audio Unit and fuzz workflows,
and the LV2 sanitizer jobs, compile through [ccache](https://ccache.dev/), set up by
[ccache-action](https://github.com/hendrikmuhs/ccache-action) and passed to
CMake as the compiler launcher. ccache's own hash covers the compiler, every
flag and every included header, so a cached object is reused only for an
identical compilation; the cache key (workflow, job and matrix entry) only
chooses which earlier cache to start from. Pull requests restore the cache that
`main` saved and never save one, so the repository's 10 GB cache stays bounded
and a pull request cannot change what `main` builds from; pushes to `main`,
scheduled and manual runs save theirs. Each job's log ends with ccache's hit statistics.

The Windows jobs use the Visual Studio generator, which takes no compiler
launcher, and the release candidates are built without a cache, from the
corresponding source alone. Setting `CL=/MP` for their build commands, so
the compiler also builds a project's files side by side, was tried on 16
November 2026 and dropped: the native Windows build was about 25 s faster and
the VST3 one slower, within the runners' variation (CI-38).
