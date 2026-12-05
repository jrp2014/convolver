<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-40

## Changed

- The Mac packages now require macOS 15 on Apple silicon and Intel. For
  Windows 11 the clean-machine checks run on Windows Server 2025 and, for
  the x64 package, Windows 11 on Arm. For a full release the Intel Mac
  host evidence identifies native Intel or Rosetta on Apple silicon for
  each plug-in format and download (REL-40).

## Done

- [x] **REL-40 — The systems 1.0 claims, with evidence.** 5 December 2026,
  PR #537. The [candidate minimums](../docs/develop/releasing.md#candidates),
  [Intel host procedure](../docs/develop/host-testing.md#intel-mac-host-under-rosetta)
  and [production gates](../docs/develop/releasing.md#production-gates)
  agree. Qualification of the 1.0 candidate is pending.
