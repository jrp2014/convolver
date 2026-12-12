<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-21

## Fixed

- Plug-ins (ROBUST-21): hardening from the external review of 1.2.24.
  - VST3: a host whose last read of the saved state also reports the end
    of the stream no longer loses the filter's name; an infinite parameter
    value is refused, as a value that is not a number already was; running
    out of memory in a call from the host to the plug-in or its Windows
    window fails that call instead of ending the host.
  - VST3 on Windows: typing left in a Gain or Mix box when the window
    closes is dropped, and the closed window's controls are forgotten;
    Choose Filter's dialog and menu no longer have a filter reloaded or the
    window resized underneath them; in high contrast the message's box is
    no longer tinted; an unchanged scale from the host no longer rebuilds
    the window.
  - Audio Unit: input buffers too small for the frames asked for, or
    holding more than one channel, are refused and logged instead of read;
    an input-is-silent flag left over from the host no longer silences
    real input; a restored Latency is reported at once while the unit is
    not initialized; parameters are refused outside the global scope.
  - LV2: an option meant for a port no longer sets the instance's block
    size; saving still succeeds when only the filter file's path could not
    be stored (the filter itself is saved), and the log says so.
  - Audio Unit and VST3 on macOS: typing left in a box when the window
    closes is dropped, as on Windows.
- Files (ROBUST-21): a Wave64 file cut short while it is read (being
  written or replaced) is refused instead of read as shorter; a
  `.vstpreset` whose list of contents overlaps its header is refused as
  damaged.

## For contributors

- Robustness (ROBUST-21): the locks and caches a host's thread may still
  use while the process exits are never destroyed (`portable/immortal.hpp`);
  the reclaimer's close waits, outside Windows, for a processor that is
  ending its thread;
  frame counts a 32-bit build cannot hold saturate instead of wrapping, so
  the decoded-sample limit still refuses the file; LV2's message walk sums
  sizes in 64 bits, its file request is built in the instance rather than
  on the audio thread's stack, and it never throws from `instantiate()`;
  the LV2 description lists `state:mapPath` and `state:freePath` and no
  longer marks Gain mode expensive. A `.vstpreset`'s version and a list
  naming more entries than it holds are read as the VST3 SDK reads them
  (not checked; the list ends at its last whole entry). Tests in
  `native.presets`, `native.io` and `vst3.adapter` fail without these
  fixes.

## Done

- [x] **ROBUST-21 — Adapter, window and file hardening from the external
  review of 1.2.24.** 12 December 2026. Each finding was checked against
  the code first; those that were not defects are listed in the pull
  request, and the twice-prepared restore is PERF-72.
