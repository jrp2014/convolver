<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-67

## For contributors

- Releases (REL-67): the two Linux window programs in the VST3 bundle are
  treated like every other packaged program. Their debugging symbols go to
  the kept symbols instead of the package, `candidate.py` checks that the two
  match, and `verify_artifact.py` checks the options they were compiled with
  ([debugging symbols](../docs/develop/releasing.md#debugging-symbols)).
- Release checks (REL-67): only the source bundle's own
  `source-manifest.json` is left out of the comparison with its list of
  files. A file of that name in any other folder used to pass unlisted.

## Done

- [x] **REL-67 — Check the Linux window programs' symbols and compile
  options, and every file of the source bundle.** 29 December 2026
  ([debugging symbols](../docs/develop/releasing.md#debugging-symbols)).
