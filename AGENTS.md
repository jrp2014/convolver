<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Guidance for coding agents and contributors

Convolver applies multichannel FIR filters to audio (GPL-2.0-or-later). The repo
holds two implementations:

- **Portable core (active):** C++20 library, CLI and plug-in adapters built
  with CMake. `include/convolver/` (public API: the installed `engine.hpp`, `io.hpp`
  and `inspection.hpp`, plus the in-tree `host.hpp` and `advice.hpp`), `portable/` (engine, host
  lifecycle, FFT backends, libsndfile I/O, `.cfg` loader, CLI), `plugins/`
  (one folder per format: `plugins/vst3/`, `plugins/lv2/` and `plugins/au/`,
  and `plugins/editor/` for the macOS window VST3 and the AU share),
  `tests/` (one folder per area), `scripts/release/` and `packaging/`
  (release builds).
- **Historical Windows code (preserved):** `historical/` — the 2005–2006 engine
  and DirectShow/WMP/VST 2/CMD/Pipe front ends. It needs a Visual Studio
  2005-era toolchain and is not built by CI. Fix only proven defects there.

Start with `CONTRIBUTING.md` (formatting, analysis, lint), `TODO.md` (open
work and priorities) and `docs/project/status.md` (what is ready);
`docs/project/decisions.md` lists what jrp has already decided. The pages written
for contributors and agents are in `docs/develop/`: build commands in
`docs/develop/build.md`, the implementation map in
`docs/develop/architecture.md`, tests in `docs/develop/testing.md`,
`docs/develop/plugin-testing.md` and `docs/develop/ci.md`, the
plug-in rules in `docs/develop/plugin-contract.md` and the procedures in
`docs/develop/workflow.md`. User behaviour is described in `docs/use/`: the
command line in `docs/use/command-line.md`, configurations in
`docs/use/configuration.md` and the plug-ins in `docs/use/plugins.md`. Open plans are in `docs/project/plans/`;
finished and superseded ones are in `docs/archive/plans/`. How the
documentation is organised and written, for agents too, is in
`docs/develop/documentation.md`.

## Taking on work

Follow `docs/develop/workflow.md`. In short:

- Tell a review, local host testing and a change apart
  ([kinds of task](docs/develop/workflow.md#kinds-of-task)). A review is
  read-only: no branch, commit or GitHub post unless the person asks, except
  the independent review of an open pull request. Host testing records what
  was observed. Only a change gets a branch and the rules below.
- One TODO item (or a tightly coupled group) per branch, and fewer, larger
  pull requests rather than many small ones, since each full CI run takes
  long. Open a **draft pull request titled with the ID** as soon as you
  start; that is the claim. Check open pull requests for the ID first.
- Keep the **handoff note** in the pull request description current, and push
  at every stopping point: cloud sessions are discarded without warning.
  Push the final commit while still a draft and mark it ready once, and
  answer each review round on a ready pull request in one push; what to
  push when, and when to mark ready, are in
  [while working](docs/develop/workflow.md#while-working) and
  [full CI runs](docs/develop/workflow.md#full-ci-runs).
- Ask jrp before deciding anything permanent or user-facing (identities,
  state/preset formats, `.cfg` syntax, licences, sound-changing defaults,
  shipped dependencies, publishing).
- Before marking ready: the definition of done in the workflow guide, and,
  for code, DSP, plug-in, saved-state, `.cfg` or release changes, an
  **independent review** by someone who did not write the change
  ([which changes](docs/develop/workflow.md#which-changes-need-one)). Wording
  findings never block or start another round.
- Call a pull request green only after listing its jobs by name on the
  latest commit ([merging](docs/develop/workflow.md#merging-and-afterwards)).
- jrp merges. Never merge, approve, push to `main` or move tags.

The procedures, for any agent, are these sections of the workflow guide.
Claude Code sessions reach the same sections through three repository
skills, `todo-item` (start, resume, hand over or finish an item),
`review-change` (the independent review) and `release` (the
[releasing guide](docs/develop/releasing.md)'s steps for a release), which
only link to them; the link check covers
`.claude/skills/`, so a renamed section fails in pre-commit.

| Task | Section |
| --- | --- |
| Decide whether this is a review, host testing or a change | [Kinds of task](docs/develop/workflow.md#kinds-of-task) |
| Start an item | [Before you start](docs/develop/workflow.md#before-you-start), then [while working](docs/develop/workflow.md#while-working) |
| Continue someone else's branch | [Picking up someone else's work](docs/develop/workflow.md#picking-up-someone-elses-work) |
| Mark ready, or re-run a failed CI job | [Full CI runs](docs/develop/workflow.md#full-ci-runs) |
| Stop or hand over | [Handoff note](docs/develop/workflow.md#handoff-note) |
| Record a change, a finished item or a decision | [Change fragments](docs/develop/workflow.md#change-fragments) |
| Finish | [Verification](docs/develop/workflow.md#verification-for-each-kind-of-change), [definition of done](docs/develop/workflow.md#definition-of-done), [clearing processed records](docs/develop/workflow.md#clearing-processed-records) |
| Review a change | [Independent review](docs/develop/workflow.md#independent-review) |

## Read only what the task needs

`TODO.md`, the testing pages and the plug-in contract are long
reference pages: go to the section your task needs instead of reading them
whole.

| Task | Read |
| --- | --- |
| Choose or claim work | [Execution priorities](TODO.md#execution-priorities), then search `TODO.md` for the item's ID |
| Find the code and its tests | [Change and test map](docs/develop/architecture.md#change-and-test-map) |
| Decide what to run before pushing | [Verification](docs/develop/workflow.md#verification-for-each-kind-of-change) |
| Build | [Sanitizer build](docs/develop/build.md#sanitizer-build-for-changes); plug-in SDKs under [plug-ins](docs/develop/build.md#plug-ins) |
| Understand a native test | [Native production tests](docs/develop/testing.md#native-production-tests) |
| Change or debug a plug-in | The [adapter contract](docs/develop/plugin-contract.md) section for the behaviour, [plug-in comparisons](docs/develop/plugin-testing.md#plug-in-comparisons) and the format's own [tests](docs/develop/plugin-testing.md#plug-in-format-tests) |
| A load-timing test failed or skipped | [Load timing](docs/develop/load-timing.md) |
| A CI run failed | [Evidence from failed CI runs](docs/develop/ci.md#evidence-from-failed-ci-runs), [intermittent failures](docs/develop/ci.md#intermittent-failures) |
| Why CI ran or skipped a job | [CI triggers](docs/develop/ci.md#ci-triggers) |
| FFT backend or a speed claim | [Selection and contract](docs/develop/fft-backends.md#selection-and-contract); the evidence on [measurements](docs/develop/fft-measurements.md) |
| Write host-test steps or record results | [Every report](docs/develop/host-testing.md#every-report) and the host's section of [host testing](docs/develop/host-testing.md). For unattended REAPER comparisons, reuse the [private profile and batched jobs](docs/develop/host-testing.md#compare-the-published-plug-in-with-reaverb) |
| Candidates and release packages | [Releasing](docs/develop/releasing.md#candidates) |
| Change documentation | [One home for each topic](docs/develop/documentation.md#one-home-for-each-topic), [writing rules](docs/develop/documentation.md#writing-rules) |
| What jrp has decided | Search [decisions](docs/project/decisions.md) for the topic (it is long: read the entries you find, not the whole page), and any **Decisions:** section in `changes/` not yet folded in |

## Build and test

Verify in proportion to the change: the
[verification table](docs/develop/workflow.md#verification-for-each-kind-of-change)
says what prose, executable examples, tooling, code, DSP and plug-in changes
each need. A prose-only change needs `pre-commit run --all-files` and a check that the
commands it adds or changes still work, not a native build. Any change to C++, CMake or a test CTest runs uses the sanitizer build
(all builds, presets and plug-in SDKs are in `docs/develop/build.md`):

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DCONVOLVER_SANITIZERS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure --parallel 4
```

What to install is in [dependencies](docs/develop/build.md#dependencies) and
[which libraries each build uses](docs/develop/build.md#which-libraries-each-build-uses);
Claude Code cloud sessions install it, and the latest stable Clang tools,
through `.claude/hooks/session-start.sh`. The configurations CI runs are in
[CI](docs/develop/ci.md#which-configurations-run-which-tests).

- Every DSP change must pass the direct double-precision oracle tests in
  `tests/native/engine_tests.cpp`; report the worst error you observed
  (relative to the output peak, as the test prints it).
- `tests/regression/` compiles **historical** functions by slicing
  `historical/` source on text markers. If you edit those files, update the
  matching `tests/regression/*.py` in the same change.
- Run `pre-commit run --all-files` before **every** push, draft commits
  included. It formats the C++ and Python, and lint CI fails on any
  difference; it also runs the [lint checks](CONTRIBUTING.md#lint-checks), the
  [repository rules](docs/develop/workflow.md#automated-checks) included.
  Changed portable C++ sources must also pass clang-tidy
  ([formatting and analysis](CONTRIBUTING.md#formatting-and-analysis)).
- Do not claim something builds or passes unless you ran it.

## Versioning

Full rules: [source versioning](docs/develop/versioning.md).

- `VERSION` is the one version source; never copy it elsewhere. Leave it
  and tags alone: a bot bumps PATCH and tags after each push
  to `main`. For a minor or major step, label the pull request
  `version:minor` or `version:major`. Never move a published tag.
- Do not change plug-in IDs or state-format versions to match a package
  version. The version helper commits and tags even without `--push`, so it
  is **not a dry run**; test with `python3 tests/versioning_tests.py`.

## Rules

- Shared records: add new entries to `CHANGELOG.md`, TODO's done list and
  `docs/project/decisions.md` only through the pull request's fragment,
  `changes/<ID>.md`; every finished TODO item gets a changelog entry there
  ([change fragments](docs/develop/workflow.md#change-fragments)).
- Clear what has been processed: once something is consolidated into its
  lasting home, delete the original (folded fragments, scratch files) or move
  dated evidence and finished plans to `docs/archive/`, in the same change
  ([clearing processed records](docs/develop/workflow.md#clearing-processed-records)).
- Documentation: follow the [documentation guide](docs/develop/documentation.md)
  (readers, kinds of page, writing rules, which page owns each topic), and
  keep [product claims current and substantiated](docs/develop/documentation.md#current-claims-and-dated-evidence)
  in the same change that affects them. Update
  the owning page when behaviour changes; keep open work and documented
  limitations in [TODO.md](TODO.md). Distinguish tests you ran from configured
  CI coverage, and preserve dated evidence and historical originals.

- External dependencies: keep every one on its newest formal release, and
  record the reason beside anything older
  ([supporting libraries](docs/develop/build.md#supporting-libraries),
  [compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
- Platform optimisation: use each platform's built-in optimisation methods
  behind a portable interface with a portable fallback, adopting each only
  for a measured gain and keeping output the same or within its stated
  bound ([platform optimisation](docs/develop/architecture.md#platform-optimisation)).
- Real-time path: `Engine::process` and everything it calls must not allocate,
  lock or do I/O (`engine_tests.cpp` checks allocation). Preparation, FFTW
  planning and wisdom stay outside processing.
- `.cfg` compatibility is a product feature (Roon, JRiver and Audiolense use it).
  Preserve relative paths, signed-zero routes, fractional route gains, delay
  truncation and list selection. Syntax changes need a recorded decision.
- Keep component boundaries in `docs/develop/architecture.md`; split files only
  when a responsibility grows.
- `docs/historical/` files are byte-exact copies with recorded hashes; never edit
  them. Do not reformat files under `historical/`; it destroys `git blame`.
- Line endings: LF in the repo; `.sln`, `.vcproj`, `.rc` are CRLF via `.gitattributes`.
- Vendored third-party code (`historical/Common/`, `historical/fftw/`,
  `historical/libsndfile/` headers) is not ours to patch.
- New files carry `// SPDX-License-Identifier: GPL-2.0-or-later`.
- Keep commits focused; state the audible or numerical effect of a DSP change.
