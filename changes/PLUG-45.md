<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-45

## Added

- Plug-ins (PLUG-45): **Choose Filter** > **Try an Example** in the
  window of the Audio Unit and of the VST3 plug-in on macOS and Windows
  plays one of eight examples at once: Echo, Ping-pong, Small room, Concert
  hall, Cathedral, Reverse swell, Telephone and Identity. Each is a
  configuration list of generated filters for 44100 to 96000 Hz, mono and
  stereo, held inside the plug-in, so it plays at the host's rate and
  channels with nothing to find or set first. A project saves it as any
  chosen filter; it is not added to Recent Filters. The same files are in
  the package's `examples/try/`. With no filter loaded, the window points
  to the menu. See
  [your first sound in a host](../docs/use/first-sound-in-a-host.md#try-an-example).

## For contributors

- Examples (PLUG-45): `examples/try/generate.py` writes the
  examples from fixed seeds into the build folder, which the build copies
  into the VST3 bundle (macOS and Windows) and the Audio Unit and the
  package installs under `examples/try/`; `native.try_examples` checks the
  entry each example plays at every rate for one, two and six channels, and
  that each whole list saves well inside the state's limit (Cathedral, the
  largest, about 10 MiB).

## Done

- [x] **PLUG-45 — Try an example from the Choose Filter menu.** 11 December
  2026 ([first sound](../docs/use/first-sound-in-a-host.md#try-an-example)).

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
  16-bit files at all four rates (44.1 to 96 kHz) with a 3-second Cathedral
  and a 1.8-second Concert hall, keeping the single-sample direct impulses
  as 32-bit float so that unity gain stays exact, and the saved-state
  format unchanged. See
  [your first sound in a host](../docs/use/first-sound-in-a-host.md#try-an-example).
