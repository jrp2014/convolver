<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-46

## Changed

- Downloads (REL-46) carry one set of all nine Try an Example filters.
  The Windows plug-in carries the files. On macOS both plug-ins share
  one copy. The Mac installer includes it when you install or update
  either plug-in, even without the tools. [Copy the folder once](../docs/use/install.md#copy-a-plug-in-by-hand)
  when installing by hand. If a plug-in finds no examples, the Mac
  menu dims Try an Example and shows the folder it checked when known.

## Done

- [x] **REL-46 — Ship the Try an Example filters once per download.**
  15 December 2026 ([where to find them](../docs/use/first-sound-in-a-host.md#where-the-examples-are)).

## Decisions: Identities and file formats

- **15 December 2026.** The Mac installer's shared Try an Example filters
  package has the receipt `….pkg.examples`, beside
  `….pkg.vst3`, `….pkg.au` and `….pkg.tools` (approved on the decision card,
  REL-46). See [Plug-in identities](../docs/develop/plugin-identities.md).
