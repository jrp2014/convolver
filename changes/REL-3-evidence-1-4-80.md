<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## For contributors

- Releases (REL-3): 1.4.80's release evidence, drafted by `evidence.py`
  from the tag's candidate run 51636109924, its full CI and the first run
  of the reworked Mac smoke test, is in `packaging/evidence/1.4.80.json`
  and its [record](../docs/archive/reviews/2026-12-24-release-evidence-1.4.80.md):
  29 of 29 automatic checks and 36 of 45 answers passed. Q4 failed in both
  hosts: Escape in the Gain box on macOS (PLUG-115, as in 1.4.71) and
  GarageBand's Undo, which removes the insert (AU-29). The
  [host notes](../docs/use/plugin-hosts.md#reaper), which said that Escape
  closes REAPER's window on both systems, now say what happens on macOS.
