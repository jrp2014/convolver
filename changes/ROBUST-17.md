<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-17

## Changed

- Audio Unit (ROBUST-17): a render Convolver refuses while it runs (its
  input not connected or not fetched, missing or too many buffers, more
  frames than the host set up, buffers that do not match the output
  format, or an output bus it does not have) now shows Audio fault, as
  VST3's refused calls do since ROBUST-16, and the Convolver log says how
  often and what the last one held; before, the render failed with Status
  and the log as in a good run.
  See [Status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log).
- Audio Unit and LV2 (ROBUST-17): the Convolver log says, with how often,
  when the host sent audio while the plug-in was not running (the Audio
  Unit refuses it; LV2 plays silence), at the next start or stop, save or
  load. See
  [a plug-in plays silence](../docs/use/troubleshooting.md#a-plug-in-plays-silence).

## For contributors

- Plug-ins (ROBUST-17): `detail::SkippedCalls` (`portable/host_skipped.hpp`)
  counts calls that played no filter on the audio thread and decides when
  each kind is logged, for all three adapters; VST3's ROBUST-16 counts now
  use it. The Audio Unit's component routes its Render method through
  `Effect::render_entry()` (`EffectLookup` and `EffectFactory`, the
  SDK's `AUBaseLookup` and `AUBaseFactory` otherwise), the only way it sees
  `AUBase::DoRender`'s refusals before `Render` from its first render: a
  render notification reaches the unit only after a render the SDK
  accepted. The bundle's entry point keeps its name.
- Tests (ROBUST-17): `au.adapter`'s `refused_renders_logged` and
  `lv2.adapter`'s `skipped_runs_logged`.

## Done

- [x] **ROBUST-17 — Name the Audio Unit and LV2 calls that play no
  filter.** 7 December 2026, PR #583: each is counted on the audio thread and
  logged off it, and a render refused while running shows Audio fault, as
  jrp chose for VST3 on 6 December 2026; the SDK's refusals before
  `Render` are seen by the unit's own Render method entry
  ([Status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log)).
