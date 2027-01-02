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
Start with [ROBUST-78](../../../TODO.md#engineering-hygiene-and-ci-watches). Give later changes their own scope and checks as
each becomes justified. The plan makes no change to the release, saved
projects, controls or sound.

| Start | Work | Ready to proceed when |
| --- | --- | --- |
| Now | [Playback tests](#first-check-the-contract) and [replay measurements](#measure-the-work-a-switch-adds) | The current build provides the baseline |
| In parallel | [Guide navigation](#window-and-guide), adapter fixtures and saved projects | Current controls and formats are captured |
| After the tests | [Playback rules, handover and loading](#move-one-responsibility-at-a-time) | The tests distinguish the intended behaviour from injected faults |
| After the contracts settle | Shared adapter logic and window components | Existing plug-ins and projects give equivalent results |
| By separate decision | Layout, new formats and [held work](#work-with-its-own-trigger) | jrp agrees the user-visible change or schedules the work |

## What to keep

Keep the partition planner, SIMD kernels, double-precision analysis,
processor lifetime protection in `playing_processor.hpp`, output settings
handover in `output_stage.hpp`, streaming state reader and separate Linux
window process. Keep the portable view models and the VST3 bridge
in `plugins/vst3/link.hpp`. Keep the existing [adapter contract](../../develop/plugin-contract.md)
and [identities](../../../plugins/identities.json). The gaps below arise
where several parts must agree on one operation.

| Finding in the review | What has landed | What the next change must preserve |
| --- | --- | --- |
| Ramps, Width and blind switching | #984, #987 and #993 | Exact endpoints, one Width rule, silence throughout a hidden draw including a host reset |
| Quiet routes changed delay and Bypass | #988 and #989 | Only significant feeds count. Find a common centre including route delays. Permuting inputs and routes must preserve the answer |
| Two idle filters caught up together | #990 and #991 | One replay budget, progress for both filters when requests settle and no clue to a blind choice |
| Matrix cost and cancellation | #992 and #994 | Share inverse transforms where possible. Preserve cancellation in the rendered signal as well as in the Clip-safe calculation |

The release and merge-order questions closed when #983, #987 and #959
merged. The held [CLAP work](2026-12-21-clap-adapter.md) is
only one part of the review.

## First, check the contract

ROBUST-78 is a test and measurement change. Keep production behaviour
fixed while building the reference. Extend `as_modelled` in
[bank_tests.cpp](../../../tests/native/bank_tests.cpp) and the
[uninterrupted renders](../../../tests/native/uninterrupted.hpp).
The existing test models the second turn of a switch but uses the
production cost estimate to set its speed. It cannot detect missing
work in that estimate.

1. Write down the allowed calls from each [thread](../../develop/architecture.md#threads-and-locks).
   Give each accepted bank a generation and each filter a stable test
   identity. Record the event frame, request, adoption and retirement.
   Mark when a request can be superseded and what a rejected load leaves
   playing. Compare observable results to the set of legal orders for
   concurrent events. Keep the expected answers independent of the
   production state machine.
2. Enumerate short histories with enough slots for the outgoing filter,
   the new pair and a replacement. Include a switch during either turn,
   a removal below the chosen index, a stale worker completion, restore,
   reset and a new draw. Cross each boundary one frame before, on and
   after it, including delay tails and a full history ring. Extend to
   eight slots with seeded sequences. Reduce each failure to a short
   trace that replays without sleeps.
3. Hold absolute event times fixed and vary block divisions, including
   single samples, irregular sizes and blocks larger than scratch space.
   Compare playing identity, timing and output against continuously fed
   filters mixed with independently calculated envelopes. Check exact
   silence and endpoints, and use the [native tests](../../develop/testing.md#native-production-tests)
   for numerical tolerances on convolution.
4. Swap the hidden draw with identical starting history. Compare the
   mute interval, notifications and visible status up to disclosure.
   Allow the chosen audio to differ once heard. Include reset during
   preparation, output delays and Play 1 or Play 2 after an answer.
   Check that a settled request eventually plays, including at replay
   speed one, and that each retired object is released exactly once.

Before relying on this suite, deliberately substitute an old slot, omit
a reset and shorten one mute by a sample in a disposable build. Each
must fail for the right reason. Keep the counterexamples, run the
existing transition stress and fuzz tests and check races under TSan
separately from ASan/UBSan. Record the explored bounds and seeds.
Passing those schedules alone cannot establish thread safety.

## Measure the work a switch adds

Count the routes the prepared engine actually visits. A long response
can feed many routes through one path. The FFT and direct tap counts
then stay the same while the input mixing and output additions grow.
[The earlier profile](../../archive/reviews/2027-01-01-catching-up.md)
and the shared inverse transforms address a different cost.

A repeatable case on 1.7.23 uses two inputs, one output and one path
at 48 kHz. Set taps 0 and 16,384 to 0.5 and 0.25 and all others to zero.
Use N input routes alternating between the inputs and N routes to the
same output, each at gain 1/N. For N of 2, 256 and 4,096, constant input
of 0.5 on both channels settles at 0.375. The engine reports 624 units
per frame and allows 16 times playback speed in all three cases.
The second input matters. With a single input, #994 can collapse the
repeated routes into one response. With two, expanding the path into
two responses would exceed its storage allowance.

Instrument the prepared input mixes, direct outputs and active stage
outputs in tests. Count shared work once. Check both representations,
dense matrices and ordinary stereo. Keep the distinction between
scheduled work and the conservative replay budget. Check arithmetic
at the limits, progress at speed one and a single allowance across
both turns. An operation count cannot guarantee a deadline.

Measure steady playback, a single switch and a paired switch in
alternating order on the same machine. Report median, upper percentiles,
fraction past the callback deadline and time until the new filter plays.
Include 64 frames at 48 kHz (1.33 ms), different rates and larger blocks.
Use deterministic counts in CI. Repeat timings in an idle Release build
before setting weights or claiming a speed improvement.

## Move one responsibility at a time

Keep the tests in place so each implementation step can be reviewed
and reverted separately. Land the contract first. The work estimate and pure playback
rules can then proceed independently. Serialise changes to the same
publication path. Keep the old and new computations side by side only
in tests, with a fixed input and an independent expected result.

### 1. Make one playback decision

Extend the pure functions in `gain_rules.cpp` and the Width rule in
`host_common.hpp`. For a given bank, settings, routing and comparison
phase, return the permitted actions, effective levels and reasons an
action is unavailable. Use this decision in load, comparison edits,
alignment, reverb advice and the window. Pass the audio thread only
the numbers and flags it needs. Keep per-sample automation local.

Use tables with independently computed answers for Manual and automatic
gain, clamping, Match levels versus Match loudness, Width, No filter,
a missing dry path, Bypass and aligned copies. Test all slot permutations
for small banks. Changing a hidden identity must leave the advice and
offered controls unchanged. Compare the saved choice, rendered level
and window after every edit. Remove each duplicate calculation once
the callers agree.

### 2. Make a bank change indivisible

Inventory every producer and consumer in `host_processor.cpp` first.
Specify what takes effect at which frame and the point after which a
request cannot be withdrawn. Use one generation for the data a bank
change needs. Separate replaceable values from ordered events.

| Information | Handover to prove |
| --- | --- |
| Prepared bank, slot mapping, selected pair, gain and matching settings, hold and blind preparation for that change | One immutable offer from the serialised control side. Adopt all its fields together. A rejected or superseded offer must release its own resources |
| Selection and automation | Preserve the any-thread `select()` contract and audio-thread `host_select()` restrictions. Order them relative to the offer. Coalesce only updates the contract allows, preserving event offsets |
| Reset, removal, history transfer and a fresh draw | Give each effect a defined order and acknowledgement. An overlapping publication may not lose an outstanding obligation or reuse a live buffer |
| Playback progress and meters | Keep feedback separate. Label observations with the generation they describe so old feedback cannot modify a new bank |

Use the three preallocated buffers of `OutputStage` as a pattern only
where there is one writer, one reader and intermediate values may be
dropped. For each transfer document the memory ordering, storage bound,
full-buffer behaviour and lifetime through reset and shutdown. Exercise
a stalled reader, a burst of writers, counter wrap and 32-bit builds.
The callback must never wait, allocate, destroy an engine or spin until
the writer stops. Preserve off-thread reclamation.

Start with the coupled choice and blind preparation. Derive any pause
bound from the same pre-draw state for both orders. The larger of the
two preparation times is symmetric, but also check it covers the actual
schedule including delayed output and interruptions. Resume only when
ready. Move the remaining fields by dependency, deleting the corresponding
latches with each change.

Share the endpoint calculation for gain, Mix, Width and output trim
only after comparing the current precision and sample order. Pin the
first sample, retargeting mid-ramp, one-frame durations, cold start,
reset and exact last sample. Keep the delay crossfade and the playback
envelopes separate where their timing differs.

### 3. Simplify bank storage and loading

Give `HostFilter` one slot lookup before replacing `held_`, `partner_`
and `others_` with a bounded table. Distinguish persistent identity,
visible letter, playing index and partner. First pin what a replacement
prepared for slot 0 means if the bank is reordered before publication.
Check which interleavings callers permit. Bind to the intended filter
or reject a stale result before committing. Test removal, undo, restore,
paired loading and every occupancy from empty to eight.

Split `HostFilter::load()` into validation, preparation of a candidate
bank, analysis, installation and a final non-throwing commit. Complete
all fallible work before publishing. Inject a failure at each boundary
and check the accepted settings, audio and saved state against the
documented failure rules. Preserve intentional refusal messages.
Measure peak memory and reload time for shared long responses.

As those boundaries settle, group the filter specification, bank
topology and transition request in `HostPlayback`. Move the related
declarations out of `host.hpp` behind compatible includes. Check the
installed consumer and all adapters. Avoid a header-only reshuffle.

### 4. Share the adapter contract

Capture what VST3, Audio Unit and LV2 advertise first. Compare
IDs, order, labels, units, bounds, defaults, discrete points, rounding,
automation and normalised conversions at both ends and either side of
each step. Keep format exceptions explicit. Use one descriptor beside
the identity registry to drive the processor, controller, Audio Unit
properties, LV2 ports and generated Turtle. Check against fixtures taken
from released plug-ins, independent of the generator.

Move shared loading, timing, level selection, retirement and failure
reporting from LV2 into the parts of `HostInstance` that can run under
the same thread contract. Keep worker scheduling, port buffers and
response delivery in LV2. Neither `run()` nor `work_response()` may
take the control lock. Test delayed and obsolete replies, failure to
schedule work, deactivate during a load and repeated restore. Compare
audio, state, latency and diagnostics across formats with the
[plug-in comparisons](../../develop/plugin-testing.md#plug-in-comparisons)
and each validator. Isolate mutable test hooks behind a test interface
as each adapter changes. Verify the installed binaries expose only
intended properties and extensions.

### 5. Separate presentation from transport

Start with one report used by every window. Keep facts, typed actions
and availability separate from localised or formatted text. Derive the
current text in a pure formatter and compare the visible report,
accessibility text and permitted action on each platform. Keep large
response data and fast meter updates out of the ordinary status message.

Map the existing report, Linux messages, meters, comparison edits,
response and output settings codecs to their producers, consumers and
Audio Unit properties. Test old and current peers, bounded lengths,
truncation, unknown actions and stale generations. Reuse common checks.
Only propose shared tagged framing where it removes a demonstrated
compatibility problem. Preserve Linux process isolation and native
Audio Unit notification rules.

Keep project state separate from window messages. Before extending
`state.cpp`, freeze representative v1 through v8 files and check
[old presets](../../use/presets.md) for the correct restored audio and
settings. Include truncation, hostile lengths and save after restore.
For a future v9, first agree with jrp how a length-delimited extension
handles optional and required fields, duplicates, downgrade and total
size. Keep the streaming limits. Ship no new writer in a refactor.

## Window and guide

The [window guide](../../use/plugin-window.md) can improve immediately.
Promote the long list under **What the window shows** to headings that
people can find in the contents. Give choosing a filter, comparing,
reading a plot and fixing a problem their own links. Keep shared steps
once. Use sibling macOS, Windows and Linux headings only for differences
so the site shows one platform at a time. Move host workarounds to the
[host notes](../../use/plugin-hosts.md) and wire details to the developer
guide. Preserve old anchors. Check search, keyboard navigation, deep
links, GitHub and the packaged guide with no JavaScript. Verify pictures
against each corresponding build.

For Windows, first record the window at normal and high scaling and
capture keyboard order, accessible names, automation IDs, resize and
close behaviour. Extract settings and comparison rows, Response,
Speakers, Reverb and Details from `editor_win.cpp` by workspace, with
one owner for child lifetimes, focus and notifications. Run the window
tests including Win32 and check file dialogs, reload and teardown after
each extraction. Follow the [window work sequence](../../develop/workflow.md#full-ci-runs).

Separately, try Match loudness beside Gain and Gain mode, and Width near
Mix, as on Linux. Check discoverability and space at the smallest size
and with enlarged text. Agree with jrp whether to keep the Reverb tab
before changing a shipped layout. Update screenshots, shortcuts,
accessibility tests and the guide together if the design changes.

## Work with its own trigger

- Keep HOST-2 in [draft #766](https://github.com/jrp2014/convolver/pull/766).
  When scheduled, port the adapter and tests to the then-current host.
  Check short-buffer failure in `value_to_text` and synchronisation of
  inactive `flush` status updates. Cover controls corresponding to
  1005–1008, reported latency, eight filters and v8 restore. Build and
  validate on Linux, Windows and macOS before reconsidering it.
- Keep the existing symmetric-delay rule and integer reporting. Add
  explicit examples of odd and even antisymmetric filters and a half-frame
  centre to the next delay tests. A change to which filters qualify or how
  the host compensates fractional delay needs a separate sound decision.
- In a tooling change, test an extra ID defined only in a local change
  fragment's Done section. `scripts/next_id.py` currently passes file
  names with empty contents to the claim checker. Read those contents
  and compare with the same fragment in an open pull request.

For each step, retain a regression case for every proved defect and
record the relevant [verification](../../develop/workflow.md#verification-for-each-kind-of-change).
Stop a migration on unexplained changes in audio, saved state, thread
behaviour or host controls. Revert the affected step and keep the test.
Move settled contracts into the implementation map and adapter guide.
Archive this plan when the remaining proposals are resolved or deferred.
