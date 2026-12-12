<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CFG-5

## Changed

- Configurations (CFG-5): a `.cfg` or configuration list reached through a
  symbolic link now resolves its relative IR and entry names beside the file
  the link leads to, as opening that file directly would, at every level of
  a list, in the command-line tool and every plug-in. Before, names were
  looked for beside the link, so Carla, which hands the LV2 plug-in a link
  in its project folder, could not load a `.cfg` with relative IR names.
  Absolute names are unchanged, and a file only beside the link is never
  used: the error names both folders. Auto-Reload While Window Is Open also
  reloads when a link to the `.cfg`, list or IR is pointed at another file,
  and `--inspect --profile portable-paths` checks names beside the real
  file. See
  [paths and configuration lists](../docs/use/configuration.md#paths-and-configuration-lists).

## Done

- [x] **CFG-5 — Resolve a linked configuration's names beside the real
  file.** Found with Carla for LV2-4, 12 December 2026
  ([paths and configuration lists](../docs/use/configuration.md#paths-and-configuration-lists)).

## Decisions: Configuration and sound

- **12 December 2026.** A `.cfg` or list reached through a symbolic link
  behaves like opening the original: relative names resolve beside the real
  file, in every format and the command-line tool alike, not only in the LV2
  plug-in. jrp: "A symlink should behave like opening the original
  configuration." He required resolution at every level of nested lists,
  absolute paths unchanged, Auto-Reload watching both the link and its
  target (including a redirected link), no silent fallback to a same-named
  IR beside the link, and regression tests where both folders hold
  different `room.wav` files. The accepted risk: someone who deliberately
  linked one configuration into several folders, each with its own IRs
  beside the link, now gets the real folder's IRs. See
  [paths and configuration lists](../docs/use/configuration.md#paths-and-configuration-lists).
