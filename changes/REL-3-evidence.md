<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## Changed

- Plug-ins (AU-22): the guides and the release notes say that GarageBand's
  sandbox may refuse a filter chosen in the window from the Downloads
  folder, and what the window says then: Convolver cannot read the file,
  where they had said only that a sandboxed host may refuse the files a
  `.cfg` names, with an explanation of permission denied. See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).

## For contributors

- Releases (REL-3): 1.2.7's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates, is in
  `packaging/evidence/1.2.7.json` and its
  [record](../docs/archive/reviews/2026-12-10-release-evidence-1.2.7.md).
  The smoke test's check for Audio fault in the Convolver log leaves out
  `auval`'s lines, which come from calls it makes on purpose (a new test in
  `tests/mac_smoke_tests.py` covers it), and its GarageBand step chooses
  the installed example, as the guide does. The guides no longer say that
  GarageBand always keeps the Convolver log in its container: with
  GarageBand 10.4.15 on macOS 27.2 it was in the usual file.
