<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-56

## Changed

- Plug-ins (PERF-56): an instance's working buffers no longer grow with the
  largest block the host says it may send. A callback longer than 1,024
  frames is processed in chunks of up to 1,024, so a stereo instance in a
  host that declares the largest possible block (2^20 frames) holds about
  50 KiB of scratch instead of 48 MiB. A filter with fewer inputs than the
  host's bus (a 2-in, 6-out crossover on a six-channel REAPER track) is no
  longer copied whole to widen it while it loads. The sound is unchanged:
  long callbacks play exactly what shorter ones do.

## For contributors

- `HostProcessor` (`portable/host_processor.cpp`) sizes `input`, `wet`,
  `old_wet` and the share vectors to `min(maximum, 1024)` frames and loops
  over chunks inside `process()`; ramps, the crossfade and the dry delay
  carry across chunks, and a replaced filter retires at the end of the chunk
  in which its crossfade ends rather than of the callback. An output that
  overflows still resets the processor once, at the end of the callback, as
  before. Each prepared
  engine keeps its filter's input count; when the host has more inputs,
  `process()` packs the first ones into a `narrow` scratch for it (PLUG-23),
  replacing `fitted_engine()`.
- Tests (PERF-56): `long_callbacks_chunked` in `tests/native/host_tests.cpp`
  checks, bit for bit, that one long callback and 1,500-frame callbacks play
  what 256-frame ones do through a replacement, Mix and Gain changes and a
  256-frame dry delay, that one long callback at 192 kHz, where the warm-up
  and crossfade cross a chunk's end, plays what 64-frame ones do, and that a 2-in crossover with input delays on six
  inputs, replaced by a 6-in filter, plays the same in one callback as in
  64-frame ones, with its expected outputs; no callback allocates.

## Done

- [x] **PERF-56 — Plug-in scratch of a fixed size.** 29 November 2026, from
  the resource audit of 29 November 2026 (part of PERF-7's notes) and jrp's
  own draft: `HostProcessor` processes a long callback in 1,024-frame chunks
  instead of sizing its scratch to the host's largest block, and no longer
  copies a filter to widen it to a wider host bus.
