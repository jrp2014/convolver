<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-13

## For contributors

- The Ardour checks (TEST-13) avoid a crash of Ardour 9.11's own, which ended
  an Ardour job seven times from 22 to 27 December 2026 as its tools started.
  CI's first backtrace of it, from `ardour9-new_session`, shows two of
  Ardour's threads using one record of port connections with no lock; the
  test now removes the file that record is read from before each Ardour
  process. That `ardour9-lua` crashed for the same reason is suspected, not
  shown. See
  [Ardour, headless](../docs/develop/plugin-testing.md#ardour-headless).
