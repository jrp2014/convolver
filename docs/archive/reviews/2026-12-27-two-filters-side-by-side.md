<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Two filters side by side, 27 December 2026

[Archived reviews](README.md) · [FFT and engine measurements](../../develop/fft-measurements.md)

EDGE-4: the cost of a second filter in `HostProcessor`, and of what a
comparison needs to know of the two. The private prototype it replaced was
measured on a Mac on [20 December 2026](2026-10-24-fft-and-engine-measurements.md#continuous-ab-comparison).

Two filters in one `HostProcessor` cost about twice one. On 27 December 2026
on a Linux cloud machine (Xeon at 2.1 GHz, FFTW, Clang 23), 64-frame
callbacks at 48 kHz, 1,333 µs available, took these microseconds
([raw results](../../benchmarks/2026-12-27-edge4-pair.csv); means and 99th
percentiles are medians of six runs, or twelve for one filter).

| Filter | One mean / p99 | Pair mean / p99 | Pair p99, both schedules together |
| --- | ---: | ---: | ---: |
| Stereo correction | 6.5 / 28 | 13.2 / 51 | 53 |
| Crossover, 2 in and 6 out | 15.9 / 50 | 31.5 / 74 | 82 |
| Eight independent channels | 26.6 / 65 | 54.6 / 100 | 109 |
| 8 × 8 matrix, 64 paths | 188.5 / 259 | 403.8 / 503 | 478 |
| Stereo reverb, 10 s | 9.0 / 71 | 19.7 / 98 | 167 |
| Stereo reverb, 30 s | 16.8 / 83 | 42.9 / 132 | 179 |
| True stereo reverb, 30 s | 33.2 / 97 | 78.5 / 157 | 214 |

The second filter's schedule of large blocks is half a period from the
first's, so that they do not both do their largest work in one callback. The
last column is without that: it helps long filters and makes no clear
difference to the rest. The machine is shared, so single maxima say little:
of 860,160 timed calls at 64 and 256 frames four went over their period,
three of them with one filter.

Loading a second filter also finds each filter's loudness and the
difference in time between the two
([raw times](../../benchmarks/2026-12-27-edge4-comparing.csv), same machine).
Medians in milliseconds:

| Filter | Loudness of one | Difference in time |
| --- | ---: | ---: |
| Stereo correction | 3 | 12 |
| Eight independent channels | 8 | 34 |
| 8 × 8 matrix, 64 paths | 56 | 238 |
| Stereo reverb, 10 s | 29 | 36 |
| Stereo reverb, 30 s | 132 | 100 |
| True stereo reverb, 30 s | 234 | 184 |

The loudness takes about a quarter of what the private prototype's did (504 and
871 ms for the last two rows on this machine), with the same figure within
0.0000000001 dB from 44.1 kHz up (0.0005 dB at 8 kHz, where the topmost bin now
counts half, as it should) and 28 MiB of working memory at most. A filter of 16,777,216
taps took 2.0 s. The time difference is found in blocks, so its memory does
not grow with the filters.

The filters are the prototype's: distinct seeded noise, 65,536 taps for each
path of the corrections, the crossover and the matrix, and decaying noise for
the reverbs. Each processor hears a whole response before the timing, and the
pair switches every 8,192 frames.

To repeat, from the repository root:

```sh
cmake -S . -B build-pair -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DCONVOLVER_BUILD_BENCHMARKS=ON
cmake --build build-pair --target convolver_comparison_benchmark
build-pair/convolver_comparison_benchmark > pair.csv
build-pair/convolver_comparison_benchmark --prepare > comparing.csv
```
