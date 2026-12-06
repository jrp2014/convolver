<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-1-evidence

## For contributors

- Releases (REL-1): `packaging/evidence/1.0.0.json` holds 1.0's production
  evidence, recorded in [the 1.0.0 release evidence](../docs/archive/reviews/2026-12-06-release-evidence-1.0.0.md),
  and the release policy enables production releases. A full release's
  notes name a check its files ship without in plain words, such as
  "installing over an earlier version" for an upgrade.

## Decisions: Releases

- **6 December 2026.** jrp authorized 1.0 after his smoke test of the
  signed candidate, choosing to ship with the one silent render after
  reopening in REAPER filed as ROBUST-16 and named in the release notes,
  rather than investigate it first. The same day he chose to have the
  notes list as not verified the upgrades no check ran on the shipped
  files (the Windows installers and every ZIP but the Macs', whose
  installers' upgrades count for them) and the ZIPs' uninstall, which the
  release policy now lets those files ship without, and asked for plainer
  words for both in the generated notes. See
  [the 1.0.0 release evidence](../docs/archive/reviews/2026-12-06-release-evidence-1.0.0.md).
