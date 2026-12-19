<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-51

## For contributors

- Releases (REL-51): a candidate's package phase now makes the installers'
  generated sources with the source archive's own `installers.py`, so the
  plug-in identities, the macOS preinstall script and the policy they use
  are the archive's. Before, it called the checkout's copy, which read the
  checkout's `plugins/identities.json` and `prune-old-examples.sh`, contrary
  to the [package phase's isolation](../docs/develop/releasing.md#candidates).
  CI builds the archive from the same commit in the same run, so no
  published package was affected. A test gives the archive identities and a
  script that differ from the checkout's and checks the installers use
  them.

## Done

- [x] **REL-51 — Make the installers from the source archive's own
  files.** 19 December 2026, PR #PRNUM
  ([candidates](../docs/develop/releasing.md#candidates)).
