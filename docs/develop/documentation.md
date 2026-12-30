<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Maintaining the documentation

[Documentation index](../README.md) · [Implementation map](architecture.md)

For anyone, person or coding agent, who writes or changes documentation.

**In short:**

- Every maintained page is for one reader and is one kind of page. Readers have
  their own folders: `docs/use/` for people applying filters, `docs/develop/`
  for people building or changing Convolver, `docs/project/` for status, plans
  and decisions. Dated records live in `docs/archive/` and are never edited.
- The four kinds are tutorial, how-to, reference and background. A section
  written for another reader or kind moves to its own page and leaves a link.
- Each fact has one home (table below); other pages link to it.
- Developer pages double as agent instructions, so repository skills and
  `AGENTS.md` point at them instead of repeating them.

The pages were sorted into these folders on 23 October 2026 (DOC-4,
[plan](../archive/plans/2026-10-23-documentation-by-reader.md)), and the
repository checks keep new pages in them.

Contents: [readers](#readers-and-folders) · [kinds of page](#kinds-of-page) ·
[writing rules](#writing-rules) · [pages agents follow](#pages-agents-follow) ·
[one home for each topic](#one-home-for-each-topic) ·
[updating a behaviour](#updating-a-behavior) ·
[current claims and dated evidence](#current-claims-and-dated-evidence) ·
[automated checks](#automated-checks)

## Readers and folders

| Folder | Reader | What they want | Keep out |
| --- | --- | --- | --- |
| `docs/use/` | Someone applying filters with the command-line tool, in a plug-in host, or system-wide on Windows or Linux. Shipped in preview packages. | Install, load a filter, hear it, fix a problem | Build recipes, SDK versions, internals, TODO IDs, test evidence |
| `docs/develop/` | Someone building from source, embedding the library, packaging a fork or changing Convolver, including coding agents | Build, find the code, know the rules and contracts, prove a change | User hand-holding, history |
| `docs/project/` | jrp, and anyone asking where Convolver is going and why | Status, direction, open plans, decisions, history | Instructions |
| `docs/archive/` | Anyone checking what was true or decided at a date | Dated reviews, completed or superseded plans, release records, full entries of finished TODO items | Anything current; records are never edited, apart from [links to removed files](workflow.md#clearing-processed-records), but the index pages in it (such as `archive/plans/README.md`) are maintained |

The root keeps the files people and GitHub expect: `README.md`,
`CONTRIBUTING.md`, `AGENTS.md`, `CLAUDE.md`, `TODO.md` and `CHANGELOG.md`.

## Kinds of page

| Kind | Purpose | Shape |
| --- | --- | --- |
| **Tutorial** | Get a newcomer to a first success | One path, real example files, the expected result at each step, no options |
| **How-to** | Do one task | Prerequisites, numbered steps, how to tell it worked, what to do if it did not |
| **Reference** | Look something up | Complete; tables; one topic per heading; no story and no history |
| **Background** | Understand why or how | Prose and diagrams, no steps; links to the how-to and reference pages |

The [index](../README.md) shows each page's kind next to its title. Dated
records (reviews, release records, completed plans) are not one of the four
kinds; the index labels them **Record**.

## Writing rules

Write for a reader who has not seen the development conversations. Short
pages help only if each sentence can be understood on its own.

1. Lead with what the reader needs most. Name the audience when the title
   and opening leave it unclear. On a longer page, add a short summary or
   contents list if it helps readers find their starting point. Keep any
   summary current when the facts change.
2. Cover one reader and one kind. If a section is for someone else, move it and
   leave a one-line link.
3. Define a term the first time it is used, or link to [concepts](../use/concepts.md).
   Explain what an option does before its internal mechanism, and use one
   working example before describing exceptions.
4. Say each fact in one place; other pages link to it, so they cannot drift
   apart.
5. Use headings a reader would search for: tasks on how-to pages ("Load a
   filter in your host"), nouns on reference pages ("Output formats"). Keep link
   text meaningful and tables small enough to scan.
6. Call the project's owner jrp, and give dates as "23 October 2026".
7. Use the [words Convolver uses](../use/concepts.md#words-convolver-uses) for
   filters, IR files, configurations, presets and projects, in pages and in
   every message a user reads (the window, the Status text, the log and the
   tools' output). Developer pages add two words users never see: the saved
   **state** is what a plug-in writes into a project or preset (a user
   message says "the saved project or preset", and what follows says what
   is wrong in the same words, such as "it ends before all of its data"), and a **CMake preset** or
   **build configuration** is named in full wherever a plug-in preset or a
   filter's configuration could be meant.
8. Name another program only as the
   [public neutrality rule](../../AGENTS.md#rules) allows, and describe it
   neutrally: say what it does, or what its users reported, with the source
   and date, and never disparage it. Name a
   source about another product by its title and date, or a repository by
   its owner, name and commit, without a link.
9. Keep what someone types or a script reads in ASCII: commands, options
   and `.cfg` or list examples use `-6`, straight quotes, `--option` and a
   decimal point. Where a page describes what someone sees, write it as
   they see it: `−6 dB`, `2 in → 2 out`, `×0.5`, and menu labels exactly,
   such as **Choose File…**. The Status line stays ASCII, as a host's short
   field may not show more. Quote a user's file name exactly as given, in
   either setting.

On pages in `docs/use/`:

- No TODO IDs, pull request numbers, commit hashes or decision dates in the
  body. The [repository checks](workflow.md#automated-checks) reject a TODO
  ID here, and in a link to a heading that names one. Where something is
  unfinished, one **Status** note near the top says so in plain words and
  links to the status page.
- No internal names (`HostFilter`, "generation", "oracle") or project words
  ("adapter", "candidate") without an explanation.
- State behaviour, not evidence: "the plug-in plays silence if the preset does
  not match" belongs here; which test checks it belongs in [testing](testing.md).
  A quantitative performance, accuracy or comparative claim is the exception:
  it links its evidence ([current claims](#current-claims-and-dated-evidence)).
- Lead with what a capable reader needs, and keep elementary steps short or
  in a part they can skip, so nobody has to wade through basics to reach it.
- End each how-to with how to tell it worked and where to look if it did not.
- Aim for fewer than about 150 lines; a longer page is usually two tasks.
- Name another program only where Convolver works with it, such as the
  programs that read `.cfg` files, and do not link to competing plug-ins.

On pages in `docs/develop/`, TODO IDs, source paths and test names are welcome,
because this reader acts on them. Contracts (what must stay true) live in
reference pages such as the [plug-in adapter contract](plugin-contract.md), not
in plans. Records carry their date and commit and are never edited afterwards;
a newer page supersedes them.

## Pages agents follow

Coding agents read the same pages as people. Write `docs/develop/` so an agent
can act on it without a separate copy of the rules:

- Give commands exactly, in code blocks, from the repository root, with the
  expected result or the check that shows success.
- Write procedures as numbered steps with explicit conditions ("if the pull
  request already exists, …"), and checklists as lists an agent can tick.
- Name files, targets, tests and options exactly, in backticks, so they can be
  searched for. `scripts/check_repository.py` checks that paths named in
  `AGENTS.md`, `CONTRIBUTING.md`, the [implementation map](architecture.md) and
  [workflow](workflow.md) exist.
- Keep anchors stable; skills and `AGENTS.md` link to sections by anchor.
- Put every rule on exactly one page. `AGENTS.md` lists the rules that apply
  everywhere and links to the rest; a repository skill in `.agents/skills/`
  only says when it applies and links to the section to follow, by anchor,
  so the [link check](#automated-checks) catches a renamed section. If a
  skill needs more than that, the missing text belongs on the page.
- Add a skill as `.agents/skills/NAME/SKILL.md`, where Codex and Antigravity
  look, and link it for Claude Code with
  `ln -s ../../../.agents/skills/NAME/SKILL.md .claude/skills/NAME/SKILL.md`.
  The file is the link, not its folder in `.agents/skills/`: Antigravity has
  been reported not to follow links there. `scripts/check_repository.py` checks that
  each skill is in both places.

## One home for each topic

| Topic | Authoritative page | Check against |
| --- | --- | --- |
| Purpose and first command | [README](../../README.md) | Build and run the example |
| Navigation and vocabulary | [Index](../README.md), [using Convolver](../use/README.md), [concepts](../use/concepts.md), and the users' A to Z [index](../use/index-of-terms.md), which holds links only: add a line when a page gains an option, setting, field or message code | Current entry points; avoid unexplained abbreviations; the A to Z index has a line for every option in `convolver --help` and one for the message codes |
| First successes | [Your first filter](../use/first-filter.md), [your first sound in a host](../use/first-sound-in-a-host.md) | `examples.first_use` runs the first; the release examples check the second |
| Configuration grammar | [Configuration](../use/configuration.md) | `config_parse.cpp`, `config.cpp`, corpus |
| CLI options, output formats and inspection | [Command-line reference](../use/command-line.md), with [output formats and dither](../use/command-line-formats.md), [inspecting and comparing files](../use/command-line-checks.md) and [FFTW plan tuning](../use/command-line-fft-tuning.md); `scripts/check_repository.py` checks that one of them names each option | `main.cpp`, `inspection_cli.cpp`, `compare_cli.cpp`, `combine_cli.cpp`, `dither_advice.cpp` and tests |
| How Convolver processes audio, what it costs and how to lower it, for users | [How Convolver processes audio](../use/processing.md); the measured load, memory and saved size on [what one plug-in can handle](../use/supported-workloads.md) | `partitions.hpp`, `engine.cpp`, the [implementation map](architecture.md#processing-data-flow), [FFT and engine measurements](fft-measurements.md) |
| A null test anyone can run, and its reference files | [Test that the output is correct](../use/null-test.md); in the package, `examples/null-test/README.md` | `examples/null-test/reference.py`, `native.null_test`, the release examples |
| What Convolver does not do | [Limits](../use/limits.md) | TODO's documented limitations |
| Symptoms and fixes | [Troubleshooting](../use/troubleshooting.md) | Diagnostics in `config.cpp`, the tools and the adapters |
| Reporting a problem or feedback | [Report a problem](../use/report-a-problem.md) | The issue forms in `.github/ISSUE_TEMPLATE/`, the release notes written by `scripts/release/prepare_release.py`, the log locations in [the Convolver log](../use/plugin-status.md#the-convolver-log) |
| Other readers of the format, path portability | [Other programs](../use/other-programs.md) | `tests/compatibility/`, `downstream-evidence.json` |
| Component boundaries and change map | [Implementation map](architecture.md) | Actual symbols, callers, targets and test names |
| Where a new script goes, and what each script does | [Where a script goes](architecture.md#where-a-script-goes); each script in its folder's README: [scripts](../../scripts/README.md), [maintenance scripts](../../scripts/maintenance/README.md) | The scripts' callers in `.pre-commit-config.yaml`, the workflows and CMake |
| Package consumption, engine API and resource limits | [Library guide](library.md) | CMake exports, public headers, external-consumer tests, `native.limits` |
| Building from source, every target and format, CMake presets | [Build from source](build.md) | `CMakeLists.txt`, `CMakePresets.json`, the CI workflows |
| Installing the plug-ins | [Install](../use/install.md) | Packaging, installers, each format's bundle layout |
| The user-guide website: how the pages become the site | [The user-guide website](#the-user-guide-website) on this page | `docs/site/`, `scripts/build_user_site.py`, `tests/user_site_tests.py`, `.github/workflows/site.yml` |
| Which licence covers each program a package holds, and why | [Licences](../use/install.md#licences); the release obligations in [releasing](releasing.md#licences-and-corresponding-source) | `packaging/licenses/`, `plugins/au/NOTICE.txt`, the VST3 credits in `plugins/vst3/CMakeLists.txt`, `plugins/lv2/generate_ttl.py`, `libsndfile_licence_problems()` in `scripts/release/contract.py` |
| How the plug-ins behave for users: formats, channels, audio, older projects, and the map of the plug-in pages | [How the plug-ins behave](../use/plugins.md) | The adapter contract, adapter and harness tests |
| What each way of loading a filter reads, configuration lists, filters that do not fit | [Loading a filter in the plug-ins](../use/plugin-filters.md), the inputs in its [loading a filter](../use/plugin-filters.md#loading-a-filter) table | The adapter contract, adapter and harness tests |
| The plug-ins' Gain, Gain mode, Mix and Latency, the tail and bypass | [Plug-in settings, latency and bypass](../use/plugin-settings.md) | `portable/host.cpp`, the adapter contract, the settings tests of each format |
| Why Bypass and Mix are silent for a crossover, which filters are missed, and how users stay safe | [Crossovers, Bypass and Mix](../use/crossovers-and-bypass.md); the rule itself in [bypass](../use/plugin-settings.md#bypass) | `dry_signal_rule()` in `host.hpp`, `native.host` `own_input_rule` |
| What Status says and what the Convolver log records, for users | [Plug-in status and the Convolver log](../use/plugin-status.md); the words each surface shows in [plug-in diagnostics](plugin-diagnostics.md) | `host_log.cpp`, `host_report.cpp`, `host_report_text.cpp`, each adapter's Status |
| Host-specific behaviour, for users | [Notes for particular hosts](../use/plugin-hosts.md) | [Host compatibility](../project/host-compatibility.md) |
| Tested host versions, failures, fixes and harness limits | [Host compatibility](../project/host-compatibility.md) | [Host testing](host-testing.md), [plug-in tests](plugin-testing.md) and [session records](../archive/reviews/README.md) |
| The LV2 plug-in's layouts, ports and Filter parameter | [The LV2 plug-in](../use/plugin-lv2.md) | `plugins/lv2/generate_ttl.py`, `plugins/identities.json`, the LV2 tests |
| What each part of Convolver's window shows and does | [Convolver's window](../use/plugin-window.md) | `plugins/editor/`, `plugins/vst3/editor_win*.cpp`, `plugins/vst3/editor_linux.cpp`, `plugins/window/`, `portable/window_model.cpp`, `portable/host_report.cpp`, `portable/host_report_text.cpp` |
| What every plug-in adapter must do | [Plug-in adapter contract](plugin-contract.md) | `host.hpp`, the PLUG-2 harness, each adapter's tests |
| Why a plug-in failed or plays silence, and the words each surface shows | [Plug-in diagnostics](plugin-diagnostics.md) | `host.hpp` (`HostFailure`, `HostStatus`), `host_log.cpp`, `host_report.cpp`, `host_report_text.cpp`, `advice.hpp` |
| What a plug-in saves and what a preset file holds | [Plug-in state and preset files](plugin-state-format.md) | `state.cpp`, `presets.cpp`, `native.state`, `native.presets` |
| Plug-in identities and channel layouts | [Plug-in identities](plugin-identities.md) | `plugins/identities.json`, `tests/identities_tests.py`, `vst3.identities` |
| Plug-in presets, the preset tool and the host preset folders | [Plug-in presets](../use/presets.md), the folders in its [preset folders](../use/presets.md#preset-folders) table; file formats in the [plug-in state format](plugin-state-format.md#preset-files) | `portable/presets.*`, `portable/preset_main.cpp`, `native.presets`, `plugins.presets`, `vst3.preset_format` |
| System-wide filtering on Windows | [Equalizer APO export](../use/equalizer-apo.md) | `portable/equalizer_apo*.cpp`, `export.equalizer_apo` and its model of Equalizer APO |
| System-wide filtering on Linux | [System-wide filtering with PipeWire](../use/pipewire.md) | The LV2 adapter's restore of a bare path (`lv2.adapter`); the [PipeWire results](../project/host-compatibility.md#jalv-and-pipewire) |
| Plug-in downloads and release gates | [Install](../use/install.md), [releasing](releasing.md), [macOS signing](macos-signing.md), [build from source](build.md#preview-recipe), [host testing](host-testing.md) | `packaging/release-policy.json`, `scripts/release/`, `tests/release/`, candidate workflow |
| Status, evidence levels and direction | [Status](../project/status.md) | TODO, open pull requests, GitHub releases, host records |
| jrp's decisions | [Decisions](../project/decisions.md), with the details on the page each row links to; other pages state decisions as plain fact ([rule](workflow.md#while-working)). New ones arrive through [change fragments](workflow.md#change-fragments) | TODO, the guides and pull requests that describe the work |
| Dependency choices: which FFT and sound-file library each build uses, and how to change it | [Build from source](build.md#which-libraries-each-build-uses); the reasons in the [implementation map](architecture.md#dependency-choices) | `CMakeLists.txt`, the release policy |
| FFT selection and performance evidence | [FFT guide](fft-backends.md); the headlines, the everyday budget and how to measure again on [FFT and engine measurements](fft-measurements.md), which indexes the archived dated records | Adapter contract; dated measurement artifacts |
| Verification | [Testing](testing.md), [plug-in tests](plugin-testing.md); the load-timing method on [load timing](load-timing.md) | CMake registrations, actual run results |
| When CI runs what, and what to do when it fails | [CI](ci.md) | The workflow files and their `scope` jobs, `scripts/ci_scope.py`, `scripts/ci_evidence.py` |
| Open work | [TODO](../../TODO.md) | Current source and linked issues/plans |
| What a person should see in a real host at the next release | [What to look at in a host](../project/host-look.md), filled from [change fragments](workflow.md#change-fragments); how a release uses it in [releasing](releasing.md#the-look-list) | The smoke test's part L, which reads the page |
| Claiming, handing over and reviewing work | [Workflow](workflow.md) | Pull request template, repository checks, `.agents/skills/` (pointers only) |
| How documentation is organised and written | This page | The index, the link and repository checks |
| Product claims in the README, user guides and release notes | [Current claims](#current-claims-and-dated-evidence) on this page; the workflow, the pull request template and AGENTS.md link to it | The guide, test or dated measurement behind each claim; the published release |
| Past releases and provenance | [History](../project/history.md) and dated records | Recorded evidence; never rewrite a past result as current |

Short summaries may link to these pages; avoid copying their option lists,
limits, test counts or TODOs into several places. Preview packages ship every
page in `docs/use/`; `scripts/release/package_docs.py` turns their links to
other pages into links to the source repository at the packaged commit, so
write those pages as usual. Commands marked `<!-- executable-example -->` in
`docs/use/` must run a bundled tool from the package folder, as
`./bin/TOOL INPUT OUTPUT...`, or as
`./bin/convolver --filter F --input I --output O` (with `--block-size N` or
`--gain-db DB` if the page needs them) or
`./bin/convolver --compare OUTPUT EXPECTED` (which must find a match). A
render marked `<!-- refused-example -->` must instead fail with exit status 1,
write no output and print the message in the next `text` block (compared with
line breaks ignored); a comparison marked so must find a difference and print
that block. The
release tests run them in page order (`tests/release/documentation_examples.py`). `VERSION` is the numeric source of
truth. Version numbers in commands are examples or compatibility requirements,
not another release metadata source.

## Updating a behavior

For contributors and agents:

1. Identify the source symbol, its callers and tests using the implementation map.
2. Update the owning guide in the same change. State the observable behavior,
   defaults, failure behavior and any compatibility effect.
3. Update navigation only when the reader's route through the docs changes.
   Keep existing heading anchors where possible; update inbound links if renamed.
4. Run documented examples where applicable. Distinguish commands actually run
   from platform instructions checked against CI configuration.
5. Run lint and local-link checks from [CONTRIBUTING](../../CONTRIBUTING.md). A link
   check establishes that a target exists, not that the prose agrees with code.
6. Put new work in TODO with a stable ID and completion evidence. Close it when
   implemented; do not leave completed features described as future proposals.

## Current claims and dated evidence

A source map can state a review date and commit. A test result needs its actual
revision, configuration and outcome. Benchmark results additionally need machine,
compiler, dependency versions, planner mode and workload.

Product claims in the README, user guides and release notes must stay current
and match their evidence:

- Substantiate product claims in the README and release notes with supporting
  references: the owning guide, a test or a dated measurement. User guides
  describe current behaviour without test-history clutter; link evidence where
  they make quantitative performance, accuracy or comparative claims. An
  ordinary instruction such as "Reload reads the filter again" needs no
  evidence link. Read the source behind each link: the
  [link check](#automated-checks) proves only that the target exists.
- When code, defaults, dependencies, measurements or a release change, check
  all affected descriptions against the implementation and update them,
  summaries included, in the same change. Do not describe an unpublished build as released: download links
  name a published release. Before publication, check the download links and
  the generated release notes against the actual tag and packages (step 5 of
  [publishing](releasing.md#publishing-an-unsigned-preview)).
- Keep the scope of the evidence: format, host, platform, settings and workload.
  Avoid words such as "latest", "all platforms" and "fully tested" without a
  defined scope. Benchmarks describe a named build and machine, not a universal
  speed or CPU guarantee. Keep the metric, baseline and material measurement
  limitations; average CPU, callback percentiles and worst callbacks are
  different claims.
- Distinguish implemented behaviour, automated checks and real-host results.
  Do not turn a test tolerance, a portability warning or a hearing model into
  a guarantee of exact output, portable files or inaudibility. Comparisons with
  other products need dated primary sources and must not generalise beyond them.
- If evidence no longer supports a current claim, narrow, qualify or remove the
  claim, and record any useful follow-up in TODO; the dated evidence stays as
  recorded (below). Refreshing wording needs only what the
  [verification table](workflow.md#verification-for-each-kind-of-change) asks
  for, not a rerun of a benchmark or host campaign.

Keep the historical website under `docs/historical/` byte-identical. Mark dated
reviews and plans as records rather than updating their results in place. Plans
in [`project/plans/`](../project/plans/) are design records for open work, not special authority
over current code or user instructions. (Until 21 October 2026 they lived in
`docs/superpowers/`, a name taken from an agent tool's convention.) When the code on
`main` implements all of a plan, move it to [`archive/plans/`](../archive/plans/README.md)
with an archive notice and a row in that index, and fix links to it. Do the
same, with the notice saying "superseded", when what a plan left open is owned
by a maintained guide and TODO items, so the plan is no longer the place to
start. Put source comments near non-obvious invariants: say the constraint,
why it holds and, where there is one, the test or upstream issue that
protects it; for a workaround, also what it does not cover and when it can
go. A comment may name what settles the question, so that a reader can look
it up: the TODO ID (`// DIAG-35: ...`), a decision of jrp's with its date, or
a measurement with its date. Leave how the code came to be (what it used to
do, the order of changes, review rounds) and a restatement of the next line
to the pull request, TODO and the changelog. Put contributor navigation
here, rather than adding large instruction blocks to implementation files.

External references should point to primary specifications, project repositories
or upstream documentation, except sources about other products, which
[rule 8](#writing-rules) names without links. Record the exact release/hash when adopting code.
An upstream link alone is not a licence audit, performance result or proof that
our vendored copy is current.

## The user-guide website

The pages of `docs/use/` are also published as a website, at
<https://jrp2014.github.io/convolver/>, with a sidebar, search and tabs for
each system (jrp, 5 December 2026). There is no second copy: write the pages
for GitHub as usual, and
[`build_user_site.py`](../../scripts/build_user_site.py) stages a copy and
builds the site from it with the latest stable
[MkDocs NG](https://pypi.org/project/mkdocs-ng/), a maintained continuation
of MkDocs 1.x, using MkDocs' own `readthedocs` theme. On the site:

- `docs/use/README.md` is the home page, and the sidebar is the `nav` in
  [`docs/site/mkdocs.yml`](../site/mkdocs.yml). Add a new page there: the
  build refuses a nav that leaves out a page of `docs/use/` or names one
  that is not there.
- A link to anything outside `docs/use/` opens that file on GitHub, on
  `main`, as the packages' copies do at their commit.
- Two or more sibling sections headed exactly `macOS`, `Windows` and
  `Linux`, in any order and at any level (such as `install.md`'s), become
  tabs. Keep them ordinary Markdown headings, one after another, so GitHub
  shows them in turn. The headings keep their anchors, and a link to one of
  them, or to a heading inside one, opens its tab. Choosing a tab chooses
  that system on every page; the first visit opens the reader's own system.
  The tab script and its style are `docs/site/platform-tabs.js` and `.css`.
- Mermaid diagrams are drawn by `docs/site/diagrams.mjs`, with Mermaid
  loaded from jsDelivr at the version it names: the site's only resource
  from elsewhere.

The build is strict: a link to a missing page or anchor fails it. Lint's
pre-commit builds the site, with the latest stable MkDocs NG, for every
pull request, and the `User-guide website` workflow
(`.github/workflows/site.yml`) publishes it to GitHub Pages after each such
change reaches `main`. To look at it locally:

```sh
python3 -m pip install --upgrade mkdocs-ng
python3 scripts/build_user_site.py --output site
python3 -m http.server --directory site
```

Choose a new output folder outside `docs/`. The folder itself cannot be a
symbolic link. Avoid links below the checkout or working directory. An
absolute path can use a system alias such as `/tmp` on macOS. The builder
records the generated files in `.convolver-site.json`
and replaces a previous build only if it still matches that record. If
`site/` contains an older build without a record, or you have changed or
added files, move it aside or choose another folder. Use `--check` to
build in a temporary folder without touching `site/`.

## Automated checks

The pre-commit configuration used by lint CI (which also checks C++ formatting) runs
[`check_doc_links.py`](../../scripts/check_doc_links.py) and its
[regression tests](../../tests/documentation_links_tests.py). The checker scans
top-level `.md` files, the repository skills under `.agents/skills/` and
Markdown under `docs/`, excluding `archive/`,
`historical/` and `review-2026-10/` as source pages. Open plans in `project/plans/` are
checked like maintained guides. Links to the excluded
records are still checked. This keeps preserved evidence separate from maintained
instructions without accepting broken navigation into the evidence.

The check covers inline and reference-definition destinations, ATX headings
(`# Heading`, including duplicate headings) and HTML `id`/`name` anchors. Code
fences and inline code are ignored. It is a deliberately small, offline check,
not a complete Markdown renderer: it does not validate external URLs, detect
undefined reference labels, or verify commands and source claims. Review those
separately; extend the checker with a regression test if maintained guides need
additional Markdown syntax.

Commands are checked in two ways (DOC-2). The
[repository checks](workflow.md#automated-checks) compare every CMake `-D`
option and every Convolver tool option the pages show with the build and the
tools' sources, so a renamed or removed option fails in pre-commit. The
examples marked `<!-- executable-example -->` or `<!-- refused-example -->`
(above) run from the staged package in the candidates workflow: on every push
to `main`, and on a pull request that changes a page with such an example or
anything else the packages are built from
([when pull requests build the candidates](ci.md#when-pull-requests-build-the-candidates)). Other examples
name files a reader has, so they are not run.

The [repository checks](workflow.md#automated-checks) add the structural rules:
every maintained page is listed in the [index](../README.md) and sits in a
reader folder, and every TODO ID a page mentions is defined.
