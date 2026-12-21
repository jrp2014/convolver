<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-49

## Changed

- Plug-ins (DIAG-49): the Software line in Technical details, Copy
  Diagnostics and the log now says that the commit it names is the plug-in
  SDK's, as in `built with VST3 SDK 3.8.1_build_84 (SDK commit
  3cdf9ca5d1f5)`, so that it is not read as Convolver's own. The Audio
  Unit's AudioUnitSDK line reads the same way. See
  [supporting libraries](../docs/develop/build.md#supporting-libraries).

## Done

- [x] **DIAG-49 — Say whose commit the Software line names.** 21 December
  2026, PR #776 ([supporting libraries](../docs/develop/build.md#supporting-libraries)).
