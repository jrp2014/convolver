<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## Changed

- Plug-ins (AU-22): the release notes and the GarageBand guide say where
  the window explains a file refused in Downloads or on the Desktop. Its
  red box asks for a copy in Music, and Technical details give the reason,
  as jrp's 1.2.19 smoke test showed; they had said the red box gave the
  reason. See [GarageBand](../docs/use/plugin-hosts.md#garageband).
- Plug-ins (REL-3): the window guide, the host-testing steps and the
  Convolver log example quote a refused file's message for another sample
  rate as 1.2.19 shows it ("filter.cfg cannot be used with this host: its
  sample rate is 44100 Hz, not 48000 Hz"). The window guide's screenshot
  still shows the earlier wording; retaking it joins PLUG-76.

## For contributors

- Releases (REL-3): 1.2.19's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates, is in
  `packaging/evidence/1.2.19.json` and its
  [record](../docs/archive/reviews/2026-12-12-release-evidence-1.2.19.md).
  The smoke test's G3 prompt sends the tester to Technical details for the
  sentence about the Downloads folder, and its I3 prompt quotes the
  window's refusal of a file for another sample rate as it now reads;
  `tests/mac_smoke_tests.py` pins both texts to the plug-in sources.

## Done

- [x] **AU-22 — A filter chosen from Downloads refused in GarageBand.**
  12 December 2026, PR #617 ([GarageBand](../docs/use/plugin-hosts.md#garageband)).
  Apple's Audio Unit hosting process never lets a plug-in read Downloads or
  the Desktop; the window refuses such a file, keeps the filter playing and
  asks for a copy in Music, as jrp's 1.2.19 smoke test showed. Naming the
  folder in the red box itself is DIAG-33.

## Decisions: Diagnostics

- **12 December 2026.** jrp closed AU-22 on his 1.2.19 smoke test: "G3
  verified the refusal, recovery advice and continued playback." The red
  box naming the Downloads folder is tracked separately, after the
  release (DIAG-33).
