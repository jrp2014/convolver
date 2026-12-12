<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-45

## Added

- Plug-ins (PLUG-45): **Choose Filter** > **Try an Example** in the
  window of the Audio Unit and of the VST3 plug-in on macOS and Windows
  plays one of nine examples at once: Echo, Ping-pong, Small room, Concert
  hall (2.3 s), Cathedral (6 s), Reservoir (30 s, for drones and ambient
  music, on stereo tracks only), Reverse swell, Telephone and Identity. Each
  is a configuration list of generated filters for 44100 to 96000 Hz, for
  mono, stereo, mono-to-stereo and multichannel tracks, held inside the
  plug-in, so it plays at the host's rate and channels with nothing to find
  or set first. A project saves it as any
  chosen filter; it is not added to Recent Filters. The same files are in
  the package's `examples/try/`. With no filter loaded, the window points
  to the menu. See
  [your first sound in a host](../docs/use/first-sound-in-a-host.md#try-an-example).

## For contributors

- Examples (PLUG-45): `examples/try/generate.py` writes the
  examples from fixed seeds into the build folder, which the build copies
  into the VST3 bundle (macOS and Windows) and the Audio Unit and the
  package installs under `examples/try/`; `native.try_examples` checks the
  entry each example plays at every rate for one, two and six channels and
  for mono to stereo, Identity's and Echo's exact taps, and that each whole
  list saves inside the state's 64 MiB limit (Reservoir about 63 MiB,
  Cathedral about 32 MiB, the others within 13 MiB).

## Done

- [x] **PLUG-45 — Try an example from the Choose Filter menu.** 12 December
  2026. With lists in the bundle in place of presets (jrp's choice), the
  checks are `native.try_examples` and the `vst3.editor` and `au.editor`
  tests choosing an example
  ([first sound](../docs/use/first-sound-in-a-host.md#try-an-example)).

## Decisions: Plug-in behaviour

- **11 December 2026.** jrp promoted PLUG-45 ahead of the meters and
  further performance work, to make a first sound two clicks. He chose
  eight examples that show what convolution can do (Echo, Ping-pong, Small
  room, Concert hall, Cathedral, Reverse swell, Telephone, Identity; not
  Repeat), and that they ship as generated FIR files rather than being
  synthesised in the plug-in: each a configuration list inside the plug-in's
  bundle, listed under Choose Filter > Try an Example, with identical
  copies in the package's examples, made once and copied to both places;
  choosing one leaves Recent Filters and the file dialog's folder alone and
  saves as any chosen list does. He preferred this to factory presets for
  each format, since it reuses configuration lists and shows users how to
  build such filters. To keep the package and projects small he chose
  16-bit files at all four rates (44.1 to 96 kHz), keeping the
  single-sample direct impulses as 32-bit float so that unity gain stays
  exact, and the saved-state format unchanged.
- **12 December 2026.** jrp set the reverbs' lengths: Small room 0.45 s,
  Concert hall 2.3 s, Cathedral 6 s, Reverse swell 1.5 s, and added
  Reservoir, a 30 s, 24-bit reverb for ambient music, drones and sound
  design, in the same menu and the same single download, since the
  examples exist to save clicks. A list holding it for every layout at
  four rates would need about 166 MB of saved state, so he chose stereo
  only at all four rates (about 63 MiB, inside the 64 MiB limit); it does
  not play on other tracks. It adds about 50 MB to each copy of the examples. See
  [your first sound in a host](../docs/use/first-sound-in-a-host.md#try-an-example).
