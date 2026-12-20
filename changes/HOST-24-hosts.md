<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-24: host notes and tests

## Changed

- Host notes (HOST-24): foobar2000 2.26.4, Qtractor 1.5.11 and Pedalboard
  0.9.26 have their own sections, with what 1.4.14 got wrong in each and
  jrp's retries of the fix. See
  [foobar2000](../docs/use/plugin-hosts.md#foobar2000),
  [Qtractor](../docs/use/plugin-hosts.md#qtractor) and
  [Pedalboard](../docs/use/plugin-hosts.md#pedalboard).
- Known limitation (HOST-24): in VST3, a host's own parameter list can show
  Status late after the host starts the plug-in or changes its rate or
  buses, as Convolver no longer asks the host to read its parameters again
  at those moments. See
  [the Status parameter](../docs/use/plugin-status.md#the-status-parameter).

## For contributors

- Tests (HOST-24): the new `vst3.pedalboard` plays the bundle in Pedalboard
  with growing calls and a rate change, against a direct convolution; it
  skips itself without the `pedalboard` module, which the Linux VST3 CI job
  installs. `vst3.adapter` adds `rate_changed_while_active` and
  `larger_blocks_while_active`, which replay foobar2000's and JUCE's call
  orders. See [Pedalboard](../docs/develop/plugin-testing.md#pedalboard).
  The Qtractor 1.5.11 crash traces are read in a
  [dated record](../docs/archive/reviews/2026-12-19-qtractor-vst3-crash.md).

## Decisions: Plug-in behaviour

- **19 December 2026.** When a host changes the sample rate while the
  plug-in runs, Convolver accepts the new rate and starts again at it: a
  configuration list switches to its entry for the new rate; with no
  matching filter it keeps the configuration, shows Mismatch and plays
  silence, in bypass too; when the original rate returns it plays that
  filter again. The old history is cleared and the change logged. The
  filter is never resampled or played at the wrong rate (jrp, after the
  foobar2000 2.26.4 host test).
- **19 December 2026.** A VST3 host's own display of Status may lag after
  the host starts the plug-in or changes its settings, because Convolver
  does not ask a host that is setting it up to read its parameters again;
  this is a documented limitation (jrp, choosing HOST-24's approach).
