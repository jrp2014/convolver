<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-31

## Changed

- Windows installers (REL-31): the installer reads the plug-in information
  (`moduleinfo.json`) of an older copy in your account's VST3 folder with
  the VST3 SDK's own reader, as hosts read it, rather than its own. A copy
  whose information cannot be read, or that has none, now stays with the
  installer's warning that hosts may keep using it, instead of staying
  without a word. See [installers](../docs/use/install.md#installers).

## For contributors

- Installers (REL-31): `convolver-moduleinfo-reader`
  (`plugins/vst3/moduleinfo_reader.cpp`), the SDK's `moduleinfoparser.cpp`
  behind a command line, replaces REL-30's 163-line JSON reader in
  `packaging/windows/installer.nsi`. Every VST3 build makes it; each Windows
  installer carries the one built for its architecture, unpacks it to its
  temporary folder and runs it before the Components page. `installers.py`
  refuses to prepare a Windows installer without it, and
  `windows_installer.py` now runs after the Windows candidate's build.
- Tests (REL-31): `vst3.moduleinfo_reader` runs the reader on every
  platform, on the layouts `moduleinfotool` and people write, another
  product's file, missing, malformed and unreadable versions and files, a
  folder outside the ANSI code page, a lower-case class ID and, where the build ran
  `moduleinfotool`, the bundle's own file. `windows_installer.py` seeds its
  per-user copies in the SDK's layout (`tests/vst3/moduleinfo_fixture.py`)
  and adds one whose file is not module information.

## Done

- [x] **REL-31 — Read Windows plug-in metadata with the VST3 SDK.**
  3 December 2026: the SDK's reader in a small program each Windows
  installer carries, adopted because it is simpler overall than REL-30's
  NSIS reader and testable on every platform
  ([what a package holds](../docs/develop/releasing.md#what-a-package-holds)).

## Decisions: Releases

- **3 December 2026.** The Windows installer reads a per-user copy's
  `moduleinfo.json` with the VST3 SDK's own parser, in a small program it
  carries, although the change adds lines overall: it replaces a
  hand-written JSON reader with the one hosts use, tested on every
  platform. A copy whose file that parser cannot read, or that has none,
  stays with the installer's "version could not be read" warning. jrp
  chose "Keep the SDK reader". See
  [what a package holds](../docs/develop/releasing.md#what-a-package-holds).
