<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-47

## Fixed

- VST3 (DIAG-47): the log names the figures of the call Convolver
  refused, not an earlier one's. A host that shrank its largest block
  while a longer block was being played had that block explained with an
  earlier refusal's frames and block size, or with none. The figures are now recorded
  for every refused call, as the call's whole length even where automation
  split it, and read whole, never mixed from two calls.

## For contributors

- Tests (DIAG-47): `vst3.adapter`'s `refusal_figures_are_the_calls` holds
  a block after `process()`'s check (`holding_for_tests`) while
  `setupProcessing()` shrinks the largest block, so `HostProcessor` refuses
  it itself after bypass automation split off its first 100 frames, and
  requires the log to name that block's 400 frames and the new 256, not
  the earlier refusal's 600 and 512 or the refused part's 300.

## Done

- [x] **DIAG-47 — VST3 refusal details.** 20 December 2026, PR #746: a
  test showed a refused call explained with an older refusal's figures;
  every refused call is now recorded under a sequence count
  ([VST3 processor](../plugins/vst3/processor.cpp)).
