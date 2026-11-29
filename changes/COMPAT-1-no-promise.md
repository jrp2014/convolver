<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# COMPAT-1

## Changed

- Documentation (COMPAT-1): before 1.0, nothing promises that presets and
  saved plug-in state keep loading in later versions. Every published
  preview's presets still do, as the upgrade tests check. See
  [old and new versions](../docs/use/presets.md#old-and-new-versions).

## Decisions: Identities and file formats

- **28 November 2026.** No backward compatibility for presets and saved
  plug-in state is promised before 1.0. jrp: "I don't yet need backward
  compatibility for presets but you could mention the point." The upgrade
  tests still check every kept preview's files, so a break is seen and
  stated in the release notes. See
  [old and new versions](../docs/use/presets.md#old-and-new-versions).
