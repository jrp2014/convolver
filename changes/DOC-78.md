<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-78

## Fixed

- README (DOC-78): the download table gives macOS 15 or later for the
  linked 1.0.0, rather than macOS 14. See [the README](../README.md).

## For contributors

- Status, TODO and the workflow guide (DOC-78): the outstanding host checks
  use the published 1.0.0's files rather than 0.22.87's; a new TODO ID
  counts the open pull requests as well as `main`, after two pairs of pull
  requests took the same ID on 6 December 2026; REL-42 (Windows signing and
  Linux packaging after 1.0) and ROBUST-17 (the Audio Unit and LV2 calls
  that play no filter) are filed. See
  [checks left](../docs/project/status.md#checks-left-before-publication)
  and [recording progress in TODO](../docs/develop/workflow.md#recording-progress-in-todo).

## Decisions: Direction

- **6 December 2026.** The order after 1.0 stands while jrp looks for an
  independent tester for 1.0.0 (REL-3), a Windows user first; their
  findings can re-rank the steps from EDGE-1 on when they come. jrp chose
  this over pausing EDGE-1 and the PERF items until then, from an outside
  review that suggested real users before them. See
  [order after 1.0](../TODO.md#order-after-10).

## Decisions: Releases

- **6 December 2026.** The published 1.0.0 replaces the signed 0.22.87 as
  the baseline for the checks left: they run on its exact files, since
  the 5 December decision has them follow 1.0. Results recorded on earlier builds
  stay as records of those builds. This supersedes the 5 December choice of
  0.22.87, which moved, with the 30 November choice of 0.22.33, to the
  [superseded decisions](../docs/archive/releases/2026-11-20-superseded-decisions.md).
  See [checks left](../docs/project/status.md#checks-left-before-publication).
- **6 December 2026.** After 1.0 the version bot still tags every source
  change merged to `main` with the next patch number: a tag identifies a
  revision, not a release, and the release-notes merge still makes the tag
  a release is built from. jrp kept this rather than tag only releases. See
  [source versions](../docs/develop/versioning.md).
- **6 December 2026.** 1.0.0's release page is shortened to its downloads,
  guides, what changed and current limitations, pointing to 0.23.2's notes
  for preview-era checks and caveats; the notes as published are
  [archived](../docs/archive/releases/2026-12-06-1.0.0-notes.md).

## Done

- [x] **DOC-78 — Bring the README, status and TODO up to date after 1.0.**
  6 December 2026, PR #574 ([status](../docs/project/status.md)).
