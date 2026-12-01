<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-53

## Changed

- Plug-ins (PERF-53): saving and restoring a long filter's state holds it
  once. The VST3 plug-in writes its state to the host's stream as it
  encodes it, and decodes a restore from the stream as it reads it, instead
  of building the whole state in memory first; the Audio Unit encodes its
  state straight into the data it hands the host, instead of into a copy
  that was then copied again. Up to 64 MiB less memory each time a host
  saves or restores an instance, autosaves included. The saved bytes are
  unchanged, and the same damaged states are refused.

## For contributors

- State codec (PERF-53): `encode_host_state()` also writes through a
  callback or into storage of the state's size, and `decode_host_state()`
  also reads through a callback. `native.state` checks that each gives the
  same bytes, and that streamed decoding refuses every truncation and
  flipped bit that decoding in memory refuses; for a 4 MiB filter, streamed
  encoding allocated about 1 KiB and streamed decoding the filter once.
  What the codec adds is fixed (a 4 KiB buffer on the stack and the
  callback), so the same holds up to the 64 MiB limit. `vst3.adapter`
  checks the VST3 stream's length word and refusals, and that saving
  allocates almost nothing and restoring holds the filter once (both fail
  with the earlier buffered adapter). The host-state fuzz target also
  decodes through a callback and requires the same verdict.

## Done

- [x] **PERF-53 — Save and restore state with one copy of the filter.**
  30 November 2026, PR #462
  ([host state](../docs/develop/plugin-state-format.md#host-state)).
