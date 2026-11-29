<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-18

## For contributors

- Maintenance (HOST-18): `host_doctor.py` counts a macOS plug-in as loaded
  only when a process maps the executable its `Info.plist` names
  (`CFBundleExecutable`) in `Contents/MacOS/`. Before, any file one folder
  below `Contents/` counted, so a process mapping a signed bundle's
  `Contents/_CodeSignature/CodeResources` was reported as having the
  plug-in loaded; that is now only "opened". On Linux the executable is the
  bundle's shared library. The time it prints is now labelled as the
  executable's modification time, read from the executable rather than
  the bundle folder, and no longer described as the package's build time.
  From jrp's check of a scripts audit, before the first signed preview's
  Mac walkthrough
  ([installed plug-ins before a host test](../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).

## Done

- [x] **HOST-18 — The host doctor's "loaded" means the bundle executable.**
  29 November 2026, PR #423, from jrp's check of a scripts audit
  ([installed plug-ins before a host test](../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
