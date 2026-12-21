<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Choosing a filter on Linux

Proposal for VST3-13 and LV2-6, 21 December 2026. Baseline: `7e4245c`.
[Open work](../../../TODO.md) · [Earlier windows plan](2026-11-10-windows-linux-plugin-windows.md)

**Start with a small VST3 window.** Let someone insert Convolver on a
stereo track, choose a filter from disk, see which filter plays and reopen
the project without the source files. Keep the host's LV2 chooser wherever
it works. Try a separate LV2 window if a host people use cannot offer that
choice. This proposal leaves the shipped plug-ins and their dependencies
unchanged.

## What the host can do today

- **LV2.** A host can turn Convolver's [Filter path](../../use/plugin-lv2.md#lv2-filter-files)
  into a file chooser. In the [Linux host results](../host-compatibility.md#linux-hosts),
  Qtractor 1.5.11 played the stereo example this way and reopened it
  without its files. A headless render in another host tells us nothing
  about its chooser.
- **VST3.** On Linux the [editor stub](../../../plugins/vst3/editor_none.cpp)
  returns no view. A host can offer numeric controls and load a prepared
  preset. Neither supplies a file browser for an arbitrary impulse response
  (IR), configuration or list. A Filter Slot would switch between filters
  already in a bank. A configuration list picks its own entry to suit the
  host's rate and channels. Neither fills this gap.
