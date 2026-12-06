<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-16

## Changed

- VST3 (ROBUST-16): a call that does not match the host's setup (more
  frames than its largest block, or other channels than it arranged) now
  shows Audio fault, as it does in the Audio Unit, and the log says how
  often and what the last such call held; before, the call was refused and
  Status and the log stayed as in a good run. See
  [Status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log).
- VST3 (ROBUST-16): the Convolver log says, with how often, when the host
  sent audio while the plug-in was not running, or gave it no input or
  nowhere to write its output, which played no filter and left Status
  unchanged. The first of each is logged at the next save, or within ten
  seconds while the window is open, and later ones every few minutes at
  most and when the host starts or stops the plug-in. See
  [a plug-in plays silence](../docs/use/troubleshooting.md#a-plug-in-plays-silence).

## For contributors

- Host tests (ROBUST-16): `scripts/reaper_check.py` records the track's and
  the master's peak meters and the device's block size while REAPER plays,
  and, on reopening, the device, whether Convolver is enabled or offline,
  whether the track or item is muted and the item's source, so that a
  repeat of the silent render after reopening shows whether REAPER played
  anything live. See
  [REAPER from one command](../docs/develop/host-testing.md#reaper-from-one-command).
- Tests (ROBUST-16): `vst3.adapter`'s `skipped_blocks_logged` checks that
  refused calls show Audio fault and the other kinds are logged with their
  counts, once each.

## Decisions: Diagnostics

- **6 December 2026.** A VST3 host's call that does not match its setup
  shows Audio fault, as an Audio Unit host's does, rather than only
  returning an error ("Yes, show the Audio fault, too"). See
  [Status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log).
