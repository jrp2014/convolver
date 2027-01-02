<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Playback, plug-ins and window architecture

[Open plans](../../README.md#open-plans) · [Implementation map](../../develop/architecture.md) · [Open work](../../../TODO.md#engineering-hygiene-and-ci-watches)

The first change should make it possible to tell whether a switch is
correct, even if another switch, a load or a reset interrupts it. A
correct filter can still play at the wrong level if the audio thread
sees the new choice with the old gain. A window can show the wrong
answer even when audio is correct if it computes that level again.

This is a proposal for contributors, checked against `40337560`
(1.7.23) on 2 January 2027. It follows up the review of 1.7.13 and
[the earlier inventory of host state](2026-12-06-plug-83-host-state-review.md).
Start with ROBUST-78. Give later changes their own scope and checks as
each becomes justified. The plan makes no change to the release, saved
projects, controls or sound.

## What to keep

Keep the partition planner, SIMD kernels, double-precision analysis,
processor lifetime protection in `playing_processor.hpp`, output settings
handover in `output_stage.hpp`, streaming state reader and separate Linux
window process. Keep the existing [adapter contract](../../develop/plugin-contract.md)
and [identities](../../../plugins/identities.json). The gaps below arise
where several parts must agree on one operation.

| Finding in the review | What has landed | What the next change must preserve |
| --- | --- | --- |
| Ramps, Width and blind switching | #984, #987 and #993 | Exact endpoints, one Width rule, silence throughout a hidden draw including a host reset |
| Quiet routes changed delay and Bypass | #988 and #989 | Only significant feeds count. Find a common centre including route delays. Permuting inputs and routes must preserve the answer |
| Two idle filters caught up together | #990 and #991 | One replay budget, progress for both filters when requests settle and no clue to a blind choice |
| Matrix cost and cancellation | #992 and #994 | Share inverse transforms where possible. Preserve cancellation in the rendered signal as well as in the Clip-safe calculation |

The release and merge-order advice for #983, #987 and #959 is spent.
All three merged. The held [CLAP work](2026-12-21-clap-adapter.md) is
only one part of the review.
