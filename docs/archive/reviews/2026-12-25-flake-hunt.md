<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CI's intermittent failures, 1 November to 25 December 2026 (TEST-12)

jrp asked on 25 December 2026 for the root cause of every intermittent CI
failure, found from CI's own records. This is what CI showed, at `c47fa82`
(1.4.83), and what became of each failure. The current rules are in
[intermittent failures](../../develop/ci.md#intermittent-failures).

## Method

- **Proof of a flake.** A job that failed on a commit and passed on the same
  commit, in a re-run or in another run of the same workflow, failed for a
  reason the change did not decide.
  [`ci_flakes.py`](../../../scripts/maintenance/README.md#intermittent-failures-in-ci)
  lists those pairs. Over 31,170 runs from 1 November to 25 December it
  found 59 jobs.
- **Failures nobody re-ran.** A survey of 286 failure episodes from 25
  November to 25 December, made for TEST-11's review, had called 50 of them
  flaky because the next passing commit seemed unrelated. Checked against
  the runs, 15 of those 50 had a pass on the same commit. Most of the rest
  failed on a branch whose next commit changed the code or test that
  failed, or failed on a step that does not run tests at all (a build
  warning, a missing file of the branch's own): fixes on the branch, not
  flakes. Those whose next commit changed nothing that the failure touched
  are kept below as likely flakes.
- **Already fixed?** For each flake, the commits after it were searched for
  a change that removed its cause, and the later runs for the same
  signature.

## Fixed before this hunt

Each was a flake in CI, and its signature has not come back since its fix
merged.

| Signature | Seen | Cause | Fix |
| --- | --- | --- | --- |
| `vst3.editor` counted recent filters another test had added (macOS and Win32) | 2 December | Tests shared one `recent-filters.txt` beside a shared log | CI-76, 2 December: a log folder, and so a list, for each test |
| `vst3.adapter` `estimate_waits` read an empty log on Windows | 6 December, 3 times | A control call returned before its line was written, when another thread had taken the queue | CI-87, 6 December |
| `lv2.adapter` `foreign_settings`: two renders parted | 30 November, 3 December | The estimate was searched for on its own thread, so the block where a render changed depended on the scheduler | PLUG-87, 8 December: the figure is found as the filter loads. 150 runs beside six busy loops passed here on 25 December |
| `fuzz_ir_file` timeout | 25 November, 16 December | The harness's write of the input to a disk file stalled on the runner | ROBUST-23, 18 December: the input is written to `/dev/shm` |
| `native.stream` `test_stop_controller`: a traceback from the server's thread | 21 December, 4 times | Ctrl-C could land while the control server's thread started | ROBUST-25, 21 December |
| `native.stream` hang at exit on loaded Macs | 22 December | The player waited for input that had already ended | ROBUST-26, 22 December |
| Ardour 9.0's tools aborted (`pure virtual method called`, `FATAL: exception not rethrown`) or crashed | 26 November to 19 December, at least 7 times with a pass on the same commit | Ardour 9.0's MIDI patch loader and exit | HOST-8, 19 December (`ARDOUR_NO_PATCHFILES=1`), and HOST-25, 22 December (Ardour 9.11) |
| `vst3.editor` on 32-bit Windows ended without a message | 22 December | A listener's thread destroyed while running | TEST-6, 23 December; the one later end, 0xc0000409, is TEST-7, open |
| apt: `packages.microsoft.com` answered 403 | 15 to 20 December, 9 times | A source outside Ubuntu stopped the whole index | CI-123, 21 December |
| Mac installer test: `pkgutil --volume` failed | 2 December | The test required an answer `pkgutil` does not always give | The test now reads it with `check=False` |
| Timeouts of `native.engine`, `native.engine_stress` and `versioning` at 120 s on Linux Debug | 26 November to 13 December, 7 times with a pass on the same commit | The heaviest tests' CPU time under sanitizers, beside each other | None since 13 December; TEST-11 (#811) and CI-127 (#814) shorten and spread them |

## Fixed in TEST-12

| Signature | Seen | Cause | Fix |
| --- | --- | --- | --- |
| Version source changes: `main has moved` or `remote rejected HEAD -> main` | 26 of its 27 failed runs, on 14 days from 22 November to 24 December (the 27th left no log) | Two merges seconds apart: the first merge's run found `main` already moved, or lost the push to the second merge. The second merge's run then versioned both, so only a red run was left | A run superseded by a newer merge now ends without a version and says so (`scripts/version_source.py`, `versioning_tests.py`) |
| `native.load_timing_harness`: `quick adapter: passed (hold passed, callbacks passed, 0 errors)` | 17 December, Intel Mac candidate | Not known: one check joined six conditions and the message named none of them | Each condition is checked apart, and a record out of order names its phase, callback and times |
| VSTHost x86 did not report a session within 45 seconds, and wrote no log | 23 December, v1.4.71's tag run | Not known: VSTHost started but never loaded Convolver, which a dialog could cause | The failure now lists VSTHost's visible windows, dialogs included, and whether the log exists; TEST-9 stays open for the next one |
| Signed Mac installer check: no `removed the tools` line in the tidy step's report | 15 December, v1.3.32's tag run ([job 152947461742](https://github.com/jrp2014/convolver/actions/runs/49575939339/job/152947461742)) | Suspected, not proven: the check had already found the account's tools removed, and the script writes that line straight after, so the line was most likely not yet in `/var/log/install.log`, which the system's logger writes, when the check read it | The check waits up to 10 seconds for the line (`tests/release/macos_installer.py`); not run here, as it needs a Mac |
| `native.stream`, `test_stop_controller`: `stream_player.py` still running 10 seconds after Ctrl-C | 26 December, macOS, on `main` at 2e3ec413 ([job 160618455697](https://github.com/jrp2014/convolver/actions/runs/51949113874/job/160618455697)), after the survey above | The system gives a signal sent to the process to any thread that does not block it; the test's SIGINT went to the controller's thread, so the main thread stayed waiting for `convolver-stream`. Shown here by sending the signal to that thread: the script then hangs, and sent to the main thread it ends in half a second | Ctrl-C is blocked in the controller's threads (`scripts/stream_player.py`); a test reads every thread's signal mask on Linux |
| `plugins.presets` stopped at CTest's 120 s limit with no output | 26 December, macOS, Ooura step, on `main` at f98f88a8 ([job 160654478454](https://github.com/jrp2014/convolver/actions/runs/51961118391/job/160654478454)); the first time in the 102 failed Native runs since 1 October | Not known: the test's output was still in its buffer, its evidence could not be downloaded here, and 200 runs under load did not repeat it | The test prints each section as it passes and, at 100 seconds, every thread's stack, so the next hang names its call |
| Windows x86 candidate: `OSError: [Errno 22] Invalid argument` creating `install-probe.exe` | 26 December, on `main` at 2e3ec413 ([job 160620461974](https://github.com/jrp2014/convolver/actions/runs/51949113843/job/160620461974)); no other in the 93 failed candidate runs since 1 November | Suspected, not proven: Windows refused a new name in a folder made a moment before, after the same copy of `moduleinfo-reader.exe` worked; something on the machine, probably its virus scanner, held it | The copy is retried for up to 7.5 seconds (`scripts/release/installers.py`) |
| LV2 job, newest lv2lint: `no download succeeded`, the own host `Not Found` and FreeBSD's copy refused for want of a checksum | 25 December, twice (one on `main`), found after the survey above; on 18 November with FreeBSD's copy unreachable | lv2lint's host has served no snapshot since at least 18 November, so every run depends on FreeBSD's checksum file on raw.githubusercontent.com; when it was not read, the error was dropped and the message said there was none | The file is read through GitHub's API when that address does not answer, and a failure names why it was not read (`scripts/release/resolve.py`) |

## Outside Convolver

| Signature | Seen | Cause | What to do |
| --- | --- | --- | --- |
| Intel Mac candidate: "The hosted runner lost communication with the server", no log | 25 and 26 November; 2, 3, 14, 18, 19 and 23 (twice) December | A stall of GitHub's `macos-26-intel` image during builds and tests, reported by other projects since April 2026 ([actions/runner-images#13882](https://github.com/actions/runner-images/issues/13882)); the job's successful build-and-test step takes 12 minutes (median, 23 at most) and the lost runs die in whichever step runs | Outside Convolver. jrp chose on 25 December to stay on the newest image and run such a job again, rather than move the Intel jobs to `macos-15-intel` as those projects did |
| `actions/upload-artifact`: `ENOTFOUND` or `ETIMEDOUT` | 29 and 30 November; 17, 19 and 22 December | GitHub's artifact service | Re-run |
| apt mirrors: 503, `Mirror sync in progress?`, 404 for a superseded package | 26 November to 16 December | Ubuntu's mirrors | The apt helper's retries and mirror switch already cover what they can |
| Signing: `security import failed`, notarytool gave no submission | 28 November, 9 December | The runner's keychain service, Apple's notary service | Re-run |
| Equalizer APO download: curl error 520 | 20 December | The upstream host | Re-run |
| Docker Hub 403 pulling `debian:12`; GitHub Pages "try again later"; lint's TLS handshake timeout | 20 November, 13 and 24 December | The services | Re-run |

## Still open

- **Ardour 9.11 crashes now and then as its tools start (TEST-13).**
  `ardour9-new_session` ended with signal 11 before Convolver was in the
  session twice on #777's branch (23 December), and `ardour9-lua` with
  signal 11 while reopening a session twice on 25 December: the LV2
  crossover at Latency 256 (`claude/project-thread-nm2b3a-build`) and the
  VST3 stereo session at Latency 1024 on `main` at 0350b6a; and
  `ardour9-new_session` again on `main` at e5b10280 and ce556f21 on 26
  December, after this survey. Each came
  straight after Ardour's "Falling back to Reasonable Synth for Midi
  Audition" warning: 3 of 444 Ardour jobs from 22 to 25 December before
  the one on `main`. The tool that loads no plug-in
  crashes the same way, so the fault is most likely Ardour's own. It did not
  come back in 4,052 reopenings (3,778 of the crossover at Latency 256) and
  1,845 session creations with Ardour 9.11 on Ubuntu 24.04, 4 to 32 at once,
  so no backtrace exists. Valgrind found no invalid read or write with
  Convolver in the stack; it found the reopening script releasing Ardour's
  track and plug-in after the session, as the script ended, and Ardour
  reading freed memory then (36 invalid reads in 6 runs; none once
  TEST-12 releases them first). That comes after the step that crashed,
  so it does not explain the crash.
- **TEST-7**, the 32-bit Windows window test's one 0xc0000409 end on 22
  December, keeps its item.
