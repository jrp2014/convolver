<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-1-licence

## Changed

- Licences (REL-1): the command-line tools on every system, the VST3 plug-in
  on Windows and Linux and the LV2 plug-in are now distributed under
  GPL-3.0-or-later, because libsndfile, which they are built with, includes
  Apple's ALAC code under the Apache License 2.0. Convolver's source code
  stays GPL-2.0-or-later, and so does the macOS VST3 plug-in. Every package
  now holds `licenses/GPL-3.0.txt`, `licenses/Apache-2.0.txt` and
  `licenses/Convolver-libsndfile.txt`, with Apple's attribution; the VST3
  plug-in's credits and the LV2 description say which licence covers them.
  See [licences](../docs/use/install.md#licences).

## For contributors

- Release (REL-1): `verify_artifact.py` refuses a new package without those
  licences or whose VST3 credits or LV2 description give the wrong licence,
  and the package, macOS installer and Windows installer checks hold
  packages and installed copies to the same rule
  (`libsndfile_licence_problems()` in `scripts/release/contract.py`); a
  candidate built before this change passes without them. The final
  dependency and licence review of 0.22.87 is a
  [dated record](../docs/archive/reviews/2026-12-05-licence-review.md).

## Decisions: Licences and dependencies

- **5 December 2026.** libsndfile's Apple ALAC code is Apache-2.0, which is
  compatible with version 3 of the GPL but not version 2. jrp: "Keep
  Convolver's own source under GPL-2.0-or-later. Distribute the CLI tools on
  all platforms, the Linux and Windows VST3, and the Linux LV2 under
  GPL-3.0-or-later when they include libsndfile's Apple ALAC code. Include
  the GPLv3 and Apache-2.0 texts and Apple's attribution alongside the
  existing libsndfile licence and corresponding source. Have the release
  check verify those materials in both ZIPs and installers." See
  [licences](../docs/use/install.md#licences) and the
  [review](../docs/archive/reviews/2026-12-05-licence-review.md).
