<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-20

## Fixed

- Plug-ins on Windows (ROBUST-20): unloading Convolver's library while an
  instance was left open could, in the moment the thread that frees
  replaced filters ended, end the host or hang it. The library no longer
  waits for that thread as it unloads. A host that unloads the library
  while the thread is still running does not hang: Windows keeps the
  library loaded until the thread is done, which the new test shows.

## For contributors

- Tests (ROBUST-20): `vst3.unload` plays a preset, restores another while
  it plays and unloads the bundle without releasing the instance, as a
  host that leaked it would, and fails if the unload does not return
  within 60 s. On the code before the fix it passed on Windows x64 and x86
  too (vst3 run 48661185826): the Microsoft C runtime holds a library
  while a thread it started there runs, so the hang the item described
  needed the thread to end within that unload.

## Done

- [x] **ROBUST-20 — Unloading the Windows library with an instance left
  alive could hang.** 10 December 2026, PR #601
  ([architecture](../docs/develop/architecture.md#invariants-to-preserve)).
