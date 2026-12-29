<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-66

## Fixed

- Audio Unit window (ROBUST-66): when no other filter in the folder suits the
  track, **Next** and **Previous** say so, with how many files they skipped.
  They only beeped.
- Plug-in windows (ROBUST-66): **Save Aligned Copy…** is offered for a delay
  alone before the host starts the plug-in.
- `convolver-preset` (ROBUST-66): a comparison bank in which **No filter**
  plays beside a filter makes an LV2 preset. It was refused, with a wrong
  reason.
- Documentation (ROBUST-66): the user guides, contracts, build steps and
  release pages describe the Linux VST3 window, host state versions 6 and 7,
  Mismatch in LV2, the Audio Unit's private properties, `convolver-preset`'s
  `--bank` and `--slot`, Convolver Doctor and the recorded Audacity checks as
  they are now.

## For contributors

- Guards (ROBUST-66): checks for cases that no known input reaches, in
  `convolver --combine`, `convolver-stream`, Convolver Doctor and the Windows
  and Linux windows; COM objects and dialogs in the Windows window are
  released when an exception passes.
- Scripts (ROBUST-66): `scripts/stream_player.py` ends a player that ignores
  the request to stop, and refuses an oversized answer; release scripts
  write the source archive whole or not at all and drop a cached download
  with its records after a checksum mismatch; `scripts/nightly.py` accepts
  that a run it cancels has finished; code fences in Markdown are read by one
  helper; `glibc` versions of different lengths compare by number.
- Clean-up (ROBUST-66): shared helpers in `portable/bytes.hpp`,
  `portable/utf8.hpp`, `portable/advice.hpp` and `portable/alignment.hpp`, and
  the LV2 worker's unused outcome removed. The finished Outputs panel plan is
  in `docs/archive/plans/`.

## Done

- [x] **ROBUST-66 — Codebase audit: cut dead code and duplication, harden core, plug-ins, tooling and docs.** 28 December 2026, PR #948.
