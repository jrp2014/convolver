<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CI-93

## For contributors

- Lint (CI-93): pre-commit checks the Lua that REAPER and Ardour run with
  Selene 0.33.0. `reaper_check.py`'s ReaScripts moved out of Python strings
  into `scripts/reaper/` (`common.lua` and one file for each stage), which
  the script reads from beside itself and the Mac smoke test downloads with
  it; the scripts it writes for REAPER are unchanged apart from two licence
  comment lines and the fixes Selene asked for: an unused pair of arguments and two names that hid
  others. Selene's crates.io build reads only Lua 5.1's syntax, so the
  REAPER scripts test the play state with `% 2` instead of `& 1`. See
  [lint checks](../CONTRIBUTING.md#lint-checks).

## Done

- [x] **CI-93 — Script helpers written once.** 11 December 2026, PRs #604
  and #605: one home for the scripts' shared helpers
  (`scripts/helpers.py`), and the REAPER and Ardour Lua in files that
  Selene checks ([lint checks](../CONTRIBUTING.md#lint-checks)).

## Decisions: Licences and dependencies

- **11 December 2026.** jrp chose Selene, with `reaper_check.py`'s Lua
  moved into files, to lint the REAPER and Ardour scripts in pre-commit,
  over luacheck (which needs Lua and LuaRocks installed), moving the Lua
  without a linter, or leaving it in Python strings. See
  [lint checks](../CONTRIBUTING.md#lint-checks).
