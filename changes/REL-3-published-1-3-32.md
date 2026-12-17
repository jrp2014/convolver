<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## For contributors

- Releases (REL-3): 1.3.32 was published on 17 December 2026 as a preview
  (a pre-release), so 1.3.22 stays the latest full release. The changelog
  gives it a heading; the README, the status page and the signing guide
  name it. jrp skipped its Mac smoke test, so the status page says its
  packages were checked only automatically. It changes no saved state, so
  no files are kept for the upgrade tests (COMPAT-1).

## Decisions: Releases

- **17 December 2026.** jrp published 1.3.32 without the Mac smoke test
  ("Skip the smoke test and publish. I want to get on with the next
  release"), as a preview rather than a full release, since the production
  gate requires the Mac host test. See
  [releasing](../docs/develop/releasing.md#publishing-a-preview).
