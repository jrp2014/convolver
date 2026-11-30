<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Audacity's "No plugin support" note on Apple silicon, 23 October 2026

> **Dated record** (DOC-55). Moved unchanged from
> [host testing](../../develop/host-testing.md#apple-silicon-and-macos-26)
> at `516a680` (0.22.35), where it explained why the note under Audacity's
> ARM64 DMG does not apply to the Mac. The page keeps the advice; this keeps
> the sources checked.

The download page shows "No plugin support" under the ARM64 DMG, but that
note was written for Windows on ARM:

- The website's
  [`DownloadCard.jsx`](https://github.com/audacity/audacity.github.io/blob/191c2e8461a9ee7ec71f32a00a21a98c4924bb92/src/components/card/DownloadCard.jsx#L64-L74)
  adds it to every download whose title contains "ARM64", whichever page
  it is on. It came in one commit,
  ["add ARM warnings"](https://github.com/audacity/audacity.github.io/commit/e55509f19168b758328f1a2bf228a394f0404824)
  (1 September 2025), which also added the `#arm` section to the Windows
  page only.
- The note's "More info" link points to `#arm`. Only the
  [Windows page](https://github.com/audacity/audacity.github.io/blob/191c2e8461a9ee7ec71f32a00a21a98c4924bb92/src/pages/download/windows.astro#L34-L45)
  has that section, "Windows on ARM notes": "Plugins (VST, OpenVINO, etc.)
  are not supported." The
  [macOS page](https://github.com/audacity/audacity.github.io/blob/191c2e8461a9ee7ec71f32a00a21a98c4924bb92/src/pages/download/mac.astro)
  has no such section, so the link goes nowhere there.
- Audacity 4.0.1's own build turns plug-ins on for every Mac architecture.
  [`CMakeLists.txt`](https://github.com/audacity/audacity/blob/Audacity-4.0.1/CMakeLists.txt#L95-L104)
  sets the VST module on for all builds and the Audio Unit module on for
  macOS. The
  [macOS build workflow](https://github.com/audacity/audacity/blob/Audacity-4.0.1/.github/workflows/au4_build_macos.yml#L65-L67)
  builds universal, arm64 and x86_64 with the same options.
