<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-43

## For contributors

- Documentation (DOC-43): the link checker now reads the READMEs of
  `examples/`, `scripts/`, the bundled third-party libraries and each
  `tests/` area, leaving out the files kept
  from published releases under `tests/upgrade/`; it found the first-use
  examples' link to a README section that no longer exists, which now
  points to the [everyday build](../docs/develop/build.md#everyday-build).
  The testing guide gives the command that runs every release script test
  module, as CI does, since CTest runs seven of them
  ([plug-in candidate checks](../docs/develop/testing.md#plug-in-candidate-checks)).
  From jrp's check of a scripts audit.

## Done

- [x] **DOC-43 — Check the example and script READMEs' links.**
  29 November 2026, PR #426, from jrp's check of a scripts audit
  ([plug-in candidate checks](../docs/develop/testing.md#plug-in-candidate-checks)).
