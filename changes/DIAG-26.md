<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-26

## Fixed

- Plug-ins (DIAG-26): a project or preset saved after a failed load now
  says "no filter is stored in this project or preset, because a filter
  had failed to load when it was saved", with a cause in plain words, where
  it said "It records the failure, not a filter." The window's Host row reads "Not
  sent by the host yet" before the host's audio settings arrive, and its
  tooltip says hosts send them when they set the plug-in up. The Status
  parameter's text is cut at a word with "..." when it is longer than a
  host shows, not in the middle of a word; a list waiting for settings
  reads "Silent: settings now known (48000 Hz, 2 in, 2 out); choose the list
  again.", and where that is too long the log's pointer is dropped first. The log says "The filter does not suit the host's present audio
  settings, so Convolver keeps it until they do" where it said "It does
  not suit ..., so it is kept until it does." A file chosen now is called
  "the filter", not "the saved filter". The stereo refusal advice says
  "filter", which takes in a .cfg and a list, not "IR file". The window's
  Software line has no ".;", and Copy Diagnostics gives the status word
  once, leaves out the blank lines of an empty explanation and puts the
  filter's note on a line of its own. The Choose Filter tooltip says a
  preset also brings its Gain mode. LV2's Mix port says it has no effect in
  the layouts whose input and output counts differ. The Audio Unit logs a
  fractional sample rate with its fraction. See
  [Convolver's window](../docs/use/plugin-window.md).
- Configurations (DIAG-26): an IR file name that leads to a folder says so,
  and one the system does not let Convolver read says permission was
  denied, where both said the file was not found (code `unreadable-asset`);
  so does a folder or an unopenable file with a raw filter's name (`.pcm`,
  `.raw`), which was reported as a damaged raw filter.
  A negative delay is told to be 0 or more, not "Use a smaller delay", and
  a delay over the limit is given the limit in milliseconds at the
  configuration's rate. See
  [inspecting and validating configurations](../docs/use/command-line.md#inspecting-and-validating-configurations).

## For contributors

- Tests (DIAG-26): `native.cli` checks the folder (also under a raw
  filter's name), unopenable raw filter and delay messages;
  `native.host_report` checks the copied report has no ".;" and no run of
  blank lines, and that a long Status line drops the log's pointer before
  the reason.

## Done

- [x] **DIAG-26 — Message wording the diagnostics audit of 0.22.79 found
  wrong.** 4 December 2026, PR #517
  ([Convolver's window](../docs/use/plugin-window.md)).
