<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-85

## For contributors

- Host layer (PLUG-85): `HostFilter::next_request()`, which no adapter
  used, is removed; `HostRequest::number`'s comment gives the reason each
  other count that orders events stays (the publication count,
  `SupersededRequest`, LV2's generation records and VST3's generation and
  stamps), as the [PLUG-83 plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-85-outcome)
  records.

## Done

- [x] **PLUG-85 — One ordering for the newest request.** 7 December 2026:
  `next_request()` removed; each other count stays, with its reason in the
  code, PR #583 ([PLUG-83 plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-85-outcome)).
