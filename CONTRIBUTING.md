<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Working on portable Convolver

Start with [the implementation map](docs/develop/architecture.md) for source entry
points, invariants and tests. Coding agents must also follow [AGENTS.md](AGENTS.md).
[Taking on and reviewing work](docs/develop/workflow.md) explains how to claim a TODO
item, leave a handoff note and get a pull request reviewed and merged.
For prose changes, use [the documentation maintenance guide](docs/develop/documentation.md).

Build with the commands in [build from source](docs/develop/build.md); the
[library guide](docs/develop/library.md) covers presets and package use. What
to run for each kind of change is in the
[verification table](docs/develop/workflow.md#verification-for-each-kind-of-change),
and the component boundaries are in the implementation map. Preserve latency,
tail, routing and file-protection behaviour unless the change explicitly
revises them.

This page owns formatting, static analysis and the lint checks, the
[repository layout](#repository-layout), and the rules for
[compatibility and output formats](#compatibility-and-output-formats).

## Repository layout

What each top-level folder holds. The [implementation map](docs/develop/architecture.md)
goes from here down to files and symbols.

| Folder | What it holds |
| --- | --- |
| `include/` | The public C++ API in `include/convolver/` ([library guide](docs/develop/library.md)) |
| `portable/` | The engine, FFT backends, sound-file reading and writing, the `.cfg` loader, the shared plug-in host layer and the command-line tools; vendored FFT code in `portable/third_party/` |
| `plugins/` | One folder per plug-in format (`plugins/vst3/`, `plugins/au/`, `plugins/lv2/`), `plugins/editor/` for the macOS window the VST3 and the Audio Unit share, and `plugins/window/` for the out-of-process Linux window |
| `tests/` | One folder per area: native, each plug-in format, the plug-in comparisons, releases, files from published releases, compatibility, fuzzing, the installed CMake package and the historical regressions; the tests of the scripts sit at its top ([testing](docs/develop/testing.md)) |
| `examples/` | What the packages carry for a first try: filters with their expected output, the plug-ins' Try an Example filters, plug-in presets and audio for listening checks in a host |
| `docs/` | Guides by reader (`docs/use/`, `docs/develop/`, `docs/project/`), dated records (`docs/archive/`) and the raw measurements in `docs/benchmarks/` ([documentation index](docs/README.md)) |
| `changes/` | One change fragment per pull request, folded into the shared records before each release ([change fragments](changes/README.md)) |
| `cmake/` | CMake modules the build includes |
| `packaging/` | The release notes template and policy, each release's evidence, extra licence texts, the trademark notice and the macOS and Windows installer files |
| `scripts/` | Checks, CI helpers, host checks and release steps ([scripts](scripts/README.md)) |
| `historical/` | The preserved 2005–2006 Windows code; not built ([history](docs/project/history.md)) |
| `.github/` | Workflows, their shared actions, issue forms and the pull request template ([CI](docs/develop/ci.md)) |
| `.agents/` | The skills coding agents use, which link to the guides ([AGENTS.md](AGENTS.md)) |
| `.claude/` | The cloud-session setup hook, and links to those skills for Claude Code |

At the top level, [`TODO.md`](TODO.md) holds open work and
[`CHANGELOG.md`](CHANGELOG.md) what each release changed. A new top-level
entry needs a row here and a place in `TOP_LEVEL` in
`scripts/check_repository.py`.

## Formatting and analysis

Use the **latest stable packaged releases** of clang-format and clang-tidy
(owner's decision, 24 October 2026). Development builds and release candidates
are not the default. The standalone packages on
[PyPI](https://pypi.org/project/clang-format/) avoid requiring a complete LLVM
installation. A package can lag an upstream LLVM patch release; use the newest
stable package available and report its version.

The `.clang-format` file defines the style. The pre-commit hook installs the
latest stable formatter when its environment is created and reformats portable
C++ in place. CI resolves the current stable package before restoring its cache,
so a new release gets a new environment. Refresh a local hook environment when
updating the tools:

```sh
pre-commit clean
pre-commit run clang-format --all-files
```

Commit through the Git hook (`pre-commit install`), which runs the checks
your files affect; [some cases](docs/develop/workflow.md#while-working) need
more before a push. A formatter update can change
layout; commit mechanical reformatting separately from behaviour changes.
Historical and vendored sources remain excluded. CI uploads a `lint-fixes`
patch when lint leaves changes, so formatting can also be reviewed and applied
without installing Clang locally.

For manual checks, install or upgrade the standalone tools in the lint
virtual environment below, then activate it:

```sh
python -m pip install --upgrade clang-format clang-tidy
clang-format --version
clang-tidy --version
python scripts/check_format.py
```

The checker honours `CLANG_FORMAT` when set. Otherwise it uses the formatter
beside its Python interpreter (the pre-commit environment), then `clang-format`
on PATH. It rejects development-version suffixes and prints the selected version;
it does not install software or query the network. Installation and CI choose
the latest release, rather than a hard-coded major-version test in the checker.

Presets export `compile_commands.json`. Run the correctness-oriented checks in
`.clang-tidy` on every portable source that build compiles, with LLVM's
`run-clang-tidy.py` (installed with the clang-tidy package), as CI does
(CI-40):

```sh
run-clang-tidy.py -quiet -p build/presets/release "^$PWD/portable/[^/]+\.cpp$"
```

Run it from the repository's top folder. The quoted argument is a pattern
matched against the absolute paths in `compile_commands.json`, so the
sources come from the build rather than from a list: a new file in
`portable/` is analysed without editing this command or the workflow, the
FFT backend and platform files the build uses are included
(`fft_accelerate.cpp` and `audio_toolbox.cpp` in a macOS build,
`fft_pffft.cpp` in a PFFFT one, as every plug-in build on Linux and Windows
is, and `fft_ooura.cpp` in an Ooura one), and a file the build does not
compile is skipped. Only files directly in `portable/` match: its one subfolder,
`portable/third_party/`, holds the vendored Ooura FFT and is left
out, so first-party code in a new subfolder would need this pattern
widened. The script analyses the files side by side, one per CPU, prints
each file's output whole and fails if any file did. `clang-tidy -p
build/presets/release portable/FILE.cpp` checks one file. Before pushing a
change that touches only `.cpp` files in `portable/`, analyse just those, as
the
[verification table](docs/develop/workflow.md#verification-for-each-kind-of-change)
asks, and leave the whole set to CI: on a 4-core cloud session the whole set
took 116 s and one file 25 to 27 s (CI-135). This command compares the
working folder, committed, staged and unstaged edits alike, with where the
branch left `main`, and leaves out deleted files; `git add` a new source
first, as it lists only files Git tracks:

```sh
git diff --name-only --diff-filter=ACMR "$(git merge-base origin/main HEAD)" -- ':(glob)portable/*.cpp' | xargs -r run-clang-tidy.py -quiet -p build/presets/release
```

A header is analysed only through the sources that include it
(`HeaderFilterRegex` in `.clang-tidy`), and the command above lists none for
a change to a header alone, so a change to any header in `portable/` or
`include/convolver/` needs the whole-set command, and one in `plugins/` the
plug-in command below.

The plug-in sources that a Linux build compiles are analysed in the same
way, from a build with their options on: the LV2 adapter
(`-DCONVOLVER_BUILD_LV2=ON`; the [LV2 workflow](.github/workflows/lv2.yml)
checks it), the VST3 adapter (`-DCONVOLVER_BUILD_VST3=ON`) and the Linux
window, which is `plugins/window/` and the adapter's `editor_linux.cpp`
(`-DCONVOLVER_BUILD_LINUX_WINDOW=ON` as well; without it the build compiles
`editor_none.cpp` in its place). The
[VST3 workflow](.github/workflows/vst3.yml) checks those two in its
address-sanitizer jobs (CI-143). The command needs `jq`, and a build
configured with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`, as the presets are.
Without that option an LV2-only build writes no `compile_commands.json`,
and a build with the VST3 SDK writes one that holds the adapters and
leaves out `plugins/window/` and `portable/`, so the command would pass
over those sources without a word:

```sh
mkdir -p build/once
jq 'unique_by(.file)' build/compile_commands.json > build/once/compile_commands.json
run-clang-tidy.py -quiet -p build/once "^$PWD/plugins/(vst3|lv2|window)/.+\.cpp$"
```

The first two lines keep one compile command for each source. A build
with tests compiles the VST3 adapter a second time for them, from the same
code with other compiler options, and clang-tidy analyses a source once
for each of its commands: on a 4-core cloud session the adapter took 60 s
that way and 35 s once, with the same result.

The Windows and macOS windows and the Audio Unit are not analysed: only
their own platforms compile them, and no job there runs clang-tidy. Match
the analyzer to the compiler/SDK headers: older analyzers may not parse newer
Apple SDKs. CI upgrades the standalone clang-tidy package before each analysis
run and prints its version. Fix real diagnostics rather than adding blanket suppressions. These tools are development dependencies;
library consumers need neither tool.

### Python formatting and lint

`ruff.toml` sets the style for the maintained Python scripts and tests: ruff's
formatter with 120 columns and single quotes, and every stable lint rule
except those it lists, each with its reason. The exceptions are rules that
contradict the formatter, type annotations and docstring conventions the
scripts do not use, pytest rules (the tests use unittest), function-size
limits, and a few that suit tests only, such as `assert`. Where one line has
to break a rule, it carries `# noqa: CODE` and a reason. An import that must
follow a `sys.path` change carries `# noqa: E402`, which needs no further
reason. pre-commit runs `ruff check --fix` and `ruff format` with the latest
stable ruff, installed when the hook environment is created, so lint CI fails
on any rule the fixes cannot resolve or on a formatting difference. Like the Clang tools, ruff is not
pinned: CI resolves the newest release before restoring its cache, and cloud
sessions refresh the hook environment when it changes. Refresh a local one
after a ruff release with `pre-commit clean`. For a manual run, install ruff in
the [lint environment](#lint-checks):

```sh
python -m pip install --upgrade ruff
ruff check .
ruff format .
```

The historical sources and the dated evidence under `docs/review-2026-10/` are
excluded. `.git-blame-ignore-revs` lists the layout-only reformats, so
`git blame` on GitHub skips them; locally, run
`git config blame.ignoreRevsFile .git-blame-ignore-revs` once.

### When a new Clang or ruff release turns CI red

Because the tools are not pinned, a new release can fail CI on code that
nobody changed. That is accepted (owner's decisions, 24 October 2026 for Clang
and 29 October 2026 for ruff); handle
it by which tool failed:

- **clang-format** changes layout only, never behaviour. Apply the
  `lint-fixes` patch from the failed Lint run, or run `pre-commit clean` and
  `pre-commit run clang-format --all-files`, and commit the result on its own
  as `style: apply clang-format X.Y.Z layout`. Do not change `.clang-format`
  to keep the old layout unless jrp asks.
- **clang-tidy** adds or sharpens checks, and `.clang-tidy` treats every
  warning as an error, so a new failure usually points at real code. Fix the
  code in its own commit and say what the diagnostic found. If a diagnostic is
  a false positive, suppress that one line with `// NOLINT(check-name)` and a
  reason; do not turn the check off. `.clang-tidy` names every check it runs
  apart from the analyzer's, and says which bugprone checks it leaves out and
  why (ROBUST-63), so a release's new checks start only when someone adds
  them there, once the sources pass them.
- **A compiler** (Clang, GCC, Apple Clang or MSVC) can warn where it did
  not before, and CI treats a warning in Convolver's own sources as an
  error (CI-107). Fix the code in its own commit and say what the warning
  found. If the warning is wrong, silence that line as
  [compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)
  describes, with the reason, so the overnight check (or, for a plug-in's
  sources, a run of it by hand) can tell when a newer compiler stops giving
  it; do not turn the warning off for the project.
- **ruff format** changes layout only. Run `pre-commit clean` and
  `pre-commit run ruff-format --all-files` (or apply the `lint-fixes` patch),
  commit the result on its own as `style: apply ruff X.Y.Z layout`, and add
  that commit's hash to `.git-blame-ignore-revs`.
- **ruff check** turns on every rule the release makes stable, since
  `ruff.toml` selects all of them; most minor releases add some, so expect
  this more often than with clang-tidy. Fix the code in its own commit and
  say what the rule found. Do not add a new rule to the ignore list in
  `ruff.toml` to make Lint pass (jrp, 29 October 2026). If one diagnostic is
  a false positive, suppress that line with `# noqa: CODE` and a reason; a
  rule that seems wrong for the whole project is a question for jrp.

## Lint checks

Use the newest stable Python and the current Node.js LTS release for the same
environment as the lint CI job
([compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
Install the newest pre-commit in an isolated environment:

```sh
python3 -m venv .venv-lint
. .venv-lint/bin/activate
python -m pip install --upgrade pre-commit
pre-commit run --all-files --show-diff-on-failure
```

On Windows, create the environment with `py -3 -m venv .venv-lint` and
activate it in PowerShell with `.venv-lint\Scripts\Activate.ps1`, then run the
same pip and pre-commit commands. Run `pre-commit install` once so the checks,
formatting included, run on staged files before each commit. The first run
downloads the tools; subsequent runs reuse their isolated environments.
Refresh the formatter environment as described above when upgrading.

The configuration runs the latest stable packaged clang-format on the portable C++ sources (see
[formatting](#formatting-and-analysis)), ruff on the Python (see
[Python formatting and lint](#python-formatting-and-lint)), ShellCheck,
markdownlint-cli2, strict yamllint, actionlint with ShellCheck for Bash embedded in GitHub Actions
workflows, and Selene on the Lua that REAPER and Ardour run (`scripts/reaper/`
and `tests/plugins/`). pre-commit builds
Selene from crates.io with Rust the first time, installing Rust if it is
missing, which takes a minute or two. That build reads only Lua 5.1's
syntax, so these scripts keep to it, though REAPER runs Lua 5.4 and Ardour
Lua 5.3; each folder's `selene.toml` and standard library (`reaper.yml`,
`ardour.yml`) say what else they allow. Hooks that fix files, such as clang-format, report "files were
modified by this hook"; review and stage the changes, then run again. Claude
Code cloud sessions update their Clang tools and ruff in `~/.cache/convolver-lint/bin/`,
refresh the formatter hook environment and install the Git hook automatically
(`.claude/hooks/session-start.sh`), so their commits run these checks.
Historical source, recovered documentation and archived review evidence are
excluded. Markdown allows soft-wrapped prose and repeated subheadings under
different parent sections; other diagnostics should be fixed at their source.
These checks are development tools and do not add package runtime dependencies.
Use `pre-commit run --files <paths>` to include new files before staging them;
`--all-files` checks files already tracked by Git. The clang-format hook is the
exception: it always checks every portable C++ source, untracked ones included.

The local hooks also check maintained Markdown links and the repository rules
(TODO IDs, the documentation index, plan folders, paths named in agent
guidance, licence lines and the top-level layout) on every invocation, and
run a checker's own regression tests when the checker changes. A further hook checks the
[permanent plug-in identities](docs/develop/plugin-identities.md#changing-the-registry),
another the [VST trademark wording](packaging/trademarks/README.md), another tests which files let a pull request
[skip the builds](docs/develop/ci.md#documentation-only-pull-requests),
and another, whenever
`scripts/fuzz_campaigns.sh` or its test changes, the
[fuzz scheduler](docs/develop/testing.md#fuzz-smoke-tests-and-longer-campaigns)'s
failure paths (it needs bash 4.3 or later and is skipped on macOS's bash 3.2),
and another, whenever the Ardour test or its build of the newest Ardour
changes, how it
[creates sessions, exports and builds Ardour](docs/develop/plugin-testing.md#ardour-headless).
They use only Python's standard library and can be run independently:

```sh
python3 scripts/check_doc_links.py
python3 tests/documentation_links_tests.py
python3 scripts/check_repository.py
python3 tests/repository_checks_tests.py
python3 tests/identities_tests.py
python3 scripts/trademarks.py
python3 tests/trademarks_tests.py
python3 tests/ci_scope_tests.py
python3 tests/ci_evidence_tests.py
python3 tests/fuzz/scheduler_tests.py
python3 tests/plugins/ardour_harness_tests.py
```

[Repository checks](docs/develop/workflow.md#automated-checks) lists each rule and what
to do when one fails.

The link check scans top-level Markdown and maintained guides under `docs/`,
including untracked files. Dated records and archives are excluded as source
pages; links into them must still resolve. It checks local destinations and
supported heading/HTML anchors, not external websites or agreement with code.
See [documentation maintenance](docs/develop/documentation.md#automated-checks) for scope.

## Compatibility and output formats

Compatibility changes need fixtures for the affected config/path or file
semantics. PCM8/16/24/32 quantization, optional dither, noise shaping and valid bits follow
[the portable guide](docs/use/command-line-formats.md#integer-formats-dither-and-noise-shaping).
Do not change their audible or numerical behavior in a build-system or formatting
patch; keep optional processing explicit and test exact samples as well as statistics.
