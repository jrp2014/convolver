<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Convolver follow-ups after the Zita comparison

**First, verify the callback improvement on dedicated audio hardware.**
The [Linux results](../../develop/fft-measurements.md#pffft-bin-order-and-callback-times)
showed lower paced p99 in 14 of 16 cases. The two exceptions were long
reverbs at 64 frames. Repeated runs disagreed about the size and direction
of the change. Those cases determine where to spend the next engineering
effort.

This plan links the separate drafts. Each draft points to the acceptance
criteria in its own TODO entry. The [project priorities](../../../TODO.md#execution-priorities)
still set the order. For each feature, first identify a reproducible
limitation, the affected workflow and a measurable result, as described in
[Before an item starts](2026-11-06-edges-over-other-convolvers.md#before-an-item-starts).

The [project effort scale](2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build)
counts **S** as about one pull request, **M** as a few and **L** as a design
and several pull requests. These estimates cover the remaining work. They
exclude waiting for hardware, testers or product decisions.

## 1. Verify responsiveness

[PR #686](https://github.com/jrp2014/convolver/pull/686) contains the
completed benchmark (PERF-79) and the callback changes (PERF-68).
**Effort S** for verification and reporting.

1. Repeat the [three-way comparison](../../develop/fft-measurements.md#pffft-bin-order-and-callback-times)
   on dedicated Linux hardware. Rotate the old PFFFT build, the new one
   and Zita. Keep the machine, filters, routing and sample rate fixed.
   Record raw trials, versions and buffer sizes. Check the scheduling
   change separately with Accelerate on Apple silicon.
2. In a live host at 48 kHz, compare 64- and 256-frame buffers. Start with
   the 60 s stereo and 30 s true-stereo filters. Include the dense matrix
   and a short stereo control. Report callback p99, calls over budget,
   late completions and host dropouts separately. Check total CPU, peak
   memory and offline speed on the same workloads.
3. Compare against the previous build for regressions and against Zita
   for the remaining gap. Check sample equality, declared latency and
   the double-precision oracle. Include slower cases in the report.
   Request independent review of the schedule and spectrum packing.

If a regression repeats, isolate the scheduler and PFFFT changes using
the separate commits in the draft. Budget **M** for a targeted fix and
a repeat of the comparison only if the measurements justify it. Keep the
current single-threaded design and retain the CPU, memory and throughput
advantages when evaluating any candidate.

## 2. Investigate routing density when the study is scheduled

[PR #680](https://github.com/jrp2014/convolver/pull/680) remains parked.
**Effort S** for the study. Use the 8×8 workload with 8, 16, 32 and 64
connected pairs. Compare the existing planner with a model that charges
shared input transforms once. Keep channel counts, tap counts and buffer
sizes fixed within each pair of trials. Include preparation and the same
runtime and accuracy checks as above.

Publish the cases where the model helps and hurts. Keep the current planner
if the gain is inconsistent. A justified planner change would take **M**
and must respect the existing memory limit and latency.

## 3. Deliver the ranked features in their existing order

| Draft | Effort | Work and checks |
| --- | --- | --- |
| [Filter display, #682](https://github.com/jrp2014/convolver/pull/682) | M | After filter banks and the Outputs panel, follow [steps 5–7](2026-12-12-filter-banks-outputs-and-display.md#phased-delivery). Verify the command-line analysis against a direct DFT, share the model across macOS and Windows, then check agreement, keyboard use and screen readers. |
| [Offline filter combination, #681](https://github.com/jrp2014/convolver/pull/681) | M | Agree on the tool and output with jrp. Build the [offline cascade](2026-11-06-edges-over-other-convolvers.md#17-combine-filters-offline). Check the full tail and channel routing against a double-precision series and preserve both inputs. |

## 4. Resolve product decisions before implementation

These estimates apply if jrp selects the feature. The rows do not set a
new priority among the proposals.

| Draft | Effort | Decision and first verification |
| --- | --- | --- |
| [Offline resampling, #684](https://github.com/jrp2014/convolver/pull/684) | M | Decide whether to ship a converter. Verify gain, physical delay and alias rejection at the target rate before adding separate file output. Preserve the source file and playback mismatch behaviour. |
| [SOFA import, #683](https://github.com/jrp2014/convolver/pull/683) | M to L | Agree on conventions, positions and reader. Verify a known pair of ear responses and their relative delay. Allow L if a new reader needs design, licensing review and cross-platform packaging. |
| [Stereo width, #685](https://github.com/jrp2014/convolver/pull/685) | M | Agree on the range, four-path mapping and saved settings. Verify neutral renders bit for bit and the dry path at every width, then check automation and project recall in hosts. |
