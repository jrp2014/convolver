<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-27

## For contributors

- Deduplicated the retained release fixtures under `tests/upgrade/` into a content-addressed object store (`tests/upgrade/objects/<aa>/<sha256>`, managed by `tests/upgrade/store.py`), replacing 4,556 duplicated per-release payload files across 23 releases with 248 unique objects while preserving every release JSON record, byte and SHA-256 unchanged (TEST-27).

## Done

- [x] **TEST-27 — Deduplicate retained `tests/upgrade/` release fixtures into a content-addressed object store** (26 December 2026): [files from released builds](../tests/upgrade/README.md#what-each-folder-holds).
