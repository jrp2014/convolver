<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, output stage

## For contributors

- Output settings (EDGE-20): the shared plug-in processor can mute, trim,
  invert and delay each output after the filter, and keep the unfiltered
  signal out of Bypass and Mix whatever the filter
  ([how](../docs/develop/architecture.md)). No plug-in uses it yet, and
  without it the output is bit for bit as before.
