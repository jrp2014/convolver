<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-16

## Changed

- VST3 (ROBUST-16): the Convolver log says, with how often, when the host
  made calls that played no filter and left Status unchanged: calls
  Convolver refused (more frames than the host's largest block, other
  channels than it arranged, or audio while the plug-in was stopped) and
  calls with no input or nowhere to write the output. The lines are written
  when the host saves or stops the plug-in, or while its window is open. See
  [a plug-in plays silence](../docs/use/troubleshooting.md#a-plug-in-plays-silence).

## For contributors

- Host tests (ROBUST-16): `scripts/reaper_check.py` records the track's and
  the master's peak meters and the device's block size while REAPER plays,
  and, on reopening, the device, whether Convolver is enabled or offline,
  whether the track or item is muted and the item's source, so that a
  repeat of the silent render after reopening shows whether REAPER played
  anything live. See
  [REAPER from one command](../docs/develop/host-testing.md#reaper-from-one-command).
- Tests (ROBUST-16): `vst3.adapter`'s `skipped_blocks_logged` checks each
  kind of call is logged once, with its count.
