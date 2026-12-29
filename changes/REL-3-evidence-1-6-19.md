<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## For contributors

- Releases (REL-3): 1.6.19's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 52602633449, its full CI and jrp's
  extended run of the guided Mac smoke test, is in
  `packaging/evidence/1.6.19.json` and its
  [record](../docs/archive/reviews/2026-12-29-release-evidence-1.6.19.md):
  49 of 49 automatic checks, with the published 1.5.0 upgraded and its
  project reopened, all 89 findings of the window by script, and a short check
  afterwards in REAPER and GarageBand. Most of the run's questions were recorded
  "ok" without being tried; the record counts none of those.
- Tests (HOST-31): the window's text and picture sizes kept for the next
  release's comparison are now those of 1.6.19 on jrp's Mac.

## Decisions: Releases

- **29 December 2026.** For 1.6.19 only, what the smoke test's scripts found
  in REAPER counts as the host test of the questions they answer, with a
  ten-minute check by hand beside it. jrp had skipped most of the steps by
  hand, and chose this over a preview or the whole smoke test again
  (decision card, 21:37 UTC). `SCRIPT_STANDS` in `scripts/mac_smoke.sh` stays
  "no": letting the scripts answer in every release is still to be decided.
  See the [record](../docs/archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test).
