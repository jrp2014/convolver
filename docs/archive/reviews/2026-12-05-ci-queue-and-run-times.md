<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CI queue and run times, 5 December 2026

This baseline records how long contributors waited for GitHub Actions on
five release pull requests. Queueing dominated two of the five. On #533
and #537 the native macOS Debug build and tests ran for 16 to 23 minutes
after starting within three seconds. On #536 the macOS VST3 job waited
34 minutes for a run that took under six.

## Time to the last check

Times are minutes:seconds. Each row follows the dependency chain that
finished last on the final PR head. Elapsed time starts when GitHub
created that workflow. Other time covers dispatch and gaps between jobs.
The linked runs contain the individual job timestamps.

| PR | Head | Last workflow | Elapsed | Queued | Running | Other | Share queued |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| [#533](https://github.com/jrp2014/convolver/pull/533) | `393d4e6f` | [Native](https://github.com/jrp2014/convolver/actions/runs/47565654434) | 16:33 | 0:03 | 16:29 | 1 s | 0.3% |
| [#534](https://github.com/jrp2014/convolver/pull/534) | `e1bd4a20` | [Lint](https://github.com/jrp2014/convolver/actions/runs/47576752870) | 2:35 | 0:01 | 2:33 | 1 s | 0.6% |
| [#535](https://github.com/jrp2014/convolver/pull/535) | `64b44f91` | [Candidates](https://github.com/jrp2014/convolver/actions/runs/47566399536) | 16:06 | 8:49 | 7:15 | 2 s | 54.8% |
| [#536](https://github.com/jrp2014/convolver/pull/536) | `883ff2d8` | [VST3](https://github.com/jrp2014/convolver/actions/runs/47579482799) | 56:22 | 50:10 | 6:11 | 1 s | 89.0% |
| [#537](https://github.com/jrp2014/convolver/pull/537) | `45b7a061` | [Native](https://github.com/jrp2014/convolver/actions/runs/47576979453) | 23:01 | 0:06 | 22:54 | 1 s | 0.4% |

On #535, the Apple silicon package waited 7:54 and ran for 5:43. The final
check also depended on two jobs after packaging. On #536, even a ten-second
Linux scope check waited 15:31. The SDK check then waited 0:08 and ran for
0:08. The macOS VST3 job waited another 34:31 and ran for 5:53. These
three waits occurred in sequence. [#535 package run](https://github.com/jrp2014/convolver/actions/runs/47566399536),
[#536 scope](https://github.com/jrp2014/convolver/actions/runs/47579482799/job/145860407451),
[SDK](https://github.com/jrp2014/convolver/actions/runs/47579482799/job/145864933720)
and [macOS VST3](https://github.com/jrp2014/convolver/actions/runs/47579482799/job/145865013891).

For #536, cutting the VST3 job's runtime by 20% would have brought the last
check forward by about 71 seconds if everything else stayed fixed. Taking
all 50:10 of queueing out of that workflow would have made another workflow
finish last. The Audio Unit finished at 23:45:34 UTC, just 5:10 before
VST3. Removing **only** the VST3 workflow's queues could therefore have saved
at most 5:10 on this PR. Addressing waits across workflows offers more scope.
[Audio Unit](https://github.com/jrp2014/convolver/actions/runs/47579482852)
and [native tests](https://github.com/jrp2014/convolver/actions/runs/47579482994).

## How typical was the macOS VST3 wait?

The preceding 30 successful jobs with the same name, on distinct PR heads,
were created on 3–5 December UTC. Eight waited longer than they ran.
The 34:31 queue on #536 exceeded all 30 earlier waits. Its 5:53 runtime
was within their observed range.

| Earlier macOS VST3 jobs | Median | 90th percentile | Maximum |
| --- | ---: | ---: | ---: |
| Queued | 0:45.5 | 13:14 | 24:03 |
| Running | 4:25.5 | 6:23 | 7:37 |

For routine feedback, profiling the native Debug build and tests is still
worthwhile when they finish last. For a stalled release wave, check when
each job was created and started across the last few workflows before
spending time on another build optimisation. The long waits justify
checking for overlapping full matrices. GitHub's timestamps alone cannot
identify why a runner took that long to start.

## Repeating the comparison

1. Record the final head SHA of each PR. List its `pull_request` workflow
   runs, keep the newest run per workflow path and find the successful job
   with the latest completion time. These five deciding runs used attempt 1.
   This measures the final CI checks. It excludes local work, review,
   superseded runs and the interval from green checks to merge.
2. In the workflow at that head, follow `needs` backwards from the last job.
   Where dependencies ran in parallel, follow the prerequisite that finished
   last. For the native runs the chain was scope → macOS Debug. Lint ran
   alone. The candidate chain was scope → sources → Apple silicon package →
   without-avx2 → collect. VST3 used scope → SDK → macOS VST3.
3. For each selected job subtract `created_at` from `started_at` for queued
   time and `started_at` from `completed_at` for running time. Sum each
   along the chain. Divide queued seconds by elapsed seconds for the share.
   Adding every parallel job would double-count wall time. Running time
   includes setup and teardown. These figures do not measure billing.
4. For the comparison jobs, list `vst3.yml` runs with event `pull_request`,
   newest first. For this baseline the date filter was 28 November through
   5 December UTC and run IDs were below 47579482799. Use completed,
   non-cancelled runs. Keep the first successful attempt-1 job named
   `vst3 (macos-latest, AUTO)` per distinct head SHA until there are 30.
   For the next comparison, record the new cutoff and date range. Calculate
   the median from the middle two values and use nearest rank for the 90th
   percentile (27th of 30). This samples successful jobs on a single runner
   label. It excludes cancelled work. CI-59 tracks cancelled macOS
   runner-minutes separately in the [open work list](../../../TODO.md).

To inspect the timestamps for one workflow, substitute its numeric run ID
in this read-only command.

```sh
gh api "repos/jrp2014/convolver/actions/runs/RUN_ID/attempts/1/jobs?per_page=100" \
  --jq '.jobs[] | [.id,.name,.conclusion,.created_at,.started_at,.completed_at] | @tsv'
```

## Comparison jobs

Durations below are whole seconds so future comparisons can use the
observations even after GitHub expires a run.

| macOS VST3 job | Created (UTC) | Queued (s) | Running (s) |
| --- | --- | ---: | ---: |
| [145861154920](https://github.com/jrp2014/convolver/actions/runs/47579140628/job/145861154920) | 2026-12-05 22:57:02 | 1291 | 274 |
| [145859460780](https://github.com/jrp2014/convolver/actions/runs/47579141412/job/145859460780) | 2026-12-05 22:51:06 | 1443 | 265 |
| [145853953791](https://github.com/jrp2014/convolver/actions/runs/47577405991/job/145853953791) | 2026-12-05 22:32:22 | 285 | 235 |
| [145852567525](https://github.com/jrp2014/convolver/actions/runs/47576979266/job/145852567525) | 2026-12-05 22:27:43 | 21 | 435 |
| [145822393284](https://github.com/jrp2014/convolver/actions/runs/47567312011/job/145822393284) | 2026-12-05 20:47:38 | 224 | 262 |
| [145819179807](https://github.com/jrp2014/convolver/actions/runs/47566399586/job/145819179807) | 2026-12-05 20:37:01 | 12 | 239 |
| [145816808185](https://github.com/jrp2014/convolver/actions/runs/47565654304/job/145816808185) | 2026-12-05 20:29:23 | 134 | 257 |
| [145815736168](https://github.com/jrp2014/convolver/actions/runs/47565312804/job/145815736168) | 2026-12-05 20:25:46 | 115 | 235 |
| [145811039044](https://github.com/jrp2014/convolver/actions/runs/47563813537/job/145811039044) | 2026-12-05 20:10:47 | 3 | 303 |
| [145801733525](https://github.com/jrp2014/convolver/actions/runs/47560879286/job/145801733525) | 2026-12-05 19:40:11 | 2 | 326 |
| [145774148288](https://github.com/jrp2014/convolver/actions/runs/47552140404/job/145774148288) | 2026-12-05 18:11:11 | 3 | 400 |
| [145758191223](https://github.com/jrp2014/convolver/actions/runs/47546669498/job/145758191223) | 2026-12-05 17:19:18 | 19 | 280 |
| [145756326150](https://github.com/jrp2014/convolver/actions/runs/47546279209/job/145756326150) | 2026-12-05 17:13:12 | 8 | 206 |
| [145751230490](https://github.com/jrp2014/convolver/actions/runs/47544841594/job/145751230490) | 2026-12-05 16:56:29 | 25 | 277 |
| [145629401533](https://github.com/jrp2014/convolver/actions/runs/47505600748/job/145629401533) | 2026-12-05 09:43:32 | 8 | 365 |
| [145628203172](https://github.com/jrp2014/convolver/actions/runs/47505198184/job/145628203172) | 2026-12-05 09:39:00 | 218 | 457 |
| [145491988308](https://github.com/jrp2014/convolver/actions/runs/47462674095/job/145491988308) | 2026-12-05 01:39:30 | 1 | 250 |
| [145460486230](https://github.com/jrp2014/convolver/actions/runs/47453301194/job/145460486230) | 2026-12-05 00:18:06 | 450 | 383 |
| [145448456964](https://github.com/jrp2014/convolver/actions/runs/47449499087/job/145448456964) | 2026-12-04 23:49:55 | 85 | 252 |
| [145438555840](https://github.com/jrp2014/convolver/actions/runs/47446849472/job/145438555840) | 2026-12-04 23:27:36 | 34 | 237 |
| [145385608811](https://github.com/jrp2014/convolver/actions/runs/47431400254/job/145385608811) | 2026-12-04 21:44:08 | 2 | 191 |
| [144951949556](https://github.com/jrp2014/convolver/actions/runs/47306776680/job/144951949556) | 2026-12-04 09:28:34 | 2 | 188 |
| [144740858795](https://github.com/jrp2014/convolver/actions/runs/47240307261/job/144740858795) | 2026-12-04 01:27:56 | 794 | 308 |
| [144693649179](https://github.com/jrp2014/convolver/actions/runs/47229754747/job/144693649179) | 2026-12-03 23:42:42 | 4 | 279 |
| [144645130681](https://github.com/jrp2014/convolver/actions/runs/47215677850/job/144645130681) | 2026-12-03 22:18:03 | 407 | 266 |
| [144643398089](https://github.com/jrp2014/convolver/actions/runs/47215261517/job/144643398089) | 2026-12-03 22:15:15 | 379 | 219 |
| [144616044975](https://github.com/jrp2014/convolver/actions/runs/47206584209/job/144616044975) | 2026-12-03 21:31:58 | 1053 | 187 |
| [144610139323](https://github.com/jrp2014/convolver/actions/runs/47205898865/job/144610139323) | 2026-12-03 21:22:46 | 154 | 332 |
| [144564478307](https://github.com/jrp2014/convolver/actions/runs/47193240265/job/144564478307) | 2026-12-03 20:11:55 | 46 | 187 |
| [144524975676](https://github.com/jrp2014/convolver/actions/runs/47182294168/job/144524975676) | 2026-12-03 19:12:26 | 45 | 323 |
