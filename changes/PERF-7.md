<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-7

## Changed

- Plug-ins (PERF-7): the audio path checks the host's samples once instead
  of twice, keeps them in one buffer for each channel all the way through
  the engine, works out its Gain, Mix and bypass shares once per callback
  when nothing is ramping, and notes which outputs it left silent while
  writing them, so the VST3 and Audio Unit plug-ins no longer read their
  whole output again to tell the host. Output is bit-identical. On a Linux
  machine (FFTW, AVX2), a stereo 65,536-tap filter at 64-frame callbacks
  took about 8% less time per frame, a 4,096-tap one at 256 frames about
  10% less, and a 6-in, 6-out 65,536-tap matrix at 512 frames about 7% less.
- Diagnostics (PERF-7): the "filter failed while processing" fault is gone.
  The engine could only fail on input the plug-in had already checked, so
  it never happened; the other three kinds of Audio fault are unchanged.

## For contributors

- PERF-7: `detail::process_checked` (`include/convolver/engine.hpp`) runs
  the engine on one buffer for each channel without `Engine::process`'s
  checks; a null input channel, or no input at all, is silence, never
  scanned. `HostProcessor` uses it, so its `try` and `HostFaults::processing_failure`
  are gone, and `HostProcessor::silent_outputs()` gives the outputs the last
  call wrote only zeros to, which the VST3 adapter's `mark_silence` and the
  Audio Unit's `Render` now use. New checks: `native.engine`'s
  `planar_entry` (bit for bit against `Engine::process`, in every oracle
  layout) and the silent outputs in `native.host`'s `unequal_channels`.

## Done

- [x] **PERF-7 — One input check on the plug-in audio path.** 8 December
  2026, #589: one check of the host's samples, planar buffers through the
  engine, steady-state shares computed once, silent outputs noted while
  mixing; bit-identical, 7–10% less time per frame in the callback benchmark
  ([processing data flow](../docs/develop/architecture.md#processing-data-flow)).
