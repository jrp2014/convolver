<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-68

## Added

- Packages (REL-68): a Linux package for 64-bit Arm computers,
  `linux-aarch64`, beside the x86-64 one. It holds the same VST3 and LV2
  plug-ins, plug-in window, tools, examples and guides, and needs glibc
  2.35 or later. See [Linux](../docs/use/install.md#linux).

## Done

- [x] **REL-68 — A Linux package for 64-bit Arm.** 30 December 2026
  ([candidates](../docs/develop/releasing.md#candidates)).

## Decisions: Releases

- **30 December 2026.** Every release has a Linux package for 64-bit Arm,
  permanently named `linux-aarch64`, as `uname -m` prints it. jrp chose
  "Ship it as linux-aarch64" over `linux-arm64` and over not shipping it.
  See [candidates](../docs/develop/releasing.md#candidates).
