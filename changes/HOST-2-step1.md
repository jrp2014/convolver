<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-2

## For contributors

- Plug-ins (HOST-2): the [opt-in CLAP build](../docs/develop/build.md#experimental-clap-adapter)
  adds an adapter with host controls, file loading by a host-supplied path,
  state streams and [tests](../docs/develop/plugin-testing.md#clap-tests).
  The corresponding source gains `dependencies/clap.tar.gz` with its MIT
  licence. The default build and binary packages still omit CLAP.
  The [21 December plan](../docs/project/plans/2026-12-21-clap-adapter.md#jrps-decisions)
  replaces the October wait for a request with the EDGE-2 and EDGE-4
  prerequisites. The windows, packages and host checks remain open.
