<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-2

## For contributors

- Measurements (PERF-2): jrp's sweep of the partition layout on an Apple M5
  Max at 0.22.17. Uniform partitions drop out from 8,192-frame blocks up;
  in the shipped non-uniform layout a largest block of 16,384 frames cost
  33% less CPU than 8,192 on a 30 s reverb, with the p99.9 callback 48
  against 26 µs, while larger blocks saved little more for much longer
  callbacks; growth 4 beat growth 2; 1.4 s filters never reach the cap.
  PERF-49 tests 16,384 on the x86-64 runners. See
  [largest block and Latency on Apple silicon](../docs/develop/fft-measurements.md#largest-block-and-latency-on-apple-silicon).

## Decisions: Plug-in behaviour

- **29 November 2026.** No partition or block-size setting for users, and
  no timing of partition layouts when a filter is loaded or its gain
  estimated. The planner already chooses the cheapest stages for each
  filter and Latency; the balance between mean cost and the largest
  callback depends on the host's buffer, rate, processor and other
  plug-ins, which the plug-in cannot know, and timing at load would vary
  between sessions; Latency is the user's setting for the trade-off (john:
  findings "to document, so that we don't revisit"). See
  [largest block and Latency on Apple silicon](../docs/develop/fft-measurements.md#largest-block-and-latency-on-apple-silicon).
