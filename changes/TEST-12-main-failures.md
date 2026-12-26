<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-12

## For contributors

- `native.stream` (TEST-12): `stream_player.py` blocks Ctrl-C in its
  browser controller's threads, so the main thread always takes it. A
  SIGINT sent to the script alone had gone to the controller's thread on
  macOS, and the script kept waiting for `convolver-stream` (26 December
  2026). From a terminal, Ctrl-C also reaches `convolver-stream`, which
  ends, so it was seen only in the test.
- `plugins.presets` (TEST-12) prints each section as it passes and, if it
  runs 100 seconds, every thread's stack: one run on macOS stopped at
  CTest's limit with nothing to say where.
- The Ardour checks (TEST-13) keep the core dump of a process that a
  signal ends and print every thread's stack from it with gdb, so the
  next crash of Ardour 9.11's tools as they start comes with a backtrace.
  See [Ardour headless](../docs/develop/plugin-testing.md#ardour-headless).
- The Windows candidate's installer sources (TEST-12): the copy of the
  programs the installer carries is retried for up to 7.5 seconds, as
  Windows once refused to create `install-probe.exe` (Errno 22).
