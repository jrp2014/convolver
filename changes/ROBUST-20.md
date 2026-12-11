<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-20

## Fixed

- Plug-ins on Windows (ROBUST-20): when a host unloaded Convolver's
  library while it still had an instance open, after a filter change, the
  host could be ended at the moment the thread that frees replaced filters
  finished, as Convolver waited for that thread from itself. It no longer
  waits for the thread while the library unloads. A host that unloads the
  library while the thread is still running was never held up: Windows
  keeps the library loaded until the thread is done.

## For contributors

- Tests (ROBUST-20): `vst3.unload` plays a preset, restores another while
  it plays and unloads the bundle without releasing the instance, as a
  host that leaked it would; on Windows it then lets the freeing thread
  finish and waits for the library to unload on it. On the code before the
  fix it ended with exit code 0xc0000409 on Windows x64 and x86 (vst3 run
  48666642615); its first form, which stopped at the unload, passed there
  (run 48661185826), which is how the item's described hang was found not
  to happen with Microsoft's C runtime.

## Done

- [x] **ROBUST-20 — Unloading the Windows library with an instance left
  alive could hang.** 10 December 2026, PR #601
  ([architecture](../docs/develop/architecture.md#invariants-to-preserve)).
