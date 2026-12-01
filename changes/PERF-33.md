<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-33

## Changed

- Plug-in windows (PERF-33): an open window reads the report twice a
  second; when it has not changed, the window no longer formats its text
  or sets its heading, Status, symbol and tooltips again, which the macOS
  window did every time. Only the settings and Bypass, which the host can
  change on its own, are read. The macOS and Windows windows' timers allow
  a tenth of their interval, so the system can wake for them with other
  timers. Numbers written for people (the window, the plug-ins' messages
  and log, the command-line tools' times and levels) are written with
  `std::to_chars` (about 50 ns each, against 350 ns with a string
  stream, on a Linux cloud machine), byte for byte as before. Building and sending the report while
  nothing changes is PERF-64.

## For contributors

- `native.host_report` compares `fixed_text()` and `general_text()` with
  the string stream they replaced and with `printf` in the C locale for
  0 to 8 places and 1 to 8 significant digits, both signs, the edges (zero, -0,
  subnormals, the largest double, infinities, NaN), every tenth from -100
  to 100 and 5,000 random values; the VST3 window test on macOS checks that
  an unchanged report leaves the title and Status as they are and a
  changed one shows, and the Windows window test guards the same, which
  that window already did. See the
  [plug-in contract](../docs/develop/plugin-contract.md#format-notes).

## Done

- [x] **PERF-33 — An idle window does nothing.** 1 December 2026, PR #483
  ([plug-in contract](../docs/develop/plugin-contract.md#format-notes)).
