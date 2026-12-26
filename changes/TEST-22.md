<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-22

## For contributors

- The upgrade tests (TEST-22): `capture_reaper.py` runs on Python 3.10 and
  earlier, and refuses a package other than the one its folder was captured
  from; and a REAPER project saved in Gain mode Estimated is compared at its
  level, as LV2 and Audio Unit states are.

## Done

- [x] **TEST-22 — Capture REAPER projects as safely as LV2 states.**
  26 December 2026, from the codebase audit of v1.4.82
  ([upgrade tests](../tests/upgrade/README.md)).
