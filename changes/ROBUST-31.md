<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-31

## Fixed

- Plug-ins (ROBUST-31) refuse a configuration list if an entry changes
  path, file kind or B-format marking between selection and decoding.
  Previously, replacing a four-channel IR file with a B-format file during
  loading could make the plug-in play it as true stereo.

## Done

- [x] **ROBUST-31 — Recheck each list entry before decoding or skipping it.**
  25 December 2026 ([configuration lists](../docs/use/plugin-filters.md#configuration-lists)).
