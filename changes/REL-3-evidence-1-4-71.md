<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## For contributors

- Releases (REL-3): 1.4.71's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 51398989188, its full CI and jrp's
  core run of the guided Mac smoke test, is in
  `packaging/evidence/1.4.71.json` and its
  [record](../docs/archive/reviews/2026-12-24-release-evidence-1.4.71.md):
  27 of 27 automatic checks, the published 1.4.53 upgraded and its project
  reopened, and jrp's Windows checks at 250% (an upgrade from 1.4.53, the
  status word after Bypass). GarageBand opens the window at a size
  remembered from another host and cannot resize it, so it can run off a
  small screen; jrp chose to publish with that as a known limitation (24
  December 2026). The first vst3 run on the tag failed once in the Win32
  VSTHost check (the plug-in never loaded); the run started again passed.
