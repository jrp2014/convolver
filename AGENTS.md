<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Guidance for coding agents and contributors

Convolver applies multichannel FIR filters to audio (GPL-2.0-or-later). The repo
holds two implementations:

- **Portable core (active):** C++20 library, CLI and plug-in adapters built
  with CMake. `include/convolver/` (public API: the installed `engine.hpp`, `io.hpp`
  and `inspection.hpp`, plus the in-tree `host.hpp` and `advice.hpp`), `portable/` (engine, host
  lifecycle, FFT backends, libsndfile I/O, `.cfg` loader, CLI), `plugins/`
  (one folder per format: `plugins/vst3/`, `plugins/lv2/` and `plugins/au/`,
  `plugins/editor/` for the macOS window VST3 and the AU share, and
  `plugins/window/` for the out-of-process Linux window),
  `tests/` (one folder per area), `scripts/release/` and `packaging/`
  (release builds).
- **Historical Windows code (preserved):** `historical/` — the 2005–2006 engine
  and DirectShow/WMP/VST 2/CMD/Pipe front ends. It needs a Visual Studio
  2005-era toolchain and is not built by CI. Fix only proven defects there.

Start with `CONTRIBUTING.md` (formatting, analysis, lint), `TODO.md` (open
work and priorities) and `docs/project/status.md` (what is ready);
`docs/project/decisions.md` lists what jrp has already decided. Pages for
contributors and agents are in `docs/develop/` (the tables below say which
to read), user behaviour is in `docs/use/`, open plans are in
`docs/project/plans/` and finished ones in `docs/archive/plans/`. How the
documentation is organised and written, for agents too, is in
`docs/develop/documentation.md`.

## Taking on work

Follow `docs/develop/workflow.md`; the table below links each procedure. The
rules that apply everywhere:

- A review is read-only (no branch, commit or GitHub post unless the person
  asks, except the independent review of an open pull request), host testing
  records what was observed, and only a change gets a branch
  ([kinds of task](docs/develop/workflow.md#kinds-of-task)).
- One TODO item, or a tightly coupled group, per branch, in few, larger pull
  requests; the macOS and Windows windows take
  [one pull request a day](docs/develop/workflow.md#full-ci-runs), built
  group on group. Check open pull requests and `changes/` for the ID, then
  open a **draft titled with the ID** at once: that is the claim. Keep its
  **handoff note** current, push at every stopping point, and mark it ready
  once.
- Ask jrp before deciding anything permanent or user-facing (identities,
  state/preset formats, `.cfg` syntax, licences, sound-changing defaults,
  shipped dependencies, publishing).
- Code, DSP, plug-in, saved-state, `.cfg` and release changes need an
  **independent review** before ready
  ([which changes](docs/develop/workflow.md#which-changes-need-one)); wording
  findings never block or start another round. Call a pull request green
  only after listing its jobs by name on the latest commit
  ([merging](docs/develop/workflow.md#merging-and-afterwards)).
- jrp merges, in [rounds](docs/develop/workflow.md#merging-and-afterwards).
  Never merge, approve, push to `main` or move tags.

The `todo-item`, `review-change` and `release` skills (the last for the
[releasing guide](docs/develop/releasing.md)) only link to these sections.
They are in `.agents/skills/`, where Codex and Antigravity look, and
`.claude/skills/` links to them for Claude Code. An agent that finds no
skills follows this table; keep a lesson for every agent on the page it
belongs to, not in one tool's own skills or memory.

| Task | Section |
| --- | --- |
| Decide whether this is a review, host testing or a change | [Kinds of task](docs/develop/workflow.md#kinds-of-task) |
| Start an item | [Before you start](docs/develop/workflow.md#before-you-start), then [while working](docs/develop/workflow.md#while-working) |
| Continue someone else's branch | [Picking up someone else's work](docs/develop/workflow.md#picking-up-someone-elses-work) |
| Mark ready, or re-run a failed CI job | [Full CI runs](docs/develop/workflow.md#full-ci-runs) |
| Stop or hand over | [Handoff note](docs/develop/workflow.md#handoff-note) |
| Record a change, a finished item or a decision | [Change fragments](docs/develop/workflow.md#change-fragments) |
| Finish | [Verification](docs/develop/workflow.md#verification-for-each-kind-of-change), [definition of done](docs/develop/workflow.md#definition-of-done), [clearing processed records](docs/develop/workflow.md#clearing-processed-records) |
| Review a change, or several related pull requests | [Independent review](docs/develop/workflow.md#independent-review), [related pull requests](docs/develop/workflow.md#related-pull-requests) |
| Audit the code | [Auditing the code](docs/develop/workflow.md#auditing-the-code) |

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
| A CI run failed | [Reading a failed job](docs/develop/ci.md#reading-a-failed-job), [evidence from failed CI runs](docs/develop/ci.md#evidence-from-failed-ci-runs), [intermittent failures](docs/develop/ci.md#intermittent-failures) |
| Why CI ran or skipped a job | [CI triggers](docs/develop/ci.md#ci-triggers) |
| FFT backend or a speed claim | [Selection and contract](docs/develop/fft-backends.md#selection-and-contract); the evidence on [measurements](docs/develop/fft-measurements.md) |
| Write host-test steps or record results | [Every report](docs/develop/host-testing.md#every-report) and the host's section of [host testing](docs/develop/host-testing.md) |
| Candidates and release packages | [Releasing](docs/develop/releasing.md#candidates) |
| Change documentation | [One home for each topic](docs/develop/documentation.md#one-home-for-each-topic), [writing rules](docs/develop/documentation.md#writing-rules) |
| What jrp has decided | Search [decisions](docs/project/decisions.md) for the topic (it is long: read the entries you find, not the whole page), and any **Decisions:** section in `changes/` not yet folded in |

## Build and test

Verify in proportion to the change: the
[verification table](docs/develop/workflow.md#verification-for-each-kind-of-change)
says what prose, executable examples, tooling, code, DSP and plug-in changes
each need. A prose-only change needs the Git hook's checks and a check that the
commands it adds or changes still work, not a native build. Any change to C++, CMake or a test CTest runs uses the sanitizer build
(all builds, presets and plug-in SDKs are in `docs/develop/build.md`):

```sh
cmake -S . -B build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DCONVOLVER_SANITIZERS=ON
cmake --build build --parallel "$(getconf _NPROCESSORS_ONLN)"
ctest --test-dir build --output-on-failure --parallel 4
```

What to install is in [dependencies](docs/develop/build.md#dependencies) and
[which libraries each build uses](docs/develop/build.md#which-libraries-each-build-uses);
Claude Code cloud sessions install it, the newest Clang and CMake and the
latest stable Clang tools through `.claude/hooks/session-start.sh`, which
writes what it installed and each step that failed to
`~/.cache/convolver-setup.txt`: read that file before building, and say in
the pull request when a failed step changed what you could run. There, add
the [faster-rebuild options](docs/develop/build.md#faster-rebuilds). The configurations CI runs are in
[CI](docs/develop/ci.md#which-configurations-run-which-tests).

- Every DSP change must pass the direct double-precision oracle tests in
  `tests/native/engine_tests.cpp`; report the worst error you observed
  (relative to the output peak, as the test prints it).
- `tests/regression/` compiles **historical** functions by slicing
  `historical/` source on text markers. If you edit those files, update the
  matching `tests/regression/*.py` in the same change.
- Commit through the pre-commit Git hook, **every** time, draft commits
  included; it runs the checks your files affect, and only
  [these cases](docs/develop/workflow.md#while-working) need more before a
  push. It formats the C++ and Python, and lint CI fails on any
  difference; it also runs the [lint checks](CONTRIBUTING.md#lint-checks), the
  [repository rules](docs/develop/workflow.md#automated-checks) included.
  Changed portable C++ sources, and the plug-in sources Linux compiles,
  must also pass clang-tidy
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
  `changes/<ID>.md`; every finished TODO item gets a changelog entry there,
  and a change that alters what a plug-in host shows says under
  **Host look** what a person should see once in a real host
  ([change fragments](docs/develop/workflow.md#change-fragments)). Do not
  edit `TODO.md` in a pull request, except to add a new open item: the
  fragment's **Done** line finishes an item, the pull request says what an
  advanced item's **Remains** should read, and the daily fold updates the
  page ([recording progress](docs/develop/workflow.md#recording-progress-in-todo)).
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
- Diagnosis: keep what was observed apart from its cause. Record the symptom
  and its evidence, say which cause you proved and which you only suspect, and
  keep the diagnostics that showed it (the Convolver log, test output, CI
  evidence) in the pull request or host record instead of replacing them.
  Verify on the path a user takes: the window as a host draws it, or its
  window test; the run-time choice of AVX2 and FMA kernels and the portable
  fallback, and the FFT backend the build actually uses; and the moments
  where work races or is cancelled, such as a filter chosen while another
  loads, or a window, project or instance closed during a load
  ([host-only behaviour](docs/develop/workflow.md#while-working)).
- Asynchronous work: tie every callback, background job and timer (filter
  loads, the Response worker, window timers, the Audio Unit's dispatch work,
  LV2's worker) to the lifetime of the object and state that started it, and
  ignore a completion that arrives after its owner was replaced or destroyed,
  or after a newer request. Apply each check that allows or refuses
  something (channel and length limits, a filter that does not suit the
  track, what a setting allows) the same way in the window, the host's
  parameters and automation, restored projects and presets, the
  command-line tools and `convolver-stream`'s control channel.
- Connected features: never add or change a feature in isolation. Check
  and update every workflow and surface it reaches, so that state and
  behaviour agree end to end: changes heard during playback (filter
  replacement, gain ramps, Latency), the Mac and Windows windows and their
  Response view, the Linux VST3 window, the host's own controls and automation
  (all LV2 has, and VST3 on Linux without Qt 6 or GTK 4),
  all three formats, saved projects and presets, host undo, Status and the
  Convolver log, `.cfg` reading, the command-line tools (`convolver` with its
  inspection and comparison, `convolver-preset`, `convolver-equalizer-apo`,
  `convolver-stream`), Convolver Doctor, the library API, the settings a new
  instance starts with, and the user guides, the A to Z index and the release
  notes.
- Public neutrality: keep public material (code, comments, documentation,
  tests, fixtures, commit messages, pull requests, issues and release notes)
  about Convolver and the open-source projects it uses or works with. Never
  name or compare proprietary convolution reverbs or room-correction
  convolvers that compete with Convolver, or describe investigations of
  them. Naming a program Convolver works with is not a comparison: plug-in
  hosts (in compatibility notes, host tests and fixes), the players and
  filter designers that read or write its `.cfg` files, and sources of
  impulse responses
  ([describing other programs](docs/develop/documentation.md#writing-rules)).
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
- Focused changes: a pull request carries one focused change, with no
  unrelated formatting or line-ending churn; leave lines you are not
  otherwise changing as they are, keep each file's line endings, and state
  the audible or numerical effect of a DSP change.
