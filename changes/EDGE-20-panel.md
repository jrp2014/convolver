<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, the panel's shared part

## For contributors

- What the windows will show of each output's settings, and what an action
  there does, are in `portable/outputs_view.*`. The VST3 plug-in and the
  Audio Unit take a window's edits (EDGE-20,
  [rules](../docs/develop/plugin-contract.md#output-settings)). No window
  sends one yet.
