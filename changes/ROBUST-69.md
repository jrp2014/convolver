<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-69

## Fixed

- Plug-ins (ROBUST-69): smaller faults that an outside audit of 1.6.15 found.
  - A left and a right file whose own names hold " + " after a sound file's
    ending, such as `Old.wav + Hall L.wav`, are read as those two files.
  - Two filters that differ only where both are quiet are no longer said to
    be as loud "at every frequency" in the Response view.
  - The arrow keys move the cursor on through the decay of a very short
    filter, where the right one stuck.
  - The decay times of a pair that is silent say so, and not that every band
    is "above the Nyquist frequency". With two filters compared they name the
    silent one, and still list the other's.
  - On Windows a screen reader reads a speaker's new name in the list as soon
    as you change it.
  - In the window on Linux a text longer than 128 bytes typed for a
    setting is refused, where part of it could be taken as another number.

## For contributors

- Examples (ROBUST-69): `examples/try/generate.py` makes the rooms at any
  `--rate`. At some, such as 11,025 Hz, it stopped with an error. The packaged
  examples are the same.

## Done

- [x] **ROBUST-69 — The smaller product faults of the 1.6.15 audit.** 29 December
  2026, PR #965
  ([two filters in Response](../docs/use/plugin-window.md#two-filters-in-response)).
