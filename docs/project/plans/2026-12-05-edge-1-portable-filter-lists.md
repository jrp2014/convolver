<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# EDGE-1 implementation plan: portable filter lists

5 December 2026. Proposed design for [EDGE-1](../../../TODO.md#edges-over-other-convolvers).
Implementation is scheduled after 1.0. The owner decision before implementation
is how to encode a list in [plug-in state](../../develop/plugin-state-format.md)
and what to do when only part of a source list can be embedded.

**Goal.** Choose the same entry and routing a fresh list load would choose for
the host's actual sample rate, input count and output count. Do this on first
use, reconfiguration and restore, with the editor closed. A copied project must
give the same result after the list, nested lists and every IR have disappeared.

The REAPER 7.86/macOS arm64 test with the 0.22.87 VST3 gives a baseline. A
two-input, six-output list held a 96 kHz entry first and a distinguishable
48 kHz entry second. Loading it at either rate chose correctly. Switching
rates gave six silent outputs until the list was reselected or the original
rate returned. REAPER's displayed project rate could change before playback
changed. Check the rate delivered to the processor in both playback and render.

## 1. Preserve selection order

- [ ] In the shared list loader, make the host selection rules usable with
  both file-backed candidate descriptions and an ordered set read from state.
  Use the existing resolver's nested-list traversal, rate checks, wider-bus
  input rule and default-routing predicates. Keep the CLI renderer and
  explicitly selected preset exports on their existing selection rules.
  See [filter_file.cpp](../../../portable/filter_file.cpp) and
  [config.cpp](../../../portable/config.cpp).
- [ ] For the actual host rate, take the first exact input/output match.
  Otherwise require the exact outputs and choose the largest input count
  below the host's, taking the first at that count. Otherwise take the first
  entry eligible for existing default routing (mono per channel or an
  eligible four-channel IR as true stereo). Preserve original list order
  across nesting and duplicates. Retain the source kind and Ambisonic
  marking needed to distinguish a directly loaded four-channel IR, a B-format file and
  a four-channel configuration. Preserve existing fractional-rate handling
  and speaker-label notices.
- [ ] Pin the old results **before** refactoring. For every rate in a fixture
  and every supported host input/output pair, compare chosen list position,
  routing and rendered impulse to today's host loader. Include an exact 6→6
  after a 2→6, equally ranked entries in different nested lists, reversed ties,
  both default routings in both orders, and a 4→4 file used in its native
  layout and on stereo. Use different signed impulses to identify winners.
  Extend [native.filter_file](../../../tests/native/filter_file_tests.cpp).

## 2. Import once and save a portable snapshot

- [ ] Walk the list on the control side. Embed the candidate descriptions,
  native routing, gains, delays and decoded coefficients required by **every
  entry that can win** for a supported format, including candidates outside
  the current host layout. Preserve enough source metadata to derive alternate
  routings after restore. Use a stable list position and a display basename
  to distinguish duplicate names without storing private folder paths.
  A lookup from a rate alone would lose channel-dependent alternatives.
- [ ] Proposed import policy for owner review: an automatic list is one
  transaction. A missing IR in a selectable alternate or an oversized set
  identifies the offending entry or size, preserves the working filter and
  offers loading the desired single configuration directly. An unreachable
  duplicate need not have its IR decoded. Respect the resolver's existing
  malformed-input, cycle, traversal and decoding limits. Bound total work,
  temporary memory and encoded metadata before publishing a replacement.
  This makes incomplete lists a deliberate compatibility decision: the
  current single-entry loader can succeed with an unused IR missing.
- [ ] Extend [HostState](../../../include/convolver/host.hpp) and its
  [codec](../../../portable/state.cpp) with a versioned ordered-list form.
  Write the existing encodings wherever they represent the full behaviour.
  Keep the 64 MiB encoded limit across the entire instance, including the
  existing 4 KiB allowance for settings and name. Store instance settings
  once. Preflight the same size the encoder writes. A save during selection
  or replacement takes one complete accepted snapshot. Explicit reimport
  replaces it atomically. Restore and host changes require zero source reads.
- [ ] In [native.state](../../../tests/native/state_tests.cpp) and the
  [upgrade suite](../../../tests/upgrade/README.md), cover legacy single
  filters, empty and failed states, new lists, near-limit and oversized sums,
  bad counts and truncated entries. Older readers should report a newer
  state clearly. Old projects retain their one embedded filter. Loading the
  original list again is how a user adds the other rates to an old project.
  Exercise the host-format preset wrappers as well as project state.

## 3. Switch at the host's processing format

- [ ] In the shared host lifecycle, retain the full accepted list separately
  from the entry and routing currently playing. On activation, actual rate
  change or bus change, run the same selector against the snapshot. Prepare
  off the audio thread. Check that the prepared result still belongs to the
  latest host setup and list before publishing it. Repeated setup at the
  same format must not reset a sounding tail unnecessarily.
- [ ] Wire this through VST3 setup and bus negotiation, AU stream format and
  initialization, and LV2 instantiation/restore for its fixed port layout.
  A provisional stereo bus, restore before setup, or transient unsupported
  format must not overwrite the snapshot. On mismatch use the existing
  format-specific silence, bypass and dry-routing rules; returning to a
  supported format must recover. Save during mismatch must keep every entry.
  Audio processing does no file I/O, allocation, locking or FFT planning.
- [ ] Test switching while playing and across stop/restart separately.
  Apply the existing replacement crossfade where both engines can render
  on the same timeline and buses. On a host restart across rates or layouts,
  start the new configuration at the host boundary. A crossfade must never
  interpret old-rate history or old channel indices as new-format audio.
  Measure discontinuity on a continuous test signal and verify that an
  offline render, including a short impulse at frame zero, starts correctly
  without waiting for a background worker or an editor poll.
- [ ] Extend [native.journeys](../../../tests/native/journey_tests.cpp) and
  the [adapter comparisons](../../develop/plugin-testing.md#plug-in-comparisons).
  Exercise 48→96→48, a channel-only switch, simultaneous rate and channel
  changes, and rapid changes during a pending replacement. Assert selected
  entry, audible samples, reported latency and preserved settings.

## 4. Tell the user which formats work and which entry plays

An audio format here is **a processing rate together with an input and output
channel count**. Stored filter dimensions and acceptable host dimensions can
differ. Derive accepted host formats by applying the shared selector within
the adapter's supported layouts. Group only genuinely equivalent combinations.
Pair each rate with its own layouts. Independently listing rates and channel
counts can promise combinations the list cannot play.

- [ ] Use one selection result in [host reports](../../../portable/host_report.cpp)
  and the [Convolver log](../../../portable/host_log.cpp). For an active
  list show the actual host format, winning entry, its native format and the
  routing used. For a tie, identify the earlier entry by position. Report
  other usable formats in Technical details and Copy Diagnostics. Give the
  host's Status control a short readable summary. LV2 keeps its status port
  and provides the textual explanation through its host log.
- [ ] Distinguish waiting for the host, active, unsupported host format and
  a refused replacement with another list still playing. Show alternatives
  even when the host has not supplied a rate. For a mismatch, give the
  actual format, what is audible, the accepted alternatives and a useful
  next action. Keep short controls within their text limits. Put complete
  grouped alternatives in detailed output, with stable order and accessible
  text. All surfaces must still work after project handoff.
- [ ] Example for a list containing only a 48 kHz 2→6 crossover and a
  96 kHz 2→2 filter, on a VST3 supporting 1–8 channels per bus:

  | Situation | Example text |
  | --- | --- |
  | Playing on a wider bus | “Playing entry 2, crossover.cfg. Host 48 kHz, 6 in → 6 out. Filter reads inputs 1–2.” |
  | Mismatch | “Silent at 96 kHz, 6 in → 6 out. At 96 kHz use 2 outputs, or switch to 48 kHz for 6 outputs.” |
  | Accepted host formats in details | “48 kHz · 2–8 inputs → 6 outputs. 96 kHz · 2–8 inputs → 2 outputs.” |

- [ ] In [native.host_report](../../../tests/native/host_report_tests.cpp),
  test zero, one and multiple alternatives, the same rate with two different
  layouts, two rates with disjoint layouts, duplicate basenames, and a mono
  entry that fits several equal-input/output layouts. Check short Status,
  window text, copied text and log for the same winner and reason. Expand
  each displayed group in tests and compare its tuples to the selector.
  Include a host without a plug-in editor and a long list.

## 5. Prove handoff in REAPER

- [ ] Use the unattended private profile, one project and one VST3 instance.
  Load the real list through the editor once, then close the editor. Verify
  the actual playback and render formats at each leg. Render at 48 and
  96 kHz and change only the track channel count at a fixed rate. Include
  a duplicate and a later exact match that beats an earlier wider-bus
  fallback. Compare every channel and frame with independent signed and
  delayed impulse references. Capture live Status separately from renders.
- [ ] Save and close. Copy the project and its dry input to another directory.
  Withhold all original lists and IRs and start a fresh host. Repeat both
  switches, save again at an unsupported format, close, reopen at a supported
  format and verify both native entries still play. Compare diagnostics
  before and after handoff. Repeat with a legacy single-filter project.
- [ ] Update the [user guide](../../use/plugins.md),
  [diagnostics contract](../../develop/plugin-diagnostics.md) and
  [state format](../../develop/plugin-state-format.md) with the implementation.
  Run the repository's sanitizer CTests, affected format validators and
  comparisons, upgrade fixtures and pre-commit. Record host evidence and
  independent review against the implementing change. The owner approves
  the permanent state format and import policy before they ship.
