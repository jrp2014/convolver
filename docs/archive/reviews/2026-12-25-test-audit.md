<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Test audit, 25 December 2026

## CI baseline

For TEST-11, the measurement window starts at 00:20 UTC on 25 November
and ends just before 00:20 UTC on 25 December. GitHub Actions recorded
17,762 distinct pull request workflow runs on 518 pull requests. At collection
14,394 had passed, 190 had failed, 3,175 were cancelled and three were
still running. A cancelled run gives no verdict on the tests.

To estimate the wait for a green commit, group runs on the same head
branch and SHA starting within ten seconds of the first workflow, starting
a fresh group if a workflow name repeats. Measure from the first creation
to the last update, including the queue. Across 1,496 groups where every
workflow passed on its first attempt, the median was 9 min 16 s. This
includes documentation changes. Native and historical tests finished last
in 550 groups, more than any other workflow.

The PR's opening commit leaves all tests and jobs as they were at
`5552adf`, so its draft run measures Linux before the changes.

## Failures and retries

Of the 14,584 workflows with a pass or fail verdict, 190 (1.30%) ended
in failure. In another 26 (0.18%) a job failed on attempt one and the
workflow passed on retry at the same commit. Among the 1,625 groups with
verdicts for every workflow, 25 (1.54%) included such a recovery.

The retry count is a lower bound on observed trouble that cleared without
a code change. It misses retries made by pushing a different commit and
cannot distinguish harmless noise from intermittent defects.

- Twelve recoveries involved infrastructure. Seven downloads failed, two
  uploads hit DNS errors and three Intel Mac runners dropped out.
- Fourteen involved tests or hosts. Five were engine stress runs, one an
  Ooura engine timeout, two plug-in load timings, three Ardour crashes,
  two Windows VST3 jobs and one stream controller stop.

The review covered 254 failed jobs across failures and retries, using 251
job logs and the runner annotations for three lost machines. Of the 190
failed workflows, 19 had no jobs and nine more had no failed job to
attribute to a test. The local cross-check covered 50 available agent
threads. Excerpts can be truncated and do not cover every local command.
Only public examples are linked below.

## Good tests

Keep these checks. The first group exposed a defect or demonstrated the
failure on an earlier revision. The second caught a problem with the test
or build itself. A passing retry alone earns neither classification.

| Check | What it caught |
| --- | --- |
| `vst3.adapter` with ThreadSanitizer | Lock order inversion while taking host messages ([#591](https://github.com/jrp2014/convolver/pull/591)). |
| `vst3.adapter` and `vst3.pedalboard` | Changing rate and growing blocks while active gave wrong samples or sound where silence was due ([#724](https://github.com/jrp2014/convolver/pull/724), [#725](https://github.com/jrp2014/convolver/pull/725)). |
| `refusal_figures_are_the_calls` | A refusal named a segment's length in place of the whole call ([#746](https://github.com/jrp2014/convolver/pull/746)). |
| LV2 adapter, `vst3.sync`, `lv2.estimate_offline` | Lost deferred reports and disagreements between gain reports and audio ([#424](https://github.com/jrp2014/convolver/pull/424), [#395](https://github.com/jrp2014/convolver/pull/395)). |
| `native.audio_toolbox` | Dispatch of WAV and text inputs sharing the name `audio.cfg` ([#710](https://github.com/jrp2014/convolver/pull/710)). |
| Editor and bus checks | Wider bus handling and status text, contrast and resizing ([#580](https://github.com/jrp2014/convolver/pull/580), [#720](https://github.com/jrp2014/convolver/pull/720), [#785](https://github.com/jrp2014/convolver/pull/785)). |
| `without_avx2.py`, `clean_machine.py` | Illegal instruction without AVX2 and a Windows upgrade over a held uninstaller ([#487](https://github.com/jrp2014/convolver/pull/487), [#786](https://github.com/jrp2014/convolver/pull/786)). |

| Build or test check | What it caught |
| --- | --- |
| `ci_scope_tests.py`, `native.stream` | Unlisted release file reference and missing loopback in a candidate build ([#406](https://github.com/jrp2014/convolver/pull/406), [#722](https://github.com/jrp2014/convolver/pull/722)). |
| `ardour_harness_tests.py` | Fatal output with a successful exit and MIDI left enabled ([#719](https://github.com/jrp2014/convolver/pull/719)). |
| `kernel_sums_one_pass`, `native.pffft_allocation` | GCC tolerance mismatch and a cached setup bypassing failure injection ([#391](https://github.com/jrp2014/convolver/pull/391), [#428](https://github.com/jrp2014/convolver/pull/428)). |

## Decisions

Three reviewers split the remaining suites by area. Each looked for cases
that could pass with broken code. The follow-up compared the actual inputs
and build settings. None of the three groups lost a whole suite.

| Decision | Scope and reason |
| --- | --- |
| Keep | Native oracles, host lifecycle, allocation, stress, I/O and comparison. Different layouts, schedules, libraries and engine backends can change results. |
| Keep | Plug-ins, editors, validators, upgrade and release. Real hosts, state, diagnostics and installed packages have distinct failure modes. |
| Keep | Repository checks, historical extraction, fuzz replay, compatibility, consumers and CLI. Rejection tests for retired CLI values and the removed CMake host component check specific migration advice. |
| Trim | Run response and decay on each distinct native compiler and build type. The engine FFT selection cannot change the analysis transform. Keep both analyses in every local suite. |
| Trim | Reuse the direct convolution reference across planning runs, the two-slope analysis for the T20 refusal and the cut response summary for both wording checks. |
| Delete | A second pass over 31 engine cases when only baseline kernels exist, and the whole-engine comparison of a kernel set with itself. Keep the independent numerical bounds. |
| Delete | Duplicate FFT length and option pairs. The small-transform matrix goes from 40 to 37 on FFTW and 10 to 7 elsewhere, with four signals per pair. |
| Delete | The separate one-step decay case. Position 10 already supplies the same four taps, sample rate and expected refusals. |
| Delete | The redundant `RuntimeError` assertion. The preceding check requires `GitError`, a declared subclass. |

## Timing evidence

On Debian 13 with Clang 19, FFTW, Debug, ASan and UBSan, ten consecutive
`ctest --test-dir build --output-on-failure --parallel 4` runs covered all
77 registered tests. Total wall time was 2,386.61 s. Median wall time was
222.08 s and the median sum of individual test times was 882.69 s.
The first run had no saved CTest costs and shared the machine with other
work. Only that run failed. Patient FFTW tuning exceeded its 60 s child
timeout. Allow that search 110 s within the unchanged 120 s CTest limit.

In the [opening draft run](https://github.com/jrp2014/convolver/actions/runs/51694470108)
the last workflow finished after 925 s. The Linux Clang backend job spent
406 s on PFFFT and 454 s on Ooura. Decay analysis finished last in both
(217 s and 232 s) and in FFTW (123 s). Response analysis took another
102 s and 102 s of test time on the secondary backends. Tests overlap, so
these times cannot simply be subtracted from wall time. See
[PR #811](https://github.com/jrp2014/convolver/pull/811) for the paired results.

## Where the wait moved

On [the first revision](https://github.com/jrp2014/convolver/actions/runs/51700314924),
the Linux Clang backend job fell from 904 s to 444 s. The two CTest
runs took 145 s and 189 s, down from 373 s and 424 s. The FFTW job rose
from 381 s to 592 s. Runners varied in speed, so one pair cannot isolate
the savings from the changed test selection.

The last of the seven workflows finished after 1,614 s, up from 925 s.
The change to the root build file also triggered fuzz and candidate builds.
Runner waits mattered even for the jobs common to both runs. In
[VST3](https://github.com/jrp2014/convolver/actions/runs/51700314939)
the SDK lock job waited 492 s after the scope check and ran for 8 s.
The last job, Ardour, started 1,488 s after the workflow was created and
ran for 125 s. In the
[candidate workflow](https://github.com/jrp2014/convolver/actions/runs/51700314868)
source preparation waited 696 s and ran for 45 s.

The follow-up reuses the scope runner for both preparations when their
respective builds are due. This removes two trips through the queue. The
waits overlap, and the length of the next queue cannot be predicted from
this pair.

## Repeated local runs

With the same test list, compiler and sanitizer configuration, and warnings
as errors enabled for the revised build, all 770 results passed after the
change. Ten runs took 2,322.22 s in total. The per-run median rose by
3.20 s, so the total saving came from the first run. Both first runs
shared the machine with other work. These runs establish no steady-state
speedup or long-term flake rate.

| Linux CTest wall time (seconds) | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | Median |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Before | 388.28 | 221.65 | 229.94 | 227.20 | 217.84 | 216.58 | 218.05 | 222.51 | 225.23 | 219.33 | 222.08 |
| After | 298.94 | 226.92 | 231.71 | 230.35 | 231.54 | 223.63 | 218.01 | 220.29 | 221.64 | 219.19 | 225.28 |

The median sum of individual test times rose from 882.69 s to 895.11 s.
The repeated local runs exercise both kernel sets. The single-kernel
reduction was checked separately in an Ooura Release build without AVX2.
