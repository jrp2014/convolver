<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Build from source

[Documentation index](../README.md) · [Implementation map](architecture.md) · [Testing](testing.md)

For anyone, person or coding agent, who builds Convolver from source: the
command-line tool, the libraries, the tests, a plug-in or a preview package.
Build recipes live on this page; other pages link here instead of repeating
them.

**In short:**

- Install CMake 3.20 or later, a C++20 compiler, libsndfile, Python 3.8 or
  later and, except on macOS, FFTW (single precision), then run the three
  commands under [everyday build](#everyday-build).
- On macOS, every build uses Apple's own Accelerate for the FFT; FFTW is an
  option there. Elsewhere the tools use FFTW and the plug-ins a built-in FFT.
  [Which libraries each build uses](#which-libraries-each-build-uses) explains
  the choices and how to change them.
- Contributors and agents use the [sanitizer build](#sanitizer-build-for-changes)
  for changes, and a Release build for measurements.
- A plug-in build adds one option and that format's SDK: see
  [plug-ins](#plug-ins). Plug-ins need no FFTW.
- Configuration downloads nothing, except PFFFT's newest release in a fresh
  PFFFT build ([FFT backend](#fft-backend)). Other missing dependencies stop
  CMake with a message naming what to install.
- CI and the preview packages keep every library, compiler, runner image and
  tool on its newest formal release; see
  [supporting libraries](#supporting-libraries) and
  [compilers and CI machines](#compilers-and-ci-machines).

Contents: [choose a build](#choose-a-build) ·
[dependencies](#dependencies) ·
[which libraries each build uses](#which-libraries-each-build-uses) ·
[everyday build](#everyday-build) ·
[sanitizer build](#sanitizer-build-for-changes) · [presets](#cmake-presets) ·
[FFT backend](#fft-backend) · [Windows](#windows) · [options](#build-options) ·
[targets and installing](#targets-and-installing) · [plug-ins](#plug-ins) ·
[supporting libraries](#supporting-libraries) ·
[compilers and CI machines](#compilers-and-ci-machines) ·
[preview recipe](#preview-recipe) ·
[when a build fails](#when-a-build-fails)

## Choose a build

| You want | Use |
| --- | --- |
| The `convolver` command-line tool | [Everyday build](#everyday-build) |
| To change the code (people and agents) | [Sanitizer build](#sanitizer-build-for-changes), then [testing](testing.md) |
| Only the C++ libraries, for your own program | [Library guide](library.md#core-only-build) |
| No FFT library at all | Add `-DCONVOLVER_FFT_BACKEND=PFFFT` or `OOURA` ([FFT backend](#fft-backend)) |
| FFTW's tuned plans on macOS | Add `-DCONVOLVER_FFT_BACKEND=FFTW` ([which libraries](#which-libraries-each-build-uses)) |
| A VST3, Audio Unit or LV2 plug-in | [Plug-ins](#plug-ins) |
| The exact recipe used for preview packages | [Preview recipe](#preview-recipe) |

## Dependencies

| Platform | Command |
| --- | --- |
| macOS (Homebrew) | `brew install cmake libsndfile` (add `fftw` only to [build with FFTW](#which-libraries-each-build-uses)) |
| Debian or Ubuntu | `sudo apt-get install cmake g++ python3 libfftw3-dev libsndfile1-dev` |
| Windows | vcpkg; see [Windows](#windows) |

Contributors on Ubuntu also need the tools the checks use:
`sudo apt-get install libclang-rt-18-dev` for the default Clang 18 compiler.
Match the runtime package to your compiler if it differs. Install the latest
stable formatting and analysis tools using the
[contributor instructions](../../CONTRIBUTING.md#formatting-and-analysis).
Claude Code cloud sessions install all of these, and the newest CMake from
PyPI ahead of Ubuntu's older one, through `.claude/hooks/session-start.sh`,
which records what it installed and each step that failed in
`~/.cache/convolver-setup.txt`; add any new build or test dependency there
and to the CI workflow in the same pull request.

Use `-DCMAKE_PREFIX_PATH=/path/to/dependencies` for libraries installed
somewhere CMake does not look. CMake finds FFTW3f and SndFile package configs,
then falls back to searching for the libraries and headers (and pkg-config for
libsndfile). FFTW builds need FFTW's **single-precision** library even if the
double-precision one is installed.

On 64-bit Arm, Ubuntu's FFTW package plans transforms very slowly. For faster
planning, build single-precision FFTW with `--enable-armv8-cntvct-el0` in
place of `--with-slow-timer` when running FFTW's `./configure`.

## Which libraries each build uses

Convolver needs two kinds of library: an FFT library for the convolution, and a
sound-file library to read filter files and to read and write audio. On macOS
it prefers what macOS already includes, so a Mac build needs no FFT library
installed and a Mac package ships none. The libraries the other platforms use
stay available as build options: the fallback when you need something only
they offer.

| What you build | FFT on macOS | FFT on Linux and Windows | Sound files |
| --- | --- | --- | --- |
| The command-line tools (`convolver`, `convolver-preset`, `convolver-equalizer-apo`) and the C++ libraries | Accelerate | FFTW, or PFFFT when a plug-in is built in the same tree, as in the preview packages: one backend serves every target in a build | libsndfile, on every platform (the core library alone needs none) |
| VST3 plug-in | Accelerate | PFFFT (built in) | For the file chosen in its window: AudioToolbox (macOS's own) on macOS, libsndfile on Linux and Windows, so configuring it there needs `CONVOLVER_BUILD_IO` on; a preset or saved project needs none |
| Audio Unit (macOS only) | Accelerate | Not built | AudioToolbox (macOS's own), for the filter file chosen in its window; a preset needs none |
| LV2 plug-in | Accelerate | PFFFT (built in) | libsndfile, for the filter file chosen in the host |

What to change, and why you might:

- **FFTW on macOS:** `brew install fftw`, then configure with
  `-DCONVOLVER_FFT_BACKEND=FFTW`. The command-line tool then offers tuned FFT
  plans and saved wisdom ([FFTW plan tuning](../use/command-line-fft-tuning.md)),
  which only FFTW has; an FFTW built for your CPU can also be faster for long
  filters ([measurements](fft-backends.md#accelerate-by-default-on-macos)).
- **No FFT library at all,** anywhere: `-DCONVOLVER_FFT_BACKEND=PFFFT`, the
  plug-ins' choice on Linux and Windows (SIMD, built in), or
  `-DCONVOLVER_FFT_BACKEND=OOURA` (plain C++, built in, slower)
  ([built-in FFTs](fft-backends.md#pffft-on-linux-and-windows)).
- **libsndfile in the Audio Unit:** `-DCONVOLVER_AU_FILE_READER=LIBSNDFILE`
  reads the files chosen in its window as `convolver-preset` reads them, to
  compare with the other platforms or to work around a macOS reader problem
  ([Audio Unit](#audio-unit)). The component then needs libsndfile wherever
  it runs, so CMake warns.
- **Accelerate** is chosen by default on macOS; `-DCONVOLVER_FFT_BACKEND=ACCELERATE`
  (or the `accelerate` presets) names it explicitly.
- **FFTW in a plug-in** works but makes CMake warn: a plug-in shares its process
  with the host and other plug-ins, which may use the same FFTW, and FFTW's
  planner is not thread-safe ([plug-in builds](fft-backends.md#plug-in-builds)).
- **Sound files:** the tools use libsndfile on macOS too, so they read and
  write the same formats on every platform. There is no option to replace it.
  macOS's own AudioToolbox (its ExtAudioFile API) can read and write sound
  files too, but it is not used for the tools, by choice:
  - Reading with it alone gains nothing: the tools write every output file
    with libsndfile, so a Mac build would still need libsndfile, and would
    have two readers to keep in agreement.
  - Writing with it as well would remove libsndfile from Mac builds of the
    tools, but at the cost of a second writer used only on macOS, whose
    formats, headers and options differ in small ways from libsndfile's,
    with its own tests. Linux and Windows would still need libsndfile, and
    the preview packages already ship it beside the tools, so users install
    nothing either way.

  AudioToolbox pays off only where a build reads files but writes none and
  must load with nothing installed beside it, such as a plug-in that opens
  filter files itself.

One FFT library serves the whole build: a build that includes a plug-in uses
the plug-in's choice for the tools as well, so build the tools separately for
FFTW (on macOS with `-DCONVOLVER_FFT_BACKEND=FFTW`). The preview packages are
such builds: everything in them uses Accelerate on macOS and PFFFT on Linux
and Windows ([preview recipe](#preview-recipe)). `convolver --version` names the FFT library and libsndfile version a
binary uses. All the FFT libraries give the same results within a small tested
tolerance ([FFT guide](fft-backends.md#correctness-evidence)).

## Everyday build

From the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel "$(getconf _NPROCESSORS_ONLN)"
ctest --test-dir build --output-on-failure
./build/convolver --version
```

`--version` names the FFT backend and the linked library versions. To check
the result, run the [first-use examples](../use/first-filter.md) and
compare its output with the expected file beside it.

If Clang is your default compiler on macOS or Linux, the default build also
runs the historical regression tests, which need Clang's sanitizer runtimes.
When configuring stops with "Clang with ASan/UBSan runtimes is required for
legacy tests", install them (`libclang-rt-18-dev` for Clang 18 on Ubuntu) or
add `-DCONVOLVER_LEGACY_TESTS=OFF`.

## Sanitizer build for changes

Build and test every change to C++, CMake or the tests CTest runs this way
before pushing; prose and tooling changes need less
([verification for each kind of change](workflow.md#verification-for-each-kind-of-change)).
It instruments the native
targets with AddressSanitizer and UndefinedBehaviorSanitizer (at `-O1` in
`Debug` builds, keeping frame pointers and `assert()` checks active so
long-running numerical and decay-time tests finish much faster) and runs the
historical regression tests too:

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DCONVOLVER_SANITIZERS=ON
cmake --build build --parallel "$(getconf _NPROCESSORS_ONLN)"
ctest --test-dir build --output-on-failure --parallel 4
```

Give `--parallel` the CPU count, as these commands do. Without a number,
CMake's default Makefile generator starts every compile it can at once: on a
4-core, 16 GB cloud session that was up to 16 compiles for this build and 64
for a VST3 and LV2 build, and the bounded build took 10 to 18% less time and
a third of the memory (CI-135). `CMAKE_BUILD_PARALLEL_LEVEL` does not limit a
bare `--parallel`; it sets the count only when `--parallel` is left out.

### Faster rebuilds

With LLVM's linker (LLD, of the same release as `clang++`) and ccache
installed, add two options when you configure a new build folder:

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DCONVOLVER_SANITIZERS=ON -DCMAKE_LINKER_TYPE=LLD -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
```

They change how fast the build runs, not what is compiled or tested. On a
4-core cloud session, rebuilding after an edit to `portable/engine.cpp` took
2.4 s instead of 6.2 s, and a clean build of a second worktree 18 s instead of
76 s (25 December 2026; the first build of all still takes about 76 s).
`CMAKE_LINKER_TYPE` needs CMake 3.29. Claude Code cloud sessions install both
tools and let worktrees share the cache, so a compiler message or backtrace
there may name a source file by its relative path.

Use a separate Release build for timing and benchmarks. A plug-in built with
sanitizers can be loaded only by programs built with the same sanitizers (the
tests), not by a host or a validator such as `auval`.

What the tests establish, and which ones a change needs, is in
[testing](testing.md); the lint and formatting checks are in
[CONTRIBUTING](../../CONTRIBUTING.md#lint-checks).

## CMake presets

`CMakePresets.json` names the common configurations. Presets use the Ninja
generator, so install Ninja first; on Windows run them from a Visual Studio
developer shell. The ordinary `cmake -S . -B build` commands also work with
Makefiles and Visual Studio. Each preset has matching configure, build and test
presets and builds into `build/presets/NAME`:

| Preset | What it builds |
| --- | --- |
| `release` | Everything in the default configuration, Release |
| `debug-sanitizers` | The same, Debug with ASan and UBSan (GCC or Clang) |
| `core-only` | Core library and its C++ and package-consumer tests; no libsndfile or Python |
| `accelerate`, `accelerate-debug` | Apple's Accelerate FFT, named explicitly (macOS, where it is already the default) |
| `pffft` | The built-in PFFFT, the plug-ins' FFT on Linux and Windows, so no FFT library is needed |
| `ooura` | The built-in Ooura FFT, so no FFT library is needed |
| `release-vst3` | The VST3 distribution; needs the SDK path ([VST3](#vst3)) |

```sh
cmake --list-presets
cmake --preset debug-sanitizers
cmake --build --preset debug-sanitizers
ctest --preset debug-sanitizers
```

The sanitizer presets need GCC or Clang; the Accelerate presets need macOS. Pass
`-DCMAKE_PREFIX_PATH=...` at configure time for local dependencies. Keep personal
paths and toolchain overrides in `CMakeUserPresets.json` (ignored by Git),
inheriting one of the checked-in presets.

## FFT backend

One FFT library serves every target in a build, chosen with
`-DCONVOLVER_FFT_BACKEND`:

| Value | Meaning |
| --- | --- |
| `AUTO` (default) | Accelerate on macOS; elsewhere FFTW, except in a plug-in build: PFFFT |
| `FFTW` | FFTW's single-precision library |
| `ACCELERATE` | Apple's Accelerate framework (macOS only); searches for and links no FFTW |
| `PFFFT` | PFFFT, built into the library (upstream C; SSE on x86-64, NEON on 64-bit ARM, Apple silicon included), with Ooura's transform for lengths under 32 points; the only remaining dependency is libsndfile for the CLI. On macOS an option beside Accelerate for the plug-ins too ([PFFFT](fft-backends.md#pffft-on-linux-and-windows)) |
| `OOURA` | Ooura's FFT, built into the library: plain C++, no SIMD, slower than PFFFT; the only remaining dependency is libsndfile for the CLI |

The choice is fixed when building, not at run time. On macOS `AUTO` prefers
Accelerate, part of macOS; pass `FFTW` for FFTW's tuned plans
([which libraries each build uses](#which-libraries-each-build-uses)). Plug-in builds avoid FFTW
because a plug-in shares its process with the host and other plug-ins, which
may use the same FFTW, and FFTW's planner is not thread-safe; selecting FFTW for
a plug-in build makes CMake warn. PFFFT's sources are C, so a PFFFT build
also needs a C compiler: CMake takes the one beside the C++ compiler (`clang`
beside `clang++`, `gcc` beside `g++`) unless `CMAKE_C_COMPILER` or `CC`
names another, so that sanitizer runtimes match. The
[FFT guide](fft-backends.md) has the numerical contract and the measurements.

A fresh PFFFT build needs Git, Python 3.8+ and network access at configure
time. The release resolver selects the newest stable upstream tag, downloads
the archive for its exact Git revision, and records its SHA-256 in
`_deps/pffft/.convolver-source.json` under the build directory.
Reconfiguring that directory reuses the recorded source offline. Start in a
new build directory to pick up a later release.

For an offline build, pass `-DCONVOLVER_PFFFT_SOURCE_DIR=/path/to/pffft`
to reuse a source directory unpacked by the resolver. From the root of an
extracted corresponding source package, prepare that directory with:

```sh
python3 convolver/scripts/release/sources.py --lock source-manifest.json \
    --cache dependencies --destination unpacked pffft
```

Point CMake at `unpacked/pffft`. Release candidates use their archived
sources this way. Other FFT backends
skip PFFFT resolution.

## Windows

With an existing vcpkg installation, in a Visual Studio developer terminal:

```powershell
vcpkg install fftw3:x64-windows 'libsndfile[core]:x64-windows'
cmake -S . -B build -A x64 "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows -DCONVOLVER_LEGACY_TESTS=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

If a parallel build fails now and then with "being used by another process"
in vcpkg's app-local DLL step, set `VCPKG_DISABLE_METRICS=1` (an older vcpkg
bug; see [intermittent failures](ci.md#intermittent-failures)).

With a Visual Studio generator, executables are in `Release/` below the build
folder. Plug-in builds on Windows use static libraries with the dynamic MSVC
runtime ([VST3](#vst3)). Use a fresh build folder when changing triplets.

Package-manager versions change over time; `--version` records the ones
linked. The [preview recipe](#preview-recipe) builds its libraries from
source and records exactly which releases it used.

### 32-bit Windows

A 32-bit (x86) build, for 32-bit hosts, takes `-A Win32` and a 32-bit
triplet instead, such as `x86-windows`, or `x86-windows-static-md` for a
plug-in. For the VST3 plug-in, as CI builds it (with the SDK unpacked as
in [VST3](#vst3)):

```powershell
vcpkg install 'libsndfile[core]:x86-windows-static-md'
cmake -S . -B build-x86 -A Win32 -DCONVOLVER_BUILD_VST3=ON `
  -DCONVOLVER_VST3_SDK=C:/path/to/vst3sdk `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x86-windows-static-md -DCONVOLVER_LEGACY_TESTS=OFF
cmake --build build-x86 --config Release
ctest --test-dir build-x86 -C Release --output-on-failure
```

A plug-in build chooses PFFFT by default, as on x64.

The plug-in is `build-x86\VST3\Release\Convolver.vst3`, with its library
in `Contents\x86-win`. CI builds and tests this configuration (CI-71), and
the [preview recipe](#preview-recipe) builds the `windows-x86` package
from source with the same generator platform (REL-28). What differs from
x64:

- **FFT:** PFFFT uses its 4-wide SSE code on 32-bit x86 as on x64; Ooura
  works too. vcpkg offers FFTW for 32-bit (`fftw3:x86-windows`), but no
  32-bit build with it has been tried ([FFT limits on 32-bit
  x86](fft-backends.md#32-bit-x86)).
- **Kernels:** the AVX2 multiply-add kernels are x86-64 only, so a 32-bit
  build always uses the baseline ones and costs more processor time.
- **Instructions:** Visual Studio's `cl.exe` compiles 32-bit code for SSE2
  by default, which PFFFT's SSE code and subnormal flushing need
  ([subnormal numbers](architecture.md#subnormal-numbers)); clang-cl needs
  `/arch:SSE2`, and GCC (MinGW) `-msse2 -mfpmath=sse`. Without SSE2 float
  arithmetic, processing keeps gradual underflow and `native.denormals`
  fails.
- **pluginval:** its Windows release is 64-bit only, so it cannot load the
  32-bit plug-in; the SDK's validator, built for 32-bit with the plug-in,
  checks it instead.

## Build options

| Option | Default | Purpose |
| --- | --- | --- |
| `CONVOLVER_BUILD_NATIVE` | ON | Enable portable targets; OFF keeps only the historical regression tests |
| `CONVOLVER_BUILD_IO` | ON | libsndfile and configuration adapter |
| `CONVOLVER_BUILD_CLI` | Same as I/O on first configure | Command-line renderer; requires I/O |
| `CONVOLVER_FFT_BACKEND` | AUTO | See [FFT backend](#fft-backend) |
| `CONVOLVER_PFFFT_SOURCE_DIR` | empty | Use an already unpacked PFFFT release with its source record ([FFT backend](#fft-backend)) |
| `CONVOLVER_BUILD_VST3` | OFF | VST3 adapter; see [VST3](#vst3) |
| `CONVOLVER_VST3_SDK` | empty | VST3 SDK source folder, with its submodules |
| `CONVOLVER_BUILD_LINUX_WINDOW` | OFF | On Linux, the plug-in window (VST3-13): the VST3 view that starts a window program, and the Qt 6 and GTK 4 window programs where those toolkits are installed; see [the Linux window](#the-linux-window-prototype). The Linux package is built with it |
| `CONVOLVER_VST3_RUNTIME_VALIDATION` | ON | Run the SDK tools that load the bundle; turn off where local policy rejects ad-hoc-signed code |
| `CONVOLVER_PLUGINVAL`, `CONVOLVER_PLUGINVAL_ARGS` | empty | Optional pluginval executable and extra options for the host-compatibility tests |
| `CONVOLVER_BUILD_AU` | OFF | Audio Unit adapter (macOS); see [Audio Unit](#audio-unit) |
| `CONVOLVER_AU_SDK` | empty | AudioUnitSDK source folder |
| `CONVOLVER_AU_FILE_READER` | AUDIOTOOLBOX | How the Audio Unit reads the filter files chosen in its window: `AUDIOTOOLBOX` (macOS's own) or `LIBSNDFILE` (as the tools and the other platforms read them; needs I/O, and the component then needs libsndfile wherever it runs); see [Audio Unit](#audio-unit) |
| `CONVOLVER_BUILD_LV2` | OFF | LV2 adapter; see [LV2](#lv2) |
| `CONVOLVER_LV2_SDK` | empty | lv2 source folder whose `include/` holds the headers, in place of the `lv2` package that `pkg-config` finds; release candidates use the one in the corresponding source |
| `CONVOLVER_PACKAGE_PLUGINS` | OFF | Stage the VST3 bundle, tools and examples for distribution, with the Audio Unit and LV2 bundle when they are built |
| `CONVOLVER_RELEASE_CHANNEL` | `developer-preview` | The release policy's channel, from which the package's `VERSION.txt` says whether it is a developer preview (`developer-preview`) or a release (any other); `candidate.py` sets it ([what a package holds](releasing.md#what-a-package-holds)) |
| `CONVOLVER_DISTRIBUTION_LICENSE_DIR` | empty | Dependency notices from `build_dependencies.py`, for packaging |
| `CONVOLVER_DEBUG_SYMBOLS` | OFF | Compile Release code with debug information and keep the packaged binaries' symbols in `symbols/` in the build folder, outside everything installed; release candidates set it ([debugging symbols](releasing.md#debugging-symbols)) |
| `CONVOLVER_BUILD_FUZZERS` | OFF | Clang libFuzzer targets; requires I/O |
| `CONVOLVER_BUILD_BENCHMARKS` | OFF | Build `convolver_benchmark`, `convolver_kernel_benchmark`, `convolver_fft_order_benchmark` (FFT-10), `convolver_estimate_benchmark` (the noise estimate, PERF-23), `convolver_callback_peaks_benchmark` (PERF-68) and the PERF-2 experiment `convolver_long_reverb_benchmark`, and `convolver_callback_benchmark` when the I/O adapter is built; in a VST3 build with tests, also `convolver_vst3_restore_benchmark` (a host's playback start step by step, PERF-22) |
| `CONVOLVER_BENCHMARK_ZITA` | OFF | With `CONVOLVER_BUILD_BENCHMARKS` on, build [`convolver_zita_benchmark`](fft-measurements.md#comparing-with-zita-convolver) on Linux. Requires the zita-convolver 4 development package. zita-convolver is GPL-3.0-or-later, so this benchmark binary is too; it is never installed or packaged |
| `CONVOLVER_FFTCONVOLVER_DIR` | empty | A checkout of FFTConvolver (KlangFalter's engine, MIT) to compare in `convolver_long_reverb_benchmark`; [`run_long_reverb.sh`](../../tests/native/benchmarks/run_long_reverb.sh) fetches a pinned copy |
| `CONVOLVER_AVX2_KERNELS` | ON when targeting x86-64 | Also compile the multiply-accumulate kernels for AVX2 with FMA and use them on CPUs that have both; output then differs from the baseline kernels by float rounding only, below -120 dBFS ([measurements](fft-backends.md#compiler-flags-and-avx2-kernels)) |
| `CMAKE_OSX_DEPLOYMENT_TARGET` | 15.0 on macOS, unless `MACOSX_DEPLOYMENT_TARGET` is set | The oldest macOS the binaries run on, the same for every target and the packages ([candidates](releasing.md#candidates)); set it on the first configure, as CMake reads it before `project()` |
| `BUILD_TESTING` | ON at top level | Master test switch |
| `CONVOLVER_BUILD_TESTS` | ON at top level; OFF as a subproject | Convolver test targets, subject to `BUILD_TESTING` |
| `CONVOLVER_PACKAGE_TESTS` | ON | Installed, relocated and source-tree C++ consumer tests |
| `CONVOLVER_DOCUMENTATION_TESTS` | Same as I/O on first configure | Historical documentation checks; requires Python |
| `CONVOLVER_SANITIZERS` | OFF | ASan and UBSan for native targets with GCC or Clang, and for the plug-in adapters and their tests (`convolver_sanitize()`): the Audio Unit's component and AudioUnitSDK too; for VST3, the adapter as its tests compile it (the bundle's own sources and the SDK are not compiled with them, but the bundle links the instrumented core), and the SDK tools that load the bundle do not run, whatever `CONVOLVER_VST3_RUNTIME_VALIDATION` says, since they cannot load an instrumented one |
| `CONVOLVER_WARNINGS_AS_ERRORS` | ON when the environment variable of that name is ON on first configure, as CI sets it; OFF otherwise | A compiler warning in Convolver's own sources fails the build (`-Werror`, `/WX`); see [compilers and CI machines](#compilers-and-ci-machines) |
| `CONVOLVER_LEGACY_TESTS` | ON with I/O and native Clang on macOS/Linux; OFF elsewhere | Historical extraction harnesses |
| `CONVOLVER_EQUALIZER_APO_BENCHMARK`, `CONVOLVER_EQUALIZER_APO_CONFIG` | empty | Optional Equalizer APO `Benchmark.exe` and its config folder, for `export.equalizer_apo.runtime` on Windows |

Cached options stay set in an existing build folder. When turning a full build
folder into a Python-free core build, turn the legacy and documentation tests
off too, or use the `core-only` preset.

## Targets and installing

| Target | Builds |
| --- | --- |
| `convolver_core`, `convolver_io` | The static libraries the package installs |
| `convolver_host` | The plug-ins' host layer, a static library used inside the source build only |
| `convolver_cli` | The `convolver` executable |
| `convolver_stream` | [Live PCM and local control](#live-pcm-and-local-control), built with the CLI, excluded from installation |
| `convolver_preset_tool`, `convolver_equalizer_apo` | The `convolver-preset` and `convolver-equalizer-apo` tools; built with the CLI |
| `convolver_doctor` | `convolver-doctor.exe` on Windows, staged in Windows packages' `bin/` |
| `convolver_window_qt6`, `convolver_window_gtk4` | The Linux VST3 window programs, built with `CONVOLVER_BUILD_LINUX_WINDOW=ON` where Qt 6 / GTK 4 are installed |
| `convolver_callback_peaks_benchmark` | [Compare callback schedules](fft-measurements.md#callback-peaks) (PERF-68) with `CONVOLVER_BUILD_BENCHMARKS=ON` |
| `check` | The native tests, then runs CTest |

`cmake --install build --prefix /desired/prefix` installs the three tools,
the core and I/O libraries, their headers and the CMake package (not the host
layer), with the licences of what they contain in `share/doc/Convolver/licenses/`
(Convolver's; Ooura's in an Ooura or PFFFT build; PFFFT's in a PFFFT build). The libraries are static and their shared
dependencies must stay installed: this is a development install, not a
self-contained application. Using the libraries from another project is in the
[library guide](library.md).

### Live PCM and local control

The experimental `convolver-stream` processes audio as it arrives. Build
the [everyday configuration](#everyday-build); no package holds it.
To try the local controls with silence on macOS or Linux, run this from
the source root and open the link printed on standard error. Stop with
Ctrl-C.

```sh
python3 scripts/stream_player.py 48000 2 2 examples/first-use/stereo/filter.cfg examples/first-use/mono/impulse.wav < /dev/zero > /dev/null
```

The same on Windows, in a Command Prompt, with the Release build of the
[Windows section](#windows):

```bat
python -c "import sys; [sys.stdout.buffer.write(bytes(65536)) for _ in iter(int, 1)]" | python scripts\stream_player.py 48000 2 2 examples\first-use\stereo\filter.cfg examples\first-use\mono\impulse.wav > NUL
```

In PowerShell, pipes carry PCM unchanged from version 7.4 only; earlier
ones turn it into text. `--engine PATH` names a build elsewhere.

This check runs at the speed of the pipes. For listening, replace the
input and output redirections with pipes from a paced source and to a
player that takes interleaved little-endian 32-bit float PCM. The three
numbers are the rate in Hz and the input and output channel counts.
The first filter plays immediately. Further paths are choices to load
in its place, or beside it to compare the two. Check the output routing and start at low volume. With
FFmpeg installed, this plays a music file in real time through the
stereo example (`-re` paces the decoder, `ffplay` plays the result):

```sh
ffmpeg -v error -re -i music.flac -f f32le -ar 48000 -ac 2 - | python3 scripts/stream_player.py 48000 2 2 examples/first-use/stereo/filter.cfg examples/first-use/mono/impulse.wav | ffplay -v error -nodisp -autoexit -f f32le -ar 48000 -ch_layout stereo -
```

The [first paced check](../archive/test-results/2026-12-20-edge-21-paced-playback/README.md)
played 46 seconds of music this way while a browser applied seven
changes.

The [Python launcher](../../scripts/stream_player.py) uses the standard
library. It leaves both PCM streams with the child process and hosts
the page on 127.0.0.1 on a system-assigned port. Keep the link private.
The page sends control messages only. It shows the accepted controls,
active filter, each output's settings, frame count, levels and peak
holds. **Apply together** sends the form in one group. If another page or
client changes playback first, the player refuses an update based on the
old settings. The next refresh shows the new settings and clears any unsent
filter choice. Choose the filter again to load it. With two filters loaded,
the comparison controls switch between them, match their levels or remove
one immediately. The source and sink handle transport and device selection.

**Local NDJSON protocol, first draft.** Launch
`convolver-stream --control-fd FD RATE INPUTS OUTPUTS FILTER [FILTER ...]`
with one end of a local stream socket pair inherited as FD (at least 3).
On Windows, FD is the number of an inherited `SOCKET`, one end of a
loopback TCP connection, as Python's `socket.socketpair()` makes; let the
player inherit that handle and its standard streams only. `start()` in
the launcher does so on each system.
Use the other end for requests and replies. See the
[stream tests](../../tests/native/stream_tests.py) for a Python client.
Each request is one JSON object on one line, at most 32,768 bytes
before LF or CRLF. Use literal ASCII field names and mode names without
escapes. Each line gets one reply, in order.

```json
{"status":true}
{"load":1,"gain_db":-6,"gain_mode":"manual","mix":0.75,"bypass":false}
{"outputs":[{"trim_db":-2,"delay_ms":0.46},{"inverted":true},{"muted":true}],"soloed":[0,1],"never_unfiltered":true}
{"load":1,"slot":"B"}
{"play":"B"}
{"remove":"A"}
```

- Send `status` alone. The reply includes `revision` (initially 0),
  `pending`, `filter` (zero-based index in the command line), the
  settings in force, every output's included, `frames`, and linear per-output `peaks` (held) and `levels`
  (decaying). A value of 1 is full scale. `input_faults` counts the blocks
  with input that was not finite, and `output_faults` those whose output
  would not have been: such samples play as silence, as in the plug-ins'
  [processing boundary](plugin-contract.md#replacement-and-threads).
- Send any nonempty subset of the second and third lines' fields together.
  `load` reads a listed file afresh on the control thread. `gain_db` is the manual setting
  from −100 to +24. `gain_mode` takes `manual`, `estimated` or `clip-safe`.
  `mix` is the wet share from 0 to 1. `bypass` is a boolean. The shared
  processor's [settings](plugin-contract.md#settings) and dry signal
  rules apply, including silence on bypass for a crossover.
- `outputs` sets what each output does after the filter, in order: `trim_db`
  from −24 to 0, `delay_ms` from 0 to 50, `inverted` and `muted`. A field or
  an output left out is neutral, so `[]` clears them all, and a group
  without `outputs` leaves them as they are. `soloed` lists the outputs to
  hear alone, from 0; `[]` ends solo. `never_unfiltered` is **Never play
  unfiltered sound**. The [plug-ins' rules](plugin-contract.md#output-settings)
  apply: settings belong to the output, not the filter, and a mute that a
  group lifts with a `load` stays until the filter before has gone, from the
  output's delay too, or until [the switch to it is
  cancelled](#cancelling-a-switch). The player keeps no names for the outputs
  and saves nothing.
- **Two filters to compare.** The player holds up to two, in slots `A`
  and `B`, both running all the time at twice the work
  ([two filters in one processor](plugin-contract.md#two-filters-in-one-processor)).
  The first starts in `A`.
  - `load` replaces the filter that plays; with `slot` it fills or replaces
    that slot, and the other plays on.
  - `play` switches to a slot, in a 5.33 ms crossfade. A filter that has not
    yet heard its whole tail is heard once it has. The newest switch wins, so
    playing the old slot again [cancels](#cancelling-a-switch) one that waits.
  - `match_levels`, on at first, turns the louder of two down to the
    quieter by their loudness for pink noise, as
    [Match levels](../use/compare-two-filters.md#2-switch-between-them) does.
  - `remove` empties a slot. The filter that stays plays on as loud as it
    was. If matching had turned it down, `gain_db` takes that over and
    `gain_mode` becomes `manual`, as in
    [the window](plugin-contract.md#comparing-from-the-window); otherwise
    neither changes. Where that would take `gain_db` out of its range, neither
    changes either: the filter keeps what matching took off as an offset of its
    own, whatever `gain_db` is set to later, until another file is loaded in
    its place or a later `remove` can take it over. `plays_at_db` includes it.
  - Settings act on both filters. So `remove` goes alone in its group, and so
    does a `play` that switches, unless the same group loads that slot: the
    group's settings then come with the new filter, and the old one keeps its
    own until then. A `match_levels` that changes goes before such a load.
  - The status reply adds `playing`, the slot chosen; `waiting_frames`, how
    long it still waits, or 0 once it is heard; `match_levels`; and `slots`,
    with each slot's `filter`, the `matched_db` that matching takes off it and
    the gain it `plays_at_db`, or `null` for an empty slot. Those are for the
    settings in force, also while a filter that waits leaves the one before
    playing with its own. `plays_at_db` is `null` where `gain_mode` finds no
    gain for the filter, which is then silent.
  - The windows' Match timing and No filter are not offered: filters that
    arrive at different times skip or repeat a little at a switch.
  <a id="cancelling-a-switch"></a>
  - Cancelling a switch, by a `play` or `remove` before the new filter is
    heard, leaves the rest of its group in force, now for the filter that
    plays on: its gain moves to that one, and mutes they lift are lifted. That
    filter is then matched to the new one too, so it can get quieter, and a
    `remove` leaves that in `gain_db`. To keep a mute, send it again before the
    cancel. To return to the old level, `remove` the new filter, then send the
    old `gain_db` and `gain_mode`.
- A reply such as `{"ok":true,"queued":1}` accepts the entire update.
  The pump applies it immediately before the next block. The revision
  advances after that block, with the processor's ordinary ramps and
  crossfade. A filter it loads is heard once it has waited
  ([replacement and threads](plugin-contract.md#replacement-and-threads)),
  with the settings of its group; the old filter plays with its own until
  then. Only one group can wait. With several clients, add the `revision`
  that the settings on show came from, as in
  `{"gain_db":-6,"revision":4}`. Send the exact unsigned integer from the
  reply. The player refuses the group if another one has been applied since.
  Without `revision`, it applies the change to the latest settings.
  An accepted group's `queued` number is
  the revision to send next; after a `remove`, which can change `gain_db`,
  read the status first. A busy channel, bad value, repeated
  field, unknown field or failed load returns `ok` false and an `error`
  string without queuing any part of the new group.
- At zero processing latency each block holds the greater of 256 frames
  and the duration of the replacement fade rounded up to whole frames
  (256 at 48 kHz). The final block may be shorter. EOF ends the stream
  after the last complete frame. Supply zeros to drain the tail. Input
  that ends part way through a frame still plays its complete frames,
  then the player exits with status 1 and says how many bytes it did not
  play. Closing the controller leaves streaming active. When the stream
  ends, the player closes the control channel at once, even while a
  request is unanswered or a reply is unread. It exits then too, unless a
  `load` is still waiting on file I/O (a slow disk or a named pipe): then
  it exits once that read returns.

## Plug-ins

Each format is optional and needs its own SDK, fetched separately. The core
alone never needs one. In every plug-in build:

- the default FFT backend is PFFFT, or Accelerate on macOS, so the plug-in links
  no FFTW ([which libraries each build uses](#which-libraries-each-build-uses));
- `convolver-preset`, which makes presets for every format, is built with the
  CLI as usual and needs libsndfile;
- do not use `CONVOLVER_SANITIZERS=ON` for a bundle you will load in a host;
- the result is a developer build: not signed, notarized or packaged. Installing
  it for a host is in [install](../use/install.md#where-each-plug-in-goes).

Builds use the newest release of each SDK and test tool and record which
([supporting libraries](#supporting-libraries)).

### VST3

Needs CMake 3.25 or later and the newest Steinberg VST3 SDK release with four
of its submodules, which `sources.py` fetches, checks and unpacks (the
summary it prints names the release):

```sh
python3 scripts/release/sources.py --latest --fetch --cache build/downloads \
  --destination build/sources vst3sdk vst3-base vst3-cmake vst3-pluginterfaces vst3-public-sdk
cmake -S . -B build-vst3 -DCMAKE_BUILD_TYPE=Release \
  -DCONVOLVER_BUILD_VST3=ON -DCONVOLVER_VST3_SDK="$PWD/build/sources/vst3sdk"
cmake --build build-vst3 --config Release --parallel 2
ctest --test-dir build-vst3 -C Release --output-on-failure
```

The bundle is `build-vst3/VST3/Release/Convolver.vst3`. Nothing is copied into
plug-in folders. On Linux and Windows a shared libsndfile (and FFTW, if you
chose it) must be present at run time. The macOS bundle reads files with
AudioToolbox, so it needs only an FFTW you chose; libraries built for a
newer macOS do not run on an older one just because the bundle names an
older deployment target.

On Windows, use static libraries with the dynamic MSVC runtime, so the plug-in
loads regardless of the host's DLL search path:

```powershell
vcpkg install 'libsndfile[core]:x64-windows-static-md'
cmake -S . -B build-vst3 -A x64 -DCONVOLVER_BUILD_VST3=ON `
  -DCONVOLVER_VST3_SDK=C:/path/to/vst3sdk `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
```

An FFTW override on Windows needs static FFTW too
(`fftw3:x64-windows-static-md`). On Windows and Linux the plug-in reads the
files chosen in its window with libsndfile, so configuring it with
`-DCONVOLVER_BUILD_IO=OFF` stops with an error; `-DCONVOLVER_BUILD_CLI=OFF`
leaves out the command-line tools, `convolver-preset` among them. The `release-vst3` preset is the
packaged variant; its recipe is the [preview recipe](#preview-recipe). A Git
checkout of the SDK works too: clone the newest `v3.*` tag of
`https://github.com/steinbergmedia/vst3sdk` and run
`git submodule update --init --depth 1 base cmake pluginterfaces public.sdk`.

macOS may refuse to load ad-hoc-signed developer bundles. Use a developer
signing or approval workflow, or set `-DCONVOLVER_VST3_RUNTIME_VALIDATION=OFF`
to skip the tests that load the bundle (this cannot qualify a release). Do not
disable system security checks.

### Audio Unit

Needs CMake 3.20+, Xcode's command-line tools (C++23, which
AudioUnitSDK has needed since 1.4.0) and the newest AudioUnitSDK release. Fetch
and unpack it, then configure with it:

```sh
python3 scripts/release/sources.py --latest --fetch --cache build/downloads \
  --destination build/sources audiounitsdk
cmake -S . -B build-au -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_BUILD_AU=ON \
  -DCONVOLVER_AU_SDK="$PWD/build/sources/AudioUnitSDK"
cmake --build build-au --parallel "$(getconf _NPROCESSORS_ONLN)"
ctest --test-dir build-au --output-on-failure
```

Keep the build directory out of folders that iCloud Drive syncs, such as
`~/Documents` with *Desktop & Documents Folders* turned on: the file
attributes iCloud adds make the build's `codesign` step fail, and macOS will
not load an unsigned component (`auval` then reports `didn't find the
component`). The tools and tests need libsndfile (`brew install libsndfile`);
a CMake installed outside Homebrew, such as conda's, may also need
`-DCMAKE_PREFIX_PATH="$(brew --prefix)"` to find it.

The Audio Unit and the VST3 plug-in can share one build tree, as the Mac
[preview recipe](#preview-recipe) builds them: the window's `.mm` files
compile as C++ in both, so the VST3 SDK's folder needs no Objective-C++
rules.

The component is `build-au/plugins/au/Convolver.component`. By default it
links only macOS's own libraries (Accelerate, and AudioToolbox for the files
chosen in its window), so it needs nothing installed beside it.
[Which libraries each build uses](#which-libraries-each-build-uses)
lists the defaults and the fallbacks, FFTW and libsndfile, as build options.
The defaults are what to ship. Specific to the Audio Unit:

- A fallback build passes the same tests (`native.audio_toolbox` checks that
  both readers give the same samples).
- `au.bundle` fails on any library outside macOS (`otool -L`); for a
  fallback build it lists them instead.
- The window's Software detail names the FFT library and the file reader,
  so a report shows which build it came from.
- The Audio Unit workflow's ASan and UBSan build, in its `au` job, builds
  both fallbacks.

The AU target builds as C++23 because AudioUnitSDK needs it; the core
and other formats stay C++20.

### LV2

Needs `pkg-config` and the `lv2` headers 1.18 or later, or an lv2 source
release named by `CONVOLVER_LV2_SDK`; the tests also need `lilv` 0.24 or
later. On Debian or Ubuntu:

```sh
sudo apt-get install pkg-config lv2-dev liblilv-dev lilv-utils
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_BUILD_LV2=ON
cmake --build build --parallel "$(getconf _NPROCESSORS_ONLN)"
ctest --test-dir build -L lv2 --output-on-failure
```

CMake requires `lilv` while `CONVOLVER_BUILD_TESTS` is on (the default at top
level); configure with `-DCONVOLVER_BUILD_TESTS=OFF` to build the plug-in
without it. The bundle is `build/lv2/convolver.lv2/`: `convolver.so`,
`manifest.ttl` and `convolver.ttl`. `plugins/lv2/generate_ttl.py` writes both
Turtle files from `plugins/identities.json`, so the URIs and layouts have one
source ([identities](plugin-identities.md)). The library exports only
`lv2_descriptor`, so it cannot clash with a VST3 build or another version in the
same host.

### <a id="the-linux-window-prototype"></a>The Linux window

`CONVOLVER_BUILD_LINUX_WINDOW` builds the Linux plug-in window (VST3-13,
which began as the prototype PLUG-112; the
[Linux window plan](../project/plans/2026-12-22-linux-plugin-window.md)).
It is off in every preset. The Linux package's build turns it on
(`window_programs` in
[`packaging/release-policy.json`](../../packaging/release-policy.json)
names the two programs the package must hold and the desktop libraries
each may need; the plug-in and the tools may need none). With it, on
Linux:

- the VST3 plug-in offers a view (`plugins/vst3/editor_linux.cpp`) that
  puts one plain window of its own in the host's X11 window (the holder,
  `plugins/window/holder.cpp`), starts a window program from the folder its
  own library is in with the holder to fill, and exchanges messages with it
  over a socket pair (`plugins/window/`);
- the plug-in is compiled against libxcb's headers (`libxcb1-dev`, which
  `libx11-dev` brings) and is not linked with libxcb: it loads the library
  itself when a host opens the window, so it scans, loads and plays without
  it and without a display;
- where Qt 6 (`qt6-base-dev`) and Xlib (`libx11-dev`) are installed, the
  window program `convolver-window-qt6` is built and copied beside the
  plug-in's library in its bundle, also when the plug-in alone is built
  (`--target convolver_vst3`);
- where GTK 4 with its X11 backend (`libgtk-4-dev`) and libX11-xcb
  (`libx11-xcb-dev`) are installed, the window program
  `convolver-window-gtk4` is built and copied the same way. The plug-in
  starts the Qt 6 program when both are there, and the GTK 4 one in its
  place when the Qt 6 program shows that it cannot run
  ([which program is started](../project/plans/2026-12-22-linux-plugin-window.md#which-program-is-started));
  the environment's `CONVOLVER_WINDOW_FACE=gtk4` names the other, and
  `gtk4,qt6` both in that order;
- CTest gains `window.program` (the messages, starting, stopping and
  collecting a program, and the holder's refusals without a display), which
  needs no display, and `vst3.editor` (the view with a test as the host and
  a scripted program in place of a real one). `vst3.editor` gives the view
  real X11 windows: it starts an X server without a screen for itself
  (`xvfb`), limited to 64 clients, and fails if any of the server's places
  for clients has not come back after its cases, after 80 openings, or
  after a host is killed with windows open. A run that has not finished
  after 170 seconds ends itself, saying which case it was waiting for and
  what each of its processes was waiting in, before CTest's limit of 180
  stops it with nothing said (`CONVOLVER_TEST_TIME_LIMIT`, in seconds,
  shows that notice sooner). The test itself is an Xlib
  program, so with the option on, a build with the VST3 tests needs
  `libx11-dev` and stops at configuration without it;
- CTest gains `window.headless`
  ([`tests/window/headless_module.py`](../../tests/window/headless_module.py)):
  the plug-in's library names no desktop library, and in a build without
  sanitizers the VST3 SDK's validator scans and plays it, with no display
  and again with one named, while the dynamic linker loads none and one
  process does it all (so no window program was started). The release
  build runs the same test on the
  [packaged plug-in](releasing.md#what-a-package-holds);
- CTest gains `window.face.qt6.100`, `.150` and `.200`, and the same for
  `gtk4`: each window program in a real X11 window at those desktop scales,
  used through the accessibility interface, the pointer and the keyboard
  ([`tests/window/faces_test.py`](../../tests/window/faces_test.py) lists
  what it checks). Each starts a virtual display, a window manager and the
  accessibility bus of its own, so it needs `xvfb`, `openbox`, `xdotool`,
  `x11-utils`, `x11-xserver-utils` (for `xrdb`, which sets the text's size
  as a desktop does for GTK), `dbus`, `at-spi2-core`, `python3-gi` and
  `gir1.2-atspi-2.0`, and `imagemagick` for the picture it keeps in
  `window/faces/` of the build folder and for comparing what is drawn.
  The font the toolkits draw with matters to it: with Noto Sans, which
  "sans" means on an Ubuntu desktop, GTK 4.22's Cairo renderer left
  pixels of earlier words behind, and with DejaVu Sans it did not. So
  the journey asks for Noto Sans wherever `fonts-noto-core` is installed,
  CI's window job installs it, and the journey's notes name the font it
  ran with;
- where GNOME's window manager is installed and can manage an X11 screen
  (`mutter` before version 50, so Ubuntu 24.04 and not 26.04 or CI),
  CTest gains `window.face.qt6.mutter` and `window.face.gtk4.mutter`: the
  same journey at 100% under Mutter, which composes the screen and tells a
  toolkit when it has shown a picture. The GTK 4 program's window stayed
  at its first picture under Mutter until it was told not to wait. Every
  run of the journey makes Openbox's screen say what Mutter's says, which
  is enough to bring that fault back, so the fix is guarded on any
  machine;
- where `mutter` and `Xwayland` are installed, CTest gains
  `window.face.qt6.wayland` and `window.face.gtk4.wayland`: the same
  journey at 100% in GNOME's Wayland session, with Mutter as the
  compositor, no screen, and the X server Mutter starts for X11 programs
  (CI installs both for its window job).
  By hand, `--window-manager kwin-wayland` does the same with KDE's
  compositor (`kwin_wayland`). The pointer and the keys are still the X
  server's own, which a compositor does not see;
- where Qt's GTK platform theme is installed (`qt6-gtk-platformtheme`),
  CTest gains `window.face.qt6.gtk-dialog`: the same journey at 100% with
  GTK's file dialog, which Qt shows in place of its own on a GNOME
  desktop. That dialog is another library's, on a connection of its own
  to the X server in the window program's process;
- where both programs are built, CTest gains
  `window.face.gtk4.after-qt6`: the Qt 6 program is tried first and
  cannot start (it is told that Qt's own plug-ins are in a folder that is
  not there, so Qt has nothing for an X11 display), and the journey is
  the GTK 4 window's that the plug-in opens in its place;
- where the Orca screen reader is installed (`orca`; CI installs it for
  its window job), CTest gains `window.face.qt6.orca` and
  `window.face.gtk4.orca`: the same journey at 100% with Orca at work in
  the session, its speech thrown away and what it says written down. It
  must say the result of a load and of a refused file. The two never run
  together, since a second Orca for the same user ends at once, and
  each takes about three times as long as the plain journey, which
  waits for Orca to finish reading after every file dialog.

With `CONVOLVER_PLUGINVAL` set as well, CTest has `vst3.pluginval.qt6` and
`vst3.pluginval.gtk4` in place of `vst3.pluginval`: pluginval opens the
window with each program ([pluginval](plugin-testing.md#pluginval)). It
cannot load a build with sanitizers.

Who owns each piece of the window's state, the states of one opening and
what the two processes send each other are in the plan's
[who owns what](../project/plans/2026-12-22-linux-plugin-window.md#who-owns-what);
the code follows it. `convolver_window_suite` builds everything the
`window` tests use. What was tried in Ardour, and what still needs a
person at a desktop, is in the
[record of 22 December 2026](../archive/test-results/2026-12-22-linux-window-ardour/README.md).
On an Ubuntu desktop,
[`tests/window/desktop_try.sh`](../../tests/window/desktop_try.sh) does all
of this for a person trying the window: `prepare` installs the
packages, fetches the SDK, builds, runs the `window` tests, puts the
plug-in in `~/.vst3` and prints the steps to do by hand in Ardour;
`run qt6 ardour` starts a host with a window program and the Convolver log
in the work folder; `report` gathers the versions, the tests' results and
that log into one file to send back.

```sh
cmake -S . -B build-window -DCMAKE_BUILD_TYPE=Debug \
  -DCONVOLVER_BUILD_VST3=ON -DCONVOLVER_VST3_SDK="$PWD/build/sources/vst3sdk" \
  -DCONVOLVER_BUILD_LINUX_WINDOW=ON
cmake --build build-window --parallel 2 --target convolver_window_suite
ctest --test-dir build-window -L window --output-on-failure
```

The face tests' host is a program of its own, for trying the window by
hand on a Linux desktop without a plug-in host: `convolver_vst3_x11_host`
in `window/` of the build folder opens the plug-in's window in a plain X11
window and takes commands on standard input
([`tests/vst3/x11_host.cpp`](../../tests/vst3/x11_host.cpp) lists them).
The plug-in's log (`CONVOLVER_LOG`) says why a window did not open or
closed.

## Supporting libraries

Builds use the **newest release** of every SDK, library and tool they depend
on, not a pinned one, so security and bug fixes arrive without anyone moving a
pin
([decision](../project/decisions.md#licences-and-dependencies)). A release is
a tag upstream publishes as stable: never a branch head, an untagged commit or
a beta, and the archive fetched is the tag's own commit. In exchange, every
build records exactly what it used, and a recorded
build can be repeated exactly. The release policy
([`packaging/release-policy.json`](../../packaging/release-policy.json)) says
only where each dependency comes from: its Git repository, how its tags name
releases, and where its archive is downloaded.

| Dependency | Newest release taken from | Used by | Recorded in |
| --- | --- | --- | --- |
| VST3 SDK (`vst3sdk` and its `base`, `cmake`, `pluginterfaces` and `public.sdk` submodules) | `vst3sdk` tags `v3.8.1_build_84` and so on; the submodule commits are the ones that tag records | VST3 builds, preview packages | Job summary, source and artifact manifests, Convolver log |
| `lv2` headers | `lv2` tags | LV2 builds | Job summary, source manifest |
| AudioUnitSDK | `AudioUnitSDK-` tags | AU builds | Job summary, source manifest, Convolver log |
| PFFFT | `marton78/pffft` tags (`v1.3.2`); the archive of the tag's commit. CMake refuses a release older than 1.3.2, the first whose setup checks its allocations (FFT-2): a lower bound, not a pin | PFFFT builds, so the Linux and Windows plug-ins and their packages; a fresh build directory resolves it when CMake configures ([FFT backend](#fft-backend)) | CMake's output, `_deps/pffft/.convolver-source.json`, source and artifact manifests, the package's `PFFFT.txt` notice, `convolver --version` |
| FFTW | `fftw3` tags; the archive from fftw.org | Source builds with the FFTW backend (none of the preview packages) | Job summary, source manifest |
| libsndfile | `libsndfile` tags; the release archive, checked against the digest GitHub publishes, if any | Preview packages and their candidates | Job summary, source and artifact manifests, `convolver --version` |
| NSIS | `kichik/nsis` tags (`v313` is 3.13); the archive from SourceForge | The Windows installer | Job summary, candidate record |
| pluginval | `Tracktion/pluginval` tags (1.0.4 in October 2026); the newest 2.0 beta in an advisory run | VST3, Audio Unit and LV2 validation | Job summary |
| `lv2lint` | Its own Git host; when that does not answer, the newest version FreeBSD's ports list | LV2 validation | Job summary |
| Qt 6 and GTK 4 (the Linux window's programs use the desktop's own; neither is shipped) | The Linux candidate's build machine's packages, with updates: Ubuntu 22.04's (Qt 6.2 and GTK 4.6), the oldest system the package runs on, so that the programs start with its toolkits and with every later Qt 6 and GTK 4. The VST3 window job builds and tests with the newest Ubuntu runner image's | The Linux package's window programs and their tests | Job summary |
| `lilv` (test host) and its libraries | The newest Ubuntu runner image's packages, with updates; the newest upstream releases in an advisory job, and in the Jalv job | LV2 tests | Job summary |
| Jalv (test host) | `drobilla/jalv` tags on GitLab, built from source, and the newest Ubuntu runner image's package | The [headless Jalv job](plugin-testing.md#jalv-headless) | Job summary |
| Ardour (test host) | The release ardour.org's release page announces (9.11 on 22 December 2026), built from its tag in Ardour's repository and cached, as Ubuntu packages only 9.0 | The [headless Ardour jobs](plugin-testing.md#ardour-headless) | Job summary |
| Carla (test host) | The newest Ubuntu runner image's package (2.5.10, Carla's newest release, on Ubuntu 26.04) | The [headless Carla jobs](plugin-testing.md#carla-headless) | Job summary |
| Pedalboard (test host) and numpy | PyPI's newest wheels, installed by the Linux VST3 job | [`vst3.pedalboard`](plugin-testing.md#pedalboard) | The test's first line in the CTest log, and the job's pip log |
| `auval` | Ships with macOS on the `macos-26` image | AU validation | Each run logs the macOS and Xcode versions |

The other CI jobs (native, VST3, LV2 and regression) take FFTW and libsndfile
from the runner's package manager (apt, Homebrew or vcpkg) at its newest
version, as a source build would. Their versions appear only in the job logs
and in `convolver --version`, not in a manifest.

A few things are not taken from a newest release, each for a stated reason:

- **Ooura's FFT** is a copy of a 2001 package with no tagged releases,
  adapted for Convolver
  ([`portable/third_party/ooura/`](../../portable/third_party/ooura/README.md)).
- **GitHub Actions and pre-commit's hook repositories** are pinned by commit
  or revision; Dependabot moves the actions to each new release, and a
  contributor moves the hooks by hand
  ([compilers and CI machines](#compilers-and-ci-machines)).
- **Benchmark kits** pin what they compare, so that a measurement can be
  repeated: FFTConvolver in
  [`run_long_reverb.sh`](../../tests/native/benchmarks/run_long_reverb.sh),
  and the PFFFT commit of the November Mac trial. A benchmark record names
  the commit it measured, not what a build uses
  ([measurements](fft-measurements.md)).
- **`historical/`** keeps its 2005–2006 libraries as they were; it is not
  built here.

For each dependency a build records the version, the tag, the commit the tag
points at and the SHA-256 of the archive it downloaded:

- every CI job lists them in its summary;
- the corresponding source bundle's `source-manifest.json` holds the full
  records, and the bundle carries the archives themselves; each published
  release attaches its bundle as `Convolver-source.tar.gz`, so that manifest
  is the lasting record of what the release was built from
  ([candidates](releasing.md#candidates));
- each preview package's `artifact-manifest.json` and
  `licenses/DEPENDENCIES.json` list the ones it was built with;
- the Convolver log's session line names the plug-in SDK, for example
  "built with VST3 SDK 3.8.1_build_84 (SDK commit 3cdf9ca5d1f5)"
  ([status and the Convolver log](../use/plugin-status.md)).
  CMake reads it from the `.convolver-source.json` that `sources.py` leaves in
  each SDK it unpacks, or from `git describe` in an SDK checkout.

`scripts/release/resolve.py` finds the newest releases (with `git ls-remote`,
so no API token is needed) and `scripts/release/sources.py` fetches, checks and
unpacks them. Most dependencies publish no checksum, so the checksum of the
first download is the one recorded. The `--cache` folder keeps each archive
with the URL and checksum it was downloaded with; a cached archive is reused
only for the same URL and only while its checksum is unchanged. One that has
changed is refused, never recorded under a new checksum: delete it to download
it again. To get the newest SDKs yourself:

```sh
python3 scripts/release/sources.py --latest --fetch --cache build/downloads \
  --destination build/sources lv2 audiounitsdk
```

`--version audiounitsdk=1.3.0` takes another release instead of the newest,
and `--record lock.json` writes the records to a file. To repeat a recorded
build exactly, pass the records back with `--lock`: a lock file, or the
`source-manifest.json` of a source bundle. The archives are then fetched by
their recorded URL and refused if their checksum differs:

```sh
python3 scripts/release/sources.py --lock source-manifest.json --fetch \
  --cache build/downloads --destination build/sources vst3sdk vst3-base vst3-cmake \
  vst3-pluginterfaces vst3-public-sdk
```

Each SDK entry in the policy lists the plug-in `formats` that use it.
`build_dependencies.py --formats vst3 lv2 au` unpacks those formats' SDKs and
ships their notices; the default is `vst3`, the format every preview
package holds (the Mac packages add `au`, the Linux packages `lv2`). An artifact manifest lists only the dependencies its build used,
while the corresponding source bundle carries every dependency's archive (about
0.4 MB more for lv2 and AudioUnitSDK), so one bundle serves every format.

In CI each SDK is resolved once per workflow run (CI-7, from jrp's review of
0.5.2): the VST3 workflow's `scope` job and the Audio Unit workflow's
`sdk` job each write a lock file with `resolve.py dependencies` and upload
it. Every build job in that run fetches exactly those releases with
`sources.py --lock` and lists them in its summary. The candidate workflow
does the same through the corresponding source its `scope` job prepares. Tools with one download per operating
system (pluginval, lv2lint) are still resolved by each job that runs them.

The VST3, LV2, Audio Unit and candidate workflows also run every Monday, so a
new upstream release is built and tested within a week even when nothing in
Convolver changes. The three with macOS jobs start half an hour apart
(candidates at 06:23 UTC, Audio Unit at 06:53, VST3 at 07:23), so they do not
queue for the same five macOS runners; LV2 and the fuzz workflow run on
Linux at 06:23 (CI-49). GitHub Actions versions are updated by Dependabot
instead.

### Pre-releases and newer upstream versions

The critical gate is the newest full release on the current platform, never a
beta or release candidate. What a newer pre-release or upstream version
signposts is still looked at, but only as advice: it is reported as a GitHub
Actions warning and in the job summary, and does not fail a run (with the one
exception below).

- Every summary names a newer pre-release of a dependency or tool when there
  is one (for example a `v1.20.0-rc1` beside lv2 1.18.10), without using it.
  Where no advisory run tries it, the job also raises a warning asking for
  its release notes to be read. Lock files and manifests leave the note out,
  since it describes upstream, not the build.
- pluginval: the formal tests use the newest full release. When a newer
  pre-release exists (2.0.0-beta3 in October 2026), the VST3 jobs also run
  `vst3.pluginval` with it, `--rtcheck` included on macOS, and report any
  problems as warnings, including a failed download. The acceptance test is
  the exception: it needs pluginval 2's `test` command, which no full release
  has yet, so it runs with the pre-release and must pass (a skip counts as a
  failure there)
  ([pluginval](plugin-testing.md#pluginval)). The advisory pluginval runs, in the
  VST3, Audio Unit and LV2 workflows, happen on pushes to `main`, the weekly
  and manual runs; a pull request runs only the required acceptance test
  (CI-38), so it neither tries the pre-release with the Audio Unit or LV2
  plug-ins nor raises the release-notes warning for it, and macOS's
  `--rtcheck relaxed` runs only after merge.
- lilv: the formal LV2 tests use the packages of the newest Ubuntu runner
  image (`ubuntu-latest`). The **Newest upstream
  lilv (advisory)** job builds the newest versions of lilv, zix, serd, sord
  and sratom (`resolve.py checkout`, from the policy's `test_sources`; a
  pre-release when it is newer than the newest release) with the newest lv2
  headers, runs the same LV2 tests against them and reports any failure,
  including a failed download or build, as a warning. Like the advisory
  pluginval runs, it runs on pushes to `main`, the weekly and manual runs,
  not for pull requests (CI-49).
- Jalv: the [headless Jalv job](plugin-testing.md#jalv-headless) builds the
  newest releases of Jalv, lilv, zix, serd, sord and sratom
  (`resolve.py checkout --releases`, which never takes a pre-release), as
  Ubuntu's Jalv lags and its lilv is too old for the newest Jalv, and also
  runs Ubuntu's `jalv` package, the one Ubuntu users have.

When an advisory run's tests report a problem, the job keeps their evidence,
as a failed job does, in an artifact named `advisory-evidence-…` (CI-8;
[evidence from CI runs](ci.md#evidence-from-failed-ci-runs)).

### When a new release breaks the build

Because builds follow upstream, a new release can turn CI red with no change
in Convolver; a scheduled Monday run is usually where it shows first. Each
failed job ends with a note saying how to tell. Compare the versions in its
summary with the last green run's. To confirm a suspect, build with the
previous release (`--version NAME=OLD_VERSION`, as above), then change
Convolver to work with the new release in a pull request. Nothing pins the old
release in the meantime: a new SDK release that needs code changes keeps CI red
until that pull request is merged. AudioUnitSDK is the likeliest: 1.4.0 needed
C++23 (for `std::expected`), so the AU target builds as C++23 while the core
and the other formats stay C++20. Its licence is Apache-2.0, which is why the
AU component is distributed under GPL-3.0-or-later
([licences](../use/install.md#licences)).

If an upstream host does not answer, the job fails and names the host; run it
again later. `lv2lint`'s small host has a fallback (FreeBSD's ports list and
distfile caches), and the summary says when it was used. When an upstream
project moves or renames its repository or tags, update its entry in the
release policy.

## Compilers and CI machines

Everything Convolver is built or tested with is kept on its newest formal
release, not only the libraries above: compilers, the GitHub runner images
CI uses, Python, the formatting and analysis tools
([contributor guide](../../CONTRIBUTING.md#formatting-and-analysis)) and the
GitHub actions ([action versions](ci.md#action-versions-and-dependency-caches)).
A beta, release candidate or public-preview image is never the gate; it may
run only as advice, as for the libraries
([pre-releases](#pre-releases-and-newer-upstream-versions)). Output may change
with a newer compiler, within the stated tolerance
([decisions](../project/decisions.md#licences-and-dependencies)). A newer
compiler's warnings in Convolver's own sources are fixed, not silenced
(CI-107), where the fix is simple and plain to read. Where the compiler is
wrong, or the only fix would bend the code out of shape, the code stays as
it was and the warning is silenced at that function or line with a pragma
and the reason, as for a clang-tidy false positive (jrp, 15 December 2026).
The core, the CLI and
tools, each plug-in, the programs built from plug-in sources and every test
build with the warnings `convolver_warnings()` in `CMakeLists.txt` lists:

- **GCC and Clang:** `-Wall -Wextra -Wpedantic -Wshadow -Wconversion
  -Wsign-conversion -Wcast-qual -Wformat=2 -Wimplicit-fallthrough -Wundef`,
  and for C++ `-Woverloaded-virtual -Wold-style-cast -Wextra-semi
  -Wzero-as-null-pointer-constant`. Clang adds `-Wcomma -Wunreachable-code
  -Wnon-virtual-dtor`; GCC adds `-Wduplicated-cond -Wduplicated-branches
  -Wlogical-op`. GCC's `-Wnon-virtual-dtor` is left out because it also
  blames the VST3 SDK's interfaces, which are released through their
  reference count and never deleted through a base pointer.
- **MSVC:** `/W4 /permissive- /utf-8`, and the off-by-default warnings for
  narrowing (C4242, C4254), hidden virtual functions and non-virtual
  destructors (C4263, C4265), an unsigned test against a negative constant
  (C4287), sign extension (C4826) and casts of string literals (C4905,
  C4906).
- **Left off as noise:** `-Wfloat-equal` (the bit-exact tests compare
  exactly on purpose), `-Wdouble-promotion` (the oracle computes in double)
  and `-Wmissing-prototypes` or `-Wmissing-declarations` (test helpers).
  Measured on 15 December 2026 they gave about 500 of 620 warnings with
  Clang 23 and no defect. MSVC's C4296 is left off too: it calls
  `t >= latency` always true while the default latency is 0, in code
  written for any latency.

Every workflow that compiles sets `CONVOLVER_WARNINGS_AS_ERRORS=ON` in its
environment, which turns on the CMake option of that name: a warning in
Convolver's own sources then fails the build (`-Werror`, `/WX`). Builds
elsewhere only warn, so a newer compiler never stops a user's build. The
plug-in SDKs' headers are included as system headers, and the SDK sources,
PFFFT and Ooura that Convolver's targets compile build with `-w` (`/w`):
warnings in the SDKs, those libraries and libsndfile are theirs.

A false warning is silenced with a `#pragma GCC diagnostic ignored` (or
`clang`) inside `#if ... !defined(CONVOLVER_CHECK_FALSE_WARNINGS)`, with a
comment that says why. A correct warning that the code is right to ignore
would have its pragma and reason without that guard, since no compiler will
stop giving it; none has one today. Where a format is one of several
literals, each branch passes its literal to `snprintf`, or the number goes
through `decimal_text.hpp`; an Objective-C object cast is a `static_cast`
(CI-116, CI-117 and CI-120). The overnight full CI's newest-GCC job runs
`scripts/check_false_warnings.py`, which builds the native targets with
that macro defined, in Debug and Release, with the newest GCC, and lists in
its summary whether each silenced warning is still given; one that no longer
is becomes a warning on the run, and its workaround goes once no compiler CI
builds with gives it. Each workaround today is GCC's. The check builds no
plug-in, so it reports the one in the VST3 adapter tests as not built; judge
that one by hand, with the SDK, through the script's CMake arguments
(`python3 scripts/check_false_warnings.py -DCONVOLVER_BUILD_VST3=ON
-DCONVOLVER_VST3_SDK=PATH`). An older GCC goes through `CXX`
(`CXX=g++-12 python3 scripts/check_false_warnings.py`).

- **Runner images:** each job uses the newest generally available image:
  `ubuntu-latest`, `macos-latest` and `windows-latest`, or the label of the
  newest image (`macos-26`, `macos-26-intel`) where a job names one so that
  its cache and logs stay comparable. Move a named label when GitHub makes a
  newer image generally available.
- **Compilers:** the
  [newest-compiler action](../../.github/actions/newest-compiler/action.yml)
  puts the newest compiler first on `PATH`, so the jobs' plain `clang++`,
  `g++`, `c++` and Xcode commands use it, and writes the version into the job
  summary. On Linux GCC is the newest `g++-N` the image has: a newer GCC release
  reaches Ubuntu only in a later Ubuntu, and building GCC in every job would
  take longer than the job itself. Clang is the newest LLVM release branch
  from [apt.llvm.org](https://apt.llvm.org), because the images carry an
  older one; that site builds the branch every few days, so the compiler can
  be a few commits past the release tag, and the job summary gives the exact
  version. When that host does not answer, the job warns and uses the
  image's Clang. The [overnight full CI](ci.md#overnight-full-ci) adds
  two builds (CI-111, jrp 15 December 2026), each of every native target
  with its tests: the newest GCC release, from GCC's official container
  image (`gcc:latest`), in Release, a gate like the other jobs; and the
  next Clang, apt.llvm.org's build of LLVM's main branch, with ASan and
  UBSan, which only warns, since it is not a release. A new compiler's
  warnings and failures so show before an image or a contributor has it.
  Claude Code cloud sessions install the same Clang through
  `.claude/hooks/session-start.sh` and link it as `/usr/local/bin/clang++`,
  so a local sanitizer build uses CI's compiler; the cloud environment's
  network must allow `apt.llvm.org`, and where it does not, the session
  says so and keeps the image's Clang. On macOS it selects the newest released Xcode on the image,
  the only place a CI job can get Xcode, and makes ccache tell Xcodes apart.
  Windows jobs use the image's newest Visual Studio.
- **Python and Node.js:** `actions/setup-python` with `3.x`, its newest
  stable release, and `actions/setup-node` with `lts/*`, the current LTS
  release: it runs markdownlint here (`native.stream` runs a page's script with
  the image's own), and its other even-numbered
  releases become LTS within six months while odd-numbered ones are
  supported for only six. The scripts still run on Python 3.8 (`ruff.toml`'s target), the
  oldest a contributor may have; the
  [repository checks](workflow.md#automated-checks) reject the newer calls
  that ruff does not report.
- **Lint tools:** pre-commit itself, ruff and clang-format are installed at
  their newest releases. pre-commit pins the other hook repositories by
  revision (ShellCheck, markdownlint-cli2 and yamllint in
  `.pre-commit-config.yaml`), and actionlint, ShellCheck and Selene by
  version in its `additional_dependencies`; nothing moves those
  automatically, so run `pre-commit autoupdate` and update the three
  versions by hand whenever you see a newer release.

An older image or compiler is allowed only for a reason recorded beside it in
the workflow. The release candidates have two, and the draft release's
clean-machine jobs a third:

| Job | Runs on | Why not newer |
| --- | --- | --- |
| Linux | `ubuntu-22.04` and `ubuntu-22.04-arm`, newest GCC on each (GCC 12) | A newer Ubuntu's glibc would stop the package loading on Ubuntu 22.04 and other glibc 2.35 systems (`max_glibc` in the release policy); GCC 12 also needs no newer libstdc++ than Ubuntu 22.04 and Debian 12 ship (GLIBCXX_3.4.30 and CXXABI_1.3.13, `max_glibcxx` and `max_cxxabi`), so a newer GCC on the image fails the candidate's check instead of shipping |
| Windows | `windows-2022`, Visual Studio 2022 | The packages use the Microsoft C++ runtime installed on the user's machine (`MultiThreadedDLL`); a Visual Studio 2026 build would need that runtime's 2026 version there. jrp kept Visual Studio 2022 for the packages when he chose the CI-43 changes (19 November 2026) |
| Clean machines (macOS) | `macos-15` and `macos-15-intel` | Both run the minimum system for their package ([candidates](releasing.md#candidates)). Revisit the minimum and its evidence when GitHub retires either image |

The Linux candidate's GCC 12.3 sometimes warns `-Wrestrict` inside
libstdc++'s string copy, where an optimised build puts text in front of a
temporary `std::string` (`" " + std::to_string(u)`). The warning is wrong
(GCC 12.4 and later do not give it). It points into libstdc++, but GCC 12.3
honours a pragma around the function the string code is inlined into, so
that function carries the pragma and the reason, as any false warning does
(CI-48). The newest GCC does not give it, so the overnight check lists
these as no longer given; they go once the Linux candidate builds with GCC
12.4 or later. It depends on what GCC inlines, so other joins of that shape
carry no pragma until GCC warns about them. Where the join is one piece
added to a string, appending the pieces (`type += '-'; type += text;`)
makes no temporary and no warning, so it needs no pragma (CI-118).

Contributors' own machines are not held to this; the
[dependencies](#dependencies) above say what a source build needs.

## Preview recipe

Preview packages are built this way. It needs CMake 3.25 or later and Ninja (or
a Visual Studio generator). The recipe builds static libsndfile (built-in
formats only; optional FLAC, Ogg and MP3 codecs are disabled) and uses PFFFT
for Linux and Windows plug-ins and Accelerate for macOS. It builds static FFTW
only when `--backend FFTW` is given, and ships FFTW's notice only then. The
commands work in a Unix shell or a Visual Studio developer terminal with Python
and CMake on `PATH` (use one line per command in PowerShell):

```sh
python3 scripts/release/build_dependencies.py --latest --cache build/downloads --work build/deps --fetch
cmake --preset release-vst3 -DCONVOLVER_VST3_SDK="$PWD/build/deps/sources/vst3sdk" \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/prefix" \
  -DCONVOLVER_DISTRIBUTION_LICENSE_DIR="$PWD/build/deps/licenses"
cmake --build --preset release-vst3
ctest --preset release-vst3
cmake --install build/presets/release-vst3 --config Release --prefix stage --component PluginDistribution
```

On Linux and Windows add
`-DCONVOLVER_PFFFT_SOURCE_DIR="$PWD/build/deps/sources/pffft"` to the CMake
command to compile the release in the dependency inventory.

For the 32-bit Windows package (REL-28), run the commands in an x86
developer terminal ("x86 Native Tools Command Prompt", or `vcvarsall.bat x86`),
so that the preset's Ninja build uses the 32-bit compiler, and add
`--architecture x86` to the `build_dependencies.py` command, so that it
builds the 32-bit libraries (with the Visual Studio generator's `-A Win32`).
The candidates build both Windows packages with the Visual Studio generator
instead, `-A x64` or `-A Win32` ([32-bit Windows](#32-bit-windows)).

On macOS the package holds the Audio Unit too (AU-5), and configuring a
package without it stops with an error. Add `--formats vst3 au` to the
`build_dependencies.py` command, so that it unpacks AudioUnitSDK, and add
`-DCONVOLVER_BUILD_AU=ON -DCONVOLVER_AU_SDK="$PWD/build/deps/sources/AudioUnitSDK"`
to the `cmake --preset` command.

On Linux the package holds the LV2 plug-in (LV2-5) and the Linux VST3 window
programs (VST3-13) too. Add `--formats vst3 lv2` to the `build_dependencies.py`
command, so that it unpacks the lv2 headers and their notice, and add
`-DCONVOLVER_BUILD_LV2=ON -DCONVOLVER_LV2_SDK="$PWD/build/deps/sources/lv2" -DCONVOLVER_BUILD_LINUX_WINDOW=ON`
to the `cmake --preset` command; the LV2 tests need `pkg-config` and lilv
([LV2](#lv2)) and the window programs need Qt 6 and GTK 4
([The Linux window](#the-linux-window-prototype)). A package configured
without them lacks `LV2/` or the window programs, which a candidate refuses.

Use `$PWD` in PowerShell or
absolute paths in cmd. `--latest` takes the newest release of each library
and `--fetch` explicitly permits downloading them; `--lock FILE` instead
builds the releases a lock file or source manifest records, and without
`--fetch` they must already be in the cache, where their checksums are
checked. No optional CPU
instruction set is enabled in an FFTW build. Windows uses static libraries and
the dynamic MSVC runtime consistently. The staged package ships `docs/use/` as
its guide (`scripts/release/package_docs.py` points links to other pages at
the source repository at the packaged commit).

`build_sources.py --latest --fetch --cache build/downloads --output build/Convolver-source.tar.gz`
assembles **committed** source and the archives of each dependency's newest
release, and records them in its `source-manifest.json` (`--lock` assembles
recorded ones again). Then
`python3 tests/release/source_build.py --archive build/Convolver-source.tar.gz`
rebuilds dependencies, core, tools and SDK from a fresh extraction without
fetching, using exactly the releases its manifest records, and runs their tests (the CMake package consumers, which nothing
shipped uses, run in native CI instead). It builds the plug-ins this system's
packages hold, so on macOS the Audio Unit too and on Linux the LV2 plug-in,
whose tests need `pkg-config` and lilv, and the VST3 plug-in's
[window programs](#the-linux-window-prototype), which need Qt 6, GTK 4 and
what their tests use. Its `--backend` defaults to `AUTO`, as above;
`--sdk`, `--prefix` and `--backend` (and `--au-sdk` for the Audio Unit,
`--lv2-sdk` for LV2, `--linux-window` for the window programs) also
check a fresh build against SDKs and dependencies you supply. A failed validator remains a release blocker.

`build_dependencies.py`, `source_build.py` and `scripts/release/candidate.py`
build and test with every CPU, as CI does. On a machine with little memory
for its CPU count, add `--jobs N` to any of them to run at most N compile or
test jobs at once; `--jobs 2` matches the CMake presets. The `cmake --build`
and `ctest` commands above take the same limit as `--parallel N`; the
`CMAKE_BUILD_PARALLEL_LEVEL` and `CTEST_PARALLEL_LEVEL` environment
variables set it for commands that leave `--parallel` out.

On a Mac that rejects ad-hoc bundles, set `-DCONVOLVER_VST3_RUNTIME_VALIDATION=OFF`
(or `--exclude-validator` for the source smoke). This disables **both** the SDK
validator and the moduleinfo tool's bundle loading. It leaves signature-integrity
and standalone adapter tests enabled, but cannot produce release qualification.
Use CI for actual bundle loading. Do not repeatedly retry a rejected local
bundle, and do not disable system security checks.

<a id="building-for-macos-before-14"></a>

## Building for an older macOS

Every Mac build targets macOS 15.0 unless the first configure sets
`CMAKE_OSX_DEPLOYMENT_TARGET` ([build options](#build-options)), and the
preview packages need macOS 15. CI builds and tests nothing older, so
everything below is untested. To build for an older macOS:

- Set `-DCMAKE_OSX_DEPLOYMENT_TARGET=<version>` on the first configure of a
  new build folder: the compiler and library checks made on a folder's
  first configure are not repeated when the target changes.
- Use libraries built for that version too. Homebrew's are built for the
  Mac they are installed on, so build libsndfile (and FFTW, if used) with
  the same deployment target; `scripts/release/build_dependencies.py` does
  this for 15.0.
- Use an Xcode whose compiler supports C++20, and C++23 for the Audio Unit.
  A newer Xcode on a newer Mac can build for an older target.
- **Before macOS 13.3** the Equalizer APO exporter (`convolver-equalizer-apo`,
  built with the command-line tools) does not compile. It formats gains with
  floating-point `std::to_chars` (IO-9), which Apple's C++ library provides
  only from macOS 13.3, so the compiler reports `to_chars` as unavailable.
  Either configure with `-DCONVOLVER_BUILD_CLI=OFF` (the library and
  plug-ins only, without the command-line tools), or restore the
  `snprintf` and `strtof` search that `number()` in
  `portable/equalizer_apo.cpp` used before IO-9 (PR #109), for example
  behind `__MAC_OS_X_VERSION_MIN_REQUIRED < 130300`. Both read back as
  the same numbers; the text differs only for ±2^-96.
- **Before macOS 11** nothing has been built: until PLUG-15 the VST3 and
  Audio Unit targets were built for 11.0, so that was the oldest target any
  build used.

## When a build fails

| Message or symptom | Cause and fix |
| --- | --- |
| "Clang with ASan/UBSan runtimes is required for legacy tests" | Install Clang's sanitizer runtimes (`libclang-rt-18-dev`), or add `-DCONVOLVER_LEGACY_TESTS=OFF` |
| CMake cannot find FFTW although it is installed | Install FFTW's single-precision (`fftw3f`) library, or choose another [backend](#fft-backend) |
| CMake cannot find a dependency in a custom location | Add `-DCMAKE_PREFIX_PATH=/path/to/prefix` |
| On macOS, `ld` warns that it is ignoring duplicate libraries | Older CMake versions can list the same static library twice. The warning is harmless. Reconfigure with Apple Clang and CMake 3.29 or later to avoid it. |
| An option seems to be ignored | It is cached from an earlier configure; set it explicitly or use a fresh build folder |
| A plug-in loads in the tests but not in a host | Sanitizers are on, a runtime library is missing, or macOS rejected the signature; see [VST3](#vst3) |
| Enabling the CLI fails with I/O off | The CLI needs `CONVOLVER_BUILD_IO=ON` |
