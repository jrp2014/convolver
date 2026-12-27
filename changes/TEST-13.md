<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-13

## For contributors

- The Ardour checks (TEST-13) avoid a crash of Ardour 9.11's own that ended
  `ardour9-new_session` in CI five times from 22 to 27 December 2026. CI's
  first backtrace of it shows the main thread writing a record of port
  connections; Ardour's source and a reproduction show its audio backend's
  thread changing that record with no lock. The test now removes the file
  the record is read from before each Ardour process, until CI builds a
  release with Ardour's fix (after 9.11) for every writer. Two crashes of
  `ardour9-lua` are not explained by this. See
  [Ardour, headless](../docs/develop/plugin-testing.md#ardour-headless).
