<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-52

## For contributors

- Releases (REL-52): the release build's `release-build-info-<config>.json`
  escapes each string it holds (`cmake/ConvolverJson.cmake`), so compiler
  flags with a quote or a backslash, such as `-DNAME="a\b"`, no longer make
  it invalid JSON, which stopped `verify_artifact.py`. No release build's
  flags have held either, and for them the file is byte for byte as before.

## Done

- [x] **REL-52 — Write the release build information as valid JSON
  whatever the flags hold.** 19 December 2026, PR #723
  ([candidates](../docs/develop/releasing.md#candidates)).
