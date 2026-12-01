<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-46

## Changed

- Command line and plug-ins (PERF-46): an entry of a configuration list
  that is not chosen no longer stops a load when its IR's name cannot be
  followed (a symbolic link loop, say), as a missing IR already did not; an
  IR that cannot be followed in the chosen entry is reported with the
  system's reason (`unreadable`) rather than as not found. See
  [paths and configuration lists](../docs/use/configuration.md#paths-and-configuration-lists).
- Command line and plug-ins (PERF-46): loading and rendering do a little
  less work. A short `.cfg` no longer costs 1 MiB set to zero; a sound file
  a plug-in opens is known not to be a configuration list after its first
  64 KiB rather than 1 MiB; an IR's channels are copied whole rather than
  one sample at a time; the IR paths of entries a list passes over are
  resolved only when asked for, and a path named more than once once; and
  the command line no longer divides twice for each sample it writes.
  Output is bit-identical; none of this was timed.

## For contributors

- Tests (PERF-46): `native.limits` checks that a configuration file of each
  size around a 64 KiB piece and the 1 MiB limit reads as it is, that a
  binary file read only to refuse it stops after its first piece, and that
  an IR that cannot be resolved in an entry passed over stops nothing;
  `native.inspection_cli` checks the same with a symbolic link loop;
  `native.cli` checks the frame and channel an overflow names on a later
  frame of the second channel.

## Done

- [x] **PERF-46 — Smaller loading and rendering costs.** 1 December 2026,
  PR #473
  ([paths and configuration lists](../docs/use/configuration.md#paths-and-configuration-lists)).

## Decisions: Configuration and sound

- **1 December 2026.** A configuration list's entry that is not chosen does
  not stop a load because its IR cannot be resolved, just as a missing IR
  does not: "they should both be treated in the same way (no stop)". See
  [paths and configuration lists](../docs/use/configuration.md#paths-and-configuration-lists).
