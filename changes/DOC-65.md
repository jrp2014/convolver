<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-65

## Changed

- README (DOC-65): the quick start names the Visual C++ runtime for each
  Windows download, `vc_redist.x86.exe` for the 32-bit installer as well
  as `vc_redist.x64.exe`, which each installer checks for; its links to
  the installation guide go to the guide of the release it links, so they
  describe the installer people download; it says how to reach the Mac
  Library folder that file dialogs hide; and "Try it" says the
  command-line tool is quickest from the ZIP package. The release steps
  move those links with each preview
  ([after publishing](../docs/develop/releasing.md#after-publishing-make-it-findable)).

## Done

- [x] **DOC-65 — Make the quick start match the download.** 4 December
  2026, from two external reviews of 0.22.41 to 0.22.75
  ([README](../README.md#quick-start)).
