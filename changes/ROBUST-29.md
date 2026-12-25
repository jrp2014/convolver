<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-29

## For contributors

- Native tests now check the reason for refusing the wrong channel count
  and distinguish the 64 MiB state limit from a malformed header.
  Corpus and historical case selectors reject unknown names, replay
  rejects missing inputs, and the callback comparison stops on a failed
  measurement (ROBUST-29).

## Done

- [x] **ROBUST-29 — Fail checks that miss the expected result.** 25 December 2026
  ([native tests](../docs/develop/testing.md#native-production-tests)).
