<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-89

## Added

- Guides (DOC-89): the [command-line reference](../docs/use/command-line.md#options)
  now lists every option of each mode in tables, with its values, default
  and where it is explained; gives each tool's and mode's
  [exit status](../docs/use/command-line.md#exit-status) exactly; and
  gathers every numeric [limit](../docs/use/command-line.md#limits) users
  meet, which were partly only in the developer guide.
  [Configuration files](../docs/use/configuration.md#fields-and-their-checks)
  gain a table of each field, what it accepts and the error it gives, how a
  `.cfg` is told from a list, and that lists take `//` comments and their
  nesting and entry limits.

## Done

- [x] **DOC-89 — Complete the command-line and `.cfg` reference.**
  12 December 2026, PR #640
  ([options](../docs/use/command-line.md#options),
  [fields](../docs/use/configuration.md#fields-and-their-checks)).
