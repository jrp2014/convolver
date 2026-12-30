<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Taking on, handing over and reviewing work

[Documentation index](../README.md) · [TODO](../../TODO.md) · [Agent rules](../../AGENTS.md)

**In short:** work on one [TODO](../../TODO.md) item, or a tightly coupled
group, per branch and pull request. Open a **draft pull request as soon as you
start**: its title names the TODO ID, so everyone can see the claim. Keep a
**handoff note** in the pull request description, so anyone can pick the work
up from there. Mark the pull request ready only when the
[definition of done](#definition-of-done) holds, including an
[independent review](#independent-review). jrp reviews and merges; agents
never merge.

This page applies to people and coding agents alike. Several streams of work
(the shared plug-in groundwork, then VST3, LV2 and AU) run at the same time,
often in sessions that end without warning. These rules let one contributor
continue where another stopped.

Contents: [kinds of task](#kinds-of-task) ·
[before you start](#before-you-start) ·
[while working](#while-working) · [full CI runs](#full-ci-runs) ·
[handoff note](#handoff-note) ·
[picking up someone else's work](#picking-up-someone-elses-work) ·
[verification](#verification-for-each-kind-of-change) ·
[definition of done](#definition-of-done) ·
[independent review](#independent-review) ·
[auditing the code](#auditing-the-code) ·
[merging](#merging-and-afterwards) ·
[recording progress in TODO](#recording-progress-in-todo) ·
[change fragments](#change-fragments) ·
[clearing processed records](#clearing-processed-records)

## Kinds of task

Decide first which kind of task you have been given. Only a change alters the
repository; recording a review's or a host test's results in it is a change.

- **A review** of a pull request, a branch, a page or the repository is
  read-only. Read the files, and build and run tests in a scratch build
  folder if that helps, but change no tracked file, create no branch or
  commit, and post nothing on GitHub unless the person asks. Give the
  findings to whoever asked, in the conversation. The
  [independent review](#independent-review) of an open pull request is the
  exception: it is posted on that pull request ([report](#report)).
  Fixing the findings is a change, started only when the person asks for it.
- **Local host testing** is steps jrp runs in a host on his own computer.
  Write the steps, then record what jrp reports as dated evidence where the
  task says (a pull request or a host record, linked from the TODO item's
  **Remains**). Record a result as it was observed, including a step that did
  not work; do not turn it into a new sequence of host operations nobody
  has tried ([while working](#while-working)). A fix the testing calls for
  is a separate change.
- **A change** to the repository: one TODO item, or a tightly coupled group,
  on its own branch with a draft pull request. The rest of this page is about
  changes.

## Before you start

1. Choose from the [execution priorities](../../TODO.md#execution-priorities).
   Check that the item's dependencies are done.
2. Check that nobody has claimed it, and that it is not already done. Search
   the open pull requests and the fragments in `changes/` for the ID (for
   example `PLUG-2`), and read what the item in TODO says remains: an item
   stays in `TODO.md` until the next [fold](#change-fragments), so a merged
   fragment is newer than the page. If someone has claimed it, pick it up
   (see below) or choose something else.
3. Read the item, the plan section it links to, the
   [implementation map](architecture.md) and the guide that owns the
   behaviour ([page ownership](documentation.md#one-home-for-each-topic)).
4. Check the source on `main`: part of the item may already be done.
5. Create a branch from current `main`. Push a first commit and open a
   **draft** pull request titled `ID: what it does` (for example
   `PLUG-2: shared adapter test harness`). Fill in the
   [template](../../.github/pull_request_template.md), including the handoff note.
   The open draft pull request is the claim, and CI runs
   automatically only once it exists ([CI triggers](ci.md#ci-triggers)).
   A draft runs Lint and the Linux jobs; marking it ready runs every
   platform, and you can start the workflows by hand on the branch sooner
   when you need macOS or Windows evidence
   ([drafts and later pushes](ci.md#drafts-and-later-pushes)).

## While working

- **Push at every stopping point.** Cloud sessions are discarded when they end,
  and unpushed work is lost. Pushing to a draft is cheap: it runs Lint and
  the Linux jobs.
- **Make each push to a ready pull request count** (DOC-21). Every push
  starts its workflows again, and a push that changes only prose still runs
  Lint. Answer a whole review round, lint fixes included, in one push. Do
  not push a commit only to record the pull request's number: open the draft
  early, as above, and give the number with the next real change.
  Later pushes run only what changed since the last full run that passed
  ([CI-53](ci.md#drafts-and-later-pushes)), so a prose fix to a code
  pull request no longer rebuilds everything.
- **Check that each push started its runs,** and report any failure where
  the work is discussed when you first see it, naming the commit and whether
  a later one fixes it. No runs usually means the pull request conflicts
  with `main`.
- **Let the Git hook check every commit,** draft commits included
  (`pre-commit install`, once for each clone; cloud sessions have it). It runs
  the checks that the commit's files affect; stage any files it changed and
  commit again until it passes. Nothing more is needed before a push, except
  where the hook did not run or could not see enough:

  | When | Run before pushing |
  | --- | --- |
  | The hook is not installed, or you merged or rebased | `git fetch origin main`, then `pre-commit run --from-ref origin/main --to-ref HEAD` |
  | You changed `.pre-commit-config.yaml` or updated its tools | `pre-commit run --all-files` |

  Lint CI runs every check on every file on each push, and jrp
  sees every red CI run. Never bypass the Git hook with `--no-verify`.
- **Keep commits focused,** with no unrelated formatting or line-ending
  changes. State the audible or numerical effect of a DSP change in its
  commit message ([AGENTS.md](../../AGENTS.md#rules)).
- **Update the handoff note** whenever you stop, even for a short break.
- **Keep product claims in step.** When your change affects a claim in the
  README, a user guide or the release notes, update it, summaries included,
  in the same change ([claims rule](documentation.md#current-claims-and-dated-evidence)).
- **Do not make the owner's decisions.** Ask jrp before changing anything that
  is permanent or changes what users get: plug-in identities (IDs, URIs, AU
  codes), state or preset formats, `.cfg` syntax, licences, defaults that
  change the sound, dependencies shipped in releases, and anything published.
  Continue only on work that does not depend on the answer. Record the answer,
  with its date, in the pull request and as a **Decisions:** section of the
  pull request's [change fragment](#change-fragments), which folding moves
  into the [decisions log](../project/decisions.md). The log is the only
  place decision notes and their dates go: other pages describe what was
  decided as plain fact, and may link to the log. When a decision changes
  what users get between releases, the fragment's changelog entry says what
  changed.
- **Keep shared files small to merge.** Entries for the CHANGELOG, TODO's
  done list and the decisions log go in the pull request's own
  [change fragment](#change-fragments), never at the top of those pages, and
  a version step is a label, not an edit to `VERSION`
  ([source versioning](versioning.md#minor-and-major-versions)). Leave
  `TODO.md` alone as well ([recording progress](#recording-progress-in-todo)):
  almost every pull request used to edit it, so each merge put the others
  into conflict, and each of those ran its full CI again. Several
  streams still edit `CMakeLists.txt`,
  `packaging/release-policy.json` and `docs/README.md`.
  Change only the lines your item needs. Merge `main` into your branch only
  when it conflicts, when your change needs something merged since, or when
  jrp asks (DOC-21): each pull request run that builds tests the branch
  merged with the `main` of that moment, the full run after a merge of code
  is the backstop (for the candidates, the
  [overnight full CI](ci.md#overnight-full-ci) is), and merging `main` changes the branch's code, so every
  workflow runs again. A change to something every stream relies on (the
  [shared adapter contract](plugin-contract.md),
  the PLUG-2 harness, the PLUG-4 identity list) goes in its own pull request,
  not inside one stream's.
- **Behaviour only a host or device can show** (a plug-in window, a file
  dialog, a host's save prompt): when jrp has to run each test, start from
  the platform's documented practice and from how established plug-in
  frameworks do it, not from a design of your own. Have the smallest working
  interaction tried in the real host early. Log the state at the first
  unexplained failure before trying another fix, and put any comparison into
  one clearly described run whose logs jrp collects. Check the
  [format notes](plugin-contract.md#format-notes) first. Where the command
  line or an automated test can show the same thing (load times, refusal
  messages, rendered audio), ask for that instead of steps in a host's
  window.
- **New dependencies:** if your work needs a new build or test dependency, add
  it in the same pull request to the CI workflow and to
  `.claude/hooks/session-start.sh`, so the next cloud session has it.

## Full CI runs

A full run, on every platform, is what a pull request waits for. GitHub runs
at most five macOS jobs at once across the account
([CI triggers](ci.md#ci-triggers)), and a full run cancelled part-way has
spent its minutes for nothing. These five rules (DOC-32, CI-90) aim at one
full run on the commit you intend to merge, with the runners kept busy.

1. **Push the final commit while the pull request is still a draft, then
   mark it ready once.** Pushing and marking ready are separate workflow
   triggers (`synchronize` and `ready_for_review`), so a push just after
   marking ready cancels the full run, and marking ready seconds after a
   push can let the draft's run cancel it (pull request #562). Wait until
   the push's runs have started before marking ready; if the full runs
   were cancelled all the same, re-run them.
2. **Mark a pull request ready as soon as its final commit is pushed and
   reviewed; don't count pull requests.** GitHub queues every job, so a
   finished pull request held back as a draft only leaves runners idle
   ([the measurement](../archive/reviews/2026-12-06-ci-throughput.md)).
   **The exception is a release or tag run:** while its macOS jobs are
   queued, hold back a pull request that needs more than one Mac until they
   have started. A pull request needs no Mac when it runs only Lint, one
   for most portable changes or one plug-in format, two for portable
   FFT and convolution changes or when only the candidates build, three
   for other code, and five with the candidates
   ([CI triggers](ci.md#ci-triggers) has the full list). To list
   this repository's macOS jobs waiting or running (jobs in the account's
   other repositories take slots too):

   ```sh
   for s in queued in_progress; do
     gh api "repos/jrp2014/convolver/actions/runs?status=$s&per_page=100" --jq '.workflow_runs[].id'
   done | while read -r id; do
     gh api "repos/jrp2014/convolver/actions/runs/$id/jobs?per_page=100" \
       --jq '.jobs[] | select(.status != "completed") | select(any(.labels[]; startswith("macos"))) | "\(.status) \(.head_branch) \(.name)"'
   done
   ```

3. **Prefer fewer, larger pull requests, grouped by what belongs in the same
   review.** Each full run takes long, so don't split work into many small
   pull requests; weigh the risk of what you group. A shared code path or
   regression test is a good reason to group; a shared deadline alone
   isn't. Keep one commit and one [change fragment](#change-fragments) for
   each TODO item, and name every ID in the pull request.

   **The macOS and Windows windows have one pull request a day.** Each of
   them has one open pull request at a time
   ([decision](../project/decisions.md#direction), 24 December
   2026), and a group of window work used to wait for the one before it to
   merge. Instead (jrp, 28 December 2026, DOC-113) the groups are built in
   their [order](../../TODO.md#execution-priorities) on one branch, each on
   top of the last, and the groups finished that day go to jrp as one pull
   request with one full run. Each group keeps its own commit, fragment and
   [independent review](#independent-review), and the title names every ID.
   A group that fails its review or CI is reverted on the branch, so that
   the rest can merge, and comes back in the next pull request. Once the
   day's pull request is marked ready, later work goes on a new branch
   started from its head, and moves onto `main` when it has merged
   (`git rebase --onto origin/main` with that head).
4. **Retry the failed job once, on the current commit, for a recognised
   flake:** one whose signature an open TODO item or upstream issue names
   as unfixed. Check the signature first; if it differs or recurs,
   investigate rather than retrying to green. Keep the failed attempt
   linked ([retry policy](ci.md#intermittent-failures)).
5. **Keep scope-based CI.** Changes to documentation only, or to scripts jrp
   runs by hand, take the Lint-only path when eligible
   ([documentation-only pull requests](ci.md#documentation-only-pull-requests),
   [pull requests for one plug-in format](ci.md#pull-requests-for-one-plug-in-format));
   give a new hand-run script's tests a hook in Lint's pre-commit. A ready
   pull request that changes only portable code runs the Linux jobs and the
   Apple silicon VST3 job, adding the AU PFFFT suite for FFT and
   convolution changes. The post-merge run on `main` tests the other
   platforms ([portable code](ci.md#portable-code-on-a-ready-pull-request)).
   Its local sanitizer run stands in for them, so **record that run in the
   pull request**: the command, the CTest result and, for a DSP change, the
   worst oracle error. The scope is decided file by file, so a change inside
   a platform branch of a portable file (`#ifdef _WIN32`, `__APPLE__` or
   `_MSC_VER`) is not seen: before marking such a pull request ready, start
   that platform's workflows by hand on the branch and link the runs.

Most macOS time goes to `main`'s post-merge runs (53% against 34% for pull
requests in that measurement), so merging documentation after the previous
merge's run has finished saves a full re-run (CI-91). Under these rules
pull requests spent about half as many macOS runner-minutes a day on
cancelled full runs as before them
([CI-59's count](../archive/reviews/2026-12-13-ci-59-cancelled-macos-minutes.md)),
and CI-82 shortened the longest macOS plug-in tests
([where their time went](../archive/reviews/2026-12-28-ci-82-macos-test-time.md)).

## Handoff note

Whenever you stop, even part-way:

1. Commit all of this item's work through the
   [Git hook](#while-working) and push it on its branch. Leave out anything unrelated to the item (a scratch
   file, a local experiment, another item's fix): keep it uncommitted, or
   give it its own branch.
2. Replace the handoff note in the pull request description (below).
3. If a partial merge is useful, say in the pull request what the TODO item's
   **Remains** should then read ([recording progress](#recording-progress-in-todo)).

The pull request description holds one handoff note, kept current. Replace it
rather than appending, so it always describes the branch as it is now. Once
the pull request is ready and nothing is left for someone else to pick up,
the note shrinks to its **State** line (DOC-21): the description's other
sections already say what changed, what ran and how the review was answered.
While it is a draft, or when you hand it over, it has every line:

- **State:** draft, ready for review, or blocked (and on what).
- **Done:** what works, with the commands that show it.
- **Next:** the next concrete step, specific enough to start on without
  reading the whole conversation that produced the branch.
- **Open questions:** owner decisions needed, and anything you were unsure of.
- **Watch out for:** traps you found (a flaky test, an SDK quirk, a host
  behaviour), so the next person does not rediscover them.

## Picking up someone else's work

1. Read the pull request description, its review comments and its CI results.
2. Read `git log main..BRANCH` and the diff.
3. Verify in proportion to what the branch changes, as the
   [verification table](#verification-for-each-kind-of-change) says: a
   branch that changes only prose needs pre-commit, not a native build.
   Results recorded for the branch's exact head commit, with the platform,
   compiler, options and commands, carry forward; rerun what later commits
   or a different environment could affect before relying on them.
4. Continue on the same branch where you can. If your tooling requires its own
   branch, start it from theirs, and say in both pull requests which one
   replaces the other, then ask jrp to close the old one.

## Verification for each kind of change

Verify in proportion to the change. This table decides what to run when you
start an item, when you pick up a branch and before you mark it ready; no
other step asks for more. Every commit passes the
[Git hook](#while-working); the rest depends on what changed. A change that spans several rows needs every
row it touches, and when unsure which row applies, take the later one. Say in
the pull request which rows you followed and what you ran.

| What changed | Run before pushing | Not needed |
| --- | --- | --- |
| **Prose:** Markdown whose commands no test runs (most of `docs/develop/`, `docs/project/`, `TODO.md`, `CHANGELOG.md`, `AGENTS.md`, `.agents/skills/`, and pages with marked commands where none of those commands changed, `README.md` included) | The Git hook: Markdown lint, links and anchors, the repository rules. Then check that each command or script you added or changed, and each one that names something your change renames or removes, still works on the branch: the files, scripts, options, targets and tests it names exist and do what the page says. Run it in a scratch folder where that is safe, and say in the pull request what you checked | A native build, CTest or clang-tidy. CI runs only Lint, and for a `docs/use/` page with marked commands, which the packages ship and run, the candidate workflow too ([documentation-only pull requests](ci.md#documentation-only-pull-requests)) |
| **Executable examples:** a command marked `<!-- first-use-example -->` in `README.md`, `examples/first-use/README.md` or `docs/use/first-filter.md` (`examples.first_use` runs them), or a command marked `<!-- executable-example -->` or `<!-- refused-example -->` in `docs/use/`. For the three first-use pages this is the split CI's [scope check](ci.md#documentation-only-pull-requests) makes; CI builds the candidates when an edit to a `docs/use/` page changes its marked commands or an image file no other guide shows | An [everyday build](build.md#everyday-build) and `ctest --test-dir build -R '^examples\.first_use$' --output-on-failure`; run each changed marked command with that build's `convolver` and check its output against the page (the [candidate workflow](testing.md#plug-in-candidate-checks) runs them from a package) | The sanitizer build and clang-tidy, unless code changed too |
| **Tooling:** Python under `scripts/` or `tests/` that CTest does not run, `.pre-commit-config.yaml`, `.github/`, `.claude/hooks/` | pre-commit (ruff, actionlint, and the checkers' own tests); the script's own tests, such as `python3 tests/repository_checks_tests.py`; for a workflow, the CI run on the draft pull request; for the Mac smoke test or the scripts it runs (`scripts/mac_smoke.sh`, `scripts/smoke/`, and with `reaper` chosen `scripts/reaper_check.py` and `scripts/reaper/`), a [rehearsal on a CI Mac](host-testing.md#rehearsal-on-a-ci-mac) of the branch before it is marked ready, its run named in the pull request, started with `rehearse_smoke` set to `reaper` when the change touches what a script plays in REAPER (the night's rehearsal runs without REAPER) | A native build, unless the script is run by CTest or builds something |
| **Code:** C++, CMake, or a test CTest runs, outside the DSP path (CLI, I/O, configuration, presets, host lifecycle) | The [sanitizer build](build.md#sanitizer-build-for-changes) with the full CTest configuration, its result recorded in the pull request (portable changes run Linux and one or two Macs in the pull request's CI, [rule 5](#full-ci-runs)); clang-tidy on the changed portable sources ([CONTRIBUTING](../../CONTRIBUTING.md#formatting-and-analysis)); the focused tests in the [change and test map](architecture.md#change-and-test-map) | |
| **DSP:** convolution, routes, delays, FFT backends, kernels, dither | As for code, and report the worst error of the direct double-precision oracle tests in `tests/native/engine_tests.cpp`; measure any speed claim in a separate Release build ([how to measure](fft-measurements.md#reproduce)) | |
| **Plug-in adapter or window:** `plugins/`, or shared host code they call | As for code, configured with the format's SDK, with clang-tidy on the changed VST3, LV2 and Linux window sources too ([CONTRIBUTING](../../CONTRIBUTING.md#formatting-and-analysis)); the format's validator, its [PLUG-2 comparisons](plugin-testing.md#plug-in-comparisons) and [pluginval](plugin-testing.md#pluginval) where they apply. What only macOS builds (the window, the Audio Unit) runs in CI if you have no Mac; say so. Before host steps on the branch, start the candidates by hand unless the pull request built them ([when pull requests build the candidates](ci.md#when-pull-requests-build-the-candidates)) | Host steps, unless the change is about behaviour only a host shows ([host testing](host-testing.md)) |
| **Versioning:** `VERSION`, `SOURCE_PATHS`, the version workflow | `python3 tests/versioning_tests.py` ([source versioning](versioning.md)) | Running the version helper, which commits and tags |

## Definition of done

A pull request is ready for review when all of these hold, and the template's
checklist says so:

- **Built and tested, as reported.** The checks in the
  [verification table](#verification-for-each-kind-of-change) for every kind
  of change in the pull request pass; for code, the full CTest configuration,
  saying which platform, compiler and options you ran. Do not claim something
  passes unless you ran it, and keep results you ran apart from what CI is
  configured to run.
- **DSP changes:** the direct double-precision oracle tests in
  `tests/native/engine_tests.cpp` pass; report the worst error relative to
  the output peak, which `native.engine` prints with the group of cases, the
  kernel set and B it came from.
- **Plug-in changes:** the format's validator and the PLUG-2 comparisons pass,
  and pluginval where it applies ([pluginval](plugin-testing.md#pluginval)).
- **Checks:** the [Git hook](#while-working) (formatting included), and
  clang-tidy when portable C++ or a plug-in source Linux compiles changed, as in
  [CONTRIBUTING](../../CONTRIBUTING.md#lint-checks).
- **Documentation:** the guide that owns the behaviour is updated
  ([page ownership](documentation.md#one-home-for-each-topic)); a new page is in
  the [index](../README.md); user-visible changes, under Added, Changed or
  Fixed, and every finished TODO item, a contributor-only one under
  **For contributors**, have an entry naming the ID in the pull request's
  [change fragment](#change-fragments), not in `CHANGELOG.md` itself.
  Affected product claims and
  their summaries follow the [claims rule](documentation.md#current-claims-and-dated-evidence).
- **Host look:** a change that alters what a plug-in host shows (the
  window, the host's own controls, a project or preset reopened) and that
  no script or test shows in a real host has a **Host look** entry in its
  fragment: one journey, ending with the question the tester answers
  ([the form](../../changes/README.md#the-form)). Where the change alters
  what one of the smoke test's
  [deeper checks](host-testing.md#the-deeper-checks) covers (VoiceOver's
  names, the keyboard's path, the window's layout and sizes, the Speakers
  panel, lists and their rates, the crossover, Reservoir), the entry
  names that check, and the next release's smoke test works it.
- **TODO:** a finished item's ticked line is in the fragment's **Done**
  section, or the pull request says what the item's **Remains** should now
  read; `TODO.md` itself is not edited, but for a new open item
  ([recording progress](#recording-progress-in-todo)). Whatever the change has processed is
  cleared ([clearing processed records](#clearing-processed-records)): a
  plan that is now fully implemented, or superseded, moves to
  [`archive/plans/`](../archive/plans/README.md)
  ([rule](documentation.md#current-claims-and-dated-evidence)).
- **Reviewed:** when the change [needs one](#which-changes-need-one), an
  [independent review](#independent-review) has been done and its blocking
  findings answered in the pull request; otherwise jrp's review is the
  review, and the pull request says so.

## Independent review

Before marking a pull request ready, when the change
[needs one](#which-changes-need-one), get it reviewed by someone or something
that did not write it: a person, or a fresh agent session with no stake in the
change. The repository's `review-change` skill starts this
procedure. The reviewer assumes nothing the author says is true until they have
checked it.

### Which changes need one

An independent review is needed when the change touches code (C++, CMake or
a test CTest runs), the DSP path, a plug-in adapter or window, saved state,
presets or `.cfg` reading, or what a release builds and publishes (release
scripts, the candidate and publish workflows). For other changes, such as
prose, records (TODO, the changelog, host results, decisions) and tooling
that has its own tests and changes neither of those, the author's own check
against the [definition of done](#definition-of-done) and jrp's review
are enough (jrp, 21 November 2026, DOC-21). When unsure, have one.

### Gather

1. Identify the pull request or branch and its TODO IDs. Read the description,
   the handoff note and any earlier review comments, which GitHub keeps in
   three places. With the pull request's number for `N`:

   ```sh
   gh api repos/jrp2014/convolver/pulls/N --jq '.head.sha, .body'
   gh api "repos/jrp2014/convolver/issues/N/comments?per_page=100" --jq '.[].body'
   gh api "repos/jrp2014/convolver/pulls/N/reviews?per_page=100" --jq '.[].body'
   gh api "repos/jrp2014/convolver/pulls/N/comments?per_page=100" --jq '.[] | "\(.path):\(.line) \(.body)"'
   ```

2. Get the full diff against `main`, following renames, and read every changed
   file, not only the hunks, where behaviour depends on context. To read a
   pull request without checking it out, fetch it with
   `git fetch origin main +refs/pull/N/head:refs/remotes/origin/pr-N`, use
   `origin/pr-N` for `HEAD` below, and read its files with
   `git show origin/pr-N:PATH`:

   ```sh
   git fetch origin main
   git diff -M --stat origin/main...HEAD
   git diff -M origin/main...HEAD
   ```

3. Read the TODO items, and the plan or contract sections the change claims to
   implement.
4. When the pull request is built on another, or other open ones touch the
   same code, also follow [related pull requests](#related-pull-requests).

### Check

Report only problems you can point to in the diff, with file and line.

- [ ] **Correctness:** the code does what the TODO item and plan say. Look for
  off-by-one latency or tail values, channel-order mistakes, unhandled failure
  paths and state left half-changed after an error.
- [ ] **Real-time path:** nothing reachable from `Engine::process`,
  `HostProcessor::process` or an adapter's audio callback allocates, locks,
  logs or does I/O. FFT planning and filter preparation stay off that thread.
- [ ] **Compatibility:** `.cfg` behaviour and the other rules in
  [AGENTS.md](../../AGENTS.md#rules) (relative paths, signed-zero routes,
  fractional gains, delay truncation, list selection); saved state and presets
  (version-1 presets keep loading); permanent identities (VST3 class IDs, AU
  codes, LV2 URIs) unchanged unless jrp decided otherwise.
- [ ] **Plug-in work:** the [plug-in adapter contract](plugin-contract.md)
  (failed loads, initial restore, replacement, bypass) and
  [channel layouts](plugin-identities.md#channel-layouts), checked by the PLUG-2
  comparisons against the independent oracle, not only the CLI.
- [ ] **Banks of filters:** what holds for one filter also holds for a
  [bank of up to eight](plugin-contract.md#a-bank-of-up-to-eight). Try the
  change with a bank of eight, a **No filter** slot, and a first filter that
  does not suit the host (`HostFilter` is told that one's suitability
  separately, as `one_suits`; only the others' `unsuited` says it). Look for
  something that concerns the whole bank but is recorded for, or read from,
  one filter, and for a list that outgrows a fixed limit: `put_filters()` in
  `plugins/window/messages.cpp` drops menu items past `most_items` without
  an error.
- [ ] **State that outlives its moment:** a value the host or the user set
  before a deactivation, a restore or a load does not override what the
  restore or load brought, unless the
  [contract](plugin-contract.md#the-hosts-filter-slot) says it should; and a
  buffer sized for the filters held still suits one that is longer.
- [ ] **Connected surfaces and lifetimes:** the change reaches every
  surface the [connected-features rule](../../AGENTS.md#rules) lists that
  it affects; asynchronous completions are tied to their owner's lifetime
  and stale ones are ignored; a check that allows or refuses something
  applies alike on every surface; the diff has no unrelated formatting or
  line-ending changes; and nothing public names or compares a proprietary
  competing product ([public neutrality](../../AGENTS.md#rules)).
- [ ] **Special cases and state:** does the change remove an existing
  special case, or add another state, copy or decision that every later
  change must remember? A fix that adds one says why the existing records
  could not carry it.
- [ ] **Moves and deletions:** text removed from one page exists on another,
  and old paths and anchors are gone from code comments, scripts, workflows,
  skills and maintained index pages under `docs/archive/`, which the link
  checker does not read (`git grep -n 'old/path'`).
- [ ] **Tests:** a test would fail if the change were wrong; tolerances are
  fixed and justified; new tests are registered in CTest and run by CI.
  Every assertion checks a user-visible contract or a meaningful internal
  invariant, and a failure names what broke. Exact audio reproduction
  qualifies ([how to compare audio](ci.md#intermittent-failures));
  incidental metadata, such as a time stamp a library writes into a file,
  does not. A retired test names the surviving case that catches the
  same defect through the same interface at the same point of failure; for
  a tricky regression, that case has been run once against the old faulty
  revision.
- [ ] **Claims:** commands and results in the description match what was run;
  "passes" means it was run, on the stated platform. Check affected product
  claims against their source evidence and current behaviour, including the
  README and release notes, using the
  [claims rule](documentation.md#current-claims-and-dated-evidence).
- [ ] **Documentation and tracking:** as in the [definition of done](#definition-of-done),
  and the pages follow the [documentation rules](documentation.md#writing-rules)
  for their reader.
- [ ] **Repository checks:** run the checks without changing files:
  `python3 scripts/check_format.py`, `python3 scripts/check_repository.py` and
  `python3 scripts/check_doc_links.py` (or `pre-commit run --all-files` on a
  clean tree, then report any diff it leaves, since its formatter edits files).
  Report every CI failure on the branch's latest commit, and any failure on
  an earlier commit that no later commit explains. A failure a later commit
  fixed, or one the pull request caused on purpose (a deliberately broken
  build that shows a failure is reported), needs only a line saying so.

If you can build, run the tests yourself ([sanitizer build](build.md#sanitizer-build-for-changes))
and say what you ran.

### Related pull requests

Review each pull request on its own changes, then what they do together:

1. For one built on another, read only what it adds:
   `git diff -M origin/pr-A...origin/pr-B`.
2. Try each merge without touching the working tree (Git 2.38 or later). It
   prints a tree, then any files in conflict:

   ```sh
   git merge-tree --write-tree --name-only origin/main origin/pr-B
   git merge-tree --write-tree --name-only origin/pr-A origin/pr-B
   ```

3. A clean merge does not mean that they agree. When two branches raise a
   format's number to the same value, that line merges without a conflict,
   and one number then stands for two layouts (#936 and #945 both took report
   encoding 16, for different fields). Compare the numbers on `origin/main`
   and on each branch, and ask for the later one to take the next free number:

   ```sh
   git grep -nE '(encoding|version) = [0-9]+;' origin/pr-B -- include portable plugins
   ```

   Compare in the same way the parameter IDs in `plugins/identities.json`,
   the order of the LV2 ports in `plugins/lv2/plugin.hpp` and the property
   numbers in `plugins/au/view_properties.hpp`.
4. When the first was squash-merged and its [change
   fragment](#change-fragments) already folded, merging `main` into the
   second can bring the fragment back, because the second branch added it
   too. `git diff --name-status origin/main...origin/pr-B -- changes/` should
   list only the second one's own fragments.

### Report

Just before posting, read the pull request's head commit and its comments
again ([gather](#gather)). Check each finding against that commit, and leave
out what a later commit fixed or somebody has already reported. Name the
commit you reviewed.

Post the review on the pull request it reviews: each finding with file and
line, why it matters and a suggested fix; then a short list of what you checked
and found sound. Put wording and style findings, where nothing is wrong or
misleading, in one list marked non-blocking (DOC-21): the author may take
them in the same push as the blocking fixes or leave them, and they never
start another round. A claim that is false, or an instruction that would
mislead a user, is blocking, however it is worded. Change no files and push nothing: the author fixes the
findings. A further round happens only when a blocking finding's fix changed code,
tests or behaviour; when the fixes were prose, the author's answer closes
the review. That round reviews the commits
since the reviewed one (`git diff -M REVIEWED..HEAD`) and whether each
finding is resolved, not the whole pull request again; review it whole only
when those commits change its approach or reach files the first round did
not read. A review that is not this step, such as a review of `main` or of
another contributor's draft, goes to whoever asked for it, and onto GitHub
only if they ask. Say plainly if you found nothing. The author answers each
finding: fixed (with the commit), or not fixed and why. Reviewers do not
approve or merge; jrp does that.

## Auditing the code

An audit looks for faults, dead code, duplication and wrong documentation
across the repository, not in one change. It is a
[review](#kinds-of-task), so read-only, until the person asks for the fixes.

1. Search the open pull requests first. Leave alone the files they change, and
   list what you left for later.
2. Reproduce each fault on current `main`, with a test or a command that
   fails, before you call it one. Search for every use before you call code
   unused, and read the comment and the history of code that looks odd before
   you remove it. Check each new sentence in a guide against the code.
3. Put the small fixes together in one pull request, not one each. A fault a
   user can meet has its own TODO ID, test and [change
   fragment](#change-fragments). Say in the description what you checked and
   what you left, with the reason.
4. The fragment claims a fix only for a fault that you reproduced.
5. Get an [independent review](#independent-review) that tries `main` and the
   branch side by side. #948 passed CI, yet its review found a script that
   no longer stopped, two false statements in the guides and claimed fixes
   for faults that had never existed.

## Merging and afterwards

- jrp reviews and merges. Agents never merge, approve, push to `main`, or
  move tags.
- For a quick overview of up to 20 open pull requests, ask GitHub once
  for their numbers, head commits, draft flags and check counts (CI-125).
  The last column is empty if GitHub reports no checks.

  ```sh
  gh pr list -R jrp2014/convolver --limit 20 \
    --json number,headRefOid,isDraft,statusCheckRollup \
    --jq '.[] | [
      .number, .headRefOid[:8], (if .isDraft then "draft" else "in review" end),
      ([.statusCheckRollup[] | (.conclusion | select(. != "")) // .status // .state // "UNKNOWN"]
        | group_by(.) | map("\(.[0])=\(length)") | join(" "))
    ] | @tsv'
  ```

  Use this snapshot to decide where to look next. It can omit checks,
  and another push can replace the commit. Verify the current head below.
- Before calling a pull request green, list its jobs by name on the head
  commit: a draft's runs show success while the macOS, Windows and Audio
  Unit jobs were skipped.

  ```sh
  gh api "repos/jrp2014/convolver/commits/SHA/check-runs?per_page=100" --jq '.check_runs[] | "\(.conclusion) \(.name)"'
  ```

- **jrp merges in rounds,** two or three a day, not as each pull request
  turns green (jrp, 28 December 2026, DOC-113). Each merge of code starts a
  full run on `main`, which takes the same five Macs as the pull requests
  still waiting: on 27 and 28 December 2026 those runs took a median of 33
  minutes against 13 to 18 for a full run with the runners free. Whoever
  prepares a round lists each pull request's jobs by name on its head
  commit, as above, and merges the round's branches together in a scratch
  worktree; when they change code, the
  [sanitizer build](build.md#sanitizer-build-for-changes) and CTest run on
  that result, and the outcome is reported with the list. After jrp has
  merged the round, cancel the runs on `main` that its earlier merges
  started and keep the last one, which tests them all together, then
  [fold](#change-fragments). A pull request that must not wait (a fix for a
  red `main`, a release's records) is merged alone.
- CI must be green on the final commit. A workflow that carried an earlier
  commit's passed result forward
  ([CI-53](ci.md#drafts-and-later-pushes)) counts as green: its `scope`
  job names that run. A failure that is also red on `main` is reported in the
  pull request, not ignored.
- While an [overnight CI incident](ci.md#overnight-full-ci) is open (an
  issue opened by the overnight run or its watchdog), investigate it before
  merging further unrelated work, and say so when asking jrp to merge
  (jrp, 11 December 2026).
- After a merge, the version workflow bumps `VERSION` and tags `main`: a
  patch, or a minor or major step when the pull request carries the
  `version:minor` or `version:major` label
  ([source versioning](versioning.md#minor-and-major-versions)).
- Merged branches are kept for a while, so their history can still be
  read, and jrp deletes them periodically (his choice, 6 November 2026;
  GitHub's automatic deletion stays off). Cloud agent sessions cannot delete
  branches, so jrp runs
  [`delete_merged_branches.py`](../../scripts/maintenance/README.md#merged-branches-on-github)
  from a clone, after a reminder every two weeks. It deletes only branches
  still at the head their merged pull request recorded, and no branch with
  an open pull request. Further work after a merge starts
  again from current `main`, even on a branch of the same name; a merged
  pull request is never reused.

## Recording progress in TODO

Each item in [TODO](../../TODO.md) has a stable ID. Do not reuse or renumber IDs;
add new ones after the highest in their group, counting the open pull
requests as well as `main` (their titles and their `TODO.md` and `changes/`
files), since several agents add items at once. If two open pull requests
claim the same new ID, the lower pull request number keeps it.
[Lint](#automated-checks) tells the later one which ID to change and links
to the earlier one. Take the next free number, update the title, TODO
entry, fragment name and references, then push. For a title-only fix,
re-run Lint.

An open item is a line or
two: what remains (**Remains**, when part is built), what counts as
finished (**Done when**) and, when it is not to be done now, what would
justify it (**Worth doing when**). Those words are rewritten in place
rather than gaining a narrative of the work:
the pull request, the plan the item links and the CHANGELOG keep the
evidence (jrp, 12 November 2026, DOC-14, and 20 November 2026, DOC-19). The items' earlier, longer text is in
[`docs/archive/todo/`](../archive/todo/README.md).

**A pull request does not edit `TODO.md`** (jrp, 28 December 2026, DOC-113).
Its [change fragment](#change-fragments) records what it finished, and the
pull request's description says, under **TODO items**, what the **Remains**
of an item it only advanced should now read. The next
[fold](#change-fragments) takes the finished items out of `TODO.md` and
brings the others up to date, in a pull request that touches nothing else,
so no two pull requests edit the same lines of the page. There is one
exception: a new open item, found on the way and left for later, is added
to `TODO.md` by the pull request that finds it, with its row in the
[execution priorities](../../TODO.md#execution-priorities), because an ID
must be defined where it is used; an item added and finished by the same
pull request needs only its fragment's **Done** line.

The item is the one home for its open work. The
[status page](../project/status.md) gives only each feature's level and
each milestone condition's status in a sentence, names what remains and
links the item. Update status only when a milestone condition, a feature's
level or the scope changes (a preview, a gate passing or failing), in the
pull request that changes it; progress within an item belongs in TODO
rather than another retelling in status (DOC-6, DOC-21). During preview qualification use the
[acceptance plan](releasing.md#what-blocks-a-preview)
to distinguish blocking findings from deferred suggestions. Report audio,
safety, state retention, host behaviour and required-gate failures first;
group non-blocking prose suggestions without hiding consequential errors in
installation, routing or recovery instructions.

When the item is complete, move lasting behaviour into the owning guide and
any owner's decision into the **Decisions:** section of the pull request's
[change fragment](#change-fragments). Then
write its one ticked line in the fragment's **Done** section: its ID and
title, the date, the pull request if there was one, and a link to the page
that now describes it. Folding puts that line at the top of TODO's
[done](../../TODO.md#done) list and removes the open item. In the same fragment, add a changelog entry
naming the ID, even for work only contributors see, which goes under
**For contributors**. TODO keeps open work only; the one-line entry keeps the
ID defined, in the fragment until it is folded, and the
[repository checks](#automated-checks) reject a TODO ID that is used but
never defined. When the done list grows long, a documentation
change moves its lines unchanged, apart from relative links, into a new dated
list in [`docs/archive/todo/`](../archive/todo/README.md), with a row in that
folder's index; an ID ticked there stays defined.

## Change fragments

The CHANGELOG, TODO's done list and the decisions log each gain an entry at
the same place from almost every pull request, so two open pull requests
used to conflict there whenever one merged. Instead, each pull request adds
its own file under [`changes/`](../../changes/README.md), named after its
TODO ID (`changes/<ID>.md`, such as PLUG-40.md), with a section for each record it adds to:
the changelog groups (**Added**, **Changed**, **Fixed**, **For
contributors** and the rest), **Done** for the item's ticked TODO line,
**Decisions:** *section* for a decision of jrp's, and **Host look** for
what a person should see once in a real host when the change alters what
a host shows, which folding gathers on
[what to look at in a host](../project/host-look.md) for the release
smoke test to ask. The
[form](../../changes/README.md#the-form) shows an example. New entries
reach those pages only through fragments
([decision](../project/decisions.md#documentation)). The pages are still
edited directly for work on what they already hold: a fold, the heading for
a published release ([releasing](releasing.md)), moving the done list to
the archive, marking a decision replaced, and correcting an entry. The
every-item rule is unchanged: every finished TODO item still gets a
changelog entry, in its fragment.

Fragments are folded, which moves each entry into its page in the order the
fragments reached `main` and deletes the fragments. It reads that order
from `origin/main`'s history, so a branch that has merged `main` in, such as
a refreshed release-notes branch, still folds in merge order: run
`git fetch origin main` first. It refuses a shallow clone, which cannot tell
when older fragments arrived (`git fetch --unshallow` first):

```sh
python3 scripts/fold_changes.py
```

- The release-notes pull request for a preview folds them, and merges
  `main` and folds again just before it is merged, so the tag it makes
  carries a complete changelog and `changes/` holds only its README
  ([releasing](releasing.md)).
- Between releases, fold once a day while pull requests are merging, after
  a [round of merges](#merging-and-afterwards), in a pull request that does
  nothing else. Other pull requests only add fragments and leave `TODO.md`
  alone, so a fold conflicts with none of them; a fragment merged while it
  is open waits for the next fold. A fold pull request needs no TODO ID or
  fragment of its own (title it `Records: fold change fragments`).
- Folding a **Done** line removes that item's open entry from `TODO.md`.
  The script then lists what is left to edit by hand in the same pull
  request: each line of `TODO.md` that still names a finished item (its row
  in the execution priorities, another item's text, the summary at the
  top), and each open item that a folded fragment advanced, whose
  **Remains** is rewritten from what its pull request said. Check the
  result with `python3 scripts/check_repository.py`.
- A fold leaves the list of what to look at in a host as folded, however
  long it is: the release-notes pull request puts it in order and
  shortens it ([the look list](releasing.md#the-look-list)).
- A fold pull request's review checks that the entries moved unchanged
  apart from their links, that each item removed has its **Done** line, and
  that each rewritten **Remains** says what its pull request said.

Until then, read the open fragments alongside the pages:
`changes/` holds jrp's newest decisions and the newest finished items. A
fragment on `main` is never edited; a later pull request for the same item
adds its own, with a suffix after the ID (PLUG-39-step6.md). Pre-commit runs
`python3 scripts/fold_changes.py --check`, which refuses a fragment that
could not be folded.

## Clearing processed records

Once something has been processed or consolidated into its lasting home,
remove the original in the same change, so that nothing stale is left to
contradict the record ([decision](../project/decisions.md#documentation)):

- Change fragments are deleted when they are folded (the script does this).
- A plan that is fully implemented or superseded moves to
  [`archive/plans/`](../archive/plans/README.md); finished TODO lines move
  to [`archive/todo/`](../archive/todo/README.md) when the done list grows
  long ([recording progress](#recording-progress-in-todo)).
- Anything else that only fed another record (a handoff note's working
  files, a review's scratch output, a temporary script or step list) is
  deleted once its result is in the pull request, the owning page or the
  log; if it is dated evidence someone may need to check, it moves to
  [`docs/archive/`](../archive/README.md) instead. Archived records are
  never edited.
- Evidence is kept in few files. Commit the pictures a record discusses, not
  a full set of screenshots, and never a copy of what the repository's
  history already holds: link the commit or the release tag instead. When a
  set of pictures has served its purpose, remove it and point its record's
  links at a release tag that holds it, with a dated note. That is the one
  kind of edit an archived record gets: a link to something removed from the
  repository. GitHub lists at most 3,000 changed files for a pull request,
  and Lint's TODO ID check fails from that number on, so split a larger move or
  deletion. The repository itself has no such limit.

## Automated checks

On opening, reopening, pushing to or marking a pull request ready, Lint
checks its new TODO IDs against earlier open pull requests, including
drafts (CI-121). It reads the leading IDs in each title (including ranges
such as `CI-1..3` and lists such as `DIAG-46/47`), definitions in a changed TODO, and the names and
**Done** entries of changed fragments. It ignores references in prose
and IDs already defined on the base branch, so two follow-ups to the same
item can proceed. This read-only GitHub check runs only in CI. If GitHub
cannot supply the records, Lint fails and you can re-run it.

The repository checker runs in pre-commit and lint CI. Its tests run
synthetic trees in one Python process and compare the results with the
command line for a passing and a failing tree. The Git tests use real
repositories (TEST-10).

`scripts/check_repository.py` checks that:

- every TODO ID mentioned in the maintained documentation or a
  [change fragment](#change-fragments) is defined in TODO, listed as deferred
  in [deferred items](../project/deferred.md), ticked in a
  fragment's **Done** section or listed as done in
  [`docs/archive/todo/`](../archive/todo/README.md), and no ID is defined
  twice;
- no TODO ID appears, in words or in a link's anchor, on a page for users:
  `README.md`, the [documentation index](../README.md), the pages in
  [`docs/use/`](../use/README.md) and the
  [first-use examples' page](../../examples/first-use/README.md), which
  people building from source follow
  ([writing rules](documentation.md#writing-rules), DOC-71);
- every open TODO item is named in a table under TODO's
  [execution priorities](../../TODO.md#execution-priorities), by its ID, a
  range such as "**PERF-39** to **PERF-42**" or "the other **EDGE** items"
  (DOC-48);
- every maintained page under `docs/` is listed in the [index](../README.md)
  and sits in a reader folder (`use/`, `develop/` or `project/`);
- every open plan in [`project/plans/`](../project/plans/) has a dated file name, and every
  archived plan is listed in the [archive index](../archive/plans/README.md);
- repository paths named in `AGENTS.md`, `CONTRIBUTING.md`, the
  [implementation map](architecture.md) and this page exist, and so do those
  four pages;
- new source, script, maintained documentation and change fragment files
  carry an SPDX licence line;
- Python outside the dated records makes none of the calls newer than
  Python 3.8 that ruff does not report, such as `Path.write_text(newline=…)`
  (3.10) and `str.removesuffix` (3.9), listed in
  `scripts/check_repository.py` (REL-35);
- Python outside the dated records names the encoding of every text file it
  reads or writes (`read_text`, `write_text`, and `open` in a text mode), so
  Windows does not use cp1252 for it; output read from a subprocess is left
  to the platform, since tools write in its encoding (REL-53);
- only known folders and files sit at the top level of the repository, and
  every adapter under `plugins/` has tests under `tests/` and is named in
  [how the plug-ins behave](../use/plugins.md);
- every script directly in `scripts/` or `scripts/maintenance/` has a line
  in its folder's README ([where a script goes](architecture.md#where-a-script-goes));
- every `-DCONVOLVER_…` option in the maintained documentation (not the
  changelog or open plans), the workflows and `scripts/` is a CMake option
  of this build, with one of its allowed values where it lists them (in any
  case, as CMake upper-cases them), and
  [building](build.md) describes every option (DOC-2);
- every option shown with `convolver`, `convolver-preset` or
  `convolver-equalizer-apo` in a code block or span of the maintained
  documentation (not the changelog or open plans), run by any path
  (`./bin/convolver`, `./build/convolver`) and as any command of a pipeline
  or `&&` list, with lines ending in `\` joined, and every option on its
  own in a span in `docs/use/`, is
  one that tool parses (a `"--name"` literal in its source), and each tool's
  guide names every option it parses: the
  [command line](../use/command-line.md), [presets](../use/presets.md) and
  [Equalizer APO](../use/equalizer-apo.md) (DOC-2);
- every skill in `.agents/skills/` is linked from `.claude/skills/`, so that
  each agent finds it ([adding a skill](documentation.md#pages-agents-follow));
- no change adds a large binary file to Git history by accident
  ([large files](#large-files), CI-58).

`scripts/trademarks.py` also runs in pre-commit and lint CI (PLUG-5): the
README and every user guide that mentions VST must write its first mention
as "VST®" and end with the VST trademark block (Steinberg's unmodified logo
and the approved wording from `packaging/trademarks/vst.json`), and the macOS
installer's text must carry the mark and the notice. Run
`python3 scripts/trademarks.py --fix` after adding a page that mentions VST;
it writes the block but leaves the ® for you
([trademarks](../../packaging/trademarks/README.md)).

`scripts/check_format.py` finds the C++ sources to format, so a new adapter
folder is covered without editing a file list. pre-commit runs it with the latest stable packaged
clang-format and lint CI fails on any formatting difference, so commit
through the [Git hook](#while-working) every time, not only before review. Extend these checks, with a
regression test in `tests/repository_checks_tests.py`, when a new rule should
hold everywhere.

### Large files

Git keeps every file it is given for good, so a disposable artifact (a host's
project folder, a recording, a build product) that lands once weighs on every
clone afterwards. `scripts/check_repository.py` therefore flags a binary file
(as Git decides, with `.gitattributes`) that a change adds, or enlarges, by
1 MiB or more, and prints its path, its size and the three choices:

- **A deliberate fixture:** keep it, and add a line such as
  `/tests/data/long.wav large-fixture` to `.gitattributes`, so the next
  change to it passes too. The check prints the line to add; its leading
  `/` anchors it at the repository root, so a file of the same name in
  another folder is still checked.
- **Generated on demand:** have the test or a script create it, and leave
  the output untracked.
- **Test evidence:** attach it to the pull request, or keep it outside the
  repository, and commit only what the record needs. PERF-22 is the
  example: its timing CSV belongs in Git, the Audacity project it was
  measured with does not.

The check looks at what would actually land. In the commit hook, and in any
pre-commit run, it compares the staged blobs with `HEAD`, so a file already
committed locally is not flagged there; Lint then compares a pull request's
merge commit with the base branch it would land on (`--base HEAD^1`). That is
what lands when jrp squash-merges; a merge commit would also keep a file
added and deleted again inside the pull request. Files the change does not
add or enlarge, the multi-megabyte audio fixtures included, are never
flagged. Nor are text files, a file moved or copied unchanged, or a file a
local merge brings in from the other branch. Replacing a binary with one of
about the same size is not flagged either, although its new content stays in
history too.
