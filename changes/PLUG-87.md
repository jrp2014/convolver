<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-87

## Changed

- Gain mode Auto (Estimated) and `--gain-db auto` (PLUG-87): the noise
  estimate is worked out from the filter's taps and spectrum instead of by
  filtering one run of noise, so it takes milliseconds instead of seconds
  (0.17 s for a 30-second true-stereo reverb, which took 1.7 s in stereo
  before) and comes out at the typical peak of many noise runs rather than
  one run's. Audible effect: a filter in Estimated, or rendered with
  `--gain-db auto`, plays at another level than before: reverbs within
  about 0.4 dB, the first-use crossover example 0.02 dB louder, and narrow
  filters, among those measured, from about 1.6 dB quieter (a 5 kHz
  resonance) to 2.3 dB louder
  (a 500 Hz low-pass; a 40 Hz band at 1 kHz 2.2 dB), where the old single
  run happened to peak low or high. Manual and
  Clip-safe are unchanged. See
  [gain and attenuation](../docs/use/command-line.md#gain-and-attenuation)
  and [projects from earlier versions](../docs/use/plugins.md#projects-from-earlier-versions).
- Plug-ins (PLUG-87): choosing Estimated, or opening a project saved in
  it, plays the filter's own figure at once in every format: no more
  Clip-safe level for a moment while the estimate was found, no wait when
  the host starts the plug-in, and the same render whether or not the
  filter was used before. Status no longer shows "No estimate yet", and
  the log no longer says the estimate is being found. See
  [settings](../docs/use/plugins.md#settings).

## Removed

- Library (PLUG-87): `estimate_attenuation()` takes only the
  configuration; its `seed` and `lengths` arguments are gone with the
  noise run.

## For contributors

- Host layer (PLUG-87): `portable/host_estimator.*`, the figure cache's
  claims, PERF-54's search slots, `HostFilter`'s estimate search
  (`estimate()`, `estimating()`, `find_estimates_later()`,
  `estimate_wanted()`, `estimate_found()`, `take_estimate()`,
  `remember_gains()`), each adapter's estimator, `estimate_ready()` and
  `finish_estimate()` calls, LV2's `EstimatesInPlace`, the offline engine
  (`portable/offline_engine.hpp`, with `Engine`'s private constructor for
  it) and `convolver_estimates_at_once_benchmark` are removed. Every
  accepted filter carries both figures (`filter_gains()`), and
  `change_gain_mode()` only builds the log line.
- Tests (PLUG-87): `native.engine`'s `estimate_against_noise` compares the
  estimate with the median of seven noise runs through the `Engine` for
  direct sound with faint reflections, decaying noise, an 80 Hz low-pass,
  a 40 Hz band at 1 kHz, a 5 kHz resonance, a sharper one, four outputs
  of the resonance and a two-in, two-out matrix (largest difference
  0.96 dB, the sharp resonance; one run alone moves by up to 1.8 dB with
  the seed), and `attenuation` checks that trailing zeros leave the figure
  as it was, that a loud tap with faint echoes peaks near 1, that equal
  taps filling a whole transform still have a figure, and that a long
  linear-phase low-pass keeps its figure from one length to the next.
  Retired with the behaviour they tested: `native.host`'s
  `estimate_searched` and `estimates_limited`, `native.engine`'s
  `offline_blocks` and the offline-engine half of `layouts`, and the
  estimate-search halves of `lv2.adapter`'s `pending_settings_stay_active`
  and `activation_names_estimate`; `native.host_settings`'
  `estimate_keeps_history` and `restore_keeps_history_with_estimate`
  still check that a figure reaches the playing filter in place, with its
  history. `lv2.upgrade` and the Audio Unit's `run_upgrade.py
  --au-render` compare a state saved in Estimated after taking out one
  level, which must be within 1 dB (`harness_tests.py`'s
  `EstimatedLevel`).

## Done

- [x] **PLUG-87 — Estimated's figure in closed form, with no search.**
  8 December 2026 ([settings](../docs/develop/plugin-contract.md#settings)).

## Decisions: Configuration and sound

- **8 December 2026.** Gain mode Estimated and `--gain-db auto` find the
  noise estimate in closed form, replacing the noise run and the
  background search (jrp chose "Options 1-4 in order" on the code review's
  card, whose first option said the figure moves by up to about 1 dB).
  The measurements found narrow filters moving further than that, from
  about 1.6 dB quieter to 2.3 dB louder among those measured, towards the median of many noise
  runs; jrp accepted that on 8 December 2026 ("I'm fine with that"). Manual stays the default Gain mode. Projects saved
  in Estimated play at
  the new figure; the upgrade check compares them after taking out the
  level change, up to 1 dB, rather than editing the retained files. See
  [settings](../docs/develop/plugin-contract.md#settings).
