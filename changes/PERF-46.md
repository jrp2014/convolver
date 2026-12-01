<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-46

## Changed

- Command line and plug-ins (PERF-46): loading and rendering do a little
  less work. A short `.cfg` no longer costs 1 MiB set to zero; a sound file
  a plug-in opens is known not to be a configuration list after its first
  64 KiB rather than 1 MiB; an IR's channels are copied whole rather than
  one sample at a time; a path named more than once in a list is resolved
  once; and the command line no longer divides twice for each sample it
  writes. Output is bit-identical; none of this was timed.

## For contributors

- Tests (PERF-46): `native.limits` checks that a configuration file of each
  size around a 64 KiB piece and the 1 MiB limit reads as it is, and that a
  binary file read only to refuse it stops after its first piece;
  `native.cli` checks the frame and channel an overflow names on a later
  frame of the second channel.
