<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-20

## Fixed

- Plug-ins on Windows (ROBUST-20): a host that unloaded Convolver's
  library while it still had an instance open, after a filter change,
  could hang. The thread that frees replaced filters now keeps the library
  loaded until it has finished, instead of being waited for while Windows
  unloads it. Hosts that close every instance first were not affected.

## For contributors

- Tests (ROBUST-20): `vst3.unload` plays a preset, restores another while
  it plays and unloads the bundle without releasing the instance, as a
  host that leaked it would, and fails if the unload does not return
  within 60 s.

## Done

- [x] **ROBUST-20 — Unloading the Windows library with an instance left
  alive could hang.** 10 December 2026, PR #601
  ([architecture](../docs/develop/architecture.md#invariants-to-preserve)).
