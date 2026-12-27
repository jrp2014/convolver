<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-12

## For contributors

- `plugins.presets` (TEST-12) prints each section as it passes and, if it
  runs 100 seconds, every thread's stack: one run on macOS stopped at
  CTest's limit with nothing to say where.
- The Ardour checks (TEST-13) keep the core dump of a process that
  crashes and print every thread's stack from it with gdb, so the
  next crash of Ardour 9.11's tools as they start comes with a backtrace.
  See [Ardour headless](../docs/develop/plugin-testing.md#ardour-headless).
- The Windows candidate's installer sources (TEST-12): the copy of the
  programs the installer carries is retried for up to 7.5 seconds, as
  Windows once refused to create `install-probe.exe` (Errno 22).
