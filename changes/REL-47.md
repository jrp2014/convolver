<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-47

## For contributors

- Releases (REL-47): `scripts/release/evidence.py` drafts a release's
  evidence file and its record from the tag's candidate run, its full CI
  and the smoke log, each entry bound to the candidate's hashes. It writes
  passed only what CI showed, leaves the host tests and the licence review
  pending for a person, which the gate refuses until then, and lists what
  is missing. The candidate run prints its record and `SHA256SUMS` in its
  log, and on a tag also runs its files on the clean machines; one command
  fetches all five symbols artifacts. See
  [drafting the release evidence](../docs/develop/releasing.md#drafting-the-release-evidence).

## Done

- [x] **REL-47 — Draft the release evidence from what CI and the smoke test
  recorded.** 19 December 2026, PR #712
  ([releasing](../docs/develop/releasing.md#drafting-the-release-evidence)).
