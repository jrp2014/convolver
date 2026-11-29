<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-27

## Changed

- Each Mac installer offers a one-account or all-users installation. It
  shows existing copies and their versions, selects both plug-ins by
  default and removes shipped files from the chosen Library when uninstalled.

## Done

- [x] **REL-27 — Choose a Mac installation destination and see existing
  versions before updating.** 29 November 2026, PR #439
  ([installers](../docs/use/install.md#installers)).

## Decisions: Releases

- **29 November 2026.** Ship one signed installer for each Mac architecture,
  offering both Apple's per-user and all-users destinations. Select VST3 and
  Audio Unit by default and show which installed versions an update affects.
