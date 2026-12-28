<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# What one plug-in can handle

[Using Convolver](README.md) · [Limits](limits.md) · [What costs processor time](processing.md#what-costs-processor-time)

For anyone wondering whether a filter will play on their computer, and what
it costs: processor time, memory and the size of the saved project, measured
on machines named below.

**In short:** on every machine measured, one Convolver used at most 6% of a
processor core for room correction or a crossover for up to 8 speakers, and
about 8% for the reverbs, of 10 to 60 seconds. Only a full 8 × 8 matrix at
96 kHz was too much for some machines. On a recent Mac a 30-second stereo
reverb took about half a percent. These are budgets for planning, not a
promise that playback never stops: one buffer held up by something else on
the computer is enough for a gap ([below](#the-longest-single-buffer)).

A filter counts as **supported** here when one Convolver plays it with an
average of at most a quarter of one processor core, and 99 buffers in 100
take at most half their time, on every machine below, at every setting
measured. The rule leaves the 100th buffer out, so it does not say that no
buffer was ever late.

## Processor time

The share of one processor core that one Convolver takes on each
[machine](#the-machines), in 64-sample buffers at Latency 0, the default.
**Slowest 1 in 100** is the time that 99 buffers in 100 stayed within, as a
share of the time they had, on whichever machine and at whichever setting it
was highest.

At 48 kHz:

| Filter | Linux | Windows | Mac, virtual | Mac, M5 Max | Slowest 1 in 100 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stereo room correction | 0.4% | 0.6% | 0.4% | 0.3% | 2% |
| 2→6 crossover (3-way stereo) | 1.0% | 1.3% | 1.1% | 0.6% | 3% |
| 5.1 room correction | 1.2% | 1.7% | 1.2% | 0.8% | 4% |
| 7.1 room correction | 1.6% | 2.3% | 2.2% | 1.0% | 7% |
| Full 8 × 8 matrix (64 filters) | 10% | 11% | 10% | 5.1% | 27% |
| 10 s stereo reverb | 0.6% | 0.8% | 0.8% | 0.4% | 6% |
| 30 s stereo reverb | 0.9% | 1.1% | 1.1% | 0.5% | 5% |
| 60 s stereo reverb | 1.6% | 1.7% | 1.4% | 0.8% | 7% |
| 10 s true-stereo reverb | 1.1% | 1.3% | 1.0% | 0.6% | 6% |
| 30 s true-stereo reverb | 1.8% | 1.8% | 1.8% | 0.9% | 6% |
| 60 s true-stereo reverb | 2.8% | 2.9% | 3.5% | 1.4% | 10% |
| 10 s 7.1 reverb | 2.6% | 3.2% | 2.4% | 1.4% | 9% |

At 96 kHz, the same filters in seconds, so with twice as many samples:

| Filter | Linux | Windows | Mac, virtual | Mac, M5 Max | Slowest 1 in 100 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stereo room correction | 0.9% | 1.3% | 1.5% | 0.7% | 9% |
| 2→6 crossover (3-way stereo) | 2.4% | 2.8% | 2.4% | 1.4% | 9% |
| 5.1 room correction | 2.8% | 3.7% | 3.3% | 1.7% | 10% |
| 7.1 room correction | 3.8% | 5.1% | 5.3% | 2.3% | 15% |
| Full 8 × 8 matrix (64 filters) | 25% | 27% | 32% | 13% | 80% |
| 10 s stereo reverb | 1.6% | 1.9% | 1.9% | 0.9% | 9% |
| 30 s stereo reverb | 3.1% | 3.4% | 3.2% | 1.6% | 10% |
| 60 s stereo reverb | 5.4% | 5.4% | 5.7% | 2.5% | 16% |
| 10 s true-stereo reverb | 2.8% | 3.1% | 2.8% | 1.5% | 12% |
| 30 s true-stereo reverb | 5.7% | 5.9% | 5.9% | 2.9% | 17% |
| 10 s 7.1 reverb | 6.9% | 7.9% | 6.4% | 3.4% | 20% |

Room correction and crossovers use 1.4 s filters (65,536 samples at 48 kHz),
one for each speaker. The matrix has one for each pair of input and output.

The full matrix at 96 kHz is the one filter here that is not supported. It
took 25.4% of a core on Linux, more on Windows and the virtual Mac, and the
virtual Mac's slowest 1 in 100 buffers used 80% of their time; the M5 Max
played it at half the limit. Latency 256 brought it within the limit on Linux and
Windows, but not on the virtual Mac.

A 60 s true-stereo reverb at 96 kHz is missing because it is too large to
save in a project; the [command line](command-line.md) plays it.

### The longest single buffer

A buffer that takes longer than the sound it holds is late, and one late
buffer can be heard. The tables above leave out the slowest 1 in 100, so here
is the longest buffer of all, over every filter and setting above and the
60 s true-stereo reverb at 96 kHz:

| Machine | Buffers timed | Longest, as a share of its time | Runs with a late buffer |
| --- | ---: | ---: | ---: |
| **Linux** | 10 million | 79% | None of 288 |
| **Windows** | 9 million | 1,304% | 8 of 288 |
| **Mac, virtual** | 9 million | 5,993% | 102 of 288 |
| **Mac, M5 Max** | 18 million | 33% | None of 288 |

On the maintainer's own Mac no buffer came near its limit. The other three
are shared, and there a buffer can wait for work that has nothing to do with
Convolver: on the virtual Mac a filter of 64 samples, which costs almost
nothing, also had buffers that took up to three times too long. That is the
likely cause, not a proven one. On your computer the host, other plug-ins or
the system can hold up a buffer in the same way, whatever Convolver costs.
Its window [says so](plugin-window.md#when-convolver-runs-late) when
Convolver itself runs late.

## Memory, saved size and preparation

| Filter | Memory, MiB, 48 kHz | In the project, MiB, 48 kHz | Preparing, 48 kHz | Memory, MiB, 96 kHz | In the project, MiB, 96 kHz | Preparing, 96 kHz |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Stereo room correction | Under 10 | 0.5 | 2 ms | Under 10 | 1.0 | 3 ms |
| 2→6 crossover (3-way stereo) | 4 (11) | 1.5 | 11 ms | 10 (22) | 3.0 | 7 ms |
| 5.1 room correction | 6 (15) | 1.5 | 4 ms | 14 (30) | 3.0 | 8 ms |
| 7.1 room correction | 9 (20) | 2.0 | 9 ms | 19 (40) | 4.0 | 11 ms |
| Full 8 × 8 matrix (64 filters) | 51 (105) | 16 | 35 ms | 103 (209) | 32 | 68 ms |
| 10 s stereo reverb | 18 (38) | 3.7 | 15 ms | 37 (75) | 7.3 | 22 ms |
| 30 s stereo reverb | 55 (111) | 11 | 31 ms | 110 (221) | 22 | 62 ms |
| 60 s stereo reverb | 110 (221) | 22 | 60 ms | 219 (441) | 44 | 120 ms |
| 10 s true-stereo reverb | 29 (61) | 7.3 | 20 ms | 59 (119) | 15 | 51 ms |
| 30 s true-stereo reverb | 88 (177) | 22 | 51 ms | 175 (353) | 44 | 102 ms |
| 60 s true-stereo reverb | 175 (353) | 44 | 101 ms | Too large to save | | |
| 10 s 7.1 reverb | 77 (155) | 15 | 43 ms | 149 (301) | 29 | 147 ms |

- **Memory** is what the filter adds to the host while it plays, measured on
  the Windows machine. In brackets, what it adds for a moment while another
  of the same size replaces it, when both are held.
- **In the project** is what each Convolver adds to a saved project or
  preset, which holds [the whole filter](plugin-filters.md#loading-a-filter).
  A host that stores a plug-in's data as text needs about a third more.
  A plug-in can save [at most 64 MiB](plugin-filters.md#when-a-filter-does-not-fit).
- **Preparing** is the work between reading the file and playing the filter,
  done away from the audio, on the machine that took longest. The host can
  pause for it ([loading a filter](plugin-filters.md#loading-a-filter)).

## Latency and processor time

Latency 0 adds no delay. Latency 256 used 17 to 33% less processor time for
room correction, crossovers and the matrix, 10 to 25% less for 10 s reverbs
and at most 18% less for 30 and 60 s ones, whose cost is mostly in their tail
(Linux, Windows and the M5 Max; the virtual Mac's runs varied too much to
tell).

What Latency does, and when a delay is heard, is in
[latency and tail](plugin-settings.md#latency-and-tail).

## The machines

| Machine | Processor | System | FFT library |
| --- | --- | --- | --- |
| **Linux** | AMD EPYC 7763, 4 virtual processors | Ubuntu 26.04 | PFFFT |
| **Windows** | AMD EPYC 7763, 4 virtual processors | Windows Server 2025 | PFFFT |
| **Mac, virtual** | Apple M1, 3 virtual processors | macOS 26.7 | Accelerate |
| **Mac, M5 Max** | Apple M5 Max, the maintainer's own Mac | macOS 27.3 | Accelerate |

Each used the FFT library that the plug-ins for its system use.

The first three are GitHub's shared servers, which other work can slow down.
The figures are medians of three runs of each filter on 28 December 2026,
with Convolver 1.5.12. A test program ran Convolver's processing as its
plug-ins run it, without a host or the plug-in format's own small share of
each buffer, in buffers of 64 and 512 samples at Latency 0 and 256
([the record](../archive/reviews/2026-12-28-edge-5-workloads.md) has every
figure and the raw data).

## Your own computer

These figures are a guide: your processor, host and other plug-ins differ.
[Measure a filter on your computer](processing.md#measuring-on-your-computer),
or read the processing time that [Convolver's window](plugin-window.md#what-the-window-shows)
shows while it plays. If it costs too much, see
[making a setup lighter](processing.md#making-a-setup-lighter).
