<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-48

## For contributors

- Releases (REL-48): the publish dry run no longer says "Every production
  gate passed" before its clean machines have run; a pull request that
  changes only the release notes, an evidence file or prepare-only scripts
  runs no clean machine, and an evidence change is checked against its own
  version's candidate; `tag_ci.py` reports the tag's workloads run without
  requiring it; and a reference machine's responsiveness result must read
  "Qualified on MACHINE: …" or "Not qualified on MACHINE: …", naming what
  did not pass. See [publishing](../docs/develop/releasing.md#publishing-an-unsigned-preview).

## Done

- [x] **REL-48 — Make the release checks say what they checked, and rehearse
  in proportion.** 19 December 2026, PR #712
  ([publishing](../docs/develop/releasing.md#publishing-an-unsigned-preview)).
