<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-27

## For contributors

- Added a content-addressed object store (`tests/upgrade/objects/<aa>/<sha256>`, managed by `tests/upgrade/store.py`) for retained release fixtures and migrated the first 11 releases (`0.13.2` to `0.19.21`, `0.22.68` to `0.22.87` and `1.0.0`) into it while leaving every release JSON record, byte and SHA-256 unchanged; the remaining 12 releases follow in a second pull request so each stays under GitHub's 3,000-file pull-request API limit (TEST-27).

## Done

- [x] **TEST-27 — Add content-addressed object store for `tests/upgrade/` and deduplicate the first 11 retained releases** (26 December 2026): [files from released builds](../tests/upgrade/README.md#what-each-folder-holds).
