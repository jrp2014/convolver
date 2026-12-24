<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## Fixed

- Host notes (REL-3): the [GarageBand notes](../docs/use/plugin-hosts.md#garageband)
  say that its Undo does not take back a change to a plug-in's settings,
  Apple's own effects included, and can remove a newly inserted plug-in.

## For contributors

- Releases (REL-3): v1.4.80 stays unpublished. Its
  [record](../docs/archive/reviews/2026-12-24-release-evidence-1.4.80.md)
  has the first run of the reworked Mac smoke test (29 of 29 automatic
  checks and 36 of 45 answers passed), jrp's diagnosis of the two Q4
  failures and his five Windows checks, all passed.

## Decisions: Releases

- **24 December 2026.** 1.4.80 is not published: the Mac's Escape key is
  fixed first (PLUG-115), "particularly because a supposedly cancelled edit
  can still change the sound" (jrp). GarageBand's Undo is no blocker: it
  treats Apple's own Audio Unit the same way
  ([record](../docs/archive/reviews/2026-12-24-release-evidence-1.4.80.md#host-smoke-test)).

## Decisions: Licences and dependencies

- **24 December 2026.** Convolver Doctor may ship with Microsoft's C++
  runtime linked in (`/MT`), so that it runs where that runtime is missing;
  every other Windows file goes on using the one installed on the computer.
