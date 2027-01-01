<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Catching up within a budget, 1 January 2027

[Archived reviews](README.md) · [Banks of filters](2026-12-28-banks-of-filters.md)

PERF-87: what a callback costs while an idle filter of a bank catches up
([the rules](../../develop/plugin-contract.md#a-bank-of-up-to-eight)), before
(`4690c903`, 1.7.15) and after the work was given a budget.

A switch to a single 8 × 8 matrix took about as much time per callback as
steady playback here. The **Two, after** column measures the separate
experiment in which two idle filters take turns (draft #990 at fd149841).
The per-filter budget alone does not serialize two switches.

Machine: a Linux cloud machine (Xeon at 2.1 GHz, four cores, Clang 23,
Release, PFFFT). Each bank holds four filters of distinct seeded noise at
48 kHz, 65,536 taps unless it says 30 s.

## Callbacks

Median and 99th percentile in microseconds at Latency 0, the worse of two
runs of each version, taken in turn. 32 frames last 667 µs and 64 last 1,333.
**One** is a switch to one idle filter, from the request until it is heard;
**two** is a pair of idle filters asked for together, over the first one's
wait. Afterwards the second catches up alone, at about the same cost.

| Bank | Frames | At rest | One, before | One, after | Two, before | Two, after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Stereo corrections | 32 | 5 / 36 | 46 / 92 | 47 / 99 | 95 / 166 | 45 / 99 |
| | 64 | 12 / 51 | 83 / 143 | 87 / 146 | 169 / 254 | 86 / 154 |
| Stereo reverbs, 30 s | 32 | 21 / 105 | 108 / 207 | 103 / 200 | 245 / 478 | 101 / 213 |
| | 64 | 43 / 114 | 201 / 334 | 197 / 327 | 431 / 773 | 197 / 339 |
| 8 channels | 32 | 36 / 98 | 210 / 296 | 136 / 224 | 432 / 597 | 140 / 228 |
| | 64 | 56 / 106 | 382 / 570 | 251 / 340 | 764 / 1031 | 259 / 404 |
| 16 channels | 32 | 79 / 231 | 259 / 528 | 168 / 298 | 512 / 700 | 207 / 369 |
| | 64 | 133 / 203 | 455 / 602 | 315 / 419 | 899 / 1161 | 322 / 425 |
| 8 × 8 matrices | 32 | 289 / 480 | 287 / 485 | 207 / 423 | 489 / 747 | 225 / 419 |
| | 64 | 411 / 601 | 566 / 837 | 343 / 551 | 980 / 2205 | 349 / 527 |

The longest callbacks are left out: this shared machine now and then took
milliseconds for one, at rest too.

## Waits

| Bank | Before | After |
| --- | ---: | ---: |
| Stereo corrections | 91 ms | 85 ms |
| Stereo reverbs, 30 s | 2,000 ms | 1,875 ms |
| 8 channels | 91 ms | 137 ms |
| 16 channels | 196 ms | 273 ms |
| 8 × 8 matrices | 1,365 ms | 1,365 ms |

In the turn-taking experiment the second filter was ready after both
waits and the crossfade between them.

These are the waits once a whole tail of input has played. Earlier, a filter
with little to hear is ready sooner, but one that runs at its own speed, such as
the matrix, always waits for its whole tail.

The matrix used to hear two frames for each it played. Hearing the last 1.4 s
that way takes 1.4 s, in which as much new input arrives, so it might as well
start from the present, at its own speed and half the work.

## Where a matrix spends its time

Callgrind's share of the instructions of one 8 × 8 matrix of 64 paths, 65,536
taps, in callbacks of 64 frames. At rest two such filters run. While one
catches up there are two as well, so the shares are the same.

| Work | Share |
| --- | ---: |
| Inverse transforms (one for each of the 64 paths) | about 46% |
| Multiplying the spectra | 27% |
| The first taps, summed directly | 8% |
| Forward transforms (one for each of the 8 inputs) | about 8% |
| Adding to the outputs, and the rest | about 11% |

Eight paths end in each output. Adding their spectra first would leave eight
inverse transforms of 64, which is most of that 46%, at rest as well. It has
not been built or measured.

The budget counts operations, not time. One engine of each of twelve shapes,
from one path to 128, made 15 to 27 thousand million of them a second here,
so the count predicts the time within a factor of two.
