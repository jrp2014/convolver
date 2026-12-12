<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## Changed

- Plug-ins (AU-22): the release notes and the GarageBand guide say where
  the window explains a file refused in Downloads or on the Desktop: its
  red box asks for a copy in Music, and Technical details give the reason,
  as jrp's 1.2.19 smoke test showed, where they had said the window itself
  says that GarageBand never lets Convolver read that folder. See
  [GarageBand](../docs/use/plugin-hosts.md#garageband).

## For contributors

- Releases (REL-3): 1.2.19's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates, is in
  `packaging/evidence/1.2.19.json` and its
  [record](../docs/archive/reviews/2026-12-12-release-evidence-1.2.19.md).
  The smoke test's G3 prompt sends the tester to Technical details for the
  sentence about the Downloads folder, and its I3 prompt quotes the
  window's refusal of a file for another sample rate as it now reads;
  `tests/mac_smoke_tests.py` pins both texts to the plug-in sources.
