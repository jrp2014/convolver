<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# CI

[Documentation index](../README.md) · [Tests](testing.md) · [Workflow](workflow.md#full-ci-runs)

For contributors whose CI run failed or ran something unexpected: what to
collect when a run fails, how intermittent failures are retried, and which
events and changes start which jobs. What each test establishes is in
[tests and their boundaries](testing.md) and
[plug-in tests](plugin-testing.md); the rules for marking a pull request
ready are in the [workflow guide](workflow.md#full-ci-runs).

**In short:**

- Collect the evidence a failed run leaves before retrying it, and retry a
  recognised intermittent failure once on the same commit.
- A job that passed on identical code shortly before is not run again, on a
  pull request or after the merge; nights and release tags run everything.
- A draft runs Lint and the Linux jobs. A ready portable pull request adds
  Apple silicon VST3 and, for FFT and convolution changes, the Audio Unit
  PFFFT suite. The scope rules below cover documentation, single-format
  changes and changes that need every platform.

Contents: [evidence from failed CI runs](#evidence-from-failed-ci-runs) ·
[intermittent failures](#intermittent-failures) ·
[CI triggers](#ci-triggers): [drafts](#drafts-and-later-pushes),
[identical code](#identical-code),
[portable code](#portable-code-on-a-ready-pull-request),
[documentation-only pull requests](#documentation-only-pull-requests),
[one plug-in format](#pull-requests-for-one-plug-in-format),
[candidates](#when-pull-requests-build-the-candidates),
[fuzz targets](#when-pull-requests-run-the-fuzz-targets),
[configurations](#which-configurations-run-which-tests),
[build targets](#build-targets-and-test-order),
[compiler cache](#compiler-cache),
[action versions and dependency caches](#action-versions-and-dependency-caches)

## Evidence from failed CI runs

When a test job fails, the native, VST3, LV2 and Audio Unit workflows keep an
artifact named `test-evidence-<job>-<index>-attempt-<n>` for 14 days (DIAG-1, jrp's review
of 24 October 2026), collected by
[`ci_evidence.py`](../../scripts/ci_evidence.py) from each build folder the job
made: CTest's full output (`Testing/Temporary/LastTest.log`, which holds every
test's output, including sanitizer reports and the failing operation
sequences of the [lifecycle tests](plugin-testing.md#lifecycle-sequences-plug-7)), the JUnit
report every `ctest` run writes (`--output-junit junit.xml`), the plug-in
tests' Convolver logs (`convolver-*tests.log`, with the `.old` file each
rotates to past 1 MiB), `CMakeCache.txt`, and `identity.txt` (commit, runner
image, compiler and build type). The candidate workflow keeps its own
`diagnostics-<platform>` artifact and the
[debugging symbols](releasing.md#debugging-symbols); the fuzz workflow keeps
its findings.

Advisory checks warn instead of failing, so their jobs pass. When the newest
pluginval pre-release reports problems (`vst3.pluginval` or the acceptance
test) or the LV2 tests fail against the newest upstream lilv, the same
collector runs with `--advisory` and the job keeps an artifact named
`advisory-evidence-<job>-…-attempt-<n>` for 14 days (the VST3 jobs keep a
folder for each pluginval run that reported problems; CI-8, from jrp's
review of 0.5.2). The job summary lists the
tests under "Advisory problem on attempt n". Failed downloads and builds in
those checks leave no test output; their step log is the evidence.

A test's Convolver log should be the file CTest names in the build folder
(`convolver-*tests.log`), written there from the start and never moved or
deleted, so a crash, a sanitizer abort or a timeout that kills the test
leaves it for the collector; a test that copied its log at exit would lose
it then (CI-27, from jrp's review of `f2dc691`). Each VST3 and Audio Unit
test, `release.stage` and `native.host.exit` have a folder of their own for it,
`test-logs/<test>/convolver-tests.log` in the folder of the build that adds
the test (`plugins/vst3/`, for example), set by `convolver_test_logs()` in
the top-level `CMakeLists.txt`, except that `vst3.lifecycle` and
`au.lifecycle` write no log file outside Windows
([lifecycle sequences](plugin-testing.md#lifecycle-sequences-plug-7), CI-82).
The folders are separate because the
plug-ins keep the recent filters beside the log `CONVOLVER_LOG` names: tests that shared a folder
shared that list, and `vst3.editor`, which counts it, failed when another
test added a filter meanwhile (`vst3.adapter` and `vst3.preset` load
lists) (CI-76). The Audio
Unit adapter and window tests, `vst3.adapter` and `vst3.sync` set `CONVOLVER_LOG` once,
only when run by hand without it, and read what each case added from an
offset (`LogSince` in `tests/plugins/test_log.hpp`) (CI-28). `au.log_evidence`
checks the adapter test's log after an abort and a kill, and
`tests/ci_evidence_tests.py` (in pre-commit) what the collector takes.

## Intermittent failures

A test that fails on one run and passes on the next has a cause, usually a
race or a time limit that a busy runner exceeds; find and fix it rather than
re-running until green. CI does not repeat failed tests automatically, as
that would hide real races like the Audio Unit's lost stop; the overnight
CI starts a job again only when it failed outside the project, never after
a failed step of the project's or a time limit
([overnight full CI](#overnight-full-ci)). For a
recognised flake, a failure signature that an open TODO item or an upstream
issue already names as unfixed, the failed job may be re-run once, on the
current commit; if the signature differs or the failure recurs, investigate
it instead ([full CI runs](workflow.md#full-ci-runs), rule 4). To find them,
list the jobs that failed and passed on the same commit
([`ci_flakes.py`](../../scripts/maintenance/README.md#intermittent-failures-in-ci));
a failure nobody ran again counts only once the same commit is seen to
pass, as a later commit may have fixed it. The causes found
so far, from CI-22's survey of 1 November 2026 onwards, each with its fix, are
archived: [to 6 November](../archive/reviews/2026-11-08-testing-guide-evidence.md#causes-of-intermittent-failures-found-to-6-november-2026)
and [to 25 December 2026](../archive/reviews/2026-12-25-flake-hunt.md) (TEST-12).
These still apply to new work:

- A Windows build that fails now and then with "The process cannot access
  the file because it is being used by another process" (exit 32) in
  vcpkg's app-local DLL step: an older vcpkg's metrics upload
  ([microsoft/vcpkg-tool#2163](https://github.com/microsoft/vcpkg-tool/issues/2163)).
  The Windows jobs set `VCPKG_DISABLE_METRICS=1`; do the same for local
  parallel builds. If the error comes back with metrics off, it has another
  cause.
- A test that changes an environment variable (`setenv`) while a plug-in's
  worker may read it (`getenv`) races: set such variables once, before any
  unit exists, as the Audio Unit tests do with `CONVOLVER_LOG`.
- A check that the reported value has arrived does not mean the plug-in's
  queued work has finished: the Audio Unit reports a Latency before every
  queued run is done. Before a step that depends on what runs next (a forced
  allocation failure, a count of notifications), wait for the queue to
  finish (`latency_settled()` in `tests/au/adapter_tests.cpp`).
- A forced allocation failure must land only in the code under test: the
  Audio Unit tests fail allocations only on the thread running the Latency
  work's locked part. A failure forced in AudioToolbox, which the work then
  calls and which allocates now and then, most likely ended `au.adapter`
  once with an uncaught `std::bad_alloc` (FFT-7).
- A test that starts a `std::thread` must join it however it leaves, a
  thrown failure included: destroying a running thread ends the program
  without a message (exit code 0xc0000409 on Windows). In a class, start it
  from a constructor that delegates to another, so that the destructor runs
  if the start throws, as `Heard` in `tests/vst3/editor_win_tests.cpp` does
  (TEST-6).
- A check that joins several conditions in one message cannot say which
  failed when it fails once on a busy runner: check each apart, and name
  the record that broke it (TEST-12, `native.load_timing_harness`).
- A Windows desktop has one keyboard focus, so a test that checks it must
  not run beside a program that opens a window: pluginval's took it from
  `vst3.editor` as a menu closed (TEST-34). Give both the CTest
  `RESOURCE_LOCK` named `keyboard_focus`, as `plugins/vst3/CMakeLists.txt`
  does. The Plot options step of `vst3.editor` names the active window's
  program when it finds the focus gone.
- Now and then macOS loses the last line that a package's preinstall or
  postinstall writes just before it ends: it never reaches
  `/var/log/install.log`, however long a check waits, and the installation
  is otherwise complete. On CI's Macs 1 of 1,169 small installations lost
  it. With macOS's reader (`package_script_service`) held back as the script
  ended, 8 of 525 scripts lost it, and none of 525 that then stayed for a
  second (31 December 2026). A script whose last line matters stays that
  long after it, as the tidy script does (REL-69).
- A Python script that must end on a signal cannot rely on it to wake a wait
  without a limit: Python acts on a signal only when its main thread runs
  again, and the signal can go to another thread or come just before the
  wait begins. Wait with a time limit, in a loop, as `wait_for()` in
  [`stream_player.py`](../../scripts/stream_player.py) does (TEST-12,
  TEST-30).
- The Intel Mac candidate's runner dies now and then with "The hosted
  runner lost communication with the server", leaving no log, in whichever
  step runs then: a stall of GitHub's `macos-26-intel` image that other
  projects report too
  ([actions/runner-images#13882](https://github.com/actions/runner-images/issues/13882)),
  not a step of Convolver's. Run the job again.
- On that image macOS's icon service did not answer (27 December 2026), so
  the first `NSAlert` of a test program without a bundle waited in
  `+[ISIconManager sharedInstance]` until CTest stopped it. `vst3.editor`
  registers an icon of its own under `NSImageNameApplicationIcon`; do the
  same in any other test that shows an alert.
- An Ardour job that ends with exit code -11 straight after "Falling back to
  Reasonable Synth for Midi Audition" is TEST-13. In `ardour9-new_session`
  it was a race of Ardour 9.11's that the test has avoided since 27 December
  2026 ([Ardour, headless](plugin-testing.md#ardour-headless)); in
  `ardour9-lua` its cause is not known. Add the backtrace in the log to
  TEST-13 before running the job again.
- A Windows runner can slow down for a while: on 27 December 2026, for about
  100 seconds, many tests, most of them ones that write files or start
  programs, took 3 to 34 times as long as in a passing run, while most
  others kept their times, and `versioning` met its time limit (TEST-29).
  What slowed the machine is not known. When a test times out, compare the
  other tests' times in the same job with a passing run before suspecting a
  hang.

To check that two renders hold the same audio, compare the sample data
exactly as stored and check the format, sample rate, channel count and frame count one
by one (`same_audio` in `tests/native/cli_tests.py`), and on failure report
the first differing sample and the largest difference. Compare file bytes,
or any other metadata, only where a requirement says what it must contain.

The package consumer tests that build a consumer do so with `--parallel 2`,
so CTest counts two CPUs for each (`PROCESSORS 2`) and runs fewer other
tests beside them. Those that only configure a consumer, which a missing
component's refusal stops, and the one that starts the installed tools run
one process and count one CPU (CI-73).

Every job but the few-second `scope` jobs has a time limit
(`timeout-minutes`): 10 to 30 minutes for most; 45 for the Audio Unit job,
which runs the selected Release, sanitizer and PFFFT builds in turn
(CI-51, CI-115), and for
the fuzz job, whose manual runs, lasting as long as asked, keep GitHub's 360
(CI-52), apart from the overnight run's 60-second campaigns; 60 for the native Windows job, the VST3 matrix (which has a
Windows leg), the VST3 sanitizer builds and the release candidates, whose
build-and-verify steps have 40; and 90 for the manual workload
measurements; 300 for the [overnight run](#overnight-full-ci), which waits
up to four and a half hours for the workflows it starts, and 5 for its
watchdog. That is a few
times the longest successful job of the 60 most recent runs (13 minutes, a
candidate). A process that CTest
cannot end then fails the job instead of holding a runner for GitHub's
default of six hours.

When a test job fails, its summary lists the failed tests (or that another
step failed) with the run attempt, and its evidence artifact's name ends in
`-attempt-<n>` ([evidence](#evidence-from-failed-ci-runs)). Most native,
VST3, LV2 and Audio Unit test jobs that pass on a re-run say so in their
summary and with a "Passed on retry" warning linking the earlier attempt
(`.github/actions/note-retry`); for the other jobs, GitHub's attempt number
is the sign. A pass on re-run means the cause is unresolved, not that there was none.

CTest lists a skipped test under "The following tests did not run"; that
is not a failure. `vst3.pluginval.acceptance` skips itself with pluginval 1
([pluginval](plugin-testing.md#pluginval)).

## CI triggers

The test workflows run for every pull request, for every push to `main` and
when started by hand; a pull request that changes only documentation skips
their builds and tests ([below](#documentation-only-pull-requests)). The
candidate workflow runs for a pull request only when it changes what the
packages are built from or hold
([below](#when-pull-requests-build-the-candidates)), and the fuzz workflow
only when it changes what the fuzz targets are built from
([below](#when-pull-requests-run-the-fuzz-targets)). The workload
measurement workflow runs only when started by hand, as on each preview's
tag for [the everyday budget](fft-measurements.md#the-everyday-budget)
([supported workloads](fft-measurements.md#supported-workloads)). Its
`peaks` option compares the two PERF-68 schedules on the
[hosted runners](fft-measurements.md#callback-peaks).
Windows ARM64 runs PFFFT with native MSVC and ClangCL in separate
jobs. Each checks the same FFT, engine and stress tests before timing.
After code changed on `main`, the overnight workflow runs every building workflow
in full on it each night, and its watchdog checks that it did
([below](#overnight-full-ci)). A commit pushed to a branch that has a pull request runs
once, as part of that pull request; a branch without one gets no automatic
run, so open the draft pull request early ([workflow](workflow.md#before-you-start))
or use Actions, then "Run workflow" on the branch. A draft pull request runs
Lint and the Linux jobs only, and a later push runs only what changed since
the last full run that passed
([drafts and later pushes](#drafts-and-later-pushes)). A ready pull request
that changes only portable code adds one Mac, or two for FFT and convolution
([below](#portable-code-on-a-ready-pull-request)). A new commit on a pull request
cancels the runs still going for the commit it replaces. Runs on `main` and
manual runs are never cancelled this way. Re-run only the latest commit's runs:
re-running an older commit's run cancels the current one.

This keeps the queue short. On the owner's Free plan GitHub runs at most 20
jobs at once across the account's repositories, and only 5 on macOS (the
Pro plan keeps the same five-macOS limit), and one
commit starts 28 jobs, 6 of them on macOS (27 October 2026). So more macOS
jobs do not shorten the wait, and the native macOS job's FFT backends stay in
one job: splitting them (CI-11, not done) would only make the candidates queue
longer. For the same reason the Audio Unit workflow runs its Release, ASan and
UBSan, and ThreadSanitizer builds in one job (CI-51), so a pull request that
runs every platform takes three macOS runners, or five with the candidates,
instead of five or seven. A change to one plug-in format takes one Mac
at most. Portable changes take one or two (CI-84, CI-115).
When the same commit also ran for the branch push, and older
commits kept running, jobs on 22 October 2026 waited a median of 10 minutes for
a macOS runner (up to an hour) while taking about 3 minutes to run.

### Drafts and later pushes

Two rules keep a pull request from rebuilding everything for every push
(jrp, 21 November 2026; measured on that day's pull requests, where 13 of 60
follow-up pushes changed only prose or hand-run scripts and 9 merged `main`,
yet each ran every workflow the pull request needed).

**A draft runs Lint and the Linux jobs** (CI-54). Each gated workflow's
`scope` job answers `full=false` for a draft: the macOS and Windows jobs are
gated on `full`, the matrices that mix platforms (the native `unix` job, the
`vst3` job and the candidates) are listed in the `scope` job and keep only
their Linux entries, and the complete-candidate `collect` job and the Audio
Unit workflow are skipped. Marking the pull request ready
(`ready_for_review`) runs every platform. To see macOS or Windows sooner,
start the workflows by hand on the branch (Actions, then "Run workflow", or
`gh workflow run vst3.yml --ref BRANCH`): a manual run tests the branch head
on every platform.

When a build is due, the VST3 workflow prepares the SDK lock and the
candidate workflow checks the release contracts and prepares the source
archive in their respective `scope` jobs (TEST-11). This saves a separate
Linux runner wait in each workflow. Builds still depend on successful
preparation and use the same artifact across platforms.

**A later push carries a passed result forward** (CI-53). Each gated
workflow looks up its own newest run on the same branch that passed and ran
in full, which its `scope` job marks with the step "Full run: later pushes
compare with this commit", and lists the files changed between that run's
commit and this one ([`ci_scope.py`](../../scripts/ci_scope.py),
`carried_from()`). On a pull request, when none of those files needs the
workflow (by the same rules as below), its jobs are skipped, and the
`scope` job's log and summary name the run whose result stands. A page
whose first-use commands a test runs counts as code here only when those
commands differ between now and the commits whose results stand, or cannot
be read there (CI-96: two merges of prose in `README.md` reran every
workflow on `main` before). A guide in `docs/use/` changed since then needs the candidates when
its marked commands or images differ between now and the commits whose
results stand (that run's commit, and on a pull request the `main` commit
it was merged into), read from GitHub because CI checks out only the last
two commits; when those texts cannot be read, the candidates run (CI-69).
Comparing with the commit before this one instead let a result carry past
a commit that removed an image. On `main`, any change other than
documentation runs every workflow in full, so every merge that changes code or tests gets the full
post-merge run, but for the candidates and for a workflow that already
passed in full on [identical code](#identical-code); a merge of documentation alone (packaged pages included,
unless the candidates need them) runs Lint. The candidates run on `main`
only when a pull request with the files changed since their last full run
on `main` would build them ([below](#when-pull-requests-build-the-candidates), CI-101). The version bot's `VERSION`
commit after each merge starts no run, so it is left out of that
comparison; the runs started by hand on a release's tag test it. Nothing is carried, and the
workflow runs as before, when no such run exists (a draft's runs do not
count, nor do runs before CI-53), when the workflow failed on the branch
after that run's jobs passed, in a newer run or a retry of an older one (jrp,
23 November 2026: CI fetches tools and SDKs as it runs, so a failure can be
real although no file changed; the next full pass ends it), when that run
[reused](#identical-code) a job that has failed on its code since, when the
earlier commit is not an
ancestor (a rebase), when 300 or more files changed, when the lookup fails,
for a re-run (attempt 2 or later) and for scheduled and manual runs. The
lookup compares with one of the workflow's newest 10 runs on the branch, so
after ten runs in a row that skipped, the next one runs in full. It looks for
failures among all the branch's runs of the last 31 days, as GitHub lets a
person run a run again for 30.

A pull request run tests the branch merged into `main` as it was then (jrp,
23 November 2026, after a docs-only push carried a result tested against an
earlier `main`). A full pull request run records the `main` commit it was
merged into as a notice titled "CI-53 base" on its `scope` job. When `main`
has moved since, a later run also counts as changed every file that landed
on `main` between that commit and the first parent of its own merge, except
the version bot's `VERSION`; so a shared header merged to `main` runs the
workflows, and a page of documentation does not. When the earlier run
recorded no `main` commit, or `main`'s changes cannot be listed (rewritten,
or 300 files or more), nothing is carried. Merging `main` into the branch
changes its code, so it runs again. Each `scope` job makes few API
calls with the run's token (lists of runs, the jobs of those that matter,
their notices, two comparisons, and the
earlier text of any changed guide or first-use page). Every release and
preview also passes every workflow started by hand on its tag
([publishing](releasing.md#publishing-an-unsigned-preview)).

### Identical code

A job that passed on exactly the same code in the last 24 hours is not run
again (CI-147). Two cases repeated most of them:

| Case | What is reused |
| --- | --- |
| A merge whose pull request passed a workflow in full on the code that is now on `main` | The whole workflow: `main` skips it |
| A draft whose Linux jobs passed is marked ready, or the same code is pushed again | The jobs that passed, one by one; the rest run |

**What counts as the same code.** Each pull request or `main` run that
builds, or completes a full pass from reused jobs, leaves a small artifact
for 30 days, named `tested-WORKFLOW-DIGEST`.
The digest covers every file the run checked out, so for a pull request it
covers the branch merged into `main` as it was then. It leaves out
documentation that no build test reads, and `VERSION`, which the version bot
changes after each merge, unless the commit itself changes it. The candidates package that
documentation, so theirs covers it. One changed byte anywhere else, or
another `main` under the pull request, gives another digest, and the jobs
run.

**Which result counts.** A job's newest verdict on that code, by when the job
ended, in any run and any attempt of it. So a failed retry of an older run
stops the reuse, and a later pass allows it again. The 24 hours run from when
the job itself ended, also when a run in between reused it. A whole workflow
is reused only when one run passed in full and the newest verdict of every
job, those it reused included, is still such a pass. A job stopped at its
time limit failed; one that a newer push cancelled has no verdict.

**What still runs in full.**

- The overnight full CI, the Monday runs, and every run started by hand, a
  release tag's included. They never look for an earlier result.
- On `main`, a workflow that its pull request ran only in part, such as a
  [portable change](#portable-code-on-a-ready-pull-request) that left
  Windows and most Mac jobs out. Its Linux jobs run again too, because only
  `main` saves the [compiler cache](#compiler-cache) that pull requests
  build from.
- On `main`, a workflow with a job whose newest verdict on that code is a
  failure. A pull request repeats only the jobs without a standing pass.
- On `main`, a workflow that failed there, at night included, until some run
  whose every job ended after that failure has passed. Whichever run was
  started first, each job counts as its newest attempt left it, and a merge
  that skipped its jobs does not count. A retry of any run of the last 30
  days is seen. The same holds for a merge of documentation, which [carries a
  result](#drafts-and-later-pushes): the first one after a failed night runs
  the workflow.
- A workflow with a run of the same code, or any run on `main`, that someone
  has started again and that has not finished.
- A run that someone re-runs, and any run whose look-up fails or cannot see
  every run of that code.
- The Audio Unit workflow on `main` when the pull request left out the
  PFFFT suite, which `main` always runs.

On a pull request, the jobs reused one by one are those in `RERUN_SKIPS` in
[`ci_scope.py`](../../scripts/ci_scope.py): the native matrix, the VST3 and
LV2 jobs and the fuzz targets. The Audio Unit job, whose steps depend on the
scope, and the candidates, whose jobs pass files to one another, are reused
only as whole workflows.

**What a merge that skips loses.** The advisory checks that pull requests
leave out (the pluginval pre-release and the newest upstream lilv) wait for
the night, and that merge does not refresh the compiler cache.

**How to see it.** The `scope` job's summary names each job it left out and
the run that passed, and it leaves a notice titled "CI-147 reused". A commit
whose result is reused this way counts as a full pass for
[later pushes](#drafts-and-later-pushes).

Replayed on the runs of 26 December 2026 to 1 January 2027, the rules would
have skipped about 5,000 of 70,000 runner-minutes: 3,400 on `main`, 1,000 of
them on macOS, and 1,600 on pull requests.

### Portable code on a ready pull request

A ready pull request that changes only portable code runs the Linux jobs
and the Apple silicon VST3 job with the `AUTO` backend (CI-84,
jrp, 6 December 2026: "a local pass gives you most of what running on
different platforms will, as we are largely relying on SDKs"). That job
builds the core with Accelerate and loads the plug-in in the validator,
which a second Linux run cannot. The native macOS and Windows jobs, the
Windows VST3 jobs and the full Audio Unit workflow run on `main` after the merge
([later pushes](#drafts-and-later-pushes)) and on each release's tag, so a
break only one of those platforms shows is found on `main` and fixed
forward. The pull request records its local sanitizer run instead
([full CI runs](workflow.md#full-ci-runs)).

CI-115 adds the [Audio Unit Release PFFFT suite](plugin-testing.md#plug-in-format-tests)
on a second Mac for changes to the engine, FFT backends, partitioning,
kernels, gain calculations and processing, the build files that select or
fetch the backend, and the tests that suite builds: the PLUG-2 harness, the
oracle it compares with and the AU tests named there. Native tests alone do
not select it, as the suite does not build them (CI-122). The file lists
are `AU_PFFFT` and `AU_PFFFT_PREFIXES` in `scripts/ci_scope.py`. Keep them current when
moving this code. Changes to the AU workflow or the scope script also
exercise the rule. A missing or empty diff selects PFFFT as a precaution.

For a portable change that second Mac runs only the PFFFT suite. The
regular AU builds, validators and sanitizer runs keep their existing
scope. If they already run, the PFFFT suite follows on the same runner.
A window-only change skips PFFFT. Drafts still skip Mac jobs. See the
Audio Unit scope summary for the decision on a particular push.

Portable code here is `PORTABLE` in [`ci_scope.py`](../../scripts/ci_scope.py):
`portable/`, `include/`, `tests/native/`, `tests/plugins/`, the VST3 and LV2
adapters and their tests, and `tests/fuzz/`, with documentation, the record
checks, the hand-run scripts, the version helper and the Ardour test beside
them. These still run every platform, as before:

- a file one platform alone builds or runs: `PLATFORM_FILES` (the
  AudioToolbox reader and its tests, the Accelerate backend, the Windows
  and macOS windows, the Windows window's tests and the test host only the
  window tests include), and any file ending
  `.mm`, `.m`, `.ps1`, `.bat`, `.cmd`, `.rc`, `.manifest`, `.plist`, `.in`,
  `.map` or `.def`, such as the 32-bit VSTHost probe script;
- the Audio Unit and the shared macOS window, which only macOS builds;
- the build configuration (any `CMakeLists.txt` or `.cmake` file), the
  toolchain and CI (`.github/`, `scripts/ci_scope.py` and the scripts not
  named above),
  shipped dependencies, the files kept from releases, and anything that
  builds the candidates.

The scope job answers `full=false` for such a pull request, and the
matrices listed in it keep their Linux entries and those marked `"ready"`;
only the VST3 workflow's Apple silicon entry is, and
`tests/ci_scope_tests.py` checks that. Such a run proves nothing for later
pushes ([CI-53](#drafts-and-later-pushes)): only a run on every platform
does, so the LV2 and fuzz workflows, which run in full on Linux, run again
on a later push instead of carrying their result forward. To see the other
platforms before merging, start the workflows by hand on the branch.

The scope is decided file by file, so it cannot see a change inside a
platform branch of a portable file, such as the Windows path handling under
`#ifdef _WIN32` in `portable/utf8.hpp` or an `_MSC_VER` branch in the
kernels. Such a change is platform-specific all the same: before marking the
pull request ready, start that platform's workflows by hand on the branch
and link the runs in the pull request
([full CI runs](workflow.md#full-ci-runs)).

In its first three weeks the scope saved about 36 macOS runner-minutes on
each portable pull request, and none of the 47 merged brought a macOS or
Windows fault to `main`
([CI-85's count](../archive/reviews/2026-12-28-ci-85-portable-scope.md)).

### Documentation-only pull requests

A pull request that changes only documentation runs Lint, which has every
documentation check: Markdown, links and anchors, the repository rules, the
plug-in identity check and a strict build of the
[user-guide website](documentation.md#the-user-guide-website),
which the `User-guide website` workflow publishes from `main`. The workflows that build or package start with a short
`scope` job on Linux, which runs [`ci_scope.py`](../../scripts/ci_scope.py) on
the files the pull request changes; their other jobs then show as skipped.
Manual and scheduled runs always run everything; pushes to `main` run
everything unless only documentation changed since the last full run or the
code [already passed in full](#identical-code), and
the candidates only when the pull request rules would build them
([above](#drafts-and-later-pushes)).
The `scope` jobs add six short Linux jobs to every commit (a full run was 18
jobs before them); a documentation-only commit starts 7, none on macOS, and one
that changes a packaged page that builds the candidates starts 13, two of them
on macOS.

Documentation here means Markdown files anywhere and everything under `docs/`,
except:

- pages the build's tests read, which run everything: the archived website
  with its two records in `docs/review-2026-10/` (`documentation`), and the
  top-level `README.md`, `examples/first-use/README.md` and
  `docs/use/first-filter.md` when a command marked
  `<!-- first-use-example -->` changes (`examples.first_use` runs those
  commands; CI-35). Other edits to those three pages count as the
  documentation or packaged page each otherwise is;
- Markdown under `tests/upgrade/`, which `upgrade.cli`, `vst3.upgrade`,
  `lv2.upgrade` and the Audio Unit state check read: the version folders
  hash their files, Markdown included (COMPAT-1). It counts with the rest of
  that folder, which runs the native, VST3, LV2 and Audio Unit workflows
  ([below](#pull-requests-for-one-plug-in-format));
- pages copied into the preview packages, which also run the
  [candidate workflow](testing.md#plug-in-candidate-checks): everything under `docs/use/`,
  `examples/plugin-presets/README.md` and the Ooura `README.md` (PFFFT's
  `NOTICE.txt` is shipped too, and any change under `portable/third_party/`
  builds the candidates). A page in
  `docs/use/` runs it only when the change alters a command marked
  `<!-- executable-example -->` or `<!-- refused-example -->` (with a refused
  example's quoted message), adds or removes such a marker, or changes which
  image files the page shows: the candidates run those commands from a
  package and check where its images come from (CI-81). An image file
  that another guide already shows, such as the VST logo, counts as
  unchanged: the packages hold it and the candidates check it there, so a
  new page builds them only for a marked command or an image of its own
  (CI-84). A page that is new, removed or unreadable runs it when any
  version has a marked command or such an image. The scope check reads
  other guides only when it needs to decide whether a changed image
  already appears elsewhere (CI-124). Other edits to a guide,
  even beside its commands and images, are left to Lint
  ([below](#when-pull-requests-build-the-candidates)).

When a test starts reading another page, or the packages gain one, add it to
the lists in `ci_scope.py`. `tests/ci_scope_tests.py` (in pre-commit) checks the
lists against the test and packaging sources and checks that every workflow
run for pull requests, other than Lint, either starts with the `scope` job or
filters its own paths, and that no job in them overrides a skip with
`always()` or `cancelled()` unless it also asks for the success of every job
it needs besides `scope`. That is how a job gets past a skipped job further
up its chain, as the Windows package job gets past `check-signed` in an
unsigned release run. A job that needs `scope` runs on exactly its
gate; only the advisory jobs the test lists, now the upstream lilv check,
also leave out pull requests, so a required job cannot skip them unnoticed
(CI-49).

No status check is required on `main` at present. If one is made required,
require a job that always reports: a skipped matrix job shows under its
unexpanded name, so a required `ubuntu-latest / clang++ / Debug` would wait
forever on a documentation-only pull request.

### Pull requests for one plug-in format

A pull request that changes only one format's own files, apart from
documentation, runs Lint and that format's workflows; the `scope` job of every
other workflow skips it (CI-13). A change to one workflow file alone runs that
workflow. Anything else in the same pull request runs every workflow, apart
from the [candidates](#when-pull-requests-build-the-candidates) and the
[fuzz targets](#when-pull-requests-run-the-fuzz-targets), which have lists
of their own.

| Files changed | Workflows that build and test |
| --- | --- |
| `plugins/vst3/`, `tests/vst3/` | VST3, and the candidates for the files listed [below](#when-pull-requests-build-the-candidates) |
| `plugins/au/`, `tests/au/` | Audio Unit, and the candidates for the files listed [below](#when-pull-requests-build-the-candidates) |
| `plugins/lv2/`, `tests/lv2/` | LV2 (not its [Jalv and Carla job](plugin-testing.md#jalv-headless), which a pull request never runs) |
| The headless Jalv and Carla tests and their shared JACK player (`HOST_CHECKS`, HOST-23) | none: Lint's pre-commit runs their host-free tests; start the LV2 or VST3 workflow by hand on the branch to run them |
| `plugins/editor/mac/` (the macOS window, CI-26) | VST3, Audio Unit and the candidates: only those builds compile it, and their `editor_tests.mm` test it |
| `plugins/window/`, `tests/window/` (the Linux window, VST3-13) | VST3, whose Linux window job builds and tests it with the newest Qt 6 and GTK 4, and the candidates, since the Linux package carries its two programs and the Linux candidate builds and tests them with Ubuntu 22.04's. A ready pull request that changes only these runs the Linux jobs, the Linux candidate among them, and the entries marked `ready`, its build file included |
| `scripts/release/`, `tests/release/`, `packaging/`, apart from the files other workflows use (CI-34) | the [candidates](testing.md#plug-in-candidate-checks) |
| `tests/upgrade/`, the [files kept from releases](../../tests/upgrade/README.md) and their checks (CI-42) | native, VST3, LV2 and Audio Unit, whose `upgrade.cli`, `vst3.upgrade`, `lv2.upgrade` and Audio Unit state check read them |
| `tests/plugins/ardour_*` and `.github/actions/ardour/`, the [headless Ardour test](plugin-testing.md#ardour-headless) and its build of the newest Ardour (HOST-9, HOST-25) | VST3 and LV2, the only workflows that run it (`ARDOUR_WORKFLOWS`); the fixtures it imports count as shared |
| `scripts/reaper_check.py`, its ReaScripts and Selene settings in `scripts/reaper/`, and its tests, the [REAPER check](host-testing.md#reaper-from-one-command) jrp runs by hand (HOST-11) | none: Lint's pre-commit runs `tests/reaper_check_tests.py` (`MANUAL`) |
| `scripts/mac_smoke.sh` and `tests/mac_smoke_tests.py`, the [release smoke test](host-testing.md#smoke-test-for-a-release) jrp runs by hand (HOST-15) | none: Lint's pre-commit runs `tests/mac_smoke_tests.py` (`MANUAL`). The candidates' `smoke-rehearsal` job runs the script itself each night and when started by hand with `rehearse_smoke` ([rehearsal](host-testing.md#rehearsal-on-a-ci-mac)) |
| `scripts/smoke_trial.sh`, `scripts/smoke/`, `scripts/reaper/serve.lua`, `tests/smoke/` and `tests/smoke_trial_tests.py`, the [trial of an unattended smoke test](host-testing.md#trial-of-an-unattended-run) jrp runs once, the scripts that answer the release smoke test's questions in REAPER and work Convolver's window in a host of their own, the window's text kept from the last release, the smoke test's rehearsal on a CI Mac and the [Linux and Windows packages' upgrade in REAPER](host-testing.md#the-linux-and-windows-packages-in-reaper) (HOST-31) | none: Lint's pre-commit runs `tests/smoke_trial_tests.py` (`MANUAL`); the rehearsal runs them on a Mac each night and when started by hand, as in the row above, and the candidates' `package-in-reaper` jobs play the Linux and Windows packages only in a run started by hand with `rehearse_smoke` set to `reaper`, not at night |
| `scripts/maintenance/`, the [maintenance scripts](../../scripts/maintenance/README.md) jrp runs by hand, and `tests/maintenance_tests.py` (CI-56, CI-57) | none: Lint's pre-commit runs `tests/maintenance_tests.py` (`MANUAL`) |
| `scripts/maintenance/host_doctor.py`, the [host doctor](../../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test) jrp runs before a host test, and `tests/host_doctor_tests.py` (HOST-14) | none: Lint's pre-commit runs `tests/host_doctor_tests.py`, and `tests/maintenance_tests.py` too for a change under `scripts/maintenance/` (`MANUAL`) |
| `scripts/maintenance/signing_secrets.py`, the [signing secrets](../../scripts/maintenance/README.md#the-macos-signing-secrets) script jrp runs on his Mac, and `tests/signing_secrets_tests.py` (REL-25) | none: Lint's pre-commit runs `tests/signing_secrets_tests.py` (also when `scripts/release/macos_signing.py` changes, whose secret names it shares), and `tests/maintenance_tests.py` (`MANUAL`) |
| `scripts/check_repository.py`, `scripts/check_doc_links.py`, `scripts/fold_changes.py` and their tests, the record checks and the [change fragment](workflow.md#change-fragments) folder (DOC-20), and the Selene settings for the Ardour scripts, `tests/plugins/ardour.yml` and `tests/plugins/selene.toml` (CI-93) | none: only Lint runs them (`RECORD_CHECKS`), through pre-commit, its large-file step (CI-58) and its [open TODO ID check](workflow.md#automated-checks) (CI-121) |
| `scripts/version_source.py` and `tests/versioning_tests.py`, the [version helper](versioning.md) (DOC-20) | native, whose CTest entry `versioning` runs the tests (`VERSIONING`); pre-commit and the version workflow on `main` run them too |
| `.github/workflows/NAME.yml` | that workflow |

The shared parts are not a format's files: the PLUG-2 harness in
`tests/plugins/`, `plugins/identities.json` (Lint checks the identities on
every pull request) and `tests/vst3/fft_symbols.py`, which the LV2 tests run
too. `tests/ci_scope_tests.py` keeps the map honest: outside a format's
folders and its workflow, only the files it lists, each with its reason, may
name that format's files or its `CONVOLVER_BUILD_` option, and CI may use no
CMake preset but `core-only`. When another build starts using a format's file,
add the file to `SHARED` in `ci_scope.py` or the workflow to
`FORMAT_WORKFLOWS`.

The candidates build and package the VST3 plug-in and the Audio Unit, but a
pull request that changes only their code does not build them unless one of
the files [below](#when-pull-requests-build-the-candidates) changes too.
Release files that other workflows use count as code: `resolve.py`,
`sources.py`, `upstream.py` and `contract.py` in `scripts/release/`, with
which the format workflows fetch their SDKs and tools, `release-policy.json`
and the VST trademark wording that the VST3 build reads. Only the files
`tests/ci_scope_tests.py` lists, each with its reason, may name another
release file, so a new use outside the candidates fails pre-commit; add that
file to `RELEASE_SHARED` in `ci_scope.py`.

The files kept from releases are read only by `upgrade.cli`, registered
wherever the CLI is built, `vst3.upgrade`, registered by the VST3 build,
`lv2.upgrade`, registered by the LV2 build with tests, which the LV2
workflow's sanitizer job runs, and the Audio Unit workflow's Release job,
whose [AVAudioEngine step](plugin-testing.md#avaudioengine-render) restores the Audio Unit state.
`tests/ci_scope_tests.py` lists, each with its reason, the only files
outside `tests/upgrade/` that may name them, and checks that those three
are the only CTest entries that run the checker; when another build starts
reading them, add its workflow to `UPGRADE_WORKFLOWS`
in `ci_scope.py`.

### When pull requests build the candidates

The candidate workflow is the longest: the 13 pull-request runs that built it
on 8 November 2026 took 8 to 24 minutes (median 13; the tag run 42437291088
took 24), with 12 more cancelled by a newer commit, and its two macOS builds hold two of the account's five
macOS runners. So a pull request builds the candidates only when it changes
what they are built from or hold (CI-34, approved by jrp on 8 November 2026):

- release files: `scripts/release/`, `tests/release/`, `packaging/` and the
  candidate workflow itself, apart from what only publishing reads (CI-62):
  the release evidence in `packaging/evidence/`, and
  `scripts/release/prepare_release.py` and `evidence.py` and their tests,
  which `candidate.py` never reads. A change to the evidence or the script runs
  lint and the publish workflow's dry run only, and one to the script's
  tests alone runs lint only, whose pre-commit runs them;
- packaged pages ([above](#documentation-only-pull-requests); a guide in
  `docs/use/` only when its marked commands or image files change, as jrp
  chose on 8 November 2026 and narrowed on 5 December 2026) and the rest of the
  package: `examples/`, `COPYING`, the bundles' `Info.plist.in` and
  notices, `plugins/identities.json`, `tests/plugins/fixtures.py` (it writes
  the packaged examples' audio) and `.gitattributes` (the source archive is
  written with `git archive`);
- files only the candidates' checks run or compile: `scripts/trademarks.py`,
  `tests/au/bundle_tests.py` and `tests/vst3/package_probe.cpp`, and the
  Windows installers' `moduleinfo.json` reader,
  `plugins/vst3/moduleinfo_reader.cpp`, with the fixture
  `tests/vst3/moduleinfo_fixture.py` that `windows_installer.py` seeds
  copies with (REL-31; the VST3 workflow tests both too), and their check
  for files in use, `plugins/vst3/install_probe.cpp` (REL-55);
- the macOS window, `plugins/editor/`;
- the build configuration: the top-level `CMakeLists.txt`, `cmake/`, the
  VST3, Audio Unit and LV2 `CMakeLists.txt`, the LV2 bundle's
  `generate_ttl.py` and `VERSION`;
- shipped dependencies: `portable/third_party/`, and `release-policy.json`,
  which names every other one.

Markdown in these folders is still documentation and builds nothing, apart
from the packaged pages. The list is `CANDIDATES` and `RELEASE`, less
`PUBLISH_ONLY`, in `ci_scope.py`, and the scope job prints which kind each changed file is.
`tests/ci_scope_tests.py` checks that it covers every source file that only a
`CONVOLVER_PACKAGE_PLUGINS` build reads and every repository file the release
scripts name.

The scope job reads both sides of the merge for a guide: the page as merged
and as it was on the base branch (`git show HEAD^1:PAGE`), so removing a
page's last marked command, or deleting a marked page, still builds the
candidates. A page that exists but cannot be read as UTF-8 on either side
counts as marked. Only `docs/use/*.md` are guides; Markdown in a subfolder
builds the candidates whatever it holds.

Any other change, ordinary code included, can still break a package, so the
[overnight full CI](#overnight-full-ci) builds the candidates on `main` each
night that code changed, and they build each Monday, on a release's tag and
when started by hand. After a merge, `main` builds them by the same rules as
a pull request, counting every file changed since their last full run after
a merge, so a file they need is never passed over (CI-101, jrp,
19 December 2026). In the week of 13 to 19 December 2026, 29 of the 49
post-merge candidate runs were for merges that changed nothing they are
built from; with the failed runs that would still have made the next merge
build them, about 27 would have been skipped, about 1,380 runner-minutes,
650 of them on macOS. When code changed since that run, a skipped run's
`scope` job says so and that the night builds them; to build them sooner,
start the workflow by hand on `main`. The nights' runs do not count here:
a night whose candidates failed does not make the next merge build them,
and its [incident](#overnight-full-ci) reports the failure. When a pull request needs them anyway (before jrp tests it
in a host, or when a change might affect what is packaged in a way the list
misses), start "Plug-in distribution candidates" by hand on its branch:
Actions, then "Run workflow", or
`gh workflow run release.yml --ref BRANCH`. That run is not shown among the
pull request's checks; link it in the pull request. A pull request whose
changed files cannot be listed still builds everything.

A manual run on a `vX.Y.Z` tag also runs the `responsiveness` job, which
qualifies the release's loading responsiveness on a hosted Mac from the
candidate's own source (REL-44,
[responsiveness qualification](releasing.md#the-ci-job)); tick
**responsiveness** (`-f responsiveness=true`) to run it on a branch. It
holds a third macOS runner while it runs, and its failure does not
fail the run.

### When pull requests run the fuzz targets

The fuzz workflow builds six libFuzzer targets and runs each for 60
seconds, about 4 minutes on one Linux runner. Many code pull requests change
nothing the targets read (about a third of the runs measured below, before
ROBUST-18 added the host code the preset reader brings in, so fewer now), so a
pull request runs them only when it changes what they are built from (CI-34,
chosen by jrp on 18 November 2026):

- the harnesses, seeds and regression inputs in `tests/fuzz/`, and the
  files the workflow runs: `fuzz_campaigns.sh`, `ci_scope.py` and the
  `use-every-cpu` action;
- the sources compiled into the targets: the configuration and list parsers
  (`config.cpp`, `config_parse.cpp`), the audio reader (`sound_files.cpp`,
  `io.cpp`), the state decoder (`state.cpp`) and the headers they include,
  among them `convolver/host.hpp`, the engine, kernels and FFTW backend,
  which the state decoder's call to `validate_configuration()` brings in, and
  the `.vstpreset` reader (`presets.cpp`, with the plug-in identities it
  includes and the host code its object file brings in: `host.cpp`,
  `host_log.cpp`, `host_report_text.cpp`, `host_processor.cpp` and the figure cache),
  which the filter changes' harness (ROBUST-1) drives directly;
- the build configuration: the top-level `CMakeLists.txt` and `cmake/`;
- the fuzz workflow itself.

The list is `FUZZED` in `ci_scope.py`. Every run of the workflow checks it
against the targets themselves: `llvm-dwarfdump --show-sources` lists every
file compiled into them, and `ci_scope.py --fuzz-sources` fails if a
repository file among them is missing from `FUZZED`, if a file the build
wrote (a generated header, made from files `FUZZED` may not name) is among
them without its name in `FUZZED_GENERATED`, or if any of the six harnesses
is missing from the list. A new dependency has to be added in a file already
compiled in, so the pull request that adds it runs the workflow and fails
there. `tests/ci_scope_tests.py` (in pre-commit)
checks that every entry exists and that the listed sources include no
unlisted header.

| Event | Fuzz targets | Seconds per target |
| --- | --- | --- |
| Pull request that changes a file in `FUZZED` or `fuzz.yml` | Run | 60 |
| Other pull request | Skipped; the `scope` job says why | — |
| Pull request whose changed files cannot be listed, or that changes nothing | Run | 60 |
| Pull request or push to `main` whose [identical code](#identical-code) passed in the last day | Skipped; the `scope` job names that run | — |
| Later push to a pull request, when nothing it needs changed since the last full run that passed | Skipped; the `scope` job names that run ([CI-53](#drafts-and-later-pushes)) | — |
| Push to `main` that changes anything but documentation since the last full run | Run | 60 |
| Each Monday at 06:23 UTC | Run | 600 |
| [Overnight full CI](#overnight-full-ci), after code changed on `main` | Run, and the [overnight campaigns](testing.md#overnight-fuzzing) | 60; 900 overnight |
| Started by hand ("Run workflow" on any branch) | Run | the `seconds` input, 600 by default |

The committed seeds and regression inputs still replay through each harness,
without libFuzzer, in every native build (`fuzz.replay.*`,
[below](#which-configurations-run-which-tests)), so every code pull request
still checks the inputs fuzzing has found. Before this change the
pull-request runs of 10 to 18 November 2026 included 37 complete fuzz runs
(median 180 seconds); counting each branch's files as merged, 11 of them, 35
of their 118 runner-minutes, would have been skipped. The job was never the
last to finish, so the saving is in Linux runners and jobs, not in the time
to a result.

### Overnight full CI

Every night at 03:17 UTC, when code or tests changed on `main` since the
last night that passed in full, the overnight workflow
([`nightly.yml`](../../.github/workflows/nightly.yml), CI-98) starts every
workflow that builds (native, VST3, LV2, Audio Unit, fuzz and the
candidates) by hand on `main`, so each runs in full on every platform with
nothing carried forward or scoped, and waits for them. A night is a full
pass only when every workflow passed on one commit, which the run records
as a notice titled "Nightly full pass" for later nights to compare with
(jrp, 12 December 2026). When `main` moves while the workflows start, those
testing the older commit are cancelled and started again on the newer one,
twice at most; if they still differ, the night records no pass and closes
no incident, so the next night runs again. A night tests nothing when
`main` has had no commit since the previous night that saw one through,
even with an incident open (jrp, 12 December 2026, CI-103). A night sees a
commit through when it decides there is nothing to test, or when every
workflow reaches a verdict on that commit, which it records as a notice
titled "Nightly tested" once its report is written; a night cancelled,
timed out, unable to start its workflows or unable to write its report
does not, so the next night tests. A night started by hand
counts too.

A workflow that failed for reasons outside the project has no verdict
(jrp, 12 December 2026). That is a failed job that was cancelled other
than at its time limit (usually by GitHub's own error, "GitHub Actions has
encountered an internal error", the note on all 39 cancelled jobs found in
recent failed runs on 12 December 2026), that lost its runner (no step failed), or
that failed in GitHub's own step (setting up or completing the job) or in
another party's action: a `uses:` step such as checkout, an artifact
upload or a cache, its `Post` step, or the local compiler-cache action,
which only runs another's, unless an upload failed because a project step
left it no file. A failure in a step the project runs, its local
actions with steps of their own included, is a verdict, even when the same
run also failed outside the project; so is a job stopped at its time limit,
as a hang is the project's to fix. A package or SDK download that fails
inside a project step therefore counts as a verdict too. The night starts
the failed jobs of a workflow with no verdict again, twice at most, and
the incident lists each such attempt; if it still has none, the incident
says so and the night records no "Nightly tested" notice, so the next night
tests that commit again, with or without a new commit. The workflow still starts on its schedule, as a
schedule cannot depend on a commit, and stops once it has decided, on one
Linux runner. After a commit, only documentation since the last full pass skips
the night, unless an incident is open. Because the night starts each
workflow by hand, it also runs the jobs kept for such runs: the LV2
workflow's [Jalv and Carla job](plugin-testing.md#jalv-headless) and the
VST3 workflow's [Carla job](plugin-testing.md#carla-headless) (HOST-23),
which jrp chose on 15 December 2026 to run overnight rather than for every
change, run only when their workflow is started by hand (overnight, on
release tags or for a branch) and on its Monday run. The Monday runs from 06:23 UTC ([supporting libraries](build.md#supporting-libraries))
stay as they are, so a Monday after a code change runs the full set twice,
the second with the longer fuzz campaigns.

The night also asks, with the `overnight` input that the native, fuzz and
candidate workflows take when started by hand, for jobs that run only then
(jrp, 15 December 2026), so that the hours after a merge's checks go on
depth rather than repeating them. Pull requests, pushes to `main`, release
tags and the Monday runs never set it, so their coverage is unchanged:

| Job | Workflow | What it adds |
| --- | --- | --- |
| [Overnight soaks](testing.md#overnight-soaks) (CI-108) | Native | The engine stress program's long trials and a three-minute soak, and 15 minutes of filter changes while playing, under ASan and UBSan and under ThreadSanitizer, with a new seed each night |
| [Overnight fuzzing](testing.md#overnight-fuzzing) (CI-109) | Fuzz | 15 minutes per target on three runners, starting from the corpus earlier nights kept, beside the 60-second smoke run |
| Clean machines (CI-110) | Candidates | The night's own unsigned packages on the thirteen clean machines a release's draft uses (`tests/release/clean_machines.json`): Ubuntu 22.04 and 24.04, Debian 12 and Fedora containers, each on x86-64 and on 64-bit Arm, Windows Server 2025 (64- and 32-bit packages), Windows 11 on Arm and macOS 15 on both architectures |
| [Smoke test rehearsal](host-testing.md#rehearsal-on-a-ci-mac) (HOST-31) | Candidates | The Mac release smoke test itself on the night's own unsigned Mac packages, with stand-ins for the tester and for signing: the installers, Convolver's window by script with its pictures, and the end of the session, without REAPER. The same job runs for a run started by hand with `rehearse_smoke`, where `reaper` adds REAPER, the renders and what a script answers in it |
| [Newest GCC release and next Clang](build.md#compilers-and-ci-machines) (CI-111) | Native | The newest GCC release from its official container image, as a gate, and the next Clang from apt.llvm.org, as advice that warns but never fails. A new GCC release alone starts no night: it is tested on the next night after a commit |

jrp asked that the night stay under an hour. A trial of the whole night,
the six workflows started by hand together on the pull request's branch
(#688) on 15 December 2026 beside that pull request's own runs, took 34.5
minutes from the first start to the last finish; the candidates' Intel
macOS build and then the clean machines were last. A failure in these jobs is reported like any other, as an
incident from the night, and the watchdog watches them with the rest.

The arrangements are jrp's (11 December 2026):

| Responsibility | Arrangement |
| --- | --- |
| Owner | jrp, initially (`NIGHTLY_OWNER` in both workflows) |
| Failure | An issue assigned to the owner, titled "Overnight CI failed on main at …", or a comment on the one already open; each names the overnight run it reports |
| Evidence | Each workflow's result and run, the failed jobs with links to their logs, the kept artifacts, the last commit that passed in full and the commits since |
| Missing run | The [watchdog](../../.github/workflows/nightly-watchdog.yml), each morning at 09:47 UTC and on every push to `main`, opens "Overnight CI did not run as expected" when the newest scheduled run is more than 27 hours old, has run more than six hours, or when the newest scheduled night that did more than decide it had nothing to test failed with no incident text naming that run (added by the night itself) and no later night passed in full: quiet nights after it do not hide it, and another edit to an incident does not count; a failure added to the incident already open raises none; its own run fails when it opens one. The morning check stops at once when `main` has had no commit since the previous morning's, the newest night, on that commit, finished with nothing to test, and no earlier failed night is unreported (CI-103), so a schedule that stops while nothing is committed is reported by the next push |
| Response | Investigate before merging further unrelated work ([merging](workflow.md#merging-and-afterwards)) |
| Recovery | The next night that passes in full comments and closes every open incident; while one is open, every night after a commit runs, and a night started by hand always does |

The nightly ran alongside the full post-merge run for a week before
anything was taken off `main` (jrp): from 13 to 19 December 2026 all eight
nights passed in full, none needed an incident or a rerun, and the
candidates then stopped building after merges that do not need them
([CI-101](#when-pull-requests-build-the-candidates)). The incidents are issues opened
by `github-actions[bot]` whose text holds `<!-- nightly-ci -->`;
[`nightly.py`](../../scripts/nightly.py) finds them by that, and its tests
are `tests/nightly_tests.py`. To run a night by hand, start "Overnight full
CI" from Actions on `main`.

### Which configurations run which tests

A local build runs every CTest entry. CI runs each kind of test only where
something that can change its result differs from every other job: the
compiler or its version, build type and flags, architecture, FFT backend,
sanitizer, CMake generator, linked libraries or the package's shape. Plug-in builds compile the core exactly
as native builds do, so a plug-in job whose compiler, flags and backend match
another job runs only its own format's tests. The CTest labels select them.

| Tests | Run in | Not run in |
| --- | --- | --- |
| `repository` label: `versioning`, `identities`, `examples.fixtures`, `documentation` (no build option changes them) | Native full builds with Clang on Linux and macOS and with MSVC on Windows; the release candidates, except `versioning` | Native g++, PFFFT, Ooura and Accelerate builds; VST3; Audio Unit; `versioning` in the candidates (it builds disposable Git repositories, which nothing in the source archive changes; pre-commit also runs it when its files change, CI-86) |
| `backend-independent` label: `native.load_timing_harness` (the load-timing harness's self-test on made-up records and a mock adapter; no FFT backend, build type, file library or core-only shape changes it, and it takes 15 to 29 s on the macOS runner) | The full build of each native job; VST3 for 32-bit Windows, as no native job is 32-bit; the candidates. The Release load-timing tests (`vst3.load_timing`, `au.load_timing`) run the harness's code on macOS | The Accelerate, PFFFT and Ooura builds; every core-only build; VST3 on macOS and 64-bit Windows; Audio Unit (CI-41, CI-86) |
| `consumer` label: `packaging.consumer.*` (the CMake development package) | Every native build | VST3, Audio Unit and the release candidates (none of them ships that package; the candidates' ZIP has its own relocation and smoke tests) |
| `response-analysis` label (TEST-11) | As for the core suite below, including FFTW Debug and macOS PFFFT Release | Secondary Linux PFFFT and Ooura builds, macOS Accelerate Debug and Ooura Release |
| Core and CLI suite (`native.*`, `compatibility.corpus`, `upgrade.cli`, `export.*`, `plugins.presets`, `examples.first_use`, `fuzz.replay.*`) | Every native build (except as listed above; on macOS the PFFFT and Ooura builds are Release without sanitizers, as the Mac ships neither and native Clang on Linux runs both with ASan and UBSan; PFFFT's NEON code so runs only in Release), VST3 on macOS (Release Accelerate on `macos-latest`; the Mac job common to ready portable pull requests), VST3 on Windows (Release MSVC with PFFFT and I/O, for x64 and for 32-bit x86), the candidates; `native.ffmpeg_pipe` only in native g++ Release on Linux, the one job that installs FFmpeg | VST3 on Linux (Release with PFFFT has the compiler, flags and image of native g++ Release's PFFFT build; Debug with sanitizers and FFTW those of native Clang Debug); Audio Unit (its Release Accelerate build on `macos-26` is the VST3 macOS job's configuration, on the same image while `macos-latest` is macOS 26, CI-86) |
| Historical extraction tests (`regression.*`, which test only `historical/`) | Native Clang Debug with sanitizers on Linux | Native g++, macOS (CI-86) and Windows; the backend and core-only builds; the plug-in jobs; the candidates |
| Format and release tests (`vst3.*`, `au.*`, `lv2.*`, `release.*`) | Their format's jobs and the candidates | — |

`native.response`, `native.decay_times` and `native.comparison` use the
analysis library's double-precision Ooura transform whichever FFT the engine
uses. Run them once per compiler and build type in the native backend matrix.
CTest starts the longer analyses early on a fresh build
([measurements](../archive/reviews/2026-12-25-test-audit.md)).

Native Clang Debug on Linux runs each FFT backend on a separate runner
(CI-128). The FFTW job runs the full suite. The PFFFT and Ooura jobs each
build the FFTW CLI for their comparison, run their own suite and check their
adapter with clang-tidy. PFFFT also checks the portable sources using the
FFTW compilation database, after its own tests. Ooura runs the core-only
preset. Before this, a two-job split (CI-100) paired PFFFT and Ooura on one
runner: over 335 passed Linux-only pull request runs of 12 to 25 December
2026 its slower job took a median 9.0 minutes, against 10.8 for the single
job it replaced, and the longest wait for a Linux runner was a median 18
seconds, but over 8 minutes in one run in ten.

CTest still runs a fixture's setup when a selected test needs it, so
`ctest -L vst3` runs `examples.first_use` before `vst3.harness`. A new CI
configuration starts from this table: add it where it changes a result, and
give a new build-independent check the `repository` label. Give the
`backend-independent` label only to a test that neither the FFT backend, the
file library nor the core-only shape can change; each job still runs it once
for each build type it has.

### Build targets and test order

Some jobs build only what their tests run. These three targets cover a
format's whole test label, with the CLI for the `examples.first_use` fixture:

| Target | Built by | Tests |
| --- | --- | --- |
| `convolver_vst3_suite` | VST3 on Linux (Release, and Debug with ASan and UBSan) | `ctest -L vst3` (with `CONVOLVER_PACKAGE_PLUGINS`, also what `release.stage` installs) |
| `convolver_au_suite` | Audio Unit Release (also builds `convolver_preset_tool` for AVAudioEngine), ASan and UBSan, and PFFFT | `ctest -L au` |
| `convolver_lv2_tests` | LV2 with ASan and UBSan, and the upstream lilv check | `examples.first_use` and `lv2.*` |

The LV2 and VST3 ThreadSanitizer jobs, the Audio Unit job's ThreadSanitizer build, the lv2lint bundle and the fuzz
workflow name their few targets directly in the workflow; the other jobs build everything.
A test whose program the target does not build fails (CTest reports "Could
not find executable", a Python-driven test its own error), so a new plug-in
test's target goes into its format's target (`au_test_targets` for the Audio
Unit).

Every build and test job uses all the runner's CPUs: the local
[`use-every-cpu`](../../.github/actions/use-every-cpu/action.yml) action sets
`CMAKE_BUILD_PARALLEL_LEVEL` and `CTEST_PARALLEL_LEVEL` to the CPU count
(4 on GitHub's Linux and Windows runners for public repositories, 3 on
`macos-latest`), so the workflows call `cmake --build` and `ctest` without a
count. The LV2 jobs build with Ninja and a bare `--parallel`, which uses
Ninja's own default, also every CPU. The release scripts (`candidate.py`, `build_dependencies.py`,
`source_build.py`) pass the machine's CPU count themselves, unless their
`--jobs` option sets a lower limit for a local build (CI-16,
[preview recipe](build.md#preview-recipe)); `tests/release/jobs_tests.py`
checks the option. The CMake presets
keep `jobs: 2` for local builds; CI passes the count to the core-only preset.

Under `ctest --parallel`, CTest starts the tests that others need first (a
fixture's setup), then the ready tests in decreasing `COST`. The long tests
carry a `COST` of about their longest CI time in seconds, so they start at
once instead of last. Plug-in tests set `COST` where they are defined; the core's
are one list in the top-level `CMakeLists.txt`, before the `check` target,
which skips a name no longer defined, so rename a test there too. Once a
run is under way, CTest fills each CPU that comes free with the costliest
ready test that fits, so a test counted as two CPUs that waits for a
fixture, as the package consumers do, starts only when two are free at
once, near the end of the run, whatever its `COST`. The 30 s reverb
journeys at 64 and 128 frames are separate tests, so that each starts
early on a CPU of its own: one program playing both took up to 152 s on
macOS and finished last (CI-74). Static
analysis runs LLVM's `run-clang-tidy.py` on every portable source the build
compiles, one file per CPU, and fails if any file did
([lint checks](../../CONTRIBUTING.md#formatting-and-analysis)). The LV2
workflow analyses its adapter, and the VST3 workflow's address-sanitizer jobs the
VST3 adapter and the Linux window, after their tests (CI-143).

### Compiler cache

The Linux, macOS and Windows jobs of the native, VST3, Audio Unit and fuzz workflows,
and the LV2 sanitizer jobs, compile through [ccache](https://ccache.dev/), set up by
[ccache-action](https://github.com/hendrikmuhs/ccache-action) and passed to
CMake as the compiler launcher, or on Windows to MSBuild as its compiler
(below). ccache's own hash covers the compiler, every
flag and every included header, so a cached object is reused only for an
identical compilation; the cache key (workflow, job and matrix entry) only
chooses which earlier cache to start from. Every run restores the cache that
`main` saved, and only runs on `main` (pushes, the overnight CI, scheduled and
manual runs there) save one (CI-102), so a pull request cannot change what
`main` builds from. Each job's log ends with ccache's hit statistics.

The repository's caches share 10 GB, and GitHub removes the least recently
used once they exceed it, as well as any unused for seven days. Each save is a
new entry, named by the time. Tag and branch runs restore `main`'s cache but
do not save, because no other run could read what they save. Before
CI-102 they saved too: on 12 December, within 25 minutes of `main` saving the
macOS VST3 job's cache, manual runs on two branches saved about 4 GB and
pushed it out, so that job on `main` and on the release tag each recompiled
204 or 205 of its 213 files.

ccache also keeps older versions of objects until the cache reaches its size
limit, so before CI-102 a full run on `main` saved about 4.5 GB, mostly stale
objects. One build fills far less: from a cold start on 12 December the
Audio Unit job wrote 48 MB into a 2 GB cache and the two Linux Clang parts
110 MB together. Since CI-102 each job drops, before saving, every object it
neither compiled nor reused (`evict-old-files: job`), so a saved cache holds
one build. A pull request whose base is behind `main` therefore recompiles
the files `main` has changed since, and a job that fails part-way saves only
what it reached. The job's log prints ccache's statistics before this
eviction; the size saved is the total in the "Sent … of N" lines that follow. A full macOS cache had not cost hits: in four runs on `main` on
11 and 12 December, the macOS native job reused 53 to 85 % of its
compilations and the Linux Clang job, whose cache was under half full, 40 to
85 %, both rising and falling with how much code had changed.

The Windows jobs use the Visual Studio generator, which takes no compiler
launcher, so the [MSVC through ccache action](../../.github/actions/msvc-ccache/action.yml)
copies ccache as `cl.exe` into a folder of its own and the configure steps
point MSBuild at it (`CMAKE_VS_GLOBALS`: `CLToolExe`, `CLToolPath`, with
`UseMultiToolTask`, which runs one `cl.exe` per file side by side, as ccache
caches one source file per call, and file tracking off, as MSBuild cannot
follow ccache's own child process; CI-134). ccache finds the real `cl.exe`
on the `PATH` MSBuild sets up. Their Release builds carry no debugging
information, which ccache could not cache from a shared PDB. On 25 December
2026 a scratch run of the native Windows job's main build took 3 min 6 s
without ccache, 4 min 19 s filling an empty cache and 26 s from a full one
(97 of 97 compilations cached and reused). The release candidates are built
without a cache, from the corresponding source alone. Setting `CL=/MP` for their build commands, so
the compiler also builds a project's files side by side, was tried on 16
November 2026 and dropped: the native Windows build was about 25 s faster and
the VST3 one slower, within the runners' variation (CI-38).

### Action versions and dependency caches

Workflows use the latest major release of each GitHub-owned action
(`actions/*`). Third-party actions are pinned to the full commit SHA of their
newest release, with the release in a comment, as in
`hendrikmuhs/ccache-action@<sha> # v1.2.24`, because a tag can be moved to
other code and a SHA cannot (jrp, 1 November 2026). Dependabot
(`.github/dependabot.yml`) checks the workflows and the composite actions in
`.github/actions/` weekly and opens one grouped pull request when
an action has a new release, moving major tags, SHAs and their comments; review
its release notes for changed inputs before merging. Pin a third-party action to
a release for the runner's current Node.js: `ccache-action`'s `v1` tag pointed
at the Node 20 release 1.2.20 on 24 October 2026. Do not keep an action that has no release for the runner's current Node.js:
the release workflow sets up the MSVC developer environment with `vswhere` and
`vcvarsall.bat` in an inline step, because `ilammy/msvc-dev-cmd` has none.

CI caches pre-commit environments by operating system, architecture, exact Python
and Node versions, and `.pre-commit-config.yaml`. Windows jobs cache vcpkg binary
archives separately for each triplet, through the local
[`vcpkg-cache`](../../.github/actions/vcpkg-cache/action.yml) action, which the
native, VST3 and workload workflows share (CI-63). Their keys include the runner
image, vcpkg revision and the calling workflow's file, which holds its install
command; fallback archives are still
checked by vcpkg's ABI matching before reuse. Only dependency archives are cached,
not installed trees, Convolver builds or test results. Dependency installation,
lint and every build/test step run even on a cache hit.

Ubuntu packages are installed with
[`apt_install.sh`](../../scripts/apt_install.sh) (CI-99), which fetches them
before installing and gives the runner's first mirror four minutes for the package index and four for the packages: on
8 December 2026 an Ardour job spent 27 min 53 s fetching 80.9 MB from it, a
download that usually takes seconds (of about 990 install steps from 7 to
11 December, four took over five minutes). When the time runs out or apt
fails, the script drops that mirror from the runner's list
(`/etc/apt/apt-mirrors.txt`) and tries again; the third try has no limit of
its own. Each switch leaves a warning in the job's annotations. When apt
names a source outside Ubuntu as the one it could not fetch, such as the
runner image's `packages.microsoft.com` (which answered 403 on 20 December
2026), the script turns that source's file off for the job instead and
keeps the Ubuntu mirrors: every package it installs comes from Ubuntu
(CI-123).

To verify caching, compare two successful runs of the same workflow revision:
the first should save a cache and the next should restore it. For vcpkg, also check
the install log for restored packages rather than relying only on the Actions
cache hit. Branch caches are scoped by GitHub, so the first run on `main` may be
cold after testing a feature branch. Bump a cache key prefix to discard a cache
generation if needed; an unavailable cache must only affect build time, with
one exception. The Windows VST3 jobs cache Hermann Seib's VSTHost archive
for their architecture under a key made from `tests/vst3/vsthost.sha256`
(x86, CI-83) or `tests/vst3/vsthost-x64.sha256` (HOST-27), the digest it
must have. Unlike ccache, pull requests save it too, as a copy only later runs
of the same pull request can read; `main` saves the one every pull request
reads. When no copy with that digest is cached and the publisher's download
fails or has changed, the VSTHost check is skipped with a warning
([VST3 tests](plugin-testing.md#vst3-tests)). GitHub removes a cache unused
for seven days, so after a week with no Windows VST3 run the next one
downloads the archive again.
