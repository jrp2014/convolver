<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Banks of filters, 28 December 2026

[Archived reviews](README.md) · [FFT and engine measurements](../../develop/fft-measurements.md)

EDGE-4: what a bank of up to eight filters costs to open, and what a switch by
the host to a filter that does not run costs while audio plays
([the rules](../../develop/plugin-contract.md#a-bank-of-up-to-eight)). Two
figures of the
[design](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#switching)
rest on it: how large a bank the host may switch, and what a switch may reset.

**In short:**

- **Opening** a bank grows with its memory, by about 1 to 2.5 ms for each MiB:
  eight stereo corrections in 29 to 34 ms, five 30-second reverbs, just under
  the 256 MiB limit, in 0.3 to 0.4 s. Two such reverbs, which Convolver's
  window needs ready in any case, take 0.19 s, about half of that.
- **A switch** raises the cost of a callback while the new filter catches up.
  The dearest bank took 0.75 ms (median) of the 1.33 ms that 64 frames last,
  where the same bank at rest took 0.58.
- **The reset** is a small part of it: 4 µs for a stereo correction, about a
  quarter of a millisecond for the largest possible.

Machines: a Linux cloud machine (Xeon at 2.1 GHz, Clang 23) and GitHub's
Windows runner (MSVC), both with PFFFT, as the plug-ins ship it there. Each
bank's filters are distinct seeded noise at 48 kHz. Raw data:
[Linux](../../benchmarks/2026-12-28-banks-cloud.csv),
[Windows](../../benchmarks/2026-12-28-banks-windows.csv).

## Opening

Medians of five in milliseconds, for a project Convolver saved and for one
whose filters nobody has measured for loudness yet, as `convolver-preset`
makes. The time is `HostInstance::install()`, while the host waits.

| Bank | Prepared | Linux: saved / first | Windows: saved / first |
| --- | ---: | ---: | ---: |
| 8 stereo corrections, 65,536 taps | 19 MiB | 29 / 65 | 34 / 68 |
| 8 crossovers, 2 in and 6 out | 54 MiB | 74 / 156 | 76 / 148 |
| 8 corrections of 8 channels | 73 MiB | 102 / 209 | 109 / 200 |
| 8 corrections of 16 channels | 145 MiB | 199 / 399 | 207 / 374 |
| 3 matrices, 8 × 8 with 64 paths | 201 MiB | 492 / 787 | 392 / 632 |
| 3 stereo reverbs, 10 s | 52 MiB | 63 / 147 | 84 / 196 |
| 8 stereo reverbs, 10 s | 134 MiB | 117 / 339 | 155 / 459 |
| 2 stereo reverbs, 30 s | 90 MiB | 186 / 527 | 186 / 449 |
| 5 stereo reverbs, 30 s | 237 MiB | 386 / 1169 | 315 / 979 |

The design also proposed a limit on samples, so that every bank the host may
switch opens within the
[load-timing limits](../../develop/load-timing.md) (100 ms, or 250 ms with 30 s
filters). These machines pass those limits with some banks well inside
256 MiB. The memory limit stands alone all the same: a second limit would turn
host switching off without making the two filters of the window any faster to
open, and few banks come near it.

Before this change a bank measured, at each opening, how much later every
filter arrives than the first, which took most of the time: about 90 ms for
the eight stereo corrections on the Linux machine. Only the two compared are
measured now.

## Switching

Median and 99th percentile of a callback in microseconds at Latency 0, where
64 frames last 1,333 and 32 last 667. **At rest** the two filters run; the
**switch** is the callback that starts another, reset included; it **catches
up** in those after it.

| Bank | Frames | Linux: at rest | switch | catching up | Windows: at rest | switch | catching up |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Stereo corrections | 32 | 7 / 28 | 49 / 86 | 50 / 92 | 8 / 31 | 54 / 82 | 65 / 112 |
| | 64 | 13 / 40 | 88 / 141 | 90 / 152 | 16 / 47 | 107 / 149 | 121 / 200 |
| Crossovers | 32 | 19 / 47 | 117 / 229 | 128 / 243 | 20 / 52 | 134 / 193 | 148 / 246 |
| | 64 | 34 / 69 | 188 / 349 | 225 / 313 | 38 / 84 | 227 / 320 | 279 / 434 |
| 8 channels | 32 | 35 / 68 | 201 / 231 | 218 / 369 | 37 / 78 | 252 / 315 | 274 / 435 |
| | 64 | 62 / 120 | 342 / 573 | 402 / 797 | 71 / 121 | 428 / 658 | 520 / 682 |
| 16 channels | 32 | 67 / 123 | 286 / 352 | 246 / 396 | 78 / 138 | 315 / 493 | 311 / 491 |
| | 64 | 131 / 186 | 445 / 539 | 443 / 567 | 145 / 219 | 516 / 668 | 580 / 858 |
| 8 × 8 matrices | 32 | 289 / 619 | 380 / 535 | 319 / 631 | 207 / 560 | 372 / 446 | 305 / 530 |
| | 64 | 580 / 977 | 554 / 623 | 751 / 1278 | 384 / 559 | 431 / 492 | 544 / 804 |
| 10 s reverbs, 8 | 32 | 6 / 109 | 133 / 177 | 76 / 208 | 8 / 107 | 132 / 193 | 84 / 209 |
| | 64 | 19 / 116 | 147 / 191 | 154 / 309 | 20 / 120 | 156 / 204 | 177 / 322 |
| 30 s reverbs, 5 | 32 | 8 / 114 | 132 / 213 | 109 / 217 | 9 / 109 | 137 / 180 | 115 / 226 |
| | 64 | 39 / 122 | 149 / 180 | 203 / 331 | 37 / 137 | 170 / 215 | 232 / 380 |

A first version let every filter hear 16 frames for each it played. A matrix
of 64 paths then took 3.0 ms (median) of the 1.33 ms available on the Linux
machine for the whole time it caught up, which would have been heard as
dropouts. So a filter of more than eight paths catches up slower, down to 2
frames for each from 64 paths on; its wait is longer instead, 1.4 s for that
matrix.

## The reset

What `Engine::reset()` clears depends on the channels and hardly on the
length: 192 KiB for a stereo correction, 448 KiB for the crossover, 768 KiB
for eight channels or for any stereo reverb of 10 s and more, and 6 MiB for
sixteen channels of 1,000,000 taps, the most a plug-in's channels allow. On
the Linux machine, with nothing of it in the processor's cache, it took
(median and longest of nine):

| Filter | Cleared | Reset |
| --- | ---: | ---: |
| Stereo correction | 192 KiB | 4 / 17 µs |
| Crossover, 2 in and 6 out | 448 KiB | 9 / 17 µs |
| 8 channels | 768 KiB | 17 / 47 µs |
| Stereo reverb, 30 s | 768 KiB | 17 / 87 µs |
| 16 channels, 1,000,000 taps each | 6 MiB | 238 / 617 µs |

A bank within 256 MiB cannot hold three of the last one, but it can hold
shorter ones of sixteen channels, so 6 MiB is the most a switch clears.

## To repeat

```sh
cmake -S . -B build-banks -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_BUILD_BENCHMARKS=ON -DCONVOLVER_BUILD_TESTS=OFF -DCONVOLVER_FFT_BACKEND=PFFFT -DCMAKE_DISABLE_FIND_PACKAGE_ConvolverFFTW=ON
cmake --build build-banks --target convolver_banks_benchmark --parallel 4
build-banks/convolver_banks_benchmark --open > opening.csv
build-banks/convolver_banks_benchmark --switch > switching.csv
```

On GitHub's machines, start the **Workload measurements** workflow with
**banks** ticked.
