<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-128

## Fixed

- Gain on macOS (PLUG-128, VST3 and Audio Unit): a value typed with its unit
  and no space, such as `-6dB`, was refused with a beep and the old value put
  back. It is now taken, as `-6 dB` was and as Windows takes it.

## Done

- [x] **PLUG-128 — Take a typed `-6dB` on macOS.** 26 December 2026, from the
  codebase audit of v1.4.82 ([the window](../docs/use/plugin-window.md)).
