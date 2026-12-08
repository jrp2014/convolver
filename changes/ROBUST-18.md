<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-18

## Fixed

- VST3 (ROBUST-18): a host that calls `setProcessing(true)` on another
  thread while audio plays could reset the filter in the middle of a block,
  from two threads at once. It now asks for the reset, and the next block
  carries it out before it plays, as the Audio Unit's `Reset` does.
- VST3 (ROBUST-18): a host that terminates the plug-in without stopping it
  first, then sends one more block, no longer crashes it; initializing it
  again gives stereo buses, not the layout it had before.
- VST3 (ROBUST-18): in a host that keeps parameters as 32-bit floats (such
  as Ardour), Status showed a generic word such as "Audio fault" instead of
  its full explanation, because the value read back did not equal the one
  sent. Status values are now compared by the state they name.
- LV2 (ROBUST-18): a damaged message from the host (an object too short to
  hold its header, a path that runs past its message or a property of the
  wrong size) could read past the end of the message. It is now ignored,
  and the filter that plays stays.
- Audio Unit (ROBUST-18): a preset or project restored off the main thread
  told its property listeners on that thread; they are now told on the
  main thread, as the unit's other notices are.
- Windows window (ROBUST-18): a window the host destroyed without asking
  the plug-in first (some hosts close the parent window directly) left its
  tooltip window behind.
- macOS window (ROBUST-18): closing the window during a slider drag now
  ends the drag, so the host's undo history gets a whole change.
- Plug-ins (ROBUST-18): a list that names a dozen or more filters, none of
  which a plug-in can play, now names ten of them and counts the rest,
  instead of every one (up to 4096) in one message.

## For contributors

- Plug-ins (ROBUST-18): `PlayingProcessor` now has one reader in every
  format; VST3's `starting_reader` is gone. `HostFilter::load()` refuses a
  list that a saved state could not hold (`storable_host_list()`, the same
  check `encode_host_state()` makes) before reading any entry, so an
  adapter's mistake cannot reach a null filter or an empty list. The Audio
  Unit report decoder bounds each list's count by the smallest size its
  items can take (a fact takes 40 bytes, not 8).
- Tests (ROBUST-18): `vst3.adapter` races `setProcessing(true)` against
  `process()`, terminates an active processor and initializes it again, and
  reads a float-rounded Status value; `lv2.adapter`'s `damaged_messages`
  sends three damaged atom sequences (the old reader failed it under
  AddressSanitizer); `native.filter_file`'s list import refuses four damaged
  lists and caps the "no entry plays" message; `au.adapter`'s
  `restored_state_notices` restores off the main thread. The test of an odd IR-file entry played from a list built in
  memory now checks that such a list is refused: decoding refused it
  already, and `pick_list()` keeps its guard.
- Fuzzing (ROBUST-18): a fifth harness, `fuzz_vst3_preset`, reads
  `.vstpreset` files and VST3 controller states (`CVCS`), replayed as
  `fuzz.replay.vst3_preset` on every compiler. Its target brings the host
  code with the preset reader, so pull requests that change `host.cpp`,
  `host_log.cpp`, `host_report.cpp`, `host_processor.cpp`, the figure cache
  or `plugins/identities.json` now run the fuzz workflow too.

## Done

- [x] **ROBUST-18 — Hardening from the 7 December code review.** 8 December
  2026, PR #586 ([adapter contract](../docs/develop/plugin-contract.md#replacement-and-threads)).
