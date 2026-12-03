<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-60

## Changed

- Documentation (DOC-60): the guides now explain up front what an impulse
  response, a FIR filter, a `.cfg`, a configuration list, a preset and a
  project are, that an IR and a FIR filter are the same list of numbers,
  and where each comes from, in a new
  [where each comes from](../docs/use/concepts.md#where-each-comes-from)
  table; the README and the user guide's summary say so in a few lines. A
  new [one IR file per channel](../docs/use/configuration.md#one-ir-file-per-channel)
  example shows the `.cfg` for a room correction written as one mono file
  per channel, which on its own would play on every channel, and
  [plug-in presets](../docs/use/presets.md#make-a-preset) shows a preset
  made from each rate's entry of a configuration list and, in
  [save one in your host](../docs/use/presets.md#save-one-in-your-host),
  where Logic, GarageBand, REAPER and Audacity save a preset of their own.
  The guides
  call the files a `.cfg` names IR files, not filter files (the
  configuration page's "Filter files" section is now
  [IR file formats](../docs/use/configuration.md#ir-file-formats)), and
  say "saved project or preset" rather than "saved state".

## Done

- [x] **DOC-60 — Explain filters, impulse responses, configurations and
  presets up front.** 3 December 2026, PR #499
  ([concepts](../docs/use/concepts.md#where-each-comes-from)).

## Decisions: Releases

- **3 December 2026.** The package's `presets/` folder, which holds each
  example as an IR file and a `.cfg` as well as a preset, is to be renamed
  `examples/`, beside `examples/first-use/`, so that the guides no longer
  have you choose a `.cfg` from a folder called presets (jrp, on DOC-60's
  review of the words the guides use). TODO REL-32 does it.
