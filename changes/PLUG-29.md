<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-29

## Changed

- Plug-ins (PLUG-29): on macOS the window's Recent Filters list is kept in
  `~/Library/Application Support/Convolver/` rather than with the
  Convolver log in `~/Library/Logs/Convolver/`, so clearing old logs no
  longer empties it. The first window to read the list moves the old file;
  Windows and Linux already kept it in their per-user application data
  folder, which is also the log's. With `CONVOLVER_LOG` set, the list is
  still kept beside the log it names. See
  [the window](../docs/use/plugin-window.md#what-the-window-shows).

## Done

- [x] **PLUG-29 — Keep the Recent list out of the log folder.** 12 December
  2026 ([the window](../docs/use/plugin-window.md#what-the-window-shows)).

## Decisions: Direction

- **12 December 2026.** jrp brought four items forward for 1.3.0, to be
  done without his help: PLUG-29 (the Recent list out of the log folder),
  PERF-16 (each loading stage timed), ROBUST-1 (longer fuzz and transition
  stress) and the second part of HOST-17 (a boosting impulse's full-scale
  output against the recommended gain), with a check of whether HOST-17's
  first part can now run on CI's macOS runners. PLUG-29, PERF-16 and
  ROBUST-1 were parked until then. See [parked](../TODO.md#parked).
