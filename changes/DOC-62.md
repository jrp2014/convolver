<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-62

## Changed

- Documentation (DOC-62): Install the plug-ins now starts with the
  installer for each system (macOS, Windows) and the three Linux commands,
  with Microsoft's runtime and the SmartScreen step in the Windows steps
  and the Audio Unit cache refresh as a fix for a host that does not list
  Convolver; copying by hand, checksums and unsigned previews follow. Your
  first sound in a host reaches step 1 sooner (Linux and the host caveats
  move to the end), and its Audacity steps move to their own page,
  [use Convolver in Audacity](../docs/use/audacity.md). Your first
  filter starts from a downloaded package's `./bin/convolver`, with
  building from source a link. Using Convolver gains a table of three
  common setups. See [install](../docs/use/install.md).

## For contributors

- Tests (DOC-62): `examples.first_use` runs the first-use commands that
  start with a package's `./bin/convolver` as well as a source build's
  `./build/convolver`, both with the built CLI.

## Done

- [x] **DOC-62 — Lead new users with the installers and a short first
  sound.** 3 December 2026 ([install](../docs/use/install.md)).
