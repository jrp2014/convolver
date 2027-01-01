# Fuzzing

Six libFuzzer harnesses exercise the inputs Convolver reads from users and hosts,
and the filter changes hosts make while audio plays.
Each one checks invariants and aborts on a broken one; sanitizers catch memory and
undefined-behaviour errors.

| Harness | Input | Checks |
| --- | --- | --- |
| `fuzz_config_text` | One configuration text | Parses or raises a located `ConfigurationError`; accepted results respect the route, delay and path limits. |
| `fuzz_config_list` | Up to eight in-memory files (`f0` to `f7`), split on NUL bytes | List resolution through in-memory sources: cycles, nesting, visit and text limits, every leaf visited. No real files are read. |
| `fuzz_host_state` | Encoded host state | Decodes or raises `invalid_argument`/`length_error`; a decoded state re-encodes to the same bytes (from version 7, whose writer packs samples and writes an earlier version where one says as much, to bytes that do), and decoding through a reader callback reaches the same verdict and state without reading past the given size. |
| `fuzz_host_transitions` | A sequence of operations, one byte choosing each and the bytes after it its values (ROBUST-1) | Filters built from the bytes (1 tap to 9,000, routes, gains, delays, nonfinite taps) loaded into a `HostFilter` and published to a playing `HostProcessor`, the playing state restored again as it was saved (PLUG-38), no filter, callbacks of 1 frame to the block (1 to 4096) with any input, resets, bypass, Gain, Mix, Gain mode, mutes, collections, each output's settings (EDGE-20) and a second filter filled, chosen, matched and removed beside the first or restored with it as a project's pair (EDGE-4), at every Latency: what is accepted is saved and reopens the same, every callback succeeds, every output sample is finite, and the output is exactly silent from the start or a reset until input other than zero arrives. A refused load is allowed. |
| `fuzz_ir_file` | One audio file | Opens through libsndfile and decodes within the 64 Mi sample limit, or raises `runtime_error`. Written to a private temporary directory, in memory (`/dev/shm`) where the system has one, removed at exit. |
| `fuzz_vst3_preset` | One `.vstpreset` file, or a VST3 controller state | Reads as `convolver-preset` and the plug-in windows read a preset, or raises `invalid_argument`/`length_error`; an accepted preset written again reads back to the same state and filter name. The same bytes decode as a controller state (`CVCS`), and a name that gives encodes and decodes to itself. |

## Replay on every compiler

The committed inputs in `seeds/<harness>/` and `regressions/<harness>/` run once
through each harness in every normal test build, without libFuzzer:

```sh
ctest --test-dir build -L fuzz --output-on-failure
```

## Run a campaign (Clang)

```sh
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug \
  -DCONVOLVER_SANITIZERS=ON -DCONVOLVER_BUILD_FUZZERS=ON -DCONVOLVER_BUILD_TESTS=OFF \
  -DCONVOLVER_LEGACY_TESTS=OFF -DCONVOLVER_DOCUMENTATION_TESTS=OFF
cmake --build build-fuzz --target fuzz_config_text
mkdir -p corpus && cp tests/fuzz/seeds/config_text/* corpus/
ASAN_OPTIONS=quarantine_size_mb=64 build-fuzz/fuzz_config_text corpus tests/fuzz/regressions/config_text \
  -max_total_time=600 -max_len=65536 -timeout=2 -rss_limit_mb=512
```

Fuzz into a scratch corpus directory, not `seeds/`, so libFuzzer's new inputs do
not end up in the repository. The smaller ASan quarantine stops ASan's own hold
on freed memory from reaching the memory limit
([why](../../docs/develop/testing.md#fuzz-smoke-tests-and-longer-campaigns)). CI (`.github/workflows/fuzz.yml`) runs each target
with these options, side by side through `scripts/fuzz_campaigns.sh`: for 60
seconds on `main` and on the pull requests that change what the targets are
built from ([when](../../docs/develop/ci.md#when-pull-requests-run-the-fuzz-targets)),
for 600 seconds each Monday, and for a chosen duration when started by hand.
`--seconds 600` runs the same campaigns locally, into the ignored
`fuzz-out/`; `scheduler_tests.py` tests the script. Failing inputs are kept
as the `fuzz-findings` artifact.

## When a fuzzer finds something

1. Reproduce: `build-fuzz/fuzz_<harness> crash-<hash>`.
2. Minimise: `build-fuzz/fuzz_<harness> -minimize_crash=1 -runs=100000 crash-<hash>`
   (or `-minimize_crash=1 -max_total_time=60`). The smallest result is written as
   `minimized-from-*`.
3. Fix the cause, then commit the minimised input to `regressions/<harness>/` with a
   name saying what it covers, for example `sample-rate-out-of-range.wav`. The replay
   test then guards it on every compiler.

## Seeds

`make_seeds.py` regenerates the configuration, list and IR seeds from the
[compatibility corpus](../compatibility/README.md), one file for each
distinct input: cases that share one keep the first case's copy. The host-state seeds
(`identity`, `bypass`, `matrix`, the version-2 `failed` and `failed-bypass`,
and the version-6 `list`, `native.state`'s literal fixture of a configuration
list) come from the C++ state encoder and are committed as they are. The
`host_transitions` seeds (`replace-while-playing`, `settings-reset-restore`,
`nonfinite-and-mute`, `filter-delays-and-empty`) were written by hand,
byte by byte, to reach each operation; they are committed as they are. So is
`blind-comparison`, the shortest input libFuzzer found that starts a blind
comparison and reveals it. `blind-resume` loads a pair, plays one frame,
starts a blind round, then plays five silent 4096-frame callbacks and a
sixth with sound across the return from silence. The
`vst3_preset` seeds (`single`, `named` and `list`, written by `convolver-preset`
from four-sample WAV files, and `controller-state`, a bare `CVCS` state) are
committed as they are too.
