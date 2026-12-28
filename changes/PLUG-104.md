<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-104

## For contributors

- The report behind the plug-in windows and Copy Diagnostics is in three
  parts (PLUG-104): `host_report.cpp` assembles it, `host_report_codec.cpp`
  turns it and the output meters into bytes for the Audio Unit's window and
  back, and `host_report_text.cpp` writes both as text. Each has its own
  header. The code moved without edits, so audio, saved state, the bytes and
  every message are as they were. The preset reader needs only the text
  part, so the fuzz targets no longer contain the assembly or the gain
  rules, and a pull request that changes only those no longer runs them.
  See the [implementation map](../docs/develop/architecture.md).

## Done

- [x] **PLUG-104 — Report assembly, codec and text apart.** 28 December
  2026 ([implementation map](../docs/develop/architecture.md)).
