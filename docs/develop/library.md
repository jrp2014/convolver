<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Building and consuming the portable library

[Documentation index](../README.md) · [Implementation map](architecture.md)

**In short:** install Convolver (or add it with `add_subdirectory`), then
`find_package(Convolver REQUIRED COMPONENTS core)` and link
`Convolver::core`. Add the `io` component for sound files and configurations
(needs libsndfile). These two are the installed C++ library. The libraries are
static development packages for the same toolchain, not a stable binary ABI.
The core-only build needs only an FFT library (or none, with PFFFT or Ooura).

The portable package reads its version from [VERSION](../../VERSION). It
provides static C++20 libraries. Before 1.0 a minor version may change the
API, so a version you ask `find_package` for matches only the same minor
version (`0.20` accepts `0.20.x`); from 1.0 it matches any later version with
the same major version (`1.0` accepts `1.4.2`, never `2.0`). Either way this
is not a stable binary ABI promise: rebuild consumers with the same
toolchain and runtime. `BUILD_SHARED_LIBS` does not change these static
targets.

## Core-only build

From a fresh build directory:

```sh
cmake -S . -B build-core -DCMAKE_BUILD_TYPE=Release \
  -DCONVOLVER_BUILD_IO=OFF -DCONVOLVER_BUILD_CLI=OFF
cmake --build build-core --parallel "$(getconf _NPROCESSORS_ONLN)"
ctest --test-dir build-core --output-on-failure
cmake --install build-core --prefix /path/to/convolver-install
```

This builds the core and its C++/consumer tests without looking for libsndfile or
Python. On Linux and Windows FFTW's float library remains required, unless
selecting the built-in `-DCONVOLVER_FFT_BACKEND=PFFFT` or `OOURA`; on Apple the default is
the system's Accelerate, so no FFT library is needed
([which libraries each build uses](build.md#which-libraries-each-build-uses)). Set `-DBUILD_TESTING=OFF` for a
library-only top-level build. Dependency discovery never downloads libraries.

The full default build still includes I/O, CLI, native tests, and documentation
tests; Clang on macOS/Linux additionally enables the historical extraction tests.
`CONVOLVER_BUILD_NATIVE=OFF` retains the historical regression-only mode. Set
`CONVOLVER_BUILD_CLI=OFF` to build libraries without the renderer. Enabling CLI
while disabling I/O is an error. In an existing build directory, cached options
remain explicit: disable legacy/documentation tests as well when converting that
directory into a Python-free core build, or use the core-only preset.

## Installed package

An external application's `CMakeLists.txt` can use:

```cmake
cmake_minimum_required(VERSION 3.20)
project(MyConvolverApp LANGUAGES CXX)
find_package(Convolver REQUIRED COMPONENTS core)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE Convolver::core)
```

Configure the application with `-DCMAKE_PREFIX_PATH=/path/to/convolver-install`
and any separate dependency prefixes. CMake supplies the public include path,
C++20 requirement and static FFT/thread link dependencies. No components means
`core`; even a full installation does not look for libsndfile until requested:

```cmake
find_package(Convolver REQUIRED COMPONENTS core io)
target_link_libraries(my_app PRIVATE Convolver::core Convolver::io)
```

Add a version, such as `find_package(Convolver 1.0 REQUIRED COMPONENTS core)`,
to refuse an installation whose API differs.

The installation does not include `convolver/host.hpp` or `Convolver::host`,
the plug-ins' host layer (planar processing, filter replacement, status
lines, saved state), which the 0.19 previews installed: it changes with the
plug-ins, so it is not a library API (REL-19). Inside Convolver's own build
(`add_subdirectory`) the target is still there for the plug-ins and tools,
with its threading rules in the [plug-in adapter contract](plugin-contract.md#replacement-and-threads),
but it may change in any version. Nor does it include `convolver/advice.hpp`
(`Advice`, a message in its parts), which the previews also installed: no
installed header uses it, and Convolver's exceptions give the same parts as
labelled lines in `what()` ("Cause: ", "Fix: ", "Note: ").

`Convolver::io` provides file/configuration functions and configuration inspection
(`convolver/inspection.hpp`), links libsndfile, and depends on `Convolver::core`.
The `.cfg` loader it is built on is inside `libconvolver_io` itself, so the
package exports no other target (IO-20). Missing required components fail
clearly; optional components can be inspected through `Convolver_core_FOUND`
and `Convolver_io_FOUND`. The package file records whether its own build
included `io`, so a core-only installation over an earlier full one refuses
`io`, saying so, rather than linking the earlier version's I/O library that
was left in the folder (IO-19).
`Convolver_FFT_BACKEND` reports the package's fixed backend. A consumer cannot
switch it without rebuilding the library.

Install exports use relative Convolver paths and recreate dependencies on the
consumer's machine. The installation prefix can move; compatible FFTW/libsndfile
dependencies must still be installed and discoverable. These are development
packages, not self-contained application bundles. Shared dependency DLLs/dylibs
must also be available at runtime. Debug sanitizer packages propagate their
sanitizer link options and are for development with a compatible compiler.

## Source-tree use

```cmake
set(CONVOLVER_BUILD_IO OFF CACHE BOOL "" FORCE)
set(CONVOLVER_BUILD_CLI OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/convolver)
target_link_libraries(my_app PRIVATE Convolver::core)
```

The namespaced targets are identical to installed consumption. Convolver's tests
default to off when included as a subproject, even if the parent uses CTest.
The parent can explicitly enable `CONVOLVER_BUILD_TESTS` if desired. Dependencies
must be provided by installed packages or suitable pre-existing imported targets.

## Using the engine

How to call the libraries once they are linked. The command-line tool's
behaviour is in the [command-line reference](../use/command-line.md).

### Engine API

[engine.hpp](../../include/convolver/engine.hpp) exposes Configuration, FilterPath, Route and Engine.
Construction prepares FFT plans and all processing buffers. `process` takes
interleaved float spans and any frame count, producing the same number of output
frames. Empty input means silence for drain. Input/output spans must not overlap;
there is no in-place mode. `latency_frames()` and `tail_frames()` are separate;
feed their sum as silence after the final nonempty input to drain fully.
`reset()` clears history and delays. Instances have separate state; an individual
instance must not be processed/reset concurrently. Construction and `process`
(and, inside the source build, `HostProcessor::process`) flush subnormal floats to zero on x86-64, 32-bit
x86 with SSE2 arithmetic and AArch64 and restore the calling thread's floating-point mode before they
return ([subnormal numbers](architecture.md#subnormal-numbers)).

This implementation uses non-uniform partitioned overlap-add with
input-spectrum history (small blocks first, larger ones for the rest of the
filter), as described in [the implementation map](architecture.md#processing-data-flow). Every FFT backend (FFTW, Accelerate, PFFFT and Ooura) exposes the same spectrum layout and
scaling; 1/N normalization is applied once when preparing IR spectra. The first
backend measurements are recorded in [the FFT guide](fft-backends.md).

Prepared processing/reset performs no C++ heap allocation; a test guards that
contract. This is not a hard real-time guarantee or instrumentation of every
possible library/system allocation. FFTW planning/destruction is serialized between
these engine instances, outside processing. Accelerate owns an independent setup
per instance, and so does PFFFT. Other FFTW users in the same process
must coordinate their planning too, which is why plug-in builds default to PFFFT
or Accelerate ([plug-in builds](fft-backends.md#plug-in-builds)).

### Resource limits

Resource limits are deliberate: 1..256 channels, 1..768000 Hz, B up to 1048576,
4096 paths/routes, and about 1 GiB of prepared float-equivalent storage. Core IRs
and individual delays are bounded to 67108864 frames. The importer additionally
limits each text file to 1 MiB and all text read per operation to 16 MiB, list nesting to 16, visited entries to 4096, total decoded IR
samples to 64 Mi (a file named by several paths counts once per path, although
it is decoded once), and each delay to 16 Mi frames. Inspection with
`all_configurations` gives every entry that decoding budget, and stops, with a
`limit` error and a selection reason starting "incomplete", before the next
entry once one check has decoded 1 Gi samples in all (cumulative decoding
work, not peak memory; the entry that crosses it is checked in full, so at
most 1 Gi + 64 Mi are decoded), or before an entry that would take it past
16,384 reported filter paths or 131,072 reported routes; a no-match message names at most ten entries and ten
sample rates. Invalid dimensions, arithmetic
overflow and nonfinite inputs/IRs/gains are rejected. DSP overflow is detected by
the CLI's output check; library callers choose their own output policy.
`convolver/engine.hpp` names the shared ones (`max_sample_rate`,
`max_channel_count`, `max_block_frames`, `max_impulse_frames` and
`max_engine_delay_frames`), which the readers, the tools and the plug-ins
check too; saved state checks the sample rate and channel limits.

### FFT plans and wisdom

Library callers can pass `FftOptions` to `Engine`, or call `tune_fft`, then
`export_fft_wisdom`/`import_fft_wisdom`. Core APIs use strings, with file handling
kept in the CLI. Wisdom is global to the FFTW library in the process. Convolver
serializes its own planning, destruction and wisdom access; applications making
other FFTW planner calls must coordinate those too. All preparation belongs
outside the audio callback.

### Inspecting configurations

`convolver::inspect_configuration` in `convolver/inspection.hpp`
(`Convolver::io`) returns the same report as `convolver --inspect`
([inspection](../use/command-line-checks.md#inspecting-and-validating-configurations)),
and the core's `convolver::analyze_configuration` returns latency, tail, FFT
length, accounted storage and partitions for an in-memory `Configuration`.
Set `InspectionOptions::latency_frames` to inspect a specific engine latency.

### Writing files

You can move an open `AudioReader` or `AudioWriter` without changing its
position. Move assignment first closes the destination and can report a
close error. After a move, the original reader reports zero channels,
a zero sample rate and no frame count. The original writer reports no
clipping counts. Closing either does nothing. Reading or writing throws
`std::logic_error` until you assign a new stream to it.
Call `close()` on the writer that now owns the file
to finish the header and check for errors.

`AudioWriter` takes an `OutputEncoding`, a `Container` and a `SampleType`
such as `{Container::flac, SampleType::pcm24}`; `supported()` says which pairs exist ([output formats](../use/command-line-formats.md#output-formats)),
and `available()` whether the libsndfile in use can write a container (only
FLAC can be missing; the writer then throws `std::runtime_error`).
`AudioReader` takes an optional `RawSpec` and a `RawEncoding` for headerless
input ([RAW streams](../use/command-line.md#raw-streams)); the encoding is
ignored for files with a header. `parse_raw_encoding()` and
`raw_encoding_name()` convert between a `RawEncoding` and the names `s16le` to
`f64be`. `sound_file_header()` says whether a file's content is a sound file
(libsndfile recognises it, or it starts with a container marker), opening
regular files only. Headerless `.pcm` and `.raw` filters in a configuration are read with
`ConfigurationSelection::raw_filter_encoding` (`f32le` by default;
[IR file formats](../use/configuration.md#ir-file-formats)); `load_configuration`'s
optional `raw_filters` argument lists those it read, and inspection takes the
same choice in `InspectionOptions` and reports it per path.

`AudioWriter` defaults to plain rounding for integer formats; pass
`QuantizationOptions` to enable dither, noise shaping or valid bits. The
command line's [integer output](../use/command-line-formats.md#integer-formats-dither-and-noise-shaping)
describes what each does and when it can be heard. Unlike the library, the
command line adds triangular dither by default below 20 bits and does not
offer `rectangular`, `second_order` or `sony_sbm`, which the library keeps for
compatibility and comparison with the historical engine. Another choice always
does better: rectangular dither leaves noise that rises and falls with the
signal, second-order shaping is within 1 dB of third-order, and the Sony SBM
curve is at least 3 dB more audible than the best choice. The noise-shaping
coefficients are in [io.hpp](../../include/convolver/io.hpp). `AudioWriter(path, info, format, {}, OutputMetadata{mask})`
writes [speaker labels](../use/command-line-formats.md#speaker-labels); the default
`OutputMetadata{}` keeps the plain header. `estimate_attenuation` in
[engine.hpp](../../include/convolver/engine.hpp) is the calculation behind
`--gain-db auto` and `no-clip` ([attenuation.cpp](../../portable/attenuation.cpp)).
`worst_case_peak` gives `no-clip`'s bound alone, without running the
convolution, and validates the configuration as the engine does (IO-21). Both
include [room for rounding](../use/command-line.md#paths-that-cancel-each-other)
where paths cancel (`cancellation_allowance()` in
[routed_kernels.hpp](../../portable/routed_kernels.hpp)). The
plug-ins' windows show it as the Theoretical peak.
`quantization_headroom` in [io.hpp](../../include/convolver/io.hpp) gives H,
the steps that rounding, dither and noise shaping can add to an integer
sample, by which the command line lowers `no-clip` for integer output.
A `Quantizer` moved from writes zeros until it is assigned again (IO-22);
its `bits` are the significant bits, and it ignores
`QuantizationOptions::valid_bits`, which only the writer reads.

## Presets

`CMakePresets.json` names the common configurations, including `core-only`.
Their prerequisites and commands are in [build from source](build.md#cmake-presets).

## What verifies the package

The `packaging.consumer.*` tests use only CMake and C++, and run under CTest.
`packaging.consumer.install` installs the
current build into a temporary prefix, moves that prefix to a path containing a
space, and each of the other tests builds/runs a separate application against the
installed package, or the source tree, in a directory of its own.
That application compares convolution against a direct oracle. A full package
also exercises a real-file I/O round trip; a core-only package verifies that I/O
cannot be requested. Unknown required and optional components, repeated lookup,
and `add_subdirectory` consumption are covered. The installed applications
build from the installed headers alone: none of the include directories the
package gives is in the source tree, and neither `convolver/host.hpp` nor
`convolver/advice.hpp` is found (REL-19).
`stale-io` stands for a core-only installation over an earlier full one: the
I/O files left in the folder must not satisfy a request for `io`, which fails
saying the package was built without it (IO-19). A consumer that asks for a
missing component is checked while it configures, where the refusal and its
message are, and is not built. Nor is `source-no-ctest`, whose parent project
does not use CTest: it only has to configure without enabling Convolver's
tests or defining `BUILD_TESTING`, and `source-core` builds the same sources
(CI-78). Every consumer that is built must register and pass its
convolution test (CI-65). Core consumers disable Python
and libsndfile package discovery explicitly. The source example is in
[`tests/consumer`](../../tests/consumer).

Where the command-line tools are built (`CONVOLVER_BUILD_CLI`),
`packaging.consumer.installed-tools` also runs the installed `convolver -h`,
`convolver-preset --version` and `convolver-preset -h` from the relocated
prefix and checks what each prints (IO-18). On Windows it puts the build's
tool folder on `PATH` only so that the installed programs find vcpkg's
DLLs.

The test builds small secondary projects, so build the primary targets before
running CTest. Disable `CONVOLVER_PACKAGE_TESTS` for cross builds which cannot
execute test applications, or disable all tests. Tests inherit the selected
compiler, generator, SDK, dependency prefixes and Windows toolchain/triplet.
The normal GitHub matrix runs these checks on Linux, Windows and macOS; Apple
also exercises Accelerate. CI results belong to the specific tested commit.

## Optional plug-in distributions

The `release-vst3` preset enables the separate `PluginDistribution` installation
component. It stages the SDK bundle, `convolver-preset`, `convolver-equalizer-apo`, presets,
notices and user guide (with the presets and Equalizer APO guides);
it does not replace the C++ library exports above. See the
[source recipe](build.md#preview-recipe) and [preview qualification record](releasing.md).
