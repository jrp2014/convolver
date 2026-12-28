<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-65

## Fixed

- `convolver-stream` (ROBUST-65): its browser page no longer undoes what
  another page or program has just changed. After **Play**, **Remove** or
  **Match levels**, a page that had not yet shown the other's change sent its
  old settings with the next **Apply together**: that could raise the gain and
  turn off **Never play unfiltered sound**. The page now says which settings it
  has shown, and the player refuses a change made on older ones; other clients
  can do the same with `revision`. The program is experimental and built from
  source only. See
  [live PCM and local control](../docs/develop/build.md#live-pcm-and-local-control).

## Done

- [x] **ROBUST-65 — A page of convolver-stream undid another client's
  changes.** 28 December 2026
  ([live PCM and local control](../docs/develop/build.md#live-pcm-and-local-control)).
