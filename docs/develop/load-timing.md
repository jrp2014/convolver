<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Load timing (PERF-9)

[Documentation index](../README.md) · [Plug-in tests](plugin-testing.md#load-timing-perf-9)

**In short:**

- A thread plays audio in real time while the test loads, replaces and
  resets 1, 10 and 30 second filters through each format's own entry points.
- Limits (jrp, 5 November 2026): no callback late or over half its period
  while a load runs elsewhere; a load holds the host's thread at most 100 ms
  (filters up to 10 s) or 250 ms (30 s).
- Only optimised builds without sanitizers are judged. A run whose timing
  cannot be qualified is skipped in CTest, never passed.
- Separately, [a host's playback start](#a-hosts-playback-start)
  records jrp's Audacity measurement and the tool that times the plug-in's
  part of it.

How the `vst3.load_timing`, `au.load_timing` and `lv2.load_timing` tests
measure loading, the limits jrp set, how each run gets its verdict and what
the records hold. Read it when one of these tests fails, is skipped or needs
changing; for which tests a change needs, see [testing](testing.md).

The [loading-responsiveness gate](../../TODO.md#loading-responsiveness)
measures, rather than judges by hand in a host, how long each format's own
load entry points hold the thread that calls them, and whether audio
callbacks running meanwhile on another thread finish in time.
[`tests/plugins/load_timing.hpp`](../../tests/plugins/load_timing.hpp) drives
each format's lifecycle driver: a thread calls `process` every 512 frames of
real time at 48 kHz, as an audio device would, while the test thread loads a
stereo filter of 1, 10 and 30 seconds into an empty instance, replaces it with
another as long, and then resets processing from the audio thread. A callback
is late when it finishes after the next one was due. Half a second with
nothing loading before the phases and another after them (the baselines)
show scheduling noise; one would not do, since on Windows
CI on 5 November 2026 a quarter-second baseline was once on time by chance
on a runner where every other phase had two or three late callbacks.

On macOS the audio thread runs as a host's audio thread does, with the
time-constraint policy for the callback's period, and sleeps until each
callback is due (PERF-69, [below](#the-audio-threads-scheduling)).
Elsewhere it sleeps until 2 ms before each callback is due and waits
out the rest. On Windows it sleeps on a high-resolution waitable timer
(PERF-62): an ordinary sleep wakes only at the scheduler's tick, about
15.6 ms, so on the CI runners the thread woke as much as 12–15 ms after the
due time and one to five callbacks in every phase were late for that alone, which
left every Windows entry not qualified (0 passed, 6 not qualified in both
Windows VST3 jobs of PRs #459 to #461, 30 November 2026). With the timer
both jobs passed all 6 entries, with no late callback and the latest wake
4.7 ms after its due time on x64 and 0.07 ms on 32-bit Windows (run
46660793834, 1 December 2026).

| Test | Entry points timed |
| --- | --- |
| `vst3.load_timing` | `setState`, and the window's file (the controller's load message to `notify`), read with AudioToolbox on macOS and libsndfile elsewhere |
| `au.load_timing` | `RestoreState` (ClassInfo) and the window's load property, macOS only |
| `lv2.load_timing` | `restore()`, with `run()` held back meanwhile because the plug-in does not declare `state:threadSafeRestore`, and a file chosen on the filter parameter, timed as the worker's `work()` |

The renderer records each callback (PERF-12, from jrp's review of
`db54160`): when it was due, when the thread woke for it, when it entered and
left the plug-in, and the thread's CPU time in the call (not on Windows,
whose thread times move only at the scheduler's tick). Each line gives the
time the caller was held and, for the callbacks in that phase, how many there
were, how many were late, how many of those were late only because of the
thread waking late (`sched.`), by how much the worst was late, the latest
wake after its due time, and the longest call into the plug-in. A slow call
with little CPU time is still the plug-in's: the thread may have been
descheduled or blocked on a lock in the plug-in, which the records cannot
tell apart (jrp's review of `5f47ecb`), so the note says so and the
callback is judged. A phase
lasts a third of a second after its load, so callbacks
do not reach a long filter's steady cost, which grows as input history fills
(PERF-5). With `--warm` (PERF-14) the renderer first plays the filter's
length of audio as fast as it can, before the replacement and again before
the reset, so both start from a full history, and half a second of each
filter playing at that cost is shown ("warm first", "warm second") but not
judged, since no limit for steady playing has been decided. Filling takes
minutes with the 30 s filter, so CI does not use it.

The limits (jrp, 5 November 2026): while a load, a replacement or a reset
runs on another thread, no callback may be late or take more than half its
period (5.3 ms here); where the host stops audio (LV2's `restore()` and its
reset) the callbacks are reported only. A load may hold the host's thread at
most 100 ms with filters up to 10 s and 250 ms with 30 s (100 ms feels
instant; 250 ms is where Apple's tools count an application as hung); the
120 s filter and LV2's worker are reported only.

Each run of an entry (one entry point with one filter) gets a verdict
(PERF-10, from jrp's review of `59ac8e0`):

| Verdict | When |
| --- | --- |
| Failed | A load was refused, a callback failed or threw, or the instance did not then save the second filter (in every build, and not run again); or the host's thread was held over its limit, whatever the audio thread saw; or callbacks broke their limits by the plug-in's own time while both baselines were on time |
| Not qualified | Callbacks broke their limits, but a baseline was late too, so the run's timing could not be qualified (the trailing baseline plays a loaded filter, so a late callback there shows uncertainty, not that the machine alone was busy); or they broke them only because the audio thread woke late (late although, started on time, the callback would have finished on time), which these measurements cannot pin on the plug-in; and every run in a build that does not enforce the limits (anything but an optimised build without sanitizers, which only prints what would exceed them) |
| Reported only | No limit applies to any of its phases: LV2's `restore()`, for which the host stops audio, and its reset (the 120 s filter's hold is reported only, but its callbacks are judged, so its entries are not) |
| Passed | None of these |

An entry that did not pass runs again, up to three times, because a shared
CI runner can stall one run without a late baseline (on Windows CI the 30 s
filter once held the host's thread for about 265 ms, where the run before
took 55 ms). The entry passes only if one run passed: one complete
qualifying run that met both limits (jrp's review of `cc2ebde`). Otherwise
it fails if a run had an error, if a limit was broken with evidence in one
run and met in none, or if every run broke a limit (a stalled hold in one,
late callbacks after an on-time baseline in another); it is reported only
if no limit applied; and it is otherwise not qualified. So limits met in
different runs do not add up to a pass: a hold that stalled on the first
run and stayed within the limit on the next, whose callbacks could not be
judged because a baseline was late, leaves the entry not qualified (the macOS
VST3 job on 5 November 2026: 281.6 ms on the first run, 25 to 39 ms on the
next two). A summary at the end lists every entry with every run that did
not pass, so the failed attempts stay in the evidence; for an entry that
did not pass after more than one run it names the run that met each limit;
and its last line counts the entries that passed only after a run that did
not. A qualification summary then lists the entries that passed, failed,
were not qualified and were reported only (PERF-69), and warns when an
entry could not be qualified in a build that enforces the limits and none
failed. On GitHub Actions that warning is also an annotation on the run's
page (the workflows' "Load timings" step prints it from CTest's log), and
each timing test adds its verdicts, the bare scheduler probe and the audio
thread's scheduling to the job's summary. The test passes only when an entry passed and every other
passed or was reported only; it fails if one failed, and exits 77 when one
was not qualified or none was judged, which CTest reports as skipped
(`SKIP_RETURN_CODE`), never as passed. So sanitizer and debug jobs show the
three tests as skipped. A release is qualified by the candidate workflow's
`responsiveness` job, which runs these tests cold and warm on the
candidate's source and requires every entry's verdict, not a green job
([responsiveness qualification](releasing.md#responsiveness-qualification)).

`native.load_timing_harness` tests the harness without timing it (PERF-12):
`judge()` gives a run's verdict from its records alone, so the rules are
checked on made-up records, as jrp's review of `db54160` listed them: a
deadline missed by a fast callback that woke late (not qualified), a slow
callback (failed) and one as slow with little CPU time (failed, its note
saying the records cannot tell blocked from descheduled), a callback blocked
past the next deadline (failed), a
loader over its limit (failed, also with every callback and both baselines
late: the reproduction from the review of `59ac8e0`), a late baseline before
or after (not qualified), functional errors (failed in every build), no limit
applying (reported only), the 120 s filter's unlimited hold, and a build that
does not enforce the limits. The timing summaries (late, missed deadlines,
whose time) and the rules across runs (`verdict()`, exit codes) are checked
the same way. A few runs with real threads and a mock adapter then check
that the renderer's records reach the verdict: a quick adapter records
every phase, each callback's times in order (due, wake, entry, return) and
its CPU time within the call; a 60 ms load over a 20 ms limit fails on both
of two runs; a refused load fails at once; and with `--warm` the two warm
phases appear, filled faster than real time and reported only. The mock's
load only copies the state, and the runs that should pass the hold use a
250 ms limit: a busy CI runner held the warm run's load, which then decoded
half a second of filter, for 130 ms (run 42522591379, 8 November 2026).
That limit stays below the 0.3 s each load's phase waits afterwards, so a
hold timed over that wait would still fail. It takes about 13 seconds in a
local sanitizer build (about 30 on macOS CI), where the first version,
which slept and spun, took 40 to 60. PERF-16's parts are checked on made-up
input too: the last stages sentence read from log lines, a hold over its
limit naming the stages and the rest, the crossfade's length at four rates,
and the time until heard at 512 and 64-frame callbacks. It also checks the
input the audio thread plays: noise from -0.1 to 0.1 of both signs (PERF-11; the first
version wrapped its negative half to about 1.8e15).

Each load phase also says where its time went and when its filter was
heard (PERF-16). CTest and the candidate qualification set `CONVOLVER_LOG`.
With it set, the harness reads the line the plug-in logged for the load,
which ends with its own stages (`Preparing it took 109.1 ms (checks 6.2 ms,
gain figures 63.0 ms, building the playback 39.9 ms).`; [the plug-in's log](plugin-diagnostics.md)),
and prints it under the phase with the rest of the hold: reading the file or
decoding the state, and logging. A hold over its limit names them in its
reason. LV2 logs no line for an accepted load, so its phases have no
stages. Each load the host does not hold audio back for also gets the time
from the start of its call until its filter is heard in full: from the first
callback that entered after the call returned (an earlier one may have
taken the filter sooner, so this is an upper bound) through its wait (its
tail, at most 3 seconds; EDGE-4) and the 5.33 ms
crossfade at zero Latency, to the return of the callback in which it ends.
The phase lasts until then, so its callbacks include those that run both
engines. Figures from before EDGE-4 have no wait in them.
Neither has a limit; both are reported. On a 4-core Linux cloud machine
(Release, Clang 23, FFTW, VST3, 12 December 2026) the 30 s filter's
`setState` held the thread 126.5 ms, of which 63.0 ms were the gain figures,
39.9 ms building the playback, 6.2 ms the checks and 17.4 ms decoding and
logging, and it was heard in full 127.8 ms after the call began; the
window's file, whose figures were already cached from that state (PERF-47),
was prepared in 49.8 ms. On CI's macOS runner (VST3 run 49020963578 at
`9df1c8e`, 12 December 2026) the 1 s filter's first load from a file held
the thread 84.3 ms, of which preparing it took 2.9 ms: the cost of a
process's first file load (PERF-69's retried cases) is in reading the file
or logging, before and after `HostFilter::load()`, not in it.

Each test also writes every run's records as JSON (PERF-13), as
`FORMAT-load-timing.json` in its work folder (`vst3-load-timing/` and the
like in the build folder): the Convolver version and commit, the build, the
compiler, the FFT backend, the operating system and processor count, the
time, the overall result and the count of entries by verdict, the audio
thread's scheduling, the bare scheduler probe with every wake (PERF-69),
and for each run its workload, limits, verdict and reasons, and for
each phase its hold (`held`), the caller's CPU time (`caller_cpu`),
the plug-in's stages and their total (`stages`, `prepared`), the time until
heard (`heard`), a summary and every callback (due, wake, entry, return,
CPU time and success, in seconds). The Release jobs of the VST3 and Audio
Unit workflows keep these files as a `load-timing-*` artifact, and a failed
job keeps them with its test evidence.

When a hold exceeds its limit, the reason also gives the calling thread's
CPU time in milliseconds where available (PERF-75). Compare it with
the whole hold. A large gap means the caller spent time off CPU.
The clocks alone cannot distinguish waiting for work or I/O from
losing time to another task.
The CPU clock reads surround the elapsed measurement, so the CPU figure
can be slightly larger on short calls. In the JSON both times are in
seconds. `caller_cpu` is `null` outside loads, when the thread clock is
unavailable (including Windows), or when the entry times a different
interval (LV2's worker). Only elapsed time decides the hold verdict.

CTest runs the three alone (`RUN_SERIAL`); the first line says which build
ran, and the last gives the overall result. The plug-in candidates leave
them out (`-LE timing` in `candidate.py`), because they run the other tests
alongside: on 5 November 2026 the macOS x86-64 candidate, with the runner
that busy, held the host's thread for about 267 ms with the 10 s filter on
all three runs. The Release jobs of the VST3 and Audio Unit
workflows print the tables in a "Load timings" step; LV2's run only in its
sanitizer job. The
`timing` label selects the three tests. Run a lifecycle executable with
`--load-timing DIRECTORY --long` (LV2: `BUNDLE DIRECTORY --load-timing --long`)
to add the 120-second filter jrp loaded in GarageBand, `--warm` (after
or instead of `--long`) for the full-history runs above, and
`--small-blocks` for callbacks at 64 and 128 frames, the buffers of live
monitoring (HOST-17), while the 30 s filter loads, judged by the same
limits (half the period is 0.67 ms at 64 frames); CI does not run them. On
a 4-core Linux cloud machine (Release, Clang 18, FFTW, VST3, 1 December
2026) all four (setState and the window's file, at each block size)
passed: the loads held the host's thread 50–61 ms, three passed on their
first run, and the 128-frame window file's first run failed on one call of
6.3 ms that was mostly off the CPU, and its third passed. With `--warm`
added, the same machine could qualify none of the four: every slow call was
off the CPU, using at most 0.30 ms of it. Deadlines while a full-history
30 s filter plays at these buffers need a machine that qualifies, and
remain part of HOST-17: a VST3 workflow run started by hand with
`small_blocks` (Actions, VST3 compatibility, Run workflow, or
`gh workflow run vst3.yml --ref BRANCH -f small_blocks=true`) runs
`--small-blocks --warm` on the macOS runner after its tests, as evidence
rather than a gate (a failure leaves the job green), and keeps the records
with the job's load-timing artifact. Its first run (run 49020963578 at
`9df1c8e`, 12 December 2026) qualified and passed 9 of the 10 cases,
the 128-frame window file on its second run. The 64-frame window file failed
twice on its reset, where one callback took 2.03 ms and then 1.02 ms of a
1.33 ms period, and its third run could not be qualified. Both calls
were on the CPU: the report did not call them mostly off it. While the
full-history 30 s filter played, 0 to 2 of each phase's 189 or 376
callbacks were late, the worst by 0.70 ms at 64 frames and, once, 8.17 ms
at 128 frames. Every one of those was the thread waking late (the `sched.`
column), not Convolver's work. On the Linux cloud machine the engine's
reset took 0.05 ms, and the reset callback and the eight after it at most
0.12 ms, at full history, at 43 points in its largest block, staggered or
not. So a slow call's reason now also names the longest call: its place in
the phase, its time and its CPU time, and in which callback the reset ran
(HOST-17). The second run (run 49026830709 at `cd108f5`) qualified and
passed all 10 cases, three after a retry. Its slow calls were all on the
CPU but in no fixed place. In the reset phase the reset ran in callback 1
and the slow call was callback 164 (1.30 ms). At full history, calls took
1.3 to 1.6 ms at 64 frames and 3.74 ms at 128. In the same job's
ordinary timing, at 512 frames, a 30 s replacement's callback 28 of 33
took 10.49 ms of a 10.67 ms period, and the retry passed. Convolver's own
work does not explain these. The engine's costliest callback position,
the least of three identical runs at each position (Release, FFTW, 30 s
stereo, staggered), is 0.23 ms at 64 frames, 0.25 ms at 128 and 0.66 ms at
512 on the Linux machine: 6 to 17% of the period, and the same on every
run. A slow call that does not recur in the same place on a retry is the
runner's: a virtual machine counts time its host takes the processor away
as the thread's CPU time.

On jrp's Mac, which is not a virtual machine (Apple M5 Max, macOS 27.2.1,
a Release build of `57e00499` with Accelerate, on mains power, 13 December
2026, [record](../archive/reviews/2026-12-13-mac-todo-session.md#part-5-load-timing-and-the-restore-benchmark)), `--small-blocks --warm` qualified and passed all 10
cases in both the VST3 and the Audio Unit, each on its first run. None of
the 142 plug-in phase rows had a late callback. At 64 and 128 frames, with
the 30 s filter's history full, the longest call into the plug-in took
0.05 ms in the VST3 and 0.17 ms in the Audio Unit, and the latest wake
0.09 ms; the reset callback took 0.05 ms.

## The audio thread's scheduling

Before PERF-69 the macOS CI runs did not qualify. In the VST3 job on
`main` at `a654cc0` (run 48892763331, 11 December 2026) no call into the
plug-in in a judged phase took over 2 ms, but in every phase, the baselines
included, the thread's latest wake was 11.7 to 59.1 ms after a callback was
due, and 2 to 21 of each phase's 29 to 48 callbacks were late: 0 passed,
6 not qualified. The
Linux and Windows jobs of the same run passed 6 of 6. jrp's count across
48 macOS timing tests (11 December 2026): late callbacks in the
first baseline of all 864 runs, 13,852 of 40,823 baseline callbacks late
only because the thread woke late, and a median worst wake of 42.65 ms in
a 10.67 ms period.

The bare scheduler probe (`tests/plugins/audio_thread.hpp`) tells the
machine from the harness. With no plug-in and nothing loading, it plays
empty callbacks at the harness's pace for each way the thread can wait:

| Waiting | How |
| --- | --- |
| `standard` | The thread as `std::thread` makes it, sleeping until 2 ms before each callback and waiting out the rest: every system before PERF-69, and Linux and Windows now |
| `interactive` | The same at the user-interactive quality of service (macOS only) |
| `realtime` | The time-constraint policy Core Audio gives the thread that calls an Audio Unit or a host's audio callback: the callback's period, the harness's computation of half of it, and the period as its constraint, sleeping until each callback is due (macOS only). While `--warm` fills a filter's history, playing callbacks back to back, the thread drops to standard scheduling and takes the policy back afterwards, so that the system does not demote it for running past its computation |
| `spin` | Never sleeping: if it is late, the system took the processor from the thread |

Each timing test runs it for 2 s each before its entries, prints a line
for each and keeps every wake in its records. On the macOS jobs of PR #616
(VST3 run 48902515973 and Audio Unit run 48902518883, 12 December 2026,
Apple silicon runners), late of 188, and the wake after due:

| Waiting | VST3 job: late | Median | 99% | Worst | AU job: late | Median | 99% | Worst |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `standard` | 56 | 7.36 ms | 67.5 ms | 70.4 ms | 54 | 6.34 ms | 32.9 ms | 44.2 ms |
| `interactive` | 71 | 6.49 ms | 66.6 ms | 70.7 ms | 54 | 6.52 ms | 32.8 ms | 32.9 ms |
| `realtime` | 0 | 0.03 ms | 2.0 ms | 2.8 ms | 0 | 0.03 ms | 5.3 ms | 5.3 ms |
| `spin` | 0 | 0.00 ms | 6.2 ms | 9.6 ms | 11 | 0.01 ms | 47.6 ms | 60.7 ms |

On these runners an ordinary thread's sleep ends tens of milliseconds late,
and in the Audio Unit job even a thread that never slept lost the processor
for up to 61 ms; the time-constraint policy wakes the thread on time and
keeps the processor for it. So the way the harness's thread waited, not
the plug-in, stopped macOS from qualifying. With the audio thread on that
policy, the VST3 job passed all 6 entries (one after a run with one late
wake, 12.7 ms) and the Audio Unit job all 6 on their first runs. The
limits did not change. A host's audio thread on macOS runs with this
policy, so the harness now measures what a host's thread would see.
`--standard-thread` waits the old way, for comparison.

`convolver_scheduler_probe`, built with the tests, runs the probe alone
(`--seconds`, `--block`, `--rate`, `--json FILE` for every wake). It needs
only its own source and `audio_thread.hpp` and `.cpp`, so it compiles on a
Mac without a Convolver build:

```sh
c++ -std=c++20 -O2 tests/plugins/scheduler_probe.cpp tests/plugins/audio_thread.cpp -o scheduler_probe
./scheduler_probe --seconds 10
```

## macOS host-thread holds

The first load from a file in each process stands out (PERF-75).
In the `responsiveness` records of five macOS candidate runs
([49006847071](https://github.com/jrp2014/convolver/actions/runs/49006847071),
[49008894992](https://github.com/jrp2014/convolver/actions/runs/49008894992),
[49138559141](https://github.com/jrp2014/convolver/actions/runs/49138559141),
[50395253536](https://github.com/jrp2014/convolver/actions/runs/50395253536)
and [50408591307](https://github.com/jrp2014/convolver/actions/runs/50408591307)),
11 of 20 first file loads exceeded 100 ms. The median was 116.6 ms.
All 42 subsequent file loads of the same length, replacements and retries
included, took 1.6 to 31.3 ms (median 2.6 ms). Each process restores
embedded state before reading its first 1 s file. Even with `--warm`,
which fills the playing history, the file reader still starts fresh.
The 110.2 ms VST3 case in the first run was warm.

In 40 ordinary macOS Release timing tests (the latest 20 artifacts per
format on 19 December 2026 through VST3 run 50420116838 and Audio Unit
run 50420116810), the 20 first file loads in VST3 took 20–96 ms and
those in the Audio Unit 42–793 ms, 17 over the limit. Preparing the
filter took only 0.7–2.3 ms in all 40. The
[measurements](../benchmarks/2026-12-19-perf75-loads.csv) keep each
process's first file load, every later 1 s file load in the qualifications
and all attempts of each phase that exceeded its hold limit. An empty
preparation time means the harness had no stages for that call.

### The first file open

The test chooses a `.cfg` naming a WAV. The resolver used to ask
AudioToolbox to open the **configuration text** as audio before parsing
it. In a [timed build](https://github.com/jrp2014/convolver/actions/runs/50421231950)
on a virtual Apple M1 (macOS 26.7.3), the first `ExtAudioFileOpenURL`
accounted for 433.6 of 442.0 ms in the cold Audio Unit test and 156.9
of 160.0 ms warm. Preparation took 2.0 and 1.1 ms. In VST3 the same
open took 67.7 of 75.8 ms cold and 26.6 of 29.0 ms warm. Opening a
WAV alone in ten new processes on that runner took at most 2.8 ms
including reading the samples.

On jrp's M5 Max (macOS 27.3, 19 December 2026), sampling the Audio
Unit test found AudioToolbox checking for Sound Designer II, initialising
the resource manager and looking up framework bundles. In ten
fresh processes with no Convolver code, AudioToolbox took 15.4–27.7 ms
to refuse the configuration, then under 0.2 ms to read the WAV and
under 0.1 ms to refuse the same text again.

The AudioToolbox reader now asks the resolver to check ordinary `.cfg`
and `.txt` files for text first. The name only selects the check. A
known audio header still goes straight to the reader, as do other
extensions. A file that exceeds the text bound, contains binary data or
is not UTF-8 still gets its audio probe. Otherwise the parser uses the
text already read. `native.audio_toolbox` checks which files reached
the reader, including a WAV named `.cfg` and binary data named `.txt`.

The [second hosted run](https://github.com/jrp2014/convolver/actions/runs/50422555828)
timed the change and a standalone control on another virtual M1. In ten
new processes, refusing a `.cfg` took 40.0–101.2 ms (median 54.7 ms)
and refusing it again took 0.2–0.6 ms. With the change, all four first
file loads met the limit on their first attempt.

First 1 s file loads in milliseconds (Release, Accelerate, one process
per cell). The hosted builds timed the system calls too. On the M5 Max
the qualification script used local builds of the lifecycle tools without
those extra timers. Both local builds passed all 24 cases and recorded
stages for all 48 holds. The machines and scheduling vary, so the table
shows individual observations.

| Entry | Hosted before | Hosted after | M5 Max before | M5 Max after |
| --- | ---: | ---: | ---: | ---: |
| VST3 cold | 75.8 | 21.3 | 22.8 | 9.5 |
| VST3 warm | 29.0 | 4.1 | 9.1 | 4.3 |
| Audio Unit cold | 442.0 | 7.4 | 20.7 | 2.2 |
| Audio Unit warm | 160.0 | 9.4 | 42.3 | 2.2 |

### Later loads

Three other holds exceeded their limit in the five qualifications, all with
the warm 10 s filter. The VST3 window's replacements took 519.2 and
121.1 ms (17.8 and 41.8 ms on retry), and the Audio Unit's first
`RestoreState` took 115.8 ms (14.5 ms on retry). A first file open
cannot explain these. A retry can reuse gain figures, so a quick retry
alone cannot establish the cause. On the M5 Max, repeating the warm
test with eight different pairs of 10 s filters took 10.2–13.7 ms for
the VST3 replacements and 17.2–27.1 ms for the Audio Unit restores
(first load), with the extra timers in place before the fix.

The ordinary tests show why the stages matter. In Audio Unit run
[50185547534](https://github.com/jrp2014/convolver/actions/runs/50185547534),
preparation took 198.5 ms of a 224.6 ms restore but only 9.3 ms of a
664.5 ms file load, both with the 10 s filter. In VST3 run
[50398814829](https://github.com/jrp2014/convolver/actions/runs/50398814829),
building the playback alone took 99.5 ms of a 113.6 ms file load.

The second hosted run passed all 24 cases, one on retry. A warm 30 s
VST3 `setState` replacement took 292.8 ms (54.3 ms on retry), with
274.5 ms in preparation but only 100.9 ms of calling-thread CPU time
in the whole call. Even a separate arithmetic loop with no locks or
file access took 130.9 ms once for 43.5 ms of CPU time. That shows
runner delays can be large. It cannot tell whether a particular load
was blocked or descheduled.

The five qualifications left `stages` empty. The qualification now gives
each process its own log in its work folder so the JSON can show where
to look if a hold recurs. The limits and retries are unchanged.

#### Repeated warm loads

On 19 December 2026 the [hosted experiment](https://github.com/jrp2014/convolver/actions/runs/50519523653)
and a local run on the M5 Max used Release builds with Accelerate.
The [temporary job](https://github.com/jrp2014/convolver/blob/fa58ef253c38ca15425199670eb07c630d583722/.github/workflows/workloads.yml#L47-L153)
shows the changes to the test alone. Each format ran its usual 1 s
workload, then 32 pairs of different 10 s filters, changing the noise
seed for every filter. Each pair went through state first and file
second, with the usual limits and retries. The first restore loads an
empty instance even with `--warm`. The replacement follows a full
history of audio. By then the file entry can reuse the state entry's
gain figures for the same filter.

A second thread sampled the caller's Mach state, requesting 1 ms of
sleep between samples. It could wake late or miss short waits. The
`running`, `waiting` and `other` columns count samples in each state,
with unclassified samples in `other`. After destroying each instance,
the caller ran 30 million steps of integer arithmetic without locks,
I/O or plug-in calls.

The [records](../benchmarks/2026-12-19-perf75-warm.csv) keep every 10 s
load, including retries. The sample gap is the longest interval without
a sample within the call, including the ends. The remainder is the hold
less logged preparation, rounded by the plug-in to 0.1 ms. Both phases
of an attempt share one arithmetic control.

Both calls met the 100 ms limit on all 32 first attempts on each Mac.
The only retry was for a late wake during reset after
VST3 `setState` on the hosted Mac (pair 4). The table gives minimum,
median and maximum elapsed milliseconds.

| Warm 10 s call | M5 Max, macOS 27.3 | Virtual M1, macOS 26.7.3 |
| --- | ---: | ---: |
| VST3 window file replacement | 5.1 / 6.2 / 13.7 | 7.7 / 10.7 / 53.2 |
| Audio Unit first `RestoreState` | 12.5 / 16.5 / 25.8 | 23.3 / 41.2 / 65.4 |

The slowest hosted calls differed.

- **VST3, pair 10.** The caller used 15.0 ms of CPU in 53.2 ms.
  Building playback took 18.6 ms and the time outside preparation
  was 32.9 ms. In pair 11, 31.4 of 37.9 ms went into building playback.
  The caller used 12.6 ms of CPU and the observer went 24.5 ms without
  a sample. Gain figures took under 0.1 ms in every file replacement.
- **Audio Unit, pair 1.** The caller used 65.3 ms of CPU in 65.4 ms.
  Gain figures took 40.7 ms and playback 19.7 ms. Across the 32 first
  restores, gain figures took 15.6–44.7 ms. The largest gap between
  elapsed and CPU time was 6.4 ms (pair 12).

The runner alone could account for delays of tens of milliseconds.
The arithmetic control after the VST3 file entry in pair 23 took
112.9 ms with 66.6 ms on CPU. Even CPU time varied on identical work.
The two controls in Audio Unit pair 13 took 100.2 and 58.6 ms of CPU
time. These differences show why subtracting one fixed allowance for
the machine would mislead.

Neither call exceeded the limit. The three older
holds lack both stages and caller CPU time, so their causes remain
unknown. If a hold recurs, compare those fields for the same entry,
phase and attempt before changing how the plug-in loads.

<a id="32-bit-windows-perf-59"></a>

## 32-bit Windows

On PR #454's head `c30101a` (run 46488255071, 30 November 2026), the 32-bit
Windows VST3 job failed `vst3.load_timing`: every run of the 30 s filter
held the host's thread 271–385 ms, over the 250 ms limit, and 204–293 ms on
the re-run. On 1 December 2026 the same job failed twice on PR #466's head
`4c2dd4a` (runs 46552633373 and its re-run), at 246–394 ms, while the 10 s
filter took 29–54 ms. Other runs of that job held 46–107 ms.

The cause was the processor, the build and the filter together. The
restore benchmark below printed each runner's processor
(experiment runs 46554914369, 46555893846, 46555897143 and 46557023567). On an
Intel Xeon Platinum 8573C runner the 32-bit build took 373 ms over the
30 s filter's whole restore, against 93 ms with the filter's 399,311
subnormal taps set to zero, and each pass that checks every tap with
`std::isfinite` took about 90 ms longer with them: `validate_configuration()`
98 ms against 7, and the same again inside `read_state()`,
`encode_host_state()` and the engine's preparation, which validate too.
That is about 100 ns for each subnormal sample, with flush-to-zero on or
off. The x64 build on the same kind of runner, and the 32-bit build on the
AMD EPYC runners (7763, 9V45 and 9V74), showed no such cost; Windows
runners are assigned at random, so the job failed only when it drew an
Intel one. The test's 30 s filter decays below the smallest normal float in
its last four seconds; the 10 s filter has no subnormal taps.

Since PERF-59, loading tests each sample's exponent bits instead
(`detail::finite_sample()` in `portable/denormals.hpp`), which gives the
same answer for every value. On a Xeon Platinum 8573C runner the 32-bit
build then validated the 30 s filter in 1.3 ms and restored it in 73 ms,
69 ms without the subnormal taps, and the load-timing test held the host
63–80 ms; on an Intel Xeon Platinum 8370C runner 65–76 ms, and on the AMD
runners 48–75 ms, against 31–38 ms for the x64 build on an AMD runner
(run 46557023567).
The validation pass is faster on every runner: 1.3 to 1.8 ms against 5 to
8 on the 32-bit build when its processor took no extra time.

What remains is the 32-bit build being slower than x64 in general: in the
passes over every tap that use 64-bit integers or count samples,
`configuration_identity()` took 17–22 ms against 4 and `kernel_sums()` 8–11
against 2.5 (PERF-61), and in its multiply-adds, which have no AVX2 version
for 32-bit x86 (the kernel benchmark took 1.7 to 2.4 times as long as the
x64 build's AVX2 kernels on the same runners).

Since PERF-61, HostFilter reads a new filter's taps once fewer: hashing
them for the identity also notes any that are not finite, so finding the
tail validates the filter without reading them again; and the 32-bit build
multiplies the hashes' 64-bit numbers by 32-bit halves, the same product,
where MSVC called a library routine for each. The restore benchmark timed
both versions on the same runner, the old hash from a copy of the code
before (experiment run 46669594212, 1 December 2026, the 30 s filter,
medians of 9): on the 32-bit build, the hash took 11.4 ms against 17.9 and
the tail 0.01 ms against 1.8 on an Intel Xeon Platinum 8573C, 8.3 ms less
in a `setState` that now takes 18.7 ms, and 8.6 against
10.7 and 0.01 against 0.9 on an AMD EPYC 9V45, 3.0 ms less; on the x64
build (AMD EPYC 7763) the hash was unchanged at 4.5 ms and the tail 1.1 ms
less. `kernel_sums()` still reads the taps on its own: its sums must keep
their order, so it cannot share the hash's loop without changing them.

<a id="a-hosts-playback-start-perf-22"></a>

## A host's playback start

Audacity 4.0.2 makes a fresh VST3 pair at every Play and hands it the state
it saved; the Convolver log shows a start at each one. So every Play decodes
the embedded filter, prepares it and saves it back, and a long filter makes
playback start later. These are records, not limits.

**At the user's action** (jrp, 27 November 2026): Apple M5 Max, macOS
27.2.1, Audacity 4.0.2, Convolver 0.19.21 VST3, 48 kHz stereo, Audacity's
100 ms buffer setting, five starts per row in the order shown. Time runs
from just before Space is sent to Audacity until the first sample above
0.015 on the first channel in a Core Audio tap of the Audacity process, so
it includes the host's own start and no speaker latency. The filters were
the 1 s, 30 s and 120 s stereo filters of the session helper
`perf22-audacity.sh` (a 0.5 and a 0.25 tap near the start, a 0.0625 tap at
the end, different on each channel), saved into the project with that
release's `convolver-preset`. Raw observations:
[2026-11-27-perf22-audacity.csv](../benchmarks/2026-11-27-perf22-audacity.csv)
(the last condition's name quoted, as it holds a comma).

| Condition | Median | Range | Over no effect |
| --- | ---: | ---: | ---: |
| No effect | 264 ms | 258–264 ms | — |
| 1 s filter | 270 ms | 265–320 ms | 6 ms |
| 30 s filter | 385 ms | 375–393 ms | 122 ms |
| 120 s filter | 667 ms | 658–684 ms | 403 ms |
| 1 s filter again | 269 ms | 266–324 ms | 5 ms |

The 320 ms and 324 ms outliers are each short block's first start, where
sending the key itself took about 60 ms.

**The plug-in's part, step by step**: `convolver_vst3_restore_benchmark`
(built with `CONVOLVER_BUILD_BENCHMARKS` in a VST3 build with tests) makes
a fresh, connected pair per trial, as Audacity does, and times the
processor's `setState`, the controller's `setComponentState`,
`setupProcessing`, `setActive` and the first block, then `getState`. It also
times the library passes inside them alone on the same filter:

```sh
build/plugins/vst3/convolver_vst3_restore_benchmark --trials 7 short/filter.cfg long-30s/filter.cfg long-120s/filter.cfg
```

On a 4-core Linux cloud machine (Release, Clang 18, Ooura, 27 November
2026, medians of 5 to 7 trials after a warm-up; the tool as added in
pull request 360, the product code as on `main` at its branch point), for
the 120 s filter (a 46 MB state): `setActive` 208 to 250 ms, almost all of it
preparing the engine (the forward transforms of every partition);
`setState` 110 to 140 ms, of which reading and decoding the state 50 to
60 ms and the gain figures (`kernel_sums`) 34 to 51 ms; `getState` 56 ms;
`setComponentState` under 0.1 ms with the pair connected (3 ms unconnected,
reading only the header as PLUG-58 does). For the 30 s filter: 47 to 55,
17 to 23, 13 to 14 and under 0.1 ms. This machine's memory is slow
(a warm 46 MB copy took 23 ms), so the passes that copy the state count for
more here than on jrp's Mac.

On jrp's Mac (Apple M5 Max, a Release build of 1.3.9 at `57e00499` with
Accelerate, 13 December 2026, medians of 7 trials,
[record](../archive/reviews/2026-12-13-mac-todo-session.md#part-5-load-timing-and-the-restore-benchmark)), the whole restore took 0.9 ms for the 1 s filter, 14.0 ms
for the 30 s and 52.7 ms for the 120 s (a 46 MB state): `setState` 16.6 ms,
`setActive` 32.2 ms, almost all of it preparing the engine (31.6 ms), the
first block 0.2 ms and `getState` 3.7 ms. Inside them, finding the
filter's key took 13.3 ms, the gain figures 6.8 ms and reading the state
4.0 ms. That is about an eighth of the 403 ms that the 120 s filter added
to Audacity's start with 0.19.21; the start in Audacity has not been
timed again with this build.

PERF-84 (20 December 2026): a configuration list given to the tool is
restored whole, as the plug-in keeps it, and plays its 48 kHz entry; the
parts then also time the list's full check (as a list not decoded gets
it) and the estimated gain figure. Each filter of a restored list used to
be validated (every tap read to check that it is finite) up to five
times: when decoded, again in the list's check after decoding, when the
plug-in checked the list, when it found the estimated gain figure and at
every save. A decoded list and what the plug-in holds are now marked as
validated, so each filter is validated once, when it is decoded
(`native.host` `filters_validated_once`); preparing the engine still
reads every tap of the entry that plays. For a list of six 10 s stereo
filters at 44.1 to 192 kHz (a 52 MB state), on a 4-core Linux cloud
machine (Release, Clang 23, FFTW; four alternating rounds of each build,
each round five runs of the median of 9 trials), the whole restore and
save fell from a median of 133 ms (112 to 149) to 103 ms (90 to 120):
`setState` from 81 to 62 ms and `getState` from 39 to 27 ms. The
independent review's own alternating rounds gave 127 ms before and 109 ms after. A single
10 s filter's `getState` fell from 0.9 to 0.4 ms; the rest of its
restore was within the spread.

Two small changes were tried and not kept then: decoding the samples in
one copy made no measurable difference, and summing a single path's gain
figures without the shared buffer saved about 9 ms at 120 s, too little for
the special case it adds. The first was made later (PERF-30, 28 November
2026), because it mirrors the encoder's single copy and adds no case: timed
alone on the same machine (Release, Clang 18, the best of 15 runs of a
scratch program for a stereo filter at 48 kHz), `decode_host_state()` fell
from 38 ms to 33 ms and `same_configuration()` from 11 ms to 5 ms at 120 s,
and from 7.4 ms to 6.2 ms and 2.2 ms to 1.1 ms at 30 s, a gain within
`setState`'s spread between runs above.

The second small change was made later after all (PERF-31, 28 November
2026), because the pre-1.0 review and both release audits of 0.22.0 asked
for it and a second timing found more than the first. Timed alone on the
same machine (Release, Clang 18, a scratch program for a stereo filter at
48 kHz with one path for each channel, the best of 15 calls in each of three
runs), `kernel_sums()` fell from 50–57 ms to 17 ms at 120 s, and from about
5 ms to 3.8 ms at 30 s. Most of the saving at 120 s is the 46 MB buffer it
no longer allocates and fills. In that build, filters where two paths joined a pair kept
the old cost: the paths were read once for each pair, and the buffer was
built only when a second path was found (a 32 × 32 matrix with two 256-tap
paths for each pair took 6.6 ms both before and after; a first version that
counted the paths in a separate pass took 13 ms; an external audit of
28 November found that doubling). The earlier 9 ms was measured inside the
restore benchmark, among the other passes and with a variant not kept, so
the two figures are not directly comparable. The figures it returns are
bit-identical, except that with GCC's default fusion of multiplies and adds
on a processor with FMA the noise figure may differ in its last bit.

On Apple silicon (Release, Accelerate), a 120 s path at 48 kHz on one output
and two 256-tap paths on another exposed a separate cost. At `4656486b`
the shared pair allocated a 46,080,000-byte kernel. PERF-48 needed 2,048
bytes for that kernel and 16 bytes for the additional path and its gain.
These counts cover gain analysis, excluding the IRs and the playing engine.
Paths that share an input and output are collected in file order so their
gains and taps are each traversed once per pair.

Two larger changes would cut the preparation:
sharing immutable prepared filter data between the instances in one host
process, so the next Play's instance reuses it, or spreading the transforms
over the processor's cores. jrp's order (27 November 2026): run this tool
on the Mac first, then investigate sharing before parallel preparation;
[PERF-29](../../TODO.md) in TODO.

**In Gain mode Estimated**, now: since PLUG-87 (8 December 2026) every
load finds the noise estimate in closed form, in every Gain mode, with no
thread of its own: about 0.1 s for a 30 s stereo filter and 0.4 s for a
120 s one (0.17 s and 0.8 s true stereo) on the same kind of machine,
Release, Clang 18, Ooura (`convolver_estimate_benchmark`, two runs of
five rounds each), added to a first
restore's Manual time below; a filter list pays it for each entry when it
is accepted. A Gain-mode switch costs nothing, and an activation waits for
no search. The rest of this section is the evidence
from before, when the estimate filtered noise.

Before PLUG-87, a restore that brought Estimated found the noise
estimate before it returned, which filters ten filter lengths of noise, so
its cost grows with the square of the length: on the same machine, 0.13 s
for a 3 s stereo filter, 0.6 s for 10 s, 1.7 s for 30 s (3.5 s true
stereo), 6 s for 60 s and 19 s for 120 s. Since PERF-47 the figures, the
estimate among them, are kept for the last filters accepted in the
process (`portable/figure_cache.hpp`: 8 at the time of this measurement,
raised to 64 by PERF-54), so only the first restore of a filter in a host
session pays that while it stays among them; Audacity's later Plays, other
instances of the filter and a reopened project do not, unless 64 other
filters have been loaded since. Restores timed as Audacity's
Play does them, through the library alone: `decode_host_state()` of the
encoded state, `HostFilter::load()` with the host's 48 kHz stereo layout, a
`HostProcessor` for 512-frame callbacks at Latency 0, then
`encode_host_state()` of `saved_view()`, in a fresh `HostFilter` each time.
The filters are stereo, one path per channel, of decaying noise, 30 s and
120 s at 48 kHz. Medians of 3 to 5 restores after a first one; Linux cloud
machine, Release, Clang 18, Ooura, 28 November 2026; before: `main` at
`ddb1394`, after: pull request 394. The first restore after PERF-47 took
1.29 s and 10.9 s in Estimated, this shared machine's speed varying from
run to run:

| Restore | Before | After PERF-47 |
| --- | ---: | ---: |
| 30 s, Estimated | 1,800 ms | 49 ms |
| 120 s, Estimated | 19,900 ms | 299 ms |
| 30 s, Manual | 77 ms | 53 ms |
| 120 s, Manual | 399 ms | 328 ms |

In Manual a repeated restore also skips the gain figures' pass over the
kernels (`HostFilter::load` 96 → 20 ms at 120 s, the 20 ms being the
identity and the cache's keyed hash, found together in one pass). The
first restore of each filter costs what it did.

From PLUG-74 until PLUG-87 that first estimate was found on a thread of each instance's
own (`portable/host_estimator.hpp`, removed by PLUG-87): a restore returns without it, and the
activation that follows waits for what remains, so instances restored
before they are activated find theirs at the same time, and VST3's
Gain-mode switch no longer waits at all. Timed through the library as the
adapters do it (`HostFilter::load()` then `search_estimate()` for each
instance's restore, then `finish_estimate()` for each activation; the
switch is `change_gain_mode()` then `search_estimate()` on a filter loaded
in Manual), with distinct stereo filters of decaying noise and an empty
figure cache; Linux cloud machine with 4 cores, Release, Clang 18, Ooura,
28 November 2026; before: in place, as pull request 394 left it; after:
pull request 395:

| Case | Before | After PLUG-74 |
| --- | ---: | ---: |
| 4 × 30 s restored, then activated | 5.7–5.9 s, all in the restores | 1.7 s: restores 65–78 ms, activations 1.6 s |
| 2 × 120 s restored, then activated | 32.5 s | 17.0 s: restores 184 ms |
| 1 × 30 s restored, then activated (median of 5) | 1.90 s | 1.81 s: restore 21 ms |
| Gain mode switched to Estimated, 30 s | 1,458–1,593 ms | 0.2 ms (estimate ready 1.5 s later) |
| Gain mode switched to Estimated, 120 s | 14,750 ms | 0.1 ms (ready 15.1 s later) |

A single instance gains nothing at its first activation (Audacity's first
Play; the medians differ by less than the runs vary): the activation waits
for the whole estimate, so that an export never starts at the Clip-safe
level. Instances of the same filter share one search, so they cost one
estimate's time and one core, as the figure cache made them cost before;
that case was not timed again.
