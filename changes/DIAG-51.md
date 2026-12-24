<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-51

## Added

- Convolver Doctor (DIAG-51), on Windows: `convolver-doctor.exe`, in `bin`
  beside the command-line tools in both Windows installers and ZIP
  archives, and on each release page as its own download, the 32-bit
  build, which runs on every Windows computer. It describes Convolver on
  the computer for a problem report: Windows and its Visual C++ runtimes,
  the installers' entries, every copy of the plug-in in the folders hosts
  scan, with the kind of host each suits, which copy each kind of host
  finds, and the Convolver log's recent sessions. It lists first what needs
  attention, such as two copies the same kind of host can find, and
  changes nothing. **Copy Report** copies the report, with your account's
  folders shown as `%USERPROFILE%` and `%LOCALAPPDATA%`. See
  [Convolver Doctor](../docs/use/report-a-problem.md#convolver-doctor).

## For contributors

- Convolver Doctor (DIAG-51): `convolver-doctor.exe`, built on Windows from
  `portable/doctor*.cpp`, writes a read-only report of Convolver on the
  computer it runs on: Windows and its Visual C++ runtimes, both installers'
  entries in both registry views, every copy of the plug-in in the folders
  hosts scan (each binary's architecture read from its header, the version
  inside it, `moduleinfo.json`'s version and any library it needs that its
  kind of program cannot find), which copy each kind of host finds, older
  copies, and the Convolver log's recent sessions, with the account's
  folders shown as `%USERPROFILE%` and `%LOCALAPPDATA%`. Its window has
  Refresh, Copy Report, Save As and Close; `--save FILE` and `--text`
  write the same report. It links nothing of Convolver's and links its C++
  runtime in. `native.doctor` checks the report against fake installations
  on every system, and `native.doctor_program` runs the program on Windows.
  Windows packages carry it (`verify_artifact.py` requires it there and
  nowhere else, `package_smoke.py` runs it, and its PDB is kept), the
  32-bit candidate attaches it as a `tool` asset that `promotion_gate.py`
  checks is the package's own file byte for byte, and
  `windows_side_by_side.py` runs each installation's copy with both
  architectures installed and checks that it changed nothing.

## Done

- [x] **DIAG-51 — Convolver Doctor.** 24 December 2026, PR #799
  ([Convolver Doctor](../docs/use/report-a-problem.md#convolver-doctor)).

## Decisions: Diagnostics

- **24 December 2026.** Convolver Doctor, a standalone read-only Windows
  diagnostic program, is installed with every release, as the command-line
  tools are. jrp: "Install it with every release (just like the command
  line tools)." Each release page also offers it as a download of its
  own, so that a computer whose installation is broken can still run it:
  that part is the project's choice, made on 24 December 2026 because it
  is easy to change before a release, and jrp can still change it. It
  follows the decision that Windows packages stay unsigned. See
  [Convolver Doctor](../docs/use/report-a-problem.md#convolver-doctor).
