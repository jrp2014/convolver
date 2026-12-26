<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Changelog

Changes to the portable C++ core, CLI and plug-ins. The portable package is
versioned separately from the historical Windows releases (1.x to 4.4), whose
release notes are archived in [docs/historical](docs/historical).

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
with one extra group, **For contributors**. Until 1.0 the C++ API may change
between minor versions.

Each release lists first, under **Added**, **Changed** and **Fixed**, what
users of the command-line tools and plug-ins and of the C++ library can see.
Work only contributors see (tests, CI, builds, contributor documentation and
records) follows under **For contributors**, where contributor-only TODO
items keep their entries until formal releases. Releases before 0.12.12, the
first published preview, keep their original grouping.

Pull requests add entries to this page only through their own
[change fragment](changes/README.md), and `scripts/fold_changes.py` folds the
fragments into `[Unreleased]` before each preview, and sometimes sooner
([change fragments](docs/develop/workflow.md#change-fragments)). Entries not
yet folded in are in [`changes/`](changes/README.md).

## [Unreleased]

## [1.4.99] - 2026-12-26

### Removed

- C++ library (REL-62): the explanation for asking CMake for the `host`
  component, which only the previews up to 0.19 installed. `find_package`
  still refuses it, with the message any unknown component gets. See
  [the installed package](docs/develop/library.md).
- Command line (IO-26): the explanations given for `--dither rectangular`,
  `--noise-shaping second-order` and `--noise-shaping sony-sbm`, which were
  dropped before the first release. They are still refused, now with the
  same message as any other unknown choice, which lists the ones there are.
  The library keeps all three. See [integer
  formats](docs/use/command-line-formats.md#integer-formats-dither-and-noise-shaping).

### Fixed

- The Windows installer (REL-64) took a file or folder that Windows would not
  let it examine for one that was not there, and went on to replace the
  installed version. It now stops before it changes anything, as it does for
  files in use. No report of this is known.
- Gain on macOS (PLUG-128, VST3 and Audio Unit): a value typed with its unit
  and no space, such as `-6dB`, was refused with a beep and the old value put
  back. It is now taken, as `-6 dB` was and as Windows takes it.
- The Windows window (PLUG-127, VST3):
  - a click on Response's words left the typing in the Gain or Mix box
    unapplied, where a click on any other words applied it;
  - when the window moved to a monitor with another scale, or the host
    changed its scale, Response's Routing table kept its old column widths
    and could cut its cells short;
  - when high contrast was turned on or off with the window open, a host
    that did not pass the change on left the old colours, and a refusal's
    text could be close to unreadable until the window was reopened. The
    window now notices by itself;
  - at 150% scaling and more, a mark's words in the Response plot covered
    part of its ring.
- The Response view (PLUG-126), in the macOS window (VST3 and Audio Unit) and
  the Windows window (VST3):
  - Impulse, for an output that stays silent, drew a "First arrival 0.000 ms"
    mark left of the plot. It now draws none;
  - a choice that could not be saved, because another program held the file or
    the disk was full, was forgotten without a word. The Convolver log now
    says so once, and why. Two hosts saving at the same moment can no longer
    leave the file empty, which put every choice back to its default;
  - on macOS, a drag that left the plot stopped the cursor where the pointer
    crossed the edge, or short of it. It now follows to the plot's end, as on
    Windows ([Response](docs/use/plugin-window.md));
  - on macOS in VST3, closing the window during an analysis left the
    analysis running until it was done. It now stops, as in the other windows.
- Messages (DIAG-53), in every plug-in format and the command-line tools on
  every platform unless one is named:
  - a folder chosen, dropped or named as a filter is now called a folder.
    The message said that reading had failed part way and to copy the file to
    a local disk (macOS and Linux), or suggested a permission problem
    (Windows);
  - after a mono filter was refused, and the track then became one it suits,
    Status in the plug-ins gave channel counts that no longer conflicted. It
    now says that the channels have changed since;
  - `convolver-equalizer-apo` gives the column of a mistake in a `.cfg`, as
    `convolver --validate` does; it gave only the line;
  - `convolver --validate --profile portable-paths` warns about a colon in a
    file's name, which Windows cannot store; it called the name valid
    ([publishing filters](docs/use/publish-filters.md));
  - `convolver --tune-fft` with `--fft-plan estimate` ends with status 2, as
    other options that contradict each other do; it ended with 1. Only builds
    with FFTW have it, which the packages are not.
- The Convolver log in the Audio Unit (AU-24): when a host's renders were
  refused twice in quick succession for different reasons, one line could mix
  the two refusals' figures. The line now holds the latest refusal's figures
  alone, as in VST3.
- Windows installers (REL-61): a silent installation (`/S`) on a computer
  without the Microsoft Visual C++ runtime ends with exit code 1. It showed
  a message and waited for an answer, which an unattended installation never
  gets. A silent x64 installation on 32-bit Windows did the same. See
  [Windows](docs/use/install.md#windows).
- Plug-in window (PLUG-125): choosing a speaker in Response's legend from
  the keyboard keeps the focus on it. The legend's buttons were made again
  at each choice, so the focus was lost, and on Windows Tab then did nothing
  until a click.
- Windows plug-in window (PLUG-125): Tab reaches every speaker in the
  legend, every workspace beside **Show**, and both **Start** and **Whole**.
  It skipped all but the chosen one. Space chooses the one reached.
- Windows plug-in window (PLUG-125): in Impulse, choosing **Start** or
  **Whole** no longer clears the mark on the speaker chosen in the legend. See
  [the plug-in window](docs/use/plugin-window.md).
- Convolver Doctor (DIAG-52): with a second `Convolver.vst3` in a folder
  below the shared VST3 folder, the report could compare the entry in
  Installed apps with that copy. It then said an upgrade had not finished, or
  that nothing needed attention though the installed plug-in was missing. It
  now checks the plug-in where the installer puts it. See
  [Convolver Doctor](docs/use/report-a-problem.md#convolver-doctor).
- The response analysis thread (ROBUST-37) can report memory exhaustion
  without allocating another message on that thread. A second allocation
  failure could previously terminate the host.
- Plug-ins (ROBUST-31) refuse a configuration list if an entry changes
  path, file kind or B-format marking between selection and decoding.
  Previously, replacing a four-channel IR file with a B-format file during
  loading could make the plug-in play it as true stereo.
- The LV2 plug-in could stay on Loading and show the wrong file when the
  host had no room for the worker's reply. The status now shows the result
  and the file chooser names the filter that plays (ROBUST-30).

### For contributors

- The Audio Unit window (PLUG-126) refuses an analysis with too few values for
  its cells instead of reading past them; Convolver itself never sends one.
  Recent Filters and the Response choices are saved by one function,
  `portable/replace_file.hpp`.
- A sentence no host could show is gone from the plug-ins' report (DIAG-53).
- The VST3 adapter tests share processor setup, connection and audio buffer
  helpers. The Audio Unit tests use one helper to read the current Status
  text and another to decode the window's report (ROBUST-40).
- The eight CTest presets (ROBUST-39) now inherit the same two-job limit
  and failure output setting from a hidden preset.
- The change fragment and maintenance tests prevent background Git
  maintenance from removing a lock while they copy a fixture. Workspace
  tests reuse the clone and Git failure helpers (ROBUST-42).
- The Windows editor shares scroll commands between axes and tooltip
  setup across messages. Its four source files use one Windows target
  header. The Mac header describes the current order of the controls
  (ROBUST-41).
- Avoid copying ELF section data and buffer dependency archives only in chunks during release checks (REL-60).
- Build only the Release targets the Audio Unit checks use and compile their Swift renderer once (CI-133).
- Tests (TEST-16): cache the read-only tracked-file snapshot across isolation
  checks in `tests/ci_scope_tests.py` and run `Command` test cases through
  `ci_scope.main()` in-process while keeping an explicit subprocess CLI smoke
  test.
- Tests (TEST-15): reuse a warm compiler-probed CMake build directory per
  worker thread across cases in `tests/release/compile_options_tests.py`,
  running every case through real CMake and its file API without repeating
  compiler detection 32 times.
- The upgrade tests (TEST-22): `capture_reaper.py` runs on Python 3.10 and
  earlier, and refuses a package other than the one its folder was captured
  from; and a REAPER project saved in Gain mode Estimated is compared at its
  level, as LV2 and Audio Unit states are.
- Test helpers and benchmarks (TEST-21): the Jalv check passes once Jalv no
  longer crashes, where it failed; a JACK server that does not start shows
  its log, where reading it failed; `run_long_reverb.sh` names the processor
  on a Mac; `compare_engines.py` works with generators that build several
  configurations; and the VST3 plug-in configures with MinGW without
  Microsoft's linker options.
- Tests that could not fail, or checked less than they said (TEST-20):
  - the lifecycle tests' `play` step stops inside a filter change's fade at
    the default Latency, so that a stop, reset or new state during a fade is
    tested again;
  - the plug-in harness plays 512 frames past the filter's tail at every
    Latency; it played none at Latency 0, the default;
  - the engine's allocation checks also see aligned allocations, which its
    FFT buffers use;
  - a Response value that is not a number fails its bound, the plug-in
    identities check covers Gain mode's parameter, and the VST3 preset check
    asks for a missing filter and requires that no preset is written;
  - a failed check in the VST3 adapter tests is reported as itself: it could
    end the whole program, or fail later tests with a hook left behind;
  - the VST3 sync test draws its random case again until it is one the
    test can judge.
- `workspace.sh tidy` (ROBUST-43) could lose work: forgetting a worktree
  whose folder was away, on an unplugged disk for example, dropped the only
  record of a commit made there on no branch. It now keeps the registration
  and says how to save the commit
  ([maintenance](scripts/maintenance/README.md)).
- `workspace.sh find-clones` (ROBUST-43) goes on past a checkout with no
  commit yet, where it stopped without a word. `host_doctor.py` reports a
  damaged XML file instead of stopping. The documentation link check no
  longer takes a code block opened inside another as the end of the first,
  and `mac_smoke.sh` leaves no `auval` running when it is interrupted.
- Release downloads (REL-63): an archive whose download stops early is now
  downloaded again, and refused if it stays short. It was accepted, and
  recorded under the short file's checksum, for every dependency that
  publishes no checksum of its own.
- When GitHub does not say whether it publishes a digest for an archive
  (REL-63), the record and a warning now say that the archive went
  unchecked, instead of recording that no digest exists. The release
  workflow signs in for that question, which GitHub answers only so many
  times an hour otherwise.
- `resolve.py` (REL-63) explains a `--version` without a name, and a Git
  host that does not answer in time, in one line instead of a traceback.
- CI (CI-139): the LV2 sanitizer job and the VST3 job fail when their test
  selection matches nothing; the LV2 ThreadSanitizer job checks that the
  plug-in is instrumented, as the VST3 one does; the fuzz job fails when the
  kept corpus cannot be copied, instead of starting from nothing; the LV2
  tools job notes a pass on a re-run; and the job with the next compilers
  keeps its JUnit report.
- Cloud sessions (CI-139) say when the newest CMake or Clang could not be
  put in place; they went on with the older one without a word.
- CI (CI-128): each Linux Clang sanitizer suite (FFTW, PFFFT and Ooura) has
  its own runner, with the portable static analysis in the PFFFT job and the
  core-only build in the Ooura job. A replay of step times from four recent
  runs puts the slowest of these jobs about a minute sooner, for one more
  runner. See
  [which configurations run which tests](docs/develop/ci.md#which-configurations-run-which-tests).
- CI (CI-100): the trial of two Linux Clang jobs is measured and over. Over
  335 passed Linux-only pull request runs its slower job took a median 9.0
  minutes, against 10.8 for the single job before it. Three jobs (CI-128)
  replace it. See
  [which configurations run which tests](docs/develop/ci.md#which-configurations-run-which-tests).
- Version source changes (TEST-12): a run that found `main` moved on by a
  newer merge, before or as it pushed, failed and left a red run on `main`,
  although the newer merge's run versioned both changes. It now ends
  without a version and says which run versions them. 26 of its 27 failed
  runs from 22 November to 24 December 2026 were this (the 27th left no
  log). A manual run from a `main` behind `origin` still fails, as no run
  follows it.
- The LV2 job's newest lv2lint (TEST-12): lv2lint's own host has served no
  release archive since at least 18 November 2026, so every run takes
  FreeBSD's copy, accepted only with the checksum from FreeBSD's ports on
  raw.githubusercontent.com. When that file could not be read, the job
  failed with "there is no published checksum" (twice on 25 December
  2026). It is now read through GitHub's API when that address does not
  answer, and a failure says why the checksum was not read.
- Tests (TEST-19): the upgrade checks (`upgrade.cli`, `vst3.upgrade`,
  `lv2.upgrade`) no longer have a mode that requires identical samples. It
  applied only to a build of the captured release's own version, and a
  release's files are added after the version has moved on, so no CI run used
  it. Every check keeps the 1e-5 bound it already applied. `run_upgrade.py`
  loses `--compiler`, `--configuration`, `--flags`, `--kernels-from`,
  `--vst3-backend` and `--lv2-backend`. See
  [the checks](tests/upgrade/README.md#the-checks).
- Releases (REL-62): the check of the kept debugging symbols
  (`symbols.py`) reads one architecture from each Mac file, as every Mac
  package has, and refuses a universal one. See
  [candidates](docs/develop/releasing.md#candidates).
- The CI scope tests now share one Git command helper. Release tests
  share the package defaults and policy loading. Removed unused test
  data, duplicate checks and redundant build settings (ROBUST-35).
- Windows window (PLUG-121): `Editor::arrange()` is split into its parts
  with no change in behaviour. `measure_layout()` measures what every pass
  shares, `lay()` is one pass, and a function for each area lays it out
  from its top and returns where it ends: `lay_top_line()`,
  `lay_body_top()` (the description, the bar and the problem),
  `lay_response()`, `lay_speakers()`, `lay_details()` and
  `lay_playback()`. `arrange()` itself is now the frame: it shares out the
  height between passes (`frame_layout()`) and places the panes. In
  `vst3.editor`'s usability check (every state, size and scale it
  visits), all 261 snapshots (145 of every control's position, 116
  pictures of the window up to 1280 pixels wide) were byte for byte the
  same before and after under Wine.
- Running a VST3 or Audio Unit editor test by hand now keeps Recent Filters and
  Response preferences in a fresh temporary folder. The Audio Unit window
  probe stops if it cannot read existing preferences and reports a failed
  restore with the path of the saved file.
- Plug-ins (ROBUST-33) use the shared status names directly in VST3 and the
  Audio Unit. The macOS editor keeps its response view in one place and
  uses one menu action for examples and recent files. CMake resolves the VST3
  bundle path once and groups the LV2 lifecycle test settings together.
- Native and plug-in tests (ROBUST-34) reuse the engine's bitwise comparison
  helper and the host report formatter. The load timing test now reserves
  its temporary folder before use. The RAW readers validate the sample
  width when opening a file. The I/O test checks all ten supported RAW
  encodings against an independent scalar decoder and verifies that the
  reader refuses PCM8. All registered tests remain in place.
- The parser retains the locations it uses for diagnostics and drops
  unused token copies. The response summaries and window share formatting
  functions directly. The window uses the host status enum and a missing
  report has no status. CLI entry points no longer forward through
  single-use templates (ROBUST-32).
- Native tests now check the reason for refusing the wrong channel count
  and distinguish the 64 MiB state limit from a malformed header.
  Corpus and historical case selectors reject unknown names, replay
  rejects missing inputs, and the callback comparison stops on a failed
  measurement (ROBUST-29).
- Formatting check (CI-138): run `clang-format --dry-run --Werror` across
  parallel chunks in `scripts/check_format.py` and read unformatted filenames
  from its diagnostics directly instead of re-invoking `clang-format` once per
  file on dirty trees.
- Debug builds with `CONVOLVER_SANITIZERS=ON` now use `-O1` to reduce
  test time. They retain frame pointers, debug information and assertions.
- The user-guide site builder (ROBUST-27) replaces only an unchanged
  previous build and refuses a symbolic link as its destination.
- Workspace cleanup (ROBUST-27) refuses to retire a clone with staged
  changes. Staged changes in a previously retired clone count as local
  work, so deletion requires `--delete-local-work`.
- REL-3 — A preview's release notes say in one entry what nobody has tried in
  a host on its own files, instead of repeating limits and host checks from
  the 0.12 to 0.23 previews. The older checks stay on those versions' release
  pages, which the notes link to.
- Versioning and release preparation tests copy isolated Git fixtures.
  Versioning, signing and change-fragment tests use in-process calls and
  stand-ins while keeping command-line entry point coverage.
- Tests (TEST-11) run each distinct FFT planning case once and avoid
  repeating engine cases on baseline-only builds. Native CI starts long
  tests earlier and skips duplicate response analysis across FFT backends.
  VST3 and candidate builds each avoid one Linux runner wait by preparing
  their shared inputs in the job that decides whether to build.
- Maintenance tests build a Git repository pair once per worker process.
  Each test has its own copy and points its clone at its private origin.
- The Mac release walkthrough now checks that both installers and ZIPs
  have the same version and source commit and match their receipts. Repeating
  a run cannot select the previous installer under `work/` (ROBUST-28).
- Fuzzing (CI-137): the campaigns and the overnight corpus merge set ASan's
  quarantine to 64 MB, so ASan's own hold on freed memory can no longer
  reach the 512 MB limit by itself, as it did in the overnight
  `config_list` campaign of 25 December 2026; that input is kept as a
  regression
  ([why](docs/develop/testing.md#fuzz-smoke-tests-and-longer-campaigns)).
- Ardour test (CI-136): `tests/plugins/ardour_build.py build --cache DIR`
  keeps the newest Ardour's build as an archive and unpacks it in a later
  session instead of building again
  ([Ardour, headless](docs/develop/plugin-testing.md#ardour-headless)).
- CI (CI-134): the native Windows job and the Windows VST3 jobs compile
  through ccache, as the Linux and macOS jobs do: MSBuild runs a copy of
  ccache named `cl.exe`. In a scratch run the native Windows build took
  26 s from a full cache, against 3 min 6 s without one. See
  [compiler cache](docs/develop/ci.md#compiler-cache).
- Build commands (CI-135): the documented `cmake --build` commands and the
  benchmark scripts give `--parallel` the CPU count, as a bare `--parallel`
  starts every compile at once with Makefiles, and contributors run
  clang-tidy on the portable sources a change touched
  ([sanitizer build](docs/develop/build.md#sanitizer-build-for-changes),
  [formatting and analysis](CONTRIBUTING.md#formatting-and-analysis)).
- CI-124 — Stop reading every guide from Git for changes that introduce no image
  difference. Preserve the comparison for changed images.
- HOST-30 — Write plain Mac smoke messages to the terminal and transcript without
  launching a pipeline for each line. Keep streaming command output and
  detecting write failures.
- HOST-29 — Wait for the owned REAPER process to exit between result checks. A quick
  exit should no longer cost a full half-second sleep.
- TEST-10 — Keep the real Git and command-line checks. Run the many synthetic rule
  cases through the checker in the same Python process.
- CI-125 — Show a single command to check several pull requests together. Confirm
  individual jobs on the final commit before merging.
- CI's intermittent failures (TEST-12):
  [`scripts/maintenance/ci_flakes.py`](scripts/maintenance/README.md#intermittent-failures-in-ci)
  lists every job that failed and passed on the same commit, with what its
  log says failed (for a job stopped at its time limit, the step it was
  in), and each workflow that failed on a commit of `main` or a tag and
  never passed on it, however often it ran. Every such failure from 1 November to 25 December 2026, and what
  became of it, is [archived](docs/archive/reviews/2026-12-25-flake-hunt.md).
- `native.load_timing_harness` (TEST-12) checks each condition of its quick
  adapter run apart and names a callback whose times are out of order; one
  failure on the Intel Mac candidate said only that one of six conditions
  failed. The x86 and x64 VSTHost checks name VSTHost's visible windows and
  whether it wrote a log when Convolver does not start in 45 seconds, as
  v1.4.71's tag run once saw (TEST-9).
- The signed Mac installer check (TEST-12) waits up to 10 seconds for the
  tidy step's last line in the installation log: once the account's tools
  were already removed but the line was not yet there.
- The Ardour checks' reopening script (TEST-12) releases Ardour's track
  and plug-in before closing the session: held to the end, they were
  freed after it, and Valgrind showed Ardour reading freed memory as the
  script ended.
- Cloud sessions (CI-131): setup runs its PyPI steps beside apt's, and
  installs ccache and LLVM's linker for
  [faster rebuilds](docs/develop/build.md#faster-rebuilds).
- Lint (CI-130): committing through the Git hook replaces
  `pre-commit run --all-files` before every push. The hook runs the checks
  the commit's files affect, and five hooks that test a checker or the CI
  scope no longer run for files they do not read. Five of the slowest test
  files run their tests side by side, through
  `scripts/run_tests_parallel.py`. Lint CI still runs every check on every
  file ([while working](docs/develop/workflow.md#while-working)).
- Public neutrality (DOC-106): the
  [edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md),
  the decisions log, the documentation index, the true-stereo order note in
  [configuration](docs/use/configuration.md#mono-and-true-stereo-ir-files)
  and two code comments no longer name proprietary convolution products.
  The plan's product table, its 0.22.87 comparisons and their sources are
  gone. The REAPER comparison with a bundled convolution reverb is retired:
  `scripts/benchmarks/compare_reaverb.py`, its ReaScript, its test and pre-commit
  hook, and its host-testing section are removed. Git history keeps them.
- Agent rules (DOC-105): [AGENTS.md](AGENTS.md#rules) adds rules for
  diagnosis and verification on the user's path, asynchronous work and
  consistent checks, connected features, focused changes and public
  neutrality, and the
  [independent review](docs/develop/workflow.md#check) checks them.

## [1.4.82] - 2026-12-26

### Added

- Convolver Doctor (DIAG-51), on Windows: `convolver-doctor.exe`, in `bin`
  beside the command-line tools in both Windows installers and ZIP
  archives, and on each release page as its own download, the 32-bit
  build, which runs on every Windows computer. It describes Convolver on
  the computer for a problem report: Windows and its Visual C++ runtimes,
  the installers' entries, every copy of the plug-in in the folders hosts
  scan, with the kind of host each suits, which copy each kind of host
  finds, and the Convolver log's recent sessions. It lists first what needs
  attention, such as two copies the same kind of host can find, and
  changes nothing. **Copy Report** copies the report, with your account's
  folders shown as `%USERPROFILE%` and `%LOCALAPPDATA%`. See
  [Convolver Doctor](docs/use/report-a-problem.md#convolver-doctor).

### Changed

- Windows installers (REL-56): a `Convolver.vst3` in your account's VST3
  folder (`%LOCALAPPDATA%\Programs\Common\VST3`) with no plug-in for the
  installer's kind of host, such as the other package's copied there by
  hand, stays where it is, and the installer now says at the end that those
  hosts may not find the version it installed, since they look in that
  folder first. See
  [upgrading on Windows](docs/use/install.md#upgrading-on-windows).
- Convolver log (DIAG-50): the first line of each session, and the
  Software line of **Copy Diagnostics**, say whether the 32-bit or 64-bit
  build is running and the plug-in file the host loaded, for example
  `Session: Convolver 1.4.72 (64-bit x86), … loaded from C:\Program
  Files\Common Files\VST3\Convolver.vst3\Contents\x86_64-win\Convolver.vst3.`
  A log now shows which installed copy a host chose; when the system does
  not name the file, the line says so rather than naming the host program.
  See
  [the Convolver log](docs/use/plugin-status.md#the-convolver-log).
- Plug-ins (PLUG-116): the status on the window's top line keeps one
  place and width for each of its usual words, so a change between
  Waiting for host, Active and Bypassed no longer moves the filter's name
  or the status itself, on macOS and Windows. See
  [Convolver's window](docs/use/plugin-window.md#what-the-window-shows).

### Fixed

- Mac plug-ins (PLUG-115): Escape cancels an unfinished Gain or Mix
  edit. With no edit to cancel, the VST3 leaves Escape to the host.
- Host notes (REL-3): the [GarageBand notes](docs/use/plugin-hosts.md#garageband)
  say that its Undo does not take back a change to a plug-in's settings,
  as with Apple's own AUPeakLimiter, and can remove a newly inserted plug-in.
- Plug-in window (PLUG-123): each curve's label at the end of Response's
  plot is in the text colour, after a short sample of the curve's colour
  and line pattern. Up to 1.4.71 the labels were in the curve's colour,
  faded for the speakers not selected, as low as 2.3:1 against the plot
  on Windows (orange 2.34:1, green 2.58:1), under the 4.5:1 that text
  needs. See [the plug-in window](docs/use/plugin-window.md).
- Plug-in window (PLUG-122): Response's finding reads its levels at the
  smoothing the plot shows and names it, so its figures are the ones on the
  curve and its labels. Up to 1.4.71 the finding always used 1/6-octave
  smoothing, so with Smoothing at None it could give −9.2 dB where the
  plot's Largest cut said −12.9 dB at the same frequency. At another
  smoothing than 1/6 octave, More about this filter adds the 1/6-octave
  reading, which `--inspect --response` keeps.
  See [the plug-in window](docs/use/plugin-window.md).
- Plug-in window on macOS (TEST-8): a problem's explanation keeps the
  box's padding below it instead of running to the box's bottom border,
  as it did with a refused file at 560 by 640.
- Plug-in window (PLUG-120): a window that remembers a large size now
  leaves room for the host's own frame on the screen, in every host, and on
  Windows it measures the monitor the host's window is on instead of the
  main one. Before, a window as large as the screen could push the host's
  title bar or plug-in header off it. See
  [the plug-in window](docs/use/plugin-window.md).
- Audio Unit (AU-28): in GarageBand, where the window cannot be resized,
  Convolver's window opens at 560 by 640 points instead of the size you
  last gave it in another host, which could run off a laptop's screen.
  See [GarageBand](docs/use/plugin-hosts.md#garageband).
- VST3 on Windows (DIAG-50): **Technical details** end with their last line,
  without the empty line or two that could follow it. The window measured
  the text with DrawText, which breaks lines in other places than the box
  does and counted the line after the last line break.
- Windows installers (REL-55): an upgrade no longer starts removing the
  previous version while a plug-in host still has one of its files open,
  which could leave no working Convolver. Before it changes anything, the
  installer checks that Windows will let it remove each of the previous
  version's files and the plug-in bundle; if a program holds one, it stops
  with a message naming the file, and the previous version stays installed
  and works. It also stops, with nothing changed, when a drive has no room
  for the new files. See
  [upgrading on Windows](docs/use/install.md#upgrading-on-windows).

### For contributors

- The Mac smoke test and its report separate Q4's Gain checks. Only
  REAPER gets the second Escape and Undo questions. Test Undo on a
  fresh Gain edit before closing the FX chain. GarageBand's Undo can
  remove the plug-in.
- Releases (REL-3): v1.4.80 stays unpublished. Its
  [record](docs/archive/reviews/2026-12-24-release-evidence-1.4.80.md)
  has the first run of the reworked Mac smoke test (29 of 29 automatic
  checks and 36 of 45 answers passed), jrp's diagnosis of the two Q4
  failures and his five Windows checks, all passed.
- Convolver Doctor (DIAG-51): `convolver-doctor.exe`, built on Windows from
  `portable/doctor*.cpp`, writes a read-only report of Convolver on the
  computer it runs on: Windows and its Visual C++ runtimes, both installers'
  entries in both registry views, every copy of the plug-in in the folders
  hosts scan (each binary's architecture read from its header, the version
  inside it, `moduleinfo.json`'s version and any library it needs that its
  kind of program cannot find), which copy each kind of host finds, older
  copies, and the Convolver log's recent sessions, with the account's
  folders shown as `%USERPROFILE%` and `%LOCALAPPDATA%`. Its window has
  Refresh, Copy Report, Save As and Close; `--save FILE` and `--text`
  write the same report. It links nothing of Convolver's and links its C++
  runtime in. `native.doctor` checks the report against fake installations
  on every system, and `native.doctor_program` runs the program on Windows.
  Windows packages carry it (`verify_artifact.py` requires it there and
  nowhere else, `package_smoke.py` runs it, and its PDB is kept), the
  32-bit candidate attaches it as a `tool` asset that `promotion_gate.py`
  checks is the package's own file byte for byte, and
  `windows_side_by_side.py` runs each installation's copy with both
  architectures installed and checks that it changed nothing.
- Response (PLUG-122): `response_summaries()` takes a `SummarySmoothing`
  (1/6 octave by default, as the command line uses); the window passes the
  plot's. `native.response_view`'s `finding_follows_smoothing` checks both
  readings.
- Tests (TEST-8): `usable_everywhere` in `au.editor` and `vst3.editor`
  checks, at each size in `tests/native/usable_sizes.hpp` (560 by 640 to
  3440 by 1440, and 420 by 360 forced), through no filter, a filter,
  Bypass, a refusal (one naming a long hyphenated file) and each workspace,
  and on Windows Waiting for host, that Choose Filter, the whole status
  word, Bypass, the workspace bar, the workspace and playback are in the
  window and the problem's notice shows whole or scrolls; on macOS that
  nothing in the notice reaches its box's edge, on Windows that the screen
  shows the status word as it paints it (VST3-52) and that the message box
  shows its last line, as the box itself wraps it. On Windows it checks the
  long refusal, Bypass and each workspace again at 120, 144, 192 and 240
  dpi through the test adapter's `win::test_dpi`. A control counts only
  when it is shown, inside the window and, on macOS, not clipped by a
  scroll view; a hidden playback control fails. The size forced smaller
  checks only Bypass, so on macOS, where the Audio Unit has no Bypass of
  its own, it checks the view's size alone.
- Plug-in window (PLUG-120): `opening_size()` keeps `host_frame` (16 by 96
  units) free within the screen; the Windows editor takes the work area of
  the foreground window's monitor when that window is the plug-in's
  process's, otherwise of the monitor under the pointer, in units at that
  monitor's own DPI (`GetDpiForMonitor`).
- Plug-in window (AU-28): `host_keeps_window_size()` names the programs
  whose windows keep their opening size (AUHostingService, where Apple's
  view hosting runs GarageBand's plug-ins); there the macOS view opens at
  the first size whatever is remembered. `au.editor`'s
  `hosting_service_size` checks it under that program name, and
  `tests/au/remote_view.swift` out of process with 1200 by 900 remembered.
- Tests (AU-27): `tests/au/remote_view.swift` finds Choose Filter, Show,
  Gain and Latency in the window it opens out of process, as GarageBand
  does, as labels on elements wholly inside the window through
  accessibility, or else reads each label from a capture of the window
  with Vision's text recognition; it waits for each step by polling with a
  time limit instead of fixed waits.
- The Mac smoke test (REL-58) asks for the version, the sample rate and
  what you hear separately in every host; what else a step shows shares one
  answer. The release guide says which walkthrough each candidate runs.
- Release evidence (REL-57) drafts a host test only when the installed
  version of that format was the candidate's and the tester confirmed the
  version, sample rate and playback in the host. It reads
  `smoke-results.tsv`, which the Mac smoke test now writes.
- Release CI (REL-56): a `windows-side-by-side` job installs both Windows
  packages on one runner, in both orders: the previous published release of
  each, an upgrade of each to the candidate, each installed plug-in opened in
  the VSTHost of its own architecture, then the first uninstalled and the
  other opened again. The session must name the installed file, version
  and architecture. Each installer must leave the other package unchanged
  (`tests/release/windows_side_by_side.py`). The second package's previous
  release is also removed by its own uninstaller once the first is the
  candidate, and what both share in the user's account (a per-user
  `Convolver.vst3` holding both binaries, the log and Older copies) must
  not change at any step. On 23 December 2026, from
  1.4.53 to 1.4.71, neither installer touched the other's files or
  registry values. Once, on 24 December 2026, the job also opened the
  installed 32-bit 1.4.71 in the 64-bit VSTHost 1.58 with both packages
  installed: VSTHost ran it through its own VSTHostBridge32.exe without
  any message, and it started in stereo with no exception (run
  51467460234); only the log's session line ("32-bit x86", host program
  vsthostBridge32) shows which copy ran. See [candidates](docs/develop/releasing.md#candidates).
- Release CI (REL-56): `windows_installer.py` also seeds a per-user copy
  holding only the other architecture's binary and checks that it stays.
- VST3 CI (HOST-27): the x64 Windows job opens the x64 build in the 64-bit
  VSTHost 1.58, as the Win32 job does with the 32-bit one, and requires the
  session and a stereo start in that process's Convolver log
  (`tests/vst3/vsthost.ps1 -Architecture x64`). Its archive's SHA-256 is in
  `tests/vst3/vsthost-x64.sha256`. On 23 December 2026 it loaded and
  started at 44.1 kHz in stereo with no exception, after a user's report
  that the 64-bit VSTHost raised one.
- Tests (DIAG-50): `native.host` checks that the session line names the
  test program's word size and its own file; `vst3.editor` checks that
  Technical details' last line ends less than a line above the box's
  bottom, and moves the focus off the details toggle before checking that
  taking it from elsewhere scrolls the toggle into view.
- Tests (HOST-28) move repeatable playback, state and window checks into
  CI. The [walkthrough](docs/develop/host-testing.md#smoke-test-for-a-release)
  concentrates on real host behaviour. The evidence report distinguishes
  automated coverage from observations made in a host.
- Windows installers (REL-55): a small helper,
  `convolver-install-probe` (`plugins/vst3/install_probe.cpp`, tested by
  `vst3.install_probe`), opens every installed file, and each folder of the
  bundle, which is removed whole, the way removal needs and names the first
  one another program holds; the uninstaller, which
  REL-54 may rename while it runs, needs only to be movable. The installer
  carries it as `install-probe.exe` and runs it before the old uninstaller,
  then checks each drive's free space against `space.nsh`, which
  `installers.py` writes from the new files' sizes.
- Release tests (REL-55): `windows_installer.py` holds the uninstaller, the
  plug-in and a tool open in turn and checks that each upgrade stops and
  leaves every file as it was, a file of the user's own included; the clean machines
  install the candidate again over itself with its uninstaller or plug-in
  held open (it must stop and change nothing). See
  [candidates](docs/develop/releasing.md#candidates).
- Releases (REL-3): 1.4.71 was published on 24 December 2026; the tags
  v1.4.68 to v1.4.70 before it stay unpublished. The changelog has its
  heading, and the README, the status page, TODO, the signing guide, the
  features page and the
  [host compatibility](docs/project/host-compatibility.md) page name it;
  the status page keeps 1.4.71's results, among them GarageBand opening
  the window at a size remembered from REAPER, and 1.4.53's results and
  candidate runs moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
  TEST-9 records the 32-bit VSTHost check that failed once on the tag.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.4.71, its LV2 and Audio Unit state included, which match 1.4.53's byte
  for byte, their records apart
  ([files from released builds](tests/upgrade/README.md)).
- Plug-in window (PLUG-117): `frame_change()` in `portable/window_model`
  names the kind of change since the last layout (a display update, a
  choice above the plot, content, a workspace, a resize) from what the
  layout was made for (`FrameKey`), and `keeps_layout()` says which keep
  it. Both windows decide whether to keep their layout through it, in
  place of each one's own flags; what they lay out is unchanged, and
  restoring a workspace's scroll position and focus stays with each
  window. `native.window_model` runs filter, status, meter, analysis,
  problem and workspace changes through it into `frame_layout()` and
  checks that playback never moves and that a display update keeps what
  is in view.
- Plug-in window (PLUG-116): `status_slot_words()` lists the words the
  status's slot is measured for; the macOS view no longer keeps a fit of
  the top line made for an earlier word; `vst3.editor` checks that
  Waiting for host, Active, Bypassed and Active again move none of Choose
  Filter, the name, the status and Bypass, at the opening width and
  narrower, on both systems, and `au.editor` that Loaded, Bypassed and
  Loaded again move none of them.
- Releases (REL-3): 1.4.71's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 51398989188, its full CI and jrp's
  core run of the guided Mac smoke test, is in
  `packaging/evidence/1.4.71.json` and its
  [record](docs/archive/reviews/2026-12-24-release-evidence-1.4.71.md):
  27 of 27 automatic checks, the published 1.4.53 upgraded and its project
  reopened, and jrp's Windows checks at 250% (an upgrade from 1.4.53, the
  status word after Bypass). GarageBand opens the window at a size
  remembered from another host and cannot resize it, so it can run off a
  small screen; jrp chose to publish with that as a known limitation (24
  December 2026). The first vst3 run on the tag failed once in the Win32
  VSTHost check (the plug-in never loaded); the run started again passed.

## [1.4.71] - 2026-12-24

### Added

- Plug-in windows (EDGE-2): the window can be made wider and taller where
  the host lets a plug-in window be resized, from 560 points wide with no
  widest. The plot, the Routing table and file names take the extra
  width; messages, notes and Technical details stay as wide as in the
  smallest window (lines of about 75 characters), and the Gain, Mix and
  Latency rows keep their controls together, so a wider window is never
  harder to read. The window opens at the size it was last given. See [the
  plug-in window](docs/use/plugin-window.md#opening-the-window).
- VST3 plug-in (VST3-45): hosts that show a plug-in's gain reduction, such
  as Studio One, are now told how far the Gain that plays (Manual's, or
  Estimated's or Clip-safe's) turns the filtered sound down, through
  PreSonus's gain reduction interface. A boost, bypass and Mix at 0%
  report none, and nothing changes in other hosts. See
  [plug-in settings](docs/use/plugin-settings.md).
- Plug-in windows (EDGE-2): **Show: Response**, the window's new default
  workspace, draws what the playing filter does from each input to each
  output: its impulse, frequency, phase and decay, and its routing, with
  a written summary of each view. See
  [the plug-in window](docs/use/plugin-window.md).

### Changed

- Plug-ins (PLUG-111): in the macOS and Windows windows, **Plot options**
  in Response is a pull-down menu at the end of the Plot shows line, at
  every window width and in every view. It holds **Smoothing** (a submenu,
  named with the smoothing chosen), **Show Cursor**, **Show Paths** and
  **Copy Data**, greyed where they do not apply to the view, and opens
  over the window, so nothing moves and nothing needs scrolling to find.
  The Frequency view now says its smoothing under the plot, such as
  "Smoothing: 1/6 octave.", and after Copy Data the button reads Copied
  for two seconds. Space or Return opens it, in REAPER too, and the window
  offers it to VoiceOver and UI Automation as a menu button and tells them
  whether the data was copied (checked by automated tests; not yet heard
  in VoiceOver or Narrator). See [Convolver's window](docs/use/plugin-window.md).
- Plug-in window (PLUG-110): the window keeps its size once it opens: only
  you or the host resize it, and nothing it shows makes it grow, shrink or
  move a control under the pointer. The top line and Bypass, the filter's
  description and the Show bar stay at the top, a problem appears under
  them with a line to set it apart, Gain, Gain mode, Mix and Latency stay
  at the bottom, and Response, Speakers or Details scrolls between them,
  each keeping its place. The notes under Gain and Mix and beside Latency
  always show whole, in room kept for them, as the cursor's readout under
  the plot has. On Windows, the mouse wheel over Gain, Mix, Gain mode or
  Latency scrolls the window unless that control has the focus. It opens
  at the size you last gave it, or 560 × 640. On macOS a control you
  reach with Tab scrolls into view and a problem too long for its box
  keeps a scroll bar in sight, as on Windows, and the cursor's
  readout goes when the focus leaves the plot, unless **Show Cursor** is
  on. The frequencies under the plot no longer run into one another at the
  smallest width. See
  [opening the window](docs/use/plugin-window.md#opening-the-window).
- The [Carla guide](docs/use/plugin-hosts.md#carla) (DOC-104) warns
  that Carla 2.5.10 on Linux can lose VST3 Latency and Gain mode edits
  made with the rack slot off. Switch it back on and let audio run before
  saving the project.
- Plug-ins (DIAG-49): the Software line in Technical details, Copy
  Diagnostics and the log now says that the commit it names is the plug-in
  SDK's, as in `built with VST3 SDK 3.8.1_build_84 (SDK commit
  3cdf9ca5d1f5)`, so that it is not read as Convolver's own. The Audio
  Unit's AudioUnitSDK line reads the same way. See
  [supporting libraries](docs/develop/build.md#supporting-libraries).
- Documentation (PLUG-102): [Troubleshooting](docs/use/troubleshooting.md#a-plug-in-plays-silence)
  shows how to read the Mismatch warning for a list with two usable rates
  in REAPER.
- Documentation (PLUG-102): the README's and guides' pictures of the
  plug-in window, and of the macOS installer, show 1.4.53's rearranged
  window, taken in its release smoke test. See
  [Convolver's window](docs/use/plugin-window.md#what-the-window-shows).

### Fixed

- Windows installer (REL-54): an upgrade no longer stops half-way with
  "Cannot remove the previous uninstaller. Close hosts and retry." after
  removing the previous version, which left no Convolver installed. In
  1.4.68's walkthrough on Windows 11 on Arm, the 1.4.53 uninstaller had
  run and exited, but Windows still held its file. The installer now tries
  to delete it for 10 seconds, then moves it aside as
  `Uninstall-previous.exe`, which Windows deletes at the next restart (and
  an uninstall removes), and writes the new uninstaller before any other
  file. Should even that fail, it stops before installing anything and
  says to restart Windows and run it again. Every published Windows
  installer had the abort. See
  [upgrading on Windows](docs/use/install.md#upgrading-on-windows).
- VST3 on Windows (VST3-52): the status word beside the dot shows whole after
  it changes. After a longer word, such as "No filter" or "Bypassed", it was
  cut ("Acti" in REAPER) or left out (Audacity, after "Waiting for host")
  until something else made the window draw it again. Found in jrp's
  walkthrough of 1.4.68 at 250% scaling; it happens at 100% too.
- Plug-ins (PLUG-113): in Response on macOS and Windows, a speaker's level
  bar is empty while its line says "no audio yet", instead of showing the
  level from before Clear Peaks, and on Windows it shrinks as the level
  falls. See
  [Convolver's window](docs/use/plugin-window.md).
- Plug-ins (VST3-48): on Windows, a file the VST3 window refuses is
  announced to Narrator once, as a UI Automation notification, when it
  appears. Convolver 1.4.53 announced nothing for a file opened in the
  window: it took the new report for the window's first, which is shown
  without an announcement. Where it did announce, it marked a live region
  through MSAA, which Narrator did not take up in REAPER. See
  [the plug-in window](docs/use/plugin-window.md#on-windows).
- Plug-ins (VST3-47): in REAPER, a key the focused control in Convolver's
  VST3 window uses now stays with it. Space presses a focused button, such
  as Technical details or Copy Diagnostics on macOS, instead of starting
  playback, and on Windows Return sets and Escape cancels what you typed in
  the Gain or Mix box without closing the window. Keys the control does
  not use, such as Space on a slider, still reach REAPER. On Windows, a
  value typed and not set is still set when you leave the box, as before,
  and dropped if the host closes the window while the box still has the
  focus, as on macOS. See [REAPER](docs/use/plugin-hosts.md#reaper).
- Plug-ins (VST3-33): on Windows, the VST3 window gives screen readers
  its Gain and Mix sliders' settings, such as "−12 dB" and "100% wet",
  instead of a percentage of the slider's travel; a UI Automation client
  reads them so in automated tests, and Narrator has not been checked
  yet. Each slider gives UI
  Automation its own element with that value, so the Windows plug-in now
  also loads Windows' own `UIAutomationCore.dll`, which the release
  policy allows. See
  [the plug-in window](docs/use/plugin-window.md#on-windows).
- Stream (ROBUST-26): `convolver-stream` no longer hangs on macOS when its
  input ends soon after it starts. The pump stopped the control thread by
  shutting the control socket down, which macOS can miss while the thread
  is entering `recv()`, and then waited for that thread for ever. On a
  loaded GitHub macOS runner 25 of 3,600 early exits hung that way;
  `native.stream` `test_partial_frame` did once in CI on 22 December 2026.
  The control thread now waits in `poll()` for the socket and for a pipe
  the pump closes, so it never blocks in `recv()` or `send()`, and the
  same 3,600 exits all ended. A controller that sends requests without
  reading the replies no longer delays the exit either. As before, the
  controller sees the channel close as soon as the stream ends, even while
  a `load` waits on file I/O; the player then exits once that read
  returns. Audio is unchanged.
- Plug-in window on macOS (PLUG-109): show when there is more to read in
  **Technical details** and keep the expanded view on screen.

### For contributors

- Plug-ins (AU-26): the Audio Unit window opens at its own size where
  Auto Layout sizes it. Since the window became resizable (EDGE-2), the
  view resizes with its host's window and its frame no longer fixed its
  size, so in GarageBand, whose view hosting fits the window to the
  view, the 1.4.68 candidate's window showed only the top line,
  everything under it hidden. Constraints now ask for the view's opening
  size, below a window's own size
  ([plug-in contract](docs/develop/plugin-contract.md)). Apple's
  out-of-process view hosting, which GarageBand uses, keeps the window at
  the size it opened at, so it cannot be resized there. Released versions
  are not affected.
- Tests (AU-26): the window test holds the view as a view controller's
  view and checks the fitting size, the opening size of a window made from
  the controller and that sizes given later stay; the Audio Unit workflow
  opens the installed unit's window through `AUAudioUnit`'s
  `requestViewController`, in process and out of process as GarageBand
  does (`tests/au/remote_view.swift`).
- Release tests (REL-54): the Windows clean machines install each
  candidate's setup a second time over itself, as an upgrade does, while
  the installed uninstaller is held (mapped as a program image, which
  refuses a delete but allows a rename), and check that it was moved aside, that the same files
  are in place, and that the uninstall removes the moved copy too. A pull
  request's publishing dry run, which runs its scripts on the last tag's
  candidate, passes over a candidate from 1.4.68 or older
  (`--older-candidate`); release runs always run the check. Clean
  machines only ever installed fresh, so nothing tested that path
  ([clean machines](docs/develop/releasing.md#publishing-a-preview)).
- VST3 (VST3-52): the Windows window's layout moves its controls with
  `SWP_NOCOPYBITS`, so each one moved or resized paints itself again rather
  than keeping its old pixels from its old top left. `vst3.editor` compares
  the status word's pixels on the screen with what the label paints, after
  Bypassed and after Active again; under Wine it failed without the fix
  ("the screen shows columns 0 to 53, the label paints 3 to 53").
- VST3 (VST3-51): when Convolver's window closes on Windows, UI Automation
  lets go of its Gain, Mix, Plot options and announcement elements. The call
  that asks for this (`UiaDisconnectProvider`) was refused every time, as the
  element had already forgotten its window. With a program reading the window
  as a screen reader does, six or seven elements were still held when the
  test ended, which could have crashed a host that unloads the plug-in. From
  VST3-33 and VST3-48, so in no release. `vst3.editor` checks it.
- VST3 (VST3-50): the reference count of the Windows window's own UI
  Automation elements is atomic, from jrp's review. It guards against a
  thread other than the window's holding an element. None was seen: in eight
  runs of `vst3.editor`, six with a second program reading the window, every
  call on an element, `AddRef` and `Release` included, came on the window's
  thread, as `ProviderOptions_UseComThreading` asks.
- Tests (TEST-6): on Windows `vst3.editor` ended with exit code 0xc0000409
  and no message when its UI Automation listener took more than two seconds
  to start on a busy machine: its thread was still running when the failure
  was thrown. On a loaded 32-bit Windows runner this ended 36 of 108 runs,
  each stopped in the listener's start, and none with the listener's thread
  joined. The listener and each announcement now have 30 seconds, the test
  prints how long they took, and a slow or failed start names the operation
  and the elapsed time; a listener started late on purpose checks this. That
  the same exit code on `main` at 1301e0d (22 December 2026) was this is
  not shown (TEST-7). See
  [plug-in tests](docs/develop/plugin-testing.md#plug-in-format-tests).
- Tests (HOST-26) combine the Mac release smoke and window checks in the
  same host sessions. Candidate CI compares the audible list at both rates.
  The [guided test](docs/develop/host-testing.md#smoke-test-for-a-release)
  offers core, window and extended runs. Release evidence needs recorded
  observations and lists 96 kHz only when confirmed.
- Plug-in windows (PLUG-111): `plot_menu()`, `plot_options_shown()` and
  `smoothing_title()` in `portable/response_view.hpp` decide the menu's
  items for both windows; `layout::options_beside_width` and
  `ResponsePreferences::options` are gone (a saved `options=` line is
  read as an unknown one). The Windows menu's commands are
  `win::PlotCommand`, also taken as `WM_COMMAND`. `vst3.editor` opens
  the menu itself on both systems. The macOS Routing table no longer adds
  columns to a table that has shown rows, which made AppKit raise an
  exception when Routing was shown a second time or resized; no release
  had that table. The design is archived
  as [Plot options as a pull-down menu](docs/archive/plans/2026-12-22-plot-options-menu.md).
- Tests (HOST-25): the headless Ardour jobs test Ardour's newest release,
  9.11, instead of Ubuntu 26.04's 9.0. `tests/plugins/ardour_build.py`
  builds the release that ardour.org's release page announces, not the
  newest tag (Ardour tagged 9.12 on 20 December 2026 and withdrew it; on
  22 December the tag was still listed), from its tag in Ardour's
  repository, and the jobs cache it (`.github/actions/ardour`). The test
  drops what only older Ardour needed: Ardour 8's tools, the export retry
  for Ardour 8.4's heap corruption (none of 100 exports failed on 9.11) and
  the VST3 mono cases that set the plug-in's channels by hand, as Ardour
  9.11 gives a mono track 1 in, 1 out by itself. Every Ardour process skips
  Ardour's MIDI patch files: on 9.11, 24 to 27 of 30 session creations and
  4 to 12 of 20 reopenings failed with them. Cloud sessions no longer install
  Ubuntu's Ardour. See [Ardour, headless](docs/develop/plugin-testing.md#ardour-headless).
- Tests (VST3-47): `vst3.editor` offers the window keys as REAPER does
  (`IPlugView::onKeyDown`) on macOS and Windows, including a host that
  also dispatches them, and checks the Windows boxes' dialog codes. See
  [plug-in contract](docs/develop/plugin-contract.md).
- Plug-in windows (PLUG-110): `frame_layout()`, `least_height()`,
  `opening_size()`, `top_line_fit()`, `explanation_heights()` and
  `kept_message()` in `portable/window_model.hpp` replace `fit_height()`
  and the layout decisions each window made for itself; the Windows panes
  scroll by moving a sheet that holds their controls, as macOS scroll
  views do, instead of laying the window out again; neither VST3 view
  calls `IPlugFrame::resizeView` after opening for anything it shows. On
  Windows a change of display scale (the system's or the host's, never the
  content's) still asks once for the same size in units at the new scale,
  as the VST3 SDK asks of a view that takes `setContentScaleFactor`. The macOS and Windows
  editor tests check that the frame, the bar and every playback control stay put
  through loads, refusals, workspaces, disclosures and Gain modes, and that
  a forced short window keeps everything reachable. On macOS a filter name
  the window has no room for is hidden from VoiceOver too, as on Windows,
  and `vst3.editor` checks that Tab brings each control into view and keeps
  pictures of the window.
- Host testing (PLUG-110, PLUG-102, PLUG-76): one set of window steps for
  REAPER, GarageBand and Windows replaces three, and leaves out what the
  editor tests, the smoke test and the 1.4.53 checks settle. See
  [the window in a host](docs/develop/host-testing.md#the-window-in-a-host).
- Window model (EDGE-2): `fit_height()` shares out the height a window is
  given between the plot and the parts that scroll; `window_width()`
  keeps a width no less than 560; `reading_width()` keeps prose and the
  settings' rows to about `layout::line_characters` (75) a line; and
  `layout::options_beside_width` is the width from which the controls may
  stand beside Plot shows. Both windows use them, and
  `native.window_model` checks them. `vst3.editor` (macOS and Windows)
  resizes the window and checks the plot, the options' places, the least
  size, the size remembered, and at laptop, desktop and ultrawide widths
  (1,280, 1,920 and 3,440) that prose, the Gain row and the buttons keep
  a readable size and nothing leaves the window; `au.editor` checks the view following its
  host's window.
- VST3 adapter (VST3-43): a new largest block size that a host sets while
  the plug-in is active, and that the processor playing cannot hold, is
  now logged with the size and the reason, as every other refused setting
  is, instead of being refused silently. `HostProcessor::max_block_samples`
  names the limit `set_max_frames()` checks, and the refusal goes through
  `setupProcessing()`'s other refusals, so the log is written. Through
  VST3 the limit is out of reach today (16 channels of the largest block,
  2^20 frames, is exactly 2^24 samples), so `vst3.adapter`'s
  `refused_resize_logged` forces the refusal with
  `refusing_max_frames_for_tests` and checks the line, that the old limit
  stays in force and that a later resize is taken. See the
  [plug-in contract](docs/develop/plugin-contract.md#vst3-setup-and-transport-host-24).
- Host testing (PLUG-102): the [1.4.53 window checks](docs/archive/reviews/2026-12-21-window-check-1.4.53.md)
  record how REAPER handled the keyboard on macOS and Windows, what
  VoiceOver and Narrator reported and what worked in GarageBand and
  Audacity. The [REAPER notes](docs/use/plugin-hosts.md#reaper) give
  the Windows workaround.
- VST3 adapter (VST3-45): the controller implements
  `Presonus::IGainReductionInfo`, declared in `plugins/vst3/presonus.hpp`
  from PreSonus's public-domain header, so the build needs nothing new; the
  processor answers through `ProcessorLink::gain_reduction_db()`.
  `vst3.adapter`'s `gain_reduction_meter` checks the cases the
  [contract](docs/develop/plugin-contract.md#settings) lists but a
  failed first load and Mix 0 without a dry signal; six deliberate faults
  (bypass, a Manual cut, a boost, an inactive plug-in, a filter kept
  unsuited, Mix 0) each fail it. Studio One has
  not shown it yet (VST3-46).
- Releases (REL-3): 1.4.53 was published on 21 December 2026. The
  changelog has its heading, and the README, the status page, TODO, the
  signing guide, the features page and the
  [host compatibility](docs/project/host-compatibility.md) page name it;
  the status page keeps 1.4.53's results, and
  1.4.31's results and candidate runs moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
  PLUG-102 records that the smoke test found the window fixes since 1.4.31
  working in REAPER and GarageBand. The 20 December 2026 decision that
  withheld decay times until EDGE-27 moved to the
  [superseded decisions](docs/archive/releases/2026-11-20-superseded-decisions.md#diagnostics),
  since EDGE-27's decision replaces it.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.4.53, its LV2 and Audio Unit state included, which match 1.4.31's byte
  for byte, their records apart, and the REAPER project jrp saved with the
  published 1.4.31 in the 1.4.53 smoke test
  ([files from released builds](tests/upgrade/README.md)).
- Host testing (PLUG-102): steps for the rearranged window in a host, on
  macOS with VoiceOver, the keyboard order and Dark, on Windows with
  Narrator and a second host, and a newcomer's walkthrough without
  coaching; the release smoke test also takes the guides' Mismatch
  picture. See [the window in a host](docs/develop/host-testing.md#the-window-in-a-host).
- Releases (REL-3): 1.4.53's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 50815470187, its full CI and jrp's
  run of the guided Mac smoke test, is in `packaging/evidence/1.4.53.json`
  and its [record](docs/archive/reviews/2026-12-21-release-evidence-1.4.53.md):
  40 of 40 automatic checks and 19 of 19 guided answers, the published
  1.4.31 upgraded and its project reopened, and the window fixes since
  1.4.31 (Outputs, Loaded, the usable rates, the Gain box) seen in a host.
  The candidate run's own clean machines (REL-50) supplied the
  installation, download and uninstall entries.
- Documentation (DOC-103): the repository's top-level folders are described
  again, in a [repository layout](CONTRIBUTING.md#repository-layout)
  table that the README, the documentation index and the repository check's
  message point to; the table left the README with DOC-99. TODO's 134
  finished items from 12 to 21 December 2026 moved to the
  [archive](docs/archive/todo/2026-12-21-done-items.md), so TODO holds
  open work only. The [scripts index](scripts/README.md) gains the three
  scripts it lacked (`check_false_warnings.py`, `fuzz_keep_corpus.sh`,
  `stream_player.py`), and the
  [repository checks](docs/develop/workflow.md#automated-checks) now
  require a line there, or in the maintenance scripts' index, for each script.

## [1.4.53] - 2026-12-21

### Added

- Command line (EDGE-27): `convolver --inspect FILTER --response` now
  gives the decay times of each energy decay curve, for the whole band
  and each octave band: the early decay time (EDT), T20 and T30. A time
  is given only when the curve supports it: the curve covers the time's
  range without a jump, falls steadily across it (ISO 3382-2's
  non-linearity at most 10 per mille), and the response's end, whether
  noise, a cut-off or a fade-out, is far enough below. A time that is
  not given names the check it failed and says why, in the Decay line
  and under `edt`, `t20` and `t30` in the JSON, which also hold the line
  that was fitted. The curves are unchanged. See
  [decay times](docs/use/command-line-checks.md#decay-times).
- Command line (EDGE-2): `convolver --inspect FILTER --response` reports
  what a filter does from each input to each output it reaches: the
  impulse (first arrival and peak, each with its sign, and how soon it
  falls 60 dB), the
  frequency response in 1/48-octave cells, phase and group delay, the
  energy decay curves for the whole band and octave bands from 125 Hz to
  8 kHz, each saying whether a noise floor was found, there is none, or it
  is indeterminate (no decay times yet: EDGE-27), and the routing, with each
  pair's paths and their files, gains and delays. The text report adds
  four plain lines a pair; `--json` adds a `response` object within report
  schema 1. Plain `--inspect` is unchanged and as fast as before. See
  [what a filter does](docs/use/command-line-checks.md#what-a-filter-does).
- Packages (EDGE-2): every package now carries `licenses/Ooura.txt`, since
  the command line's response analysis compiles in a double-precision copy
  of Ooura's FFT on every platform.
- [Host compatibility](docs/project/host-compatibility.md) (DOC-102)
  lists the host and Convolver versions tested together, what failed,
  workarounds and successful retests. It separates checks in virtual
  machines and headless hosts from tests of the published installers.

### Changed

- Plug-ins and the experimental PCM stream (PERF-85): mixing the output
  takes less time while no setting or filter change is ramping. With short
  filters, where the mix is much of the work, a Linux cloud machine spent
  4–8% less time per frame; with long filters the difference was within
  its noise. The output is the same bit for bit
  ([measurements](docs/develop/fft-measurements.md#mixing-in-the-steady-state)).
- Plug-ins (PERF-84): restoring and saving a configuration list is
  quicker. Each filter is now checked once, when the saved state is read,
  instead of up to five times (preparing the filter that plays still
  reads it); on a Linux cloud machine a list of six 10 s
  stereo filters restored and saved in a median of 103 ms rather than
  133 ms
  ([load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
  Messages are unchanged.
- The [PipeWire guide](docs/use/pipewire.md#start-the-device) now shows
  how to send the whole desktop or a single program through Convolver,
  check the filter by ear and verify crossover routing (DOC-101).
- Plug-ins (PLUG-107): the window's **Reset Peaks** button is now **Clear
  Peaks**, in both windows, their notes and Copy Diagnostics. Its tooltip
  says what it clears (the peaks, the count of samples over full scale and
  the Processing time figures), that measuring starts again at once, and
  that the sound and settings stay as they are. See
  [Convolver's window](docs/use/plugin-window.md#what-the-window-shows).

### Fixed

- Plug-in windows (PLUG-105): on macOS, the Speakers button's tooltip
  while samples are over full scale names the workspace as it is now
  (Speakers or Outputs), also when the outputs gain or lose speaker names
  meanwhile, as on Windows. See [Convolver's window](docs/use/plugin-window.md).
- Plug-ins (ROBUST-24): a filter that took over while Manual's gain was
  still ramping down from the previous filter's Clip-safe or Estimated
  figure, within 1.3 ms of choosing Manual, could fade in carrying that
  figure's boost. That gave a brief burst louder than the new filter can
  make: in a reproduction, a peak of 9.4 where 1.5 is the most possible,
  about +16 dB, for under 1.3 ms; the excess grew with the outgoing
  filter's figure. This happened whenever the Latency was shorter than
  1.3 ms at the sample rate: at the default zero Latency, with 64 frames
  at 88.2 kHz and above, 128 at 176.4 kHz and above, and so on. The new filter now starts
  at its own gain in every mode, and the crossfade covers the change, as
  it already did in Clip-safe and Estimated
  ([gain mode](docs/develop/plugin-contract.md)).
- VST3 (DIAG-47): the log names the figures of the call Convolver
  refused, not an earlier one's. A host that shrank its largest block
  while a longer block was being played had that block explained with an
  earlier refusal's frames and block size, or with none. The figures are now recorded
  for every refused call, as the call's whole length even where automation
  split it, and read whole, never mixed from two calls.
- Audio Unit (AU-23): switching bypass, and the window's report while a
  filter loads, no longer wait for that load to finish. Each used to try
  the unit's control lock so as not to wait, then waited for it while
  telling the host and the window. The Latency work no longer reads the
  stream formats while the host changes them on another thread. See
  [threads of each adapter](docs/develop/architecture.md#threads-of-each-adapter).
- [Plug-in window](docs/use/plugin-window.md) (PLUG-102): distinguish
  the host's speaker positions from the filter's outputs, clarify what the
  Audio Unit knows about bypass, show the rates a list supports up front
  and make the gain easier to read when changing modes.

### For contributors

- Tests (TEST-4): a failed case of `native.host`, `vst3.adapter`, `au.adapter`,
  `lv2.adapter` or `native.cli` can be run again alone: name it after the
  program's own arguments, as the other case-based programs allow
  (`select_cases()`), or run the rest with `--except`
  ([running one case](docs/develop/testing.md#native-production-tests)).
  `run_selected()` in `tests/native/cases.hpp` selects and runs in one call.
  `lv2.adapter`'s checks are now named cases (one for each example filter
  where they repeat, such as `lifecycle/stereo`), so a case that throws
  fails alone and the rest still run. `native.cli`'s checks are named
  cases too, each writing the files it reads, and it also reports every
  failed case instead of stopping at the first. `vst3.adapter` now takes
  its preset as `--preset PRESET FILTER_NAME`.
- Plug-in windows (PLUG-105): what the macOS and Windows windows both decide
  as a report or the meters change has one home in the window model,
  tested without a window: when Speakers lays out its rows, holds back
  levels while its rows are selected and announces samples over full
  scale (never what a window opens with, as both windows already did), the
  bar's tooltip then, when a problem is announced, the problem's kind in
  words, the fix's button and the workspace the next window opens on. How
  each window orders and styles the text of Speakers' rows and of a
  problem stays with the window. The Windows window's screen-reader
  annotations (`editor_win_access.cpp`) and its calls to the Windows shell
  (`editor_win_shell.cpp`) moved out of `editor_win.cpp`, so only those
  files include oleacc and UI Automation, or the shell's COM interfaces.
  Audio, saved state and diagnostic text are unchanged. See the
  [architecture](docs/develop/architecture.md#the-shared-macos-window).
- Analysis (EDGE-27): the rule was chosen on 188 labelled synthetic
  responses (jrp's 66 and every review counterexample among them) and 472
  measured ones, frozen, and then run once on 644 held-out responses from
  four published datasets. On cut, faded and noisy copies of held-out
  responses no time it gave was more than 10% from the original's, where
  range gates alone gave 280. The method, data, tables and limits are in
  the
  [research record](docs/archive/test-results/2026-12-20-edge-27-decay-times/README.md).
- Tests (EDGE-27): `native.decay_times` is the fixed acceptance suite, 152
  responses with each time required, forbidden or allowed only near the
  true time, checked against an independent long-double fit (worst
  fitted-time error 5.7e-9, relative). `native.inspection_cli` checks the
  JSON and the Decay line. The analysis takes 5 to 30% longer than before
  on PERF-3's workloads, with the same memory.
- CI (CI-123): the workflows' package installs now find a failing source
  outside Ubuntu also where its file names the repository without a
  trailing slash (`deb https://packages.microsoft.com resolute main`), or
  in another case or with a port, instead of dropping good Ubuntu mirrors.
  See [CI](docs/develop/ci.md#action-versions-and-dependency-caches).
- `detail::load_configuration()` (the reader-taking overload in
  `portable/sound_files.hpp`) and `filter_file_state()` take their
  optional outputs and choices as a named `detail::LoadOptions` struct
  (`source_paths`, `raw_filters`, `chosen_paths`, `chosen_layout`,
  `plugin`, `from_options`, `default_layouts`, `fewer_inputs`) instead of
  up to eight positional arguments, so each caller names what it asks for,
  as in `{.chosen_paths = &sources, .plugin = true}`. The public
  `load_configuration()` overloads in `convolver/io.hpp` are unchanged.
  `.cfg` behaviour and messages are unchanged.
- Stream (ROBUST-25): `scripts/stream_player.py` prints the browser
  address only once the control server's thread has started, inside the
  block that shuts the server down. Before, a Ctrl-C as soon as the address
  appeared could land while the thread started; the server closed under it
  and the thread printed a `ValueError` traceback. `native.stream`
  `test_stop_controller` failed that way on the Intel Mac candidate of the
  21 December 2026 overnight run (incident #754).
- `native.host_settings` `gain_modes` adopts a tap of 3 one frame after
  Clip-safe on a tap of 0.01 (+40 dB) gives way to Manual, at 48 kHz with
  no latency and at 96 kHz with a 64-frame Latency, and requires no sample
  above 3. Before the fix it failed, peaking at 18.8 and 4.9. The overnight soak
  `convolver_transition_stress` found it on 21 December 2026 (seed
  3476600183, block 64, incident #754).
- CI (CI-122): the Audio Unit PFFFT suite on ready pull requests now
  follows the tests it builds. A change to the PLUG-2 harness selects it,
  and a change only to native tests no longer spends a Mac on it. A ready
  portable pull request's scope log again says that the other platforms
  run on `main` after the merge and how to run them sooner
  ([scope](docs/develop/ci.md#portable-code-on-a-ready-pull-request)).
- CI (CI-123): when a source outside Ubuntu fails the package index, such
  as the runner image's `packages.microsoft.com` answering 403, the
  workflows' package installs turn that source off for the job and try
  again, instead of dropping good Ubuntu mirrors and failing. See
  [CI](docs/develop/ci.md#action-versions-and-dependency-caches).
- Comparison (EDGE-4): the private comparison processor can level-match
  30-second reverbs. It analyses all taps in groups of frequency bins
  within the previous FFT and weight storage bound. The preparation
  benchmark measures stereo and true-stereo pairs with and without
  matching. Host load qualification remains open. See
  [preparing matched reverbs](docs/develop/fft-measurements.md#preparing-matched-reverbs).
- Tests (TEST-5): `vst3.adapter` prepares, starts, stops and connects its
  processors, builds its blocks and states and rewinds its streams through
  shared helpers instead of repeating each step: 371 fewer lines of code
  (6,756 to 6,385, by `cloc`), with the same cases and checks. Six faults
  put into the VST3 processor failed the same cases before and after. A
  measurement of the codebase found no thousand-line cut in the product's
  code ([codebase size](docs/archive/reviews/2026-12-20-codebase-size.md)).
- `HostState::validated_list` (set by `decode_host_state()`) and
  `HostSnapshot::validated` (set by `HostFilter::snapshot()`) name the
  list or filter already validated, through a weak pointer, so
  `HostFilter::load()`, `storable_host_list()` and `encode_host_state()`
  check only the rest while it is still the one held; one put in its
  place is validated in full; `detail::estimate_attenuation()`
  no longer validates, as every caller has. `native.host`
  `filters_validated_once` counts the taps read to validate
  (`detail::count_validated_taps()`), `native.filter_file` refuses as
  damaged a list that was not decoded and has an invalid entry, and
  `convolver_vst3_restore_benchmark` restores a list whole.
- Analysis (EDGE-2): `portable/response.hpp` (`analyse_response()`,
  `response_summaries()`, `routing_summary()`) in the private
  `convolver_analysis` library, with its own double-precision Ooura
  transform, for the plug-in windows' display to use next.
  `native.response` checks it against a direct-DFT oracle (worst magnitude
  error 1.9e-6 dB; a pure delay's group delay within 1.4e-17 s; the decay
  curve within 3.3e-6 dB of a direct sum), and `native.inspection_cli`
  checks the JSON against an independent calculation. Its cost on PERF-3's
  workloads is in the
  [measurement record](docs/archive/test-results/2026-12-20-edge-2-response-cost/README.md).
- Lint (CI-121) now checks [new TODO IDs](docs/develop/workflow.md#recording-progress-in-todo)
  against earlier open pull requests, including drafts. If two claim
  the same ID, the later one fails with a link to the earlier one.
- CI (CI-115): ready pull requests that change the convolution engine,
  FFT backends or their build settings run the Release Audio Unit tests
  with PFFFT. A portable change adds only that build to the usual
  [portable checks](docs/develop/ci.md#portable-code-on-a-ready-pull-request).
- Tests (DIAG-47): `vst3.adapter`'s `refusal_figures_are_the_calls` holds
  a block after `process()`'s check (`holding_for_tests`) while
  `setupProcessing()` shrinks the largest block, so `HostProcessor` refuses
  it itself after bypass automation split off its first 100 frames, and
  requires the log to name that block's 400 frames and the new 256, not
  the earlier refusal's 600 and 512 or the refused part's 300.
- Tests (CI-120): the Audio Unit editor tests cast the view factory's
  `NSView*` to Convolver's view class with `static_cast`, so they no
  longer silence `-Wold-style-cast` for the rest of the file.
- Release scripts (CI-119): the dependency resolver downloads only
  `https://` and `http://` URLs (plain HTTP still only for a mirror with a
  checksum from HTTPS), so `urlopen` never copies a local `file:` URL into
  the cache. The clean-machine check reads ctypes' module handle directly
  rather than through `getattr`, and the resolver tests lose pylint comments
  that no tool here reads.
- CLI (CI-118): the name `--output-format` messages give a file type
  (`wav-pcm24`) is built by appending its pieces, so GCC 12.3 has no
  temporary string to warn `-Wrestrict` about wrongly and
  `portable/main.cpp` needs no pragma. With this and CI-116, `include/`
  and `portable/` carry no diagnostic pragma.
- Tests (CI-117): the decimal text test's `printf` reference passes each of
  its four formats to `snprintf` as a literal, so it no longer silences
  `-Wformat-nonliteral`.
- CLI (CI-116): `--compare` writes its differences, decibels and
  milliseconds with `decimal_text.hpp`'s helpers instead of a
  `snprintf` wrapper that silenced `-Wformat-nonliteral`. The text is
  byte for byte what it was: the command line never sets a locale, and the
  helpers write what `printf` writes in the C locale.
- LV2 (DIAG-46): `run()` now records the fault total a report covers
  before scheduling it, and puts the old total back if the queue refuses,
  so the total `work()` records after logging always lands last. Before,
  a worker thread pre-empted at the wrong moment could leave the replaced
  processor's total in place, holding back the next processor's reports
  until its count passed it. `HostFilter::observe()` already returned each
  fault once, so nothing was logged twice. `lv2.adapter`'s
  `fault_reports_once_each` checks that the invalid samples reported add up
  to those sent, on one processor and on the one a new Latency builds, with
  synchronous, immediate and threaded workers, and after the queue refuses
  a report. A fault the replaced processor counts after the control side
  last observed it is still never logged (DIAG-48).
- Tests (AU-23): `au.adapter` switches bypass while a held Latency run
  takes the control lock just before the notification
  (`au::status_notifying_for_tests`) and the log becomes read-only, so the
  notification must leave the Status to the Latency work; and it sets the stream formats while
  the Latency work holds the lock, checking that only the threads that set
  them read AUBase's formats (`au::stream_formats_read_for_tests`).
- Releases (REL-3): 1.4.31 was published on 20 December 2026, after the
  v1.4.30 tag was left unpublished when its VST3 tag run failed in Carla
  (fixed by VST3-42). The changelog has its heading, and the README, the
  status page, TODO and the signing guide name it; the status page keeps
  1.4.31's results and its feature table names the rearranged window
  (PLUG-102), and 1.4.14's results and candidate runs moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
  PLUG-102 lists what the smoke test's first look at the window found, and
  VST3-43 and VST3-44 hold two notes from jrp's outside review of the
  release.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.4.31, its LV2 and Audio Unit state included, which match 1.4.14's byte
  for byte, their records apart, and the REAPER project jrp saved with the
  published 1.4.14 in the 1.4.31 smoke test
  ([files from released builds](tests/upgrade/README.md)).
- Releases (REL-3): 1.4.31's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 50648399774, its full CI and jrp's
  run of the guided Mac smoke test, is in `packaging/evidence/1.4.31.json`
  and its [record](docs/archive/reviews/2026-12-20-release-evidence-1.4.31.md):
  40 of 40 automatic checks and 19 of 19 guided answers, the published
  1.4.14 upgraded and its project reopened, and the first notes on the
  rearranged window in a host. It is the first evidence written by the
  script rather than by hand, and the candidate run's own clean machines
  (REL-50) supplied the installation, download and uninstall entries.

## [1.4.31] - 2026-12-20

### Changed

- Host notes (HOST-24): foobar2000 2.26.4, Qtractor 1.5.11 and Pedalboard
  0.9.26 have their own sections, with what 1.4.14 got wrong in each and
  jrp's retries of the fix. See
  [foobar2000](docs/use/plugin-hosts.md#foobar2000),
  [Qtractor](docs/use/plugin-hosts.md#qtractor) and
  [Pedalboard](docs/use/plugin-hosts.md#pedalboard).
- Plug-in window (PLUG-102), on macOS and Windows, in the agreed Option E
  layout with today's functions: Choose Filter, the filter's name, the
  status and Bypass on one line; a problems area that shows the problem
  whole (what was refused and what still plays, Cause and Fix labelled)
  with a button for its fix; the filter described in one line; and a
  **Show: Speakers · Details** bar. Speakers lists each output with its
  speaker and what feeds it before anything plays, and its level once audio
  does; Details holds Host and signal and Technical details. The levels
  updating never moves the window, a selection or "Copied", and samples
  over full scale show in Speakers and on its button. Warnings (Mismatch,
  Silent, Audio fault) are orange and failures red, in Light and Dark; the
  Fix comes before the Cause. Speakers is named Outputs while no output
  has a speaker's name. A host that keeps the window short gets the long
  parts scrolling. See
  [what the window shows](docs/use/plugin-window.md#what-the-window-shows).
- Documentation (DOC-99) — The [README](README.md) shows how to try the
  plug-in, filter audio in an FFmpeg pipeline and run a benchmark. The
  [user guide](docs/use/features.md) includes demonstrations and measurements.
- Plug-ins (DOC-99) — Shorter messages explain silent filters, mismatched
  channels and bypass. [Troubleshooting](docs/use/troubleshooting.md#a-plug-in-plays-silence)
  starts with three checks for missing audio.
- Plug-in window (DIAG-44): after a failed replacement, **Could not load**
  names the choice and **Still playing** names the active filter. Folders
  distinguish files with the same name. For a list you also see which entry
  plays and which list it comes from. See [what the window shows](docs/use/plugin-window.md#what-the-window-shows).

### Fixed

- VST3 selects the correct filter when a host supplies the track rate
  after activation, as in foobar2000. Changing the largest block during
  continuous playback keeps the filter tail, including in Pedalboard.
  Opening the plug-in in Qtractor no longer requests a restart during
  activation (HOST-24).
- On macOS, **Could not load** is easier to read in Light mode in the
  VST3 and Audio Unit windows (DIAG-45). It uses the same colour and
  weight as **Still playing**. The red box still explains the problem.
- Plug-in window (DIAG-44): on macOS, **Still playing** is now in the
  ordinary text colour, so it stays readable in Light mode; it was in system
  green, about 2.2:1 against white. **Could not load** is emphasised even
  when the refusal has no file name. The red box gives the two sample rates
  in hertz (“The new filter is for 44100 Hz.”), as the rest of the window
  does. See [what the window shows](docs/use/plugin-window.md#what-the-window-shows).
- On macOS, the VST3 and Audio Unit no longer ask AudioToolbox to open
  ordinary UTF-8 `.cfg` and `.txt` configuration text as audio. That search
  could hold up the first load for hundreds of milliseconds (PERF-75).

### For contributors

- VST3 (VST3-42): when the host starts the plug-in or changes its rate or
  buses, the controller asks a host that has read Status to read it again,
  so hosts that keep their own copy of each value, such as Carla 2.5.10,
  show the new Status. A host that never reads Status, such as Qtractor
  1.5.11, is still not asked during setup (HOST-24). The known limitation
  that Status could show late in a host's parameter list is gone. See
  [plug-in diagnostics](docs/develop/plugin-diagnostics.md).
- [Stream PCM and control it locally](docs/develop/build.md#live-pcm-and-local-control)
  from Python or a browser with the experimental Unix source build
  (EDGE-21). Its tests cover ten seconds of streaming under repeated
  changes, a controller or browser that goes away, and a killed launcher;
  a [paced check](docs/archive/test-results/2026-12-20-edge-21-paced-playback/README.md)
  played music in real time while a browser changed settings.
- The Linux candidate's network namespace now has its loopback interface
  up, so tests can reach 127.0.0.1 while nothing outside the runner is
  reachable (EDGE-21).
- Filter comparison (EDGE-4) has a private processor for preparing
  corrections, matching their wet levels by attenuation and switching
  with a crossfade. Both sides play through the same input continuously
  so the fade between them can start at once. The plug-ins do not offer
  these controls yet.
- Engine delay lines now reset in constant time per channel. A prepared
  bank of more than two limits the buffers cleared for a new partner.
- Tests (HOST-24): the new `vst3.pedalboard` plays the bundle in Pedalboard
  with growing calls and a rate change, against a direct convolution; it
  skips itself without the `pedalboard` module, which the Linux VST3 CI job
  installs. `vst3.adapter` adds `rate_changed_while_active` and
  `larger_blocks_while_active`, which replay foobar2000's and JUCE's call
  orders. See [Pedalboard](docs/develop/plugin-testing.md#pedalboard).
  The Qtractor 1.5.11 crash traces are read in a
  [dated record](docs/archive/reviews/2026-12-19-qtractor-vst3-crash.md).
- Scripts and tests (REL-53): every Python text file read or written under
  `scripts/` and `tests/` names UTF-8, so Windows no longer reads release
  notes, manifests and fixtures as cp1252; 329 calls had named no
  encoding. A [repository rule](docs/develop/workflow.md#automated-checks)
  now refuses a `read_text`, `write_text` or text-mode `open` without one,
  which ruff's `unspecified-encoding` rule cannot do: it is a preview rule
  and sees only `Path` objects it can name. Output read from a subprocess
  keeps the platform's encoding, as the tools write in it.
- Releases (REL-52): the release build's `release-build-info-<config>.json`
  escapes each string it holds (`cmake/ConvolverJson.cmake`), so compiler
  flags with a quote or a backslash, such as `-DNAME="a\b"`, no longer make
  it invalid JSON, which stopped `verify_artifact.py`. No release build's
  flags have held either, and for them the file is byte for byte as before.
- Releases (REL-51): a candidate's package phase now makes the installers'
  generated sources with the source archive's own `installers.py`, so the
  plug-in identities, the macOS preinstall script and the policy they use
  are the archive's. Before, it called the checkout's copy, which read the
  checkout's `plugins/identities.json` and `prune-old-examples.sh`, contrary
  to the [package phase's isolation](docs/develop/releasing.md#candidates).
  CI builds the archive from the same commit in the same run, so no
  published package was affected. A test gives the archive identities and a
  script that differ from the checkout's and checks the installers use
  them.
- The headless LV2 and VST3 tests skip MIDI patch loading when creating
  Ardour sessions and fail on any session creation abort (HOST-8).
- Design (PLUG-101): Option E, the window that filter banks, the speakers
  and the display build on, was measured with each system's own controls
  on macOS and Windows and walked through in an interactive mock-up, and
  jrp agreed it on 19 December 2026. The final measurements, pictures and
  checks are [archived](docs/archive/test-results/2026-12-19-option-e-design/README.md)
  for checking the production window against; the mock-ups and their CI
  steps were removed.
- Releases (REL-50): "Draft preview release" no longer runs the nine clean
  machines again when the candidate run on the tag already passed them on
  the same files, listed the same way; it runs only those that did not pass
  there, or whose entry has changed since the tag, and names the ones it
  reused. `-f rerun_clean_machines=true` runs them all. See
  [publishing](docs/develop/releasing.md#publishing-an-unsigned-preview).
- Releases (REL-48): the reference machine's responsiveness result must be
  one sentence on one line, its machine named without leading or trailing
  spaces. See [a reference machine](docs/develop/releasing.md#a-reference-machine).
- Tests (PERF-75): the AudioToolbox reader's test also checks that a `.txt`
  over the 1 MiB text bound and a `.cfg` that is not UTF-8 still reach the
  audio reader, as [load timing](docs/develop/load-timing.md) says.
- Load timing (PERF-75) records the caller's CPU time alongside the elapsed
  hold where available. A slow hold still fails on elapsed time. See the
  [warm 10 s trials](docs/develop/load-timing.md#later-loads).
- Plug-ins (PLUG-103): `HostFilter` keeps each part of its state once.
  Whether it holds a filter is the accepted filter itself, and how the last
  start left it is the start's failure record, whose kind tells a kept,
  unsuited filter from a processor that could not be built; only the
  failed-first-load and awaiting flags remain as members of their own. The
  `State` value of PLUG-72, which repeated those records beside them, is
  gone. No change to audio, saved state or diagnostic text. See
  [states and transitions](docs/develop/plugin-contract.md#states-and-transitions).
- Documentation (DOC-100): the plug-in contract's state-event table is
  three tables, one for each kind of event: requests (the accepted filter
  and what is saved), host starts (activation and suitability) and
  settings and faults (what each state plays). A row whose outcome is the
  same from every state says it once. No behaviour changes. See
  [states and transitions](docs/develop/plugin-contract.md#states-and-transitions).
- Releases (REL-48): the publish dry run no longer says "Every production
  gate passed" before its clean machines have run; `tag_ci.py` reports the tag's workloads run without
  requiring it; and a reference machine's responsiveness result must read
  "Qualified on MACHINE: …" or "Not qualified on MACHINE: …", naming what
  did not pass. See [publishing](docs/develop/releasing.md#publishing-an-unsigned-preview).
- Releases (REL-47): `scripts/release/evidence.py` drafts a release's
  evidence file and its record from the tag's candidate run, its full CI
  and the smoke log, each entry bound to the candidate's hashes. It writes
  passed only what CI showed, leaves the host tests and the licence review
  pending for a person, which the gate refuses until then, and lists what
  is missing. The candidate run prints its record and `SHA256SUMS` in its
  log, and on a tag also runs its files on the clean machines; one command
  fetches all five symbols artifacts. See
  [drafting the release evidence](docs/develop/releasing.md#drafting-the-release-evidence).
- Loading responsiveness (PERF-75) now records the plug-in's preparation
  stages in the macOS candidate's timing JSON as CTest does. The
  [measurements](docs/develop/load-timing.md#macos-host-thread-holds)
  separate the first file open from slower replacements and restores.
- CI (CI-101): after a merge, `main` builds the candidates only when a pull
  request with the files changed since their last full run on `main` would
  build them; every other workflow keeps the full post-merge run after a
  change to code or tests. The overnight full CI still builds the candidates
  on `main` each night that code changed, and they still build each Monday,
  on a release's tag and when started by hand. A skipped run's `scope` job
  says that code changed and that the night builds them. In the trial week
  of 13 to 19 December 2026, about 27 of 49 post-merge candidate runs would
  have been skipped, about 1,380 runner-minutes, 650 of them on macOS. See
  [when pull requests build the candidates](docs/develop/ci.md#when-pull-requests-build-the-candidates).
- Releases (REL-3): 1.4.14 was published on 19 December 2026. The
  changelog has its heading, and the README, the status page, TODO and the
  signing guide name it; the status page keeps its results and its feature
  table names LV2-16's port groups and layouts and EDGE-23's Processing
  time, and 1.3.22's results and the 1.3.32 preview's candidate runs moved
  to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.4.14, its LV2 and Audio Unit state included, which match 1.3.22's byte
  for byte, their records and the examples' README apart
  ([files from released builds](tests/upgrade/README.md)).
- Releases (REL-3): 1.4.14's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates (run 50408591307), is in
  `packaging/evidence/1.4.14.json` and its
  [record](docs/archive/reviews/2026-12-19-release-evidence-1.4.14.md).
  The published 1.3.32 was upgraded and its project reopened, and
  Reservoir from the shared Try an Example copy (REL-46) saved and
  reopened in REAPER (0.07 s, about 2 s) and GarageBand (about 1 s and
  2.5 s). PERF-75 now lists the retried qualification cases of v1.4.12 and
  v1.4.14.

## [1.4.14] - 2026-12-19

### Added

- Plug-ins (EDGE-23): the VST3 and Audio Unit windows show **Processing
  time** figures under Technical details, and Copy Diagnostics includes
  them: Convolver's average and longest time per block, the longest as a
  share of the host's largest block's time, and how many blocks took
  longer, with a note on what they cannot see. It measures Convolver's own processing
  only, and not offline renders. The Audio Unit now takes the host's
  offline render property. See [the plug-in window](docs/use/plugin-window.md#what-the-window-shows).
- VST3 (DIAG-43) reports the last Bypass, Mix and Gain edits, the changes the
  host delivered to the processor and the targets used for the last audio
  in **Copy Diagnostics**. It flags differences between the controls and
  the last audio. See [Report a problem](docs/use/report-a-problem.md).
- LV2 plug-ins (LV2-16): each plug-in now groups its inputs and its outputs
  as LV2 port groups, so a host can tell a stereo pair from separate
  channels. One channel is a mono group, two a stereo group (left, right),
  and any other count a discrete group that names no speakers. Port
  numbers, symbols, names and plug-in URIs are unchanged. See
  [LV2 channel layouts](docs/use/plugin-lv2.md#lv2-channel-layouts).
- LV2 plug-ins (LV2-16): seven new layouts: 4→4, 9→9, 12→12 and 16→16,
  and Ambisonic 4→4, 9→9 and 16→16 (Ambisonic BH1P1, BH2P2 and BH3P3, the
  LV2 names) for streams of order 1 to 3 in ACN order. `convolver-preset`
  and `convolver --pipewire-config` now accept filters with those counts,
  choosing the discrete plug-in. See
  [LV2 channel layouts](docs/use/plugin-lv2.md#lv2-channel-layouts).

### Changed

- Documentation (REL-3, LV2-16): projects from earlier versions and
  configuration lists say that LV2 now also keeps a list's entries for 9
  to 16 channels, so LV2 versions up to 1.3.32 refuse a session that holds
  them, as VST3 and the Audio Unit up to 1.3.22 do
  ([plug-ins](docs/use/plugins.md#projects-from-earlier-versions)).
  The plug-in pages' table names VSTHost among the host notes.
- Downloads (REL-46) carry one set of all nine Try an Example filters.
  The Windows plug-in carries the files. On macOS both plug-ins share
  one copy. The Mac installer includes it when you install or update
  either plug-in, even without the tools. [Copy the folder once](docs/use/install.md#copy-a-plug-in-by-hand)
  when installing by hand. If a plug-in finds no examples, the Mac
  menu dims Try an Example and shows the folder it checked when known.
- The [VSTHost guide](docs/use/plugin-hosts.md#vsthost) (DOC-98)
  warns that 32-bit VSTHost 1.57 can leave a reverb audible when
  Convolver shows Bypassed or Mix at 0%. Use the host's **PlugIn › Bypass**
  or switch to 32-bit VSTHost 1.58.
- Documentation (REL-3, LV2-16): projects from earlier versions says that
  versions up to 1.3.32 have only the eight earlier LV2 layouts, so an LV2
  session that uses a newer one cannot find its plug-in there
  ([plug-ins](docs/use/plugins.md#projects-from-earlier-versions)).
- Performance (PERF-68): in calls of up to 64 frames, the engine can
  move a transform one boundary earlier when it predicts a smaller peak.
  Larger calls keep the original schedule. Across 12 workloads on the
  [M5 Max](docs/develop/fft-measurements.md#m5-max-scheduler-results),
  median recurring peak time fell 7.29% with Accelerate and 10.95% with
  PFFFT. Mean time changed little and the samples matched bit for bit.
  The Accelerate 2-to-6 crossover's recurring peak rose by 167 ns.
- Plug-ins (PERF-72): a project or preset whose Latency differs from the
  one playing prepares its filter once, for the new Latency, instead of
  first for the old one. In the Audio Unit the new Latency also plays and
  is reported as soon as the restore returns, rather than after a second
  preparation. See [Latency and tail](docs/use/plugin-settings.md#latency-and-tail).
- Performance (PERF-82): the direct sum of a filter's first taps now takes
  the full-chunk path of PERF-81 with every kernel set, not only AVX2, with
  the same output bit for bit. A full 64-frame chunk takes 67–68% less time
  in the Mac's arm64 build (measured on a hosted runner) and 1–12% less in
  the 32-bit Windows package, measured with both Visual Studio 2022 and
  the newer MSVC on hosted runners; with GCC and Clang it takes 17–52%
  less on ARM64 and 30–50% less with the SSE2 kernels of x86-64 CPUs
  without AVX2. See
  [every kernel set](docs/develop/fft-measurements.md#every-kernel-set).
- Performance (PERF-81): with the AVX2 kernels on x86-64, the direct sum
  of a filter's first taps takes 29–47% less time for each full 64-frame
  chunk, with the same output bit for bit (measured on Linux with GCC 13.3
  and Clang 23; MSVC and Apple Clang not measured). At Latency 0 in
  64-frame callbacks the median callback took 3.6–7.7% less time. See
  [the direct sum of full chunks](docs/develop/fft-measurements.md#the-direct-sum-of-full-chunks).
- The [VSTHost guide](docs/use/plugin-hosts.md#vsthost) explains why
  the host's Bypass menu can stay clear when Convolver passes dry audio.
- The [Carla notes](docs/use/plugin-hosts.md#carla) explain where to
  find Gain and Mix on Linux. Carla 2.5.10's native VST3 host leaves
  Bypass out of its parameter list.
- Performance (FFT-10): the Linux and Windows plug-ins' FFT (PFFFT) no
  longer puts each spectrum into frequency order before the engine's
  products, which only need every spectrum in the same order. A forward
  and inverse transform pair took 2–9% less time on Linux x86-64 (GCC
  and Clang; Windows and ARM not measured, and the whole engine's
  difference was within the test machine's noise); the output is the
  same bit for bit. See
  [PFFFT bin order](docs/develop/fft-measurements.md#pffft-bin-order).
- Documentation (DOC-97): the host notes say what ZestBay, a PipeWire
  patchbay for Linux that hosts plug-ins, does with Convolver: version 1.5.2
  cannot give it a filter, so use it to link programs to the Room correction
  device. See [ZestBay](docs/use/plugin-hosts.md#zestbay).
- Plug-in guide (HOST-23): Jalv 1.8 and 1.10 crash when given a filter file
  for Convolver (1 in, 2 out), a fault in Jalv; the guide says to start Jalv
  with a preset for that layout, and that Jalv 1.8.0, Ubuntu 26.04's
  package, plays. See [Jalv](docs/use/plugin-lv2.md).
- Plug-in hosts (HOST-23): a Carla section. Carla 2.5.10 runs the VST3
  plug-in with 2 inputs and 2 outputs, so a crossover needs the LV2
  plug-in there, and it tells JACK no latency. See
  [Carla](docs/use/plugin-hosts.md#carla).

### Fixed

- Windows ARM64 (FFT-11). Native MSVC builds now compute the 16- and
  32-point Ooura inverse transforms correctly and flush subnormal audio
  samples while processing. This also fixes the short-transform fallback
  in PFFFT. The caller's floating-point mode is restored on return.
  See the [Windows ARM64 tests](docs/develop/fft-backends.md#windows-arm64-and-msvc-1952).
- Host (FFT-11). Closing the last processor after a filter change could
  terminate a native MSVC ARM64 host. The processor now swaps the cleanup
  thread into an empty thread before joining it.
- VST3 (DIAG-43) restores Bypass, Mix and Gain in the window when the
  host refuses an edit. A full queue in VSTHost could leave Bypass ticked
  and Mix at 0% while the filter still played. See
  [VSTHost](docs/use/plugin-hosts.md#vsthost).

### For contributors

- Releases (REL-3): the notes for the release after 1.3.32 add the shared
  Try an Example filters (REL-46) and the VSTHost 1.57 warning (DOC-98).
  The v1.4.12 tag, made by the first notes pull request (#703), is left
  unpublished.
- Tests (ROBUST-23): `fuzz_ir_file` writes each input to a file in memory
  (`/dev/shm`) where the system has one, instead of the temporary folder on
  disk. The overnight campaign's one slow input (run 49683993494) was not
  slow to read: with ASan, writing, opening and decoding it takes about
  0.6 ms (20,000 runs on a Linux cloud VM). Its report shows the harness
  still opening its scratch file to write the input after 3 seconds, before
  libsndfile read a byte, most likely a stall of the runner's disk. Memory
  makes another such stall less likely, though it cannot be shown to
  prevent one. The input is kept as the regression case
  `tests/fuzz/regressions/ir_file/corrupt-riff-id.wav`
  ([the fuzz guide](tests/fuzz/README.md)).
- DSP (PERF-68): an early inverse now writes directly into its stage's
  spent sum. This saves a copy without increasing the buffer size.
  `native.fft` checks the result bit for bit after reusing FFT scratch
  and checks the saved product in PFFFT's own bin order (FFT-10).
- Tests (PERF-68): for four workloads, `native.engine_stress` checks
  that moving a transform preserves the output bits and total modelled
  work, lowers the modelled peak and never exceeds the larger cost of
  the two adjacent callbacks. Calls of 128, 192 and 256 frames retain
  the original schedule. `convolver_callback_peaks_benchmark` times
  both schedules in one engine, switching every cycle.
- Benchmarks (PERF-68): select `peaks` in Workload measurements to compare
  the schedules on Linux, macOS and Windows, including VS 2022 and
  2026 on x64 and Win32, and native MSVC and ClangCL on Windows
  ARM64. Each job checks sample equality
  and saves the trial CSV and per-workload medians. See the
  [hosted measurements](docs/develop/fft-measurements.md#hosted-callback-comparisons)
  and the [Mac controls](docs/develop/fft-measurements.md#tracing-the-mac-regressions)
  for the original copy cost and the variation between identical
  schedules. The [rerun](docs/develop/fft-measurements.md#writing-early-inverses-directly)
  covers the direct write and the comparison with Zita. See also
  [the same matrix after FFT-10](docs/develop/fft-measurements.md#callback-comparison-after-fft-10)
  with the merged Zita benchmark and the
  [last boundary and Ooura checks](docs/develop/fft-measurements.md#last-boundary-and-ooura).
  The [Windows ARM64 comparison](docs/develop/fft-measurements.md#native-windows-arm64-msvc-after-fft-11)
  covers both compilers after FFT-11.
- Measurements (PERF-83): plain C++ arithmetic in place of the AVX2
  kernels' fused multiply-add intrinsics kept accuracy but gained no speed,
  so the intrinsics stay. See
  [plain arithmetic in the AVX2 kernels](docs/develop/fft-measurements.md#plain-arithmetic-in-the-avx2-kernels).
- Releases (REL-3): 1.3.32 was published on 17 December 2026 as a preview
  (a pre-release), so 1.3.22 stays the latest full release. The changelog
  gives it a heading; the README, the status page and the signing guide
  name it. jrp skipped its Mac smoke test, so the status page says its
  packages were checked only automatically. It changes no saved state, so
  no files are kept for the upgrade tests (COMPAT-1).
- Benchmarks (PERF-81): `convolver_kernel_benchmark --direct TAPS FRAMES
  SECONDS [--baseline]` times the direct sum of one chunk.
- Tests (PERF-81): `native.engine` checks that both kernel sets give the
  same direct sum bit for bit for chunks of 1, 33, 63, 64, 65 and 128
  frames, and that a full 64-frame chunk matches two 32-frame chunks.
- VST3 (DIAG-43) tests a host that delays, omits or rejects an edit and
  compares the diagnostics with an impulse and its echo. See
  [VST3 tests](docs/develop/plugin-testing.md#vst3-tests).
- Added a [Linux comparison with Zita](docs/develop/fft-measurements.md#comparison-with-zita-convolver)
  for the FFTW and PFFFT builds, with impulse checks, paced callbacks and
  offline renders. Only the optional benchmark needs zita-convolver,
  which is GPL-3.0-or-later, so that benchmark binary is too; it is never
  installed or packaged.
- Benchmarks (FFT-10): `convolver_fft_order_benchmark` times a transform
  pair in frequency order and in the backend's own order, taking turns in
  one process. `native.fft` checks that both orders give the same product
  bit for bit.
- Code (API-3): diagnostics, in the code and its tests, name their parts
  (`Advice{.problem = ..., .cause = ..., .fix = ...}`), so a swapped cause
  and fix no longer compiles; algorithms take whole ranges (`std::ranges::find(list, x)`);
  integer range checks use `std::in_range` and `std::cmp_equal`, prefix
  checks `starts_with`, and pi, the square root of 2 and the natural
  logarithm of 10 come from `std::numbers`. Audio, saved state and every
  diagnostic's text are unchanged. Why the code stays on C++20 is in
  [dependency choices](docs/develop/architecture.md#dependency-choices).
- Build (CI-111): the overnight full CI builds every native target and runs
  the tests with the newest GCC release, from GCC's official container image,
  which Ubuntu's images reach only with a later Ubuntu (GCC 16.2 where the
  image has 15.2, 15 December 2026), and with the next Clang from
  apt.llvm.org, as advice only. The check of known false warnings moves to
  the newest GCC. See
  [compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines).
- CI (CI-110): the overnight full CI runs the night's own unsigned packages
  on the nine clean machines a release's draft uses (stock Linux images,
  Windows Server 2025 and Windows 11 on Arm with the installers, macOS 15 on
  both architectures with the .pkg), so a package that will not install or
  run shows the next morning rather than on release day. Both workflows read
  the list from `tests/release/clean_machines.json`. See
  [overnight full CI](docs/develop/ci.md#overnight-full-ci).
- CI (CI-109): the overnight full CI fuzzes each target for 15 minutes on
  three runners, beside the 60-second smoke run, starting from the corpus
  earlier nights kept; each night merges the corpus to the smallest set
  with the same coverage and bounds it at 8 MiB per target
  (`scripts/fuzz_keep_corpus.sh`), and a finding is kept with the command
  that replays it. See [overnight fuzzing](docs/develop/testing.md#overnight-fuzzing).
- CI (CI-108): the overnight full CI runs the stress programs far longer
  than CTest does, with a new seed each night that the job summary gives
  with the commands that replay it: 60 engine trials with filters up to
  400,000 taps and a three-minute soak, and 15 minutes of filter changes
  while playing, under ASan and UBSan, and the filter changes again under
  ThreadSanitizer, which no other native job used. The allocation guard of
  the native tests steps aside under ThreadSanitizer, whose runtime defines
  `operator new`. See [overnight soaks](docs/develop/testing.md#overnight-soaks).
- Tests (LV2-16): `lv2.adapter` reads each plug-in's groups through lilv:
  the main input and output, the output's source, each group's classes and
  symbol, and every audio port's group and designation. The registry test
  checks Ambisonic layouts (4, 9 or 16 channels, N to N, `ambisonic-N-N`).
  Tests that used a 16-channel entry as wider than every LV2 layout use 17
  channels. The release package check (`tests/release/lv2_bundle.py`) lets a
  package older than the checkout, which a publish dry run checks, list only
  the layouts released by then. The overnight Jalv check (HOST-23) plays
  the seven new layouts too, the Ambisonic ones on their own URIs, and
  checks that each preset names its case's plug-in.
- Tests (HOST-23): the LV2 workflow plays every LV2 layout in headless
  Jalv, the LV2 reference host, on JACK's dummy driver, the filter given by
  path and as a preset, against the oracle; on Jalv's newest release, built
  from source with the newest lilv, and on Ubuntu's package. Jalv's known
  bugs are named and accepted only in the form seen. It runs on the
  overnight, release tag, weekly and manual runs, never for pull requests
  or pushes to `main`. `resolve.py checkout --releases` takes releases only,
  for a formal test. See
  [Jalv, headless](docs/develop/plugin-testing.md#jalv-headless).
- Tests (HOST-23): the LV2 job and a new job of the VST3 workflow load the
  first-use examples in headless Carla, Ubuntu's 2.5.10, check Status and
  Latency, play them against the oracle, save the project with Carla,
  reopen it and play again; on the same runs as the Jalv test. See
  [Carla, headless](docs/develop/plugin-testing.md#carla-headless).
- Build (CI-107): Convolver's own sources build with stricter warnings
  (`-Wshadow`, `-Wconversion`, `-Wsign-conversion`, `-Wold-style-cast` and
  more on GCC and Clang, and extra MSVC warnings), with each warning they
  gave fixed in the code where the fix is simple, or else silenced at that
  function with a pragma and the reason, and every workflow that
  compiles treats a warning in them as an error. An overnight check reports
  when the newest GCC stops giving a warning that a pragma silences. See
  [compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines).
- Plug-ins (CI-107): the output meters' sequence lock orders each figure
  with release and acquire operations instead of fences, which
  ThreadSanitizer cannot follow; meters read the same, and audio is
  unchanged.

## [1.3.32] - 2026-12-17

### Added

- Plug-ins (EDGE-8): the VST3 and Audio Unit plug-ins take up to 16 inputs
  and 16 outputs on a single bus each way. Channels follow the host's order.
  In these two formats, reloading a list from disk can now bring in entries
  with 9 to 16 channels, which count towards the same 64 MiB limit.
  LV2 and PipeWire keep their eight-channel limit.
  See [channels](docs/use/plugins.md#channels).

### Changed

- Documentation (REL-3, EDGE-8): projects from earlier versions says that
  1.3.22 and earlier refuse a project whose filter, or any entry of whose
  list, has more than eight channels, which VST3 and the Audio Unit can
  now save even on a stereo track, and that choosing the list again there
  keeps the entries they can play
  ([plug-ins](docs/use/plugins.md#projects-from-earlier-versions)). The
  status page's checks left gain the 7.1.4 and 9.1.6 host check.
- Command line (PERF-76): a file render without `--block-size` was 1.2 to
  3.1 times faster in the measured renders (Linux with FFTW and macOS with
  Accelerate, filters of 65 taps to 30 s). It uses a latency of 16384
  frames, which it trims as before, so the output has the same length and
  alignment and differs from the plug-ins' Latency 0 only by float
  rounding: 127 to 130 dB below the output's peak for the measured reverbs,
  less for a filter that makes its output much quieter than its input
  (87 dB for a 4,096-tap moving average fed a 12 kHz tone). `--block-size 0` still gives the
  plug-ins' output sample for sample. A render stays at 0, as before, for a
  filter of at most 64 taps (a gain, delay or routing alone, which is exact
  there), a filter set that fits in memory only at 0, measured planning or
  `--fft-wisdom`, and pipes, whether `-` or a path such as `/dev/stdin`. `--keep-latency` keeps only the latency
  `--block-size` asks for. See
  [file rendering](docs/use/command-line.md#file-rendering).
- Documentation (DOC-96): the page on other programs says what JRiver's
  `.cfg` reading leaves out, from its own wiki. See
  [other programs](docs/use/other-programs.md#what-other-programs-read).
- Convolver searches fewer filters when preparing large matrices (PERF-78).
  A 32-input, 32-output Eigenmike matrix took 12% less time to prepare on
  an Apple M5 Max. The output stayed bit-identical
  ([measurements](docs/develop/fft-measurements.md#finding-shared-filters)).
- Plug-ins (DIAG-42): the Status text for a filter the Gain mode has no
  gain for says so in the window's words: `Silent: the Gain mode has no
  gain for this filter.`, or `The Gain mode has no gain for this filter:
  only the dry signal plays.` when Mix lets the dry signal through. It
  said "no gain figure", a word DIAG-39 removed from the window. The Gain
  mode and Mix rows of the settings page speak of gains too. See
  [status and the Convolver log](docs/use/plugin-status.md).

### Fixed

- When `--compare` rereads files to explain a difference, it stops if a
  sample rate, channel count or length has changed (PERF-77).
- Plug-in window (DIAG-41): after a refused filter, the box no longer
  describes host settings that have gone. A four-channel filter refused on
  a stereo track that then became mono showed the stereo track's reason
  ("the host gives the plug-in 2 inputs and 2 outputs") and cause above a
  fix for the mono track, and a filter refused at 44100 Hz still named
  44100 Hz after the host moved to 96000 Hz. Once the rate or the channels
  the refusal named have changed, the reason says what the host had then
  (`The filter has 4 inputs and 4 outputs, and the host gave the plug-in 2
  inputs and 2 outputs at the time; the host's settings have changed
  since.`), the cause is left to Technical details, and the fix answers the
  settings the host has now. Found by an outside review of 13 December
  2026. See the [plug-in window](docs/use/plugin-window.md).

### For contributors

- Releases (REL-3): the notes' Report a problem section names Try an
  Example among the ways to load a filter, and the plug-in identities page
  lists the host state's version 6, a configuration list, which 1.2.7
  introduced ([plug-in identities](docs/develop/plugin-identities.md)).
- Tests (TEST-2): the sanitizer CTest run takes about 75 s rather than
  92 s on a 4-core Linux machine. `native.engine_stress` takes 18 s rather
  than 36 s: its direct reference skips the taps that meet no input and
  reads through pointers, giving the same sums in the same order.
  `native.engine` still plans FFTW's measured, patient and exhaustive modes
  under every partition layout, but exhaustive plans run unlimited only
  under the smallest layout (up to 32 points) and with a 0.02 s limit under
  the others, where the wisdom-only exhaustive case cannot run (a
  time-limited plan is no exhaustive wisdom); `native.fft` limits all its
  exhaustive plans. Unlimited exhaustive planning above 32 points, which
  took 11 s and 12 s of those programs, no longer runs in any test.
  `packaging.consumer.source-core` counts as one CPU, builds with one job
  and starts first, rather than waiting for two free CPUs at the end of
  the run.
- Tests (PERF-76): `examples.first_use` renders each fixture again with
  `--block-size 0`, and the plug-in harness compares every format with that
  render, so a fresh plug-in must still reproduce the CLI sample for sample
  ([plug-in comparisons](docs/develop/plugin-testing.md#plug-in-comparisons)).
- FFT backends (API-2): the four backends share one way to borrow or own
  their scratch (`scratch_for()`), and `RealFft::time()` and `frequency()`
  are inline. `RealFft::sum()`, which every backend made the same buffer as
  `frequency()` since PERF-51, is gone. Output is bit-identical.
- The adapter tests share the setup for VST3 audio buffers, state snapshots
  and paired restores, and for choosing files in an Audio Unit (TEST-3).
- Inspection checks UTF-8 while writing JSON. Single-digit unsigned routes
  and delays no longer need a stream to read a number (PERF-77).
- Plans (DOC-96): the comparison with other convolvers describes Hang
  Loose Convolver 2.14 instead of its 2022 review, rechecks every other
  row, adds the players that read the same filters (Roon, JRiver,
  HQPlayer, Equalizer APO) and the convolution plug-ins on Linux, and says
  what they show for the ranked edges. See
  [the edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md), whose product table DOC-106 removed.
- `workspace.sh` (CI-106) appends to its lists with `printf -v` instead of
  `eval`, and stops if asked to append to any list but its own three. No
  argument ever reached `eval` before, but a Skylos scan of 13 December
  2026 rated it a critical command injection.
- `workspace.sh update-main` (CI-105) recognises a squash merge when the
  pull request records the current branch and exact commit and its merge
  is on `origin/main`. A later local commit still stops the update.
- Plug-ins (DIAG-41): `HostFailure::host` records the host's settings a
  refusal's message names: the rate, the channels or both, with any it
  does not name left at 0. `HostFilter::load()` passes them for its
  `fit()` refusal (the rate or the channels by the refusal's kind, both
  for a list) through `refuse()`, `record()` and `record_unexplained()`,
  and `HostFilter::reject()` takes them from the adapters, which pass
  `FilterFileFailure::host` from `read_filter_file()` in VST3, LV2 and the
  Audio Unit: for a file the selection refused, the settings its message
  names, which the selection reports (`NoMatch::named`,
  `no_match_names()`: for one filter only those that differ, for a list
  all it asked for); the rate alone at a fractional rate.
  Refusals that hold whatever the host (the plug-in's channel limit,
  damaged state, size, preparation) record none, so they read as before.
  `host_report()` compares only the settings named. Tests: `cases` in
  `native.host_report` (a channel refusal after the track became mono, a
  rate refusal after a rate change, a rate refusal after only a channel
  change, a refused list, an adapter's refusal, and a refusal for the
  plug-in's channel limit, which keeps its reason) and `native.filter_file`
  (which settings `FilterFileFailure::host` holds; a file for another rate
  and other channels after the track became mono, and one for another rate
  alone, which keeps its reason, each read and reported as the adapters
  do). The first two failed on `main`, the channel-limit and
  `FilterFileFailure::host` checks on 02bfa6e, the rate-and-channels case
  on fdae668, and the settings held on 41182c7.
- Releases (REL-4): the steps after publishing make the community posts,
  the KVR news item and the SourceForge note once, announcing Convolver
  rather than a release and linking the README; awesome-linuxaudio now
  takes additions on Codeberg. See
  [releasing](docs/develop/releasing.md#after-publishing-make-it-findable).
- Releases (REL-3): 1.3.22 was published on 13 December 2026. The README,
  the status page, TODO and the signing guide name it; the status page keeps
  its results, and 1.2.19's moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
  The README's quick start plays Try an Example's Echo instead of a file
  found in the installed examples, and the status page counts saved state
  versions up to 6. The guides' three Mac screenshots (the installer's
  Destination Select, the window in REAPER with its Output section, and a
  file refused for its sample rate) show 1.3.22, from jrp's smoke test,
  cropped to the window's content, without the title bar or the pointer
  of the tool that took them.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.3.22, its LV2 and Audio Unit state included, which match 1.2.19's byte
  for byte, their records and the examples' README apart, and a REAPER
  project saved with the published 1.2.19 in the 1.3.22 smoke test, which
  `vst3.upgrade` restores and compares with 1.2.19's own render.
  `capture.py` leaves out the package's Try an Example filters (about
  60 MiB), which no upgrade case plays
  ([files from released builds](tests/upgrade/README.md)).
- Releases (REL-3): 1.3.22's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates (run 49138559141), is in
  `packaging/evidence/1.3.22.json` and its
  [record](docs/archive/reviews/2026-12-13-release-evidence-1.3.22.md).
  It includes the owed Reservoir save and reopen (PLUG-45): REAPER saved
  in 0.07 s and reopened from a cold start in about 1.6 s, GarageBand in
  about 0.8 s and 2.5 s. The smoke test's F6 now mutes F5's six-channel
  track first, and a skipped screenshot no longer leaves an earlier run's
  file behind. PERF-75 now covers all three of the release qualification's
  retried cases, warm ones and a replacement included.
- Releases (REL-3): the Mac smoke test captures three windows for the user
  guides into `screenshots/`: the installer's Destination Select (part C),
  Convolver's window in REAPER playing with its Output meters (part F) and
  a file refused for its sample rate (part I), each named after the Mac
  image it replaces. A skipped or refused capture never fails the test. See
  [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release).

## [1.3.22] - 2026-12-13

### Added

- Guides (DOC-95): answers the review found missing. Troubleshooting has a
  section for a refused filter or clipping output: GarageBand's Downloads
  and Desktop folders, the 64 MiB project limit, the Reservoir example's
  63 MiB in each project, the red Output peak line, and a dimmed
  **Reload** ([troubleshooting](docs/use/troubleshooting.md#a-plug-in-refuses-a-filter-or-the-output-clips)).
  Also: the three ways to make a filter that does not fit play
  ([when a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit));
  the Reservoir example's size where the examples are listed; Windows
  PowerShell 5.1 corrupting audio piped between programs
  ([RAW streams](docs/use/command-line.md#raw-streams)); the Visual C++
  runtime for the command-line tools on Windows; Linux's requirements on
  the install page; and every way of loading a filter in what to write
  down for a problem report, and **Try an Example** in the bug report
  form ([report a problem](docs/use/report-a-problem.md)).
- Command line (LV2-15): `convolver --pipewire-config FILTER` prints the
  PipeWire configuration that adds a Linux sound device running the
  Convolver LV2 plug-in with that filter, so system-wide filtering no longer
  needs a hand-written file. It checks the filter plays at PipeWire's rate
  (48 kHz unless `--sample-rate` says otherwise), chooses the plug-in whose
  channel counts play it, labels the outputs with the `.cfg`'s speakers or
  PipeWire's usual order, and takes `--name` for the device and `--target`
  for the output it feeds. A configuration list is checked as the plug-in
  reads it (an entry it cannot read refuses the list) and labelled from the
  entry the plug-in plays at that rate. A filter that cannot be played, or that no
  plug-in layout fits, is refused with the reason and nothing is written.
  See [system-wide filtering with PipeWire](docs/use/pipewire.md#add-the-room-correction-device).
- Guides (DOC-92): an A to Z [index](docs/use/index-of-terms.md) of
  every command-line option, plug-in setting, `.cfg` field, message code
  and term, each linked to the page that explains it, in the page list and
  the website's sidebar.
- Guides (DOC-91): [configuration examples](docs/use/configuration-examples.md),
  a new page of `.cfg` recipes, each checked with `--validate` and a
  render: a one-sample unit filter made with one command, swapping
  channels, inverting polarity, lining up speakers in time, mono and
  mid/side mixes, a gain above 1 by repeating a route, a 2.1 subwoofer fed
  from both sides, and a 2 × 2 matrix such as cross-talk cancellation.
- Guides (DOC-90): [how Convolver processes audio](docs/use/processing.md),
  a new page that explains how a filter is split into directly summed taps
  and blocks of 64 to 16384 frames, what a larger Latency saves, the
  precision and its measured error, what costs processor time and what
  costs nothing, six ways to make a heavy setup lighter, how to measure a
  filter's cost on your own computer with a timed render, and why
  Convolver has no clock of its own. Concepts now links to it.
- Guides (DOC-89): the [command-line reference](docs/use/command-line.md#options)
  now lists every option of each mode in tables, with its values, default
  and where it is explained; gives each tool's and mode's
  [exit status](docs/use/command-line.md#exit-status) exactly; and
  gathers every numeric [limit](docs/use/command-line.md#limits) users
  meet, which were partly only in the developer guide.
  [Configuration files](docs/use/configuration.md#fields-and-their-checks)
  gain a table of each field, what it accepts and the error it gives, how a
  `.cfg` is told from a list, and that lists take `//` comments and their
  nesting and entry limits.
- Documentation (DOC-88): [publish filters for
  Convolver](docs/use/publish-filters.md), a guide for people who share
  impulse responses: one configuration list for every rate, relative ASCII
  file names, the saved-state size, checking the package with
  `convolver --validate --all-configurations --profile portable-paths --warnings-as-errors`,
  presets made per rate with `convolver-preset`, and a click with its
  expected render so users can check their host with `convolver --compare`.
- Plug-ins (PLUG-10): the window's new Output section shows what the
  outputs actually played, beside the theoretical peak: the loudest peak in
  dBFS since the filter changed or Reset Peaks was pressed, how many samples
  went over full scale (with what to do about it), and each output's level
  now, so a crossover shows which outputs receive audio. Copy Diagnostics
  lists every output's measurements, and the LV2 plug-in, which has no
  window, gains two output ports, `output_peak` and `overs`. The audio is
  unchanged. See [Convolver's window](docs/use/plugin-window.md#what-the-window-shows)
  and [LV2 ports](docs/use/plugin-lv2.md#lv2-ports).
- Plug-ins (PLUG-45): **Choose Filter** > **Try an Example** in the
  window of the Audio Unit and of the VST3 plug-in on macOS and Windows
  plays one of nine examples at once: Echo, Ping-pong, Small room, Concert
  hall (2.3 s), Cathedral (6 s), Reservoir (30 s, for drones and ambient
  music, on stereo tracks only), Reverse swell, Telephone and Identity. Each
  is a configuration list of generated filters for 44100 to 96000 Hz, for
  mono, stereo, mono-to-stereo and multichannel tracks, held inside the
  plug-in, so it plays at the host's rate and channels with nothing to find
  or set first. A project saves it as any
  chosen filter; it is not added to Recent Filters. The same files are in
  the package's `examples/try/`. With no filter loaded, the window points
  to the menu. See
  [your first sound in a host](docs/use/first-sound-in-a-host.md#try-an-example).

### Changed

- Plug-ins (DIAG-40): a new status, **Silent**, replaces Active when the
  filter suits the host but nothing is heard: every value in its IR files
  is zero or too small to play, or the Gain mode cannot work out a gain
  for it, and Mix lets no dry signal through (Mix at 100%, or a filter
  whose inputs and outputs differ). The window's badge reads Silent with
  the orange warning symbol (a filled orange dot on Windows), and the
  host's Status parameter shows Silent with the same text as before, which
  says why. Where Mix still lets the dry signal through, the status stays
  Active, in orange, and both the Status text ("The filter plays as
  silence: only the dry signal plays") and the window's message ("Only the
  dry signal plays, as Mix lets it through.") say so.
  Silent is the last Status value, so saved automation of other parameters
  is unaffected. LV2's status port shows it as running, as it does Active.
  See [status and the Convolver log](docs/use/plugin-status.md).
- Plug-ins (DIAG-40): the last places that called a Gain mode's gain a
  "figure" now speak of a gain worked out from the filter's IR values: the
  log's Gain mode line ("gain by Estimated: no filtered sound, as this
  mode cannot work out a gain from this filter's IR values", and "each
  filter gets its own gain when it loads" with no filter), the LV2 Gain
  mode port's description, and the Gain row of the settings page.
- Plug-in window (DIAG-39): a problem is no longer shown in green. When an
  Active filter has a message of its own (it plays as silence, its Gain
  mode has no gain for it, or its speaker labels differ from the host's
  bus), the badge shows the orange warning symbol (a filled dot on
  Windows) and the message box is orange. Previously the badge showed a green tick and the box was green.
  See [what the window shows](docs/use/plugin-window.md#what-the-window-shows).
- Plug-in window (DIAG-39): a filter whose Gain mode has no gain for it
  (its IR values add up beyond the largest float) now explains itself in
  the message box: why it is silent, and in Clip-safe (Static) the gain
  Auto (Estimated) would play, or else to check how the IR files were
  exported. The note under the Gain row now reads "No filtered sound: this
  mode cannot work out a gain from this filter's IR values." in place of
  "Silence: this filter has no figure.", and with no filter loaded it reads
  "Each filter gets its own gain when it loads."
  See [settings](docs/use/plugin-settings.md#gain-mode).
- Plug-in window (DIAG-39): a refused file's box now gives its cause
  beside the quickest fix, also when the problem is the host's sample rate
  or channels. When the host's settings have changed so that the fix
  answers a different problem, the box leaves the cause out, and Technical
  details keep it. On a mono track,
  the fix for a refused file now says "Choose a mono filter for this mono
  track, or put Convolver on a stereo track." (the stereo-track part only
  for a filter that a stereo track takes). A stereo filter kept on a mono
  track now gives "Put Convolver on a stereo track" first in its Fix. It
  used to suggest the host's track or routing settings, which GarageBand
  does not have. See
  [what the window shows](docs/use/plugin-window.md#what-the-window-shows).
- Plug-in window (DIAG-39): with no filter loaded, the note on where the
  examples are says how to reach them: "For filters to try, click Choose
  Filter and choose Try an Example." On Windows it says to click the arrow
  on Choose Filter, since the button itself opens the file dialog.
- Plug-in window (DIAG-39): the Gain mode tooltip says what each mode
  suits (Auto (Estimated) for reverbs, Clip-safe (Static) for room
  correction and crossovers, but far quieter than music needs on a long
  reverb). It no longer describes how the estimate is computed. The filter
  facts' tooltip names the Host and signal section, which used to be
  called Audio.
- Plug-ins (DIAG-39): the message for a filter whose IRs are all zero or
  too small to play says so in plain words ("every value in its IR files is
  zero, or too small to play"). It now gives the 1.2e-38 threshold in its
  cause, and names an empty or badly scaled export as the usual reason.
- Long Technical details scroll in the plug-in window. On Windows the
  file chooser can filter by type, tooltips stay visible longer, and Tab
  works after a click beside the controls. On macOS the disclosure has a
  single accessibility label (PLUG-95).
- The Reservoir example shows how much filter data it saves per instance.
- Auto-Reload checks for changes to filter files in the background
  while the plug-in window is open. The first check can detect an edit
  made during or just after loading, and it notices a file replaced by
  another of the same size and modification time (PLUG-96).
- Loading and inspecting filters (PERF-74) checks where a linked
  configuration or list leads once per pass instead of for every
  reference. Paths using the same IR share one file record. List labels
  are compared without making temporary copies of their folders.
- Plug-ins (DOC-93): the Output section's tooltip names the
  **Host and signal** section for the theoretical peak, as the window
  and the [window guide](docs/use/plugin-window.md#what-the-window-shows)
  call it, instead of the old "Audio facts".
- Guides (DOC-94): plainer user guides, from the same review. The two
  kinds of bypass are told apart (Convolver's own Bypass, and switching the
  effect off in the host), and Gain mode has its own section instead of a
  219-word table cell ([settings](docs/use/plugin-settings.md#gain-mode));
  the batch example is safe for file names with spaces
  ([command-line reference](docs/use/command-line.md#file-rendering));
  the PipeWire settings are a table with every value
  ([PipeWire](docs/use/pipewire.md#settings-in-the-node)); the guides'
  home and the install page link to the releases page; and the website's
  **Get started** puts the first sound in a host before the first command
  line filter. Internal names (the saved "state", `Quantizer`, the CRT
  reader, CPU kernels, `auval` in the window page), test dates, a CI run
  link and links to files a package does not ship are gone from the user
  guides; the example folders' READMEs link their generators in the
  source repository, since packages do not ship them, and name every
  example folder.
- Guides (DOC-94): a table of which settings a host can automate and how
  each change sounds, Bypass and Status included, with when Gain and Mix
  changes land within the host's blocks in each format, checked against
  each format's code ([automation](docs/use/plugin-settings.md#automation)).
- C++ callers can move an open audio reader or writer. Compilers can
  warn when a caller ignores a filter analysis or inspection (API-1).
- During playback the engine checks for a channel delay once per
  chunk. Channels with no delay skip the delay line (PERF-73).
- Loading a configuration list reuses the identities already calculated
  for its filters and compares candidates within each sample rate.
  Convolver checks the header of a VST3 preset before reading a large
  file for another plug-in (PERF-73).
- Documentation (DOC-85): The [plug-in settings guide](docs/use/plugin-settings.md#settings)
  explains how block size affects Gain and Mix automation in VST3,
  Audio Unit and LV2, including during export.
- Plug-ins (PLUG-29): on macOS the window's Recent Filters list is kept in
  `~/Library/Application Support/Convolver/` rather than with the
  Convolver log in `~/Library/Logs/Convolver/`, so clearing old logs no
  longer empties it. The first window to read the list moves the old file;
  Windows and Linux already kept it in their per-user application data
  folder, which is also the log's. With `CONVOLVER_LOG` set, the list is
  still kept beside the log it names. See
  [the window](docs/use/plugin-window.md#what-the-window-shows).
- Plug-ins (PERF-16): in VST3 and the Audio Unit, the Convolver log's line
  for an accepted filter ends with how long preparing it took and on what,
  for example `Preparing it took 41.3 ms (checks 0.3 ms, gain figures
  15.0 ms, building the playback 26.0 ms).`, so a slow load can be traced
  to its stage; so does LV2's line for a saved filter the session keeps but
  cannot play. Repeated failures that differ only in that time are still
  logged once. See [the Convolver log](docs/use/plugin-status.md#the-convolver-log).
- Plug-ins (LV2-4): the LV2 guide says how to play a filter in Jalv
  without a plug-in host, through JACK or PipeWire's JACK layer, and to
  keep Latency at 0 there, because Jalv 1.6 tells JACK the latency on the
  wrong ports. See [the LV2 plug-in](docs/use/plugin-lv2.md#lv2-filter-files).
- Configurations (CFG-5): a `.cfg` or configuration list reached through a
  symbolic link now resolves its relative IR and entry names beside the file
  the link leads to, as opening that file directly would, at every level of
  a list, in the command-line tool and every plug-in. Before, names were
  looked for beside the link, so Carla, which hands the LV2 plug-in a link
  in its project folder, could not load a `.cfg` with relative IR names.
  Absolute names are unchanged, and a file only beside the link is never
  used: the error names both folders. Auto-Reload While Window Is Open also
  reloads when a link to the `.cfg`, list or IR is pointed at another file,
  and `--inspect --profile portable-paths` checks names beside the real
  file. See
  [paths and configuration lists](docs/use/configuration.md#paths-and-configuration-lists).
- Command-line tools (DIAG-35): `convolver`, `convolver-preset` and
  `convolver-equalizer-apo` now all exit with status 0 on success, 1 for
  an operational failure (a file that cannot be read or written, an
  invalid filter configuration, a render error) and 2 for incorrect
  command-line usage (a missing argument, an unknown option, an option
  value it does not take). These used to exit with 1 and now exit with 2:
  every usage mistake when rendering with `convolver` or running
  `--tune-fft`, including a `--dither` or `--noise-shaping` value it does
  not take and `--fft-plan measure`, `patient` or `exhaustive` in a build
  without FFTW; and in `convolver-preset`, a `--name` or a preset name
  taken from an output's file name that it cannot store, an output name of
  no known preset format, and `--sample-rate`, `--input-channels` or
  `--output-channels` with a `.vstpreset` input. **A script that tests for
  1 after one of these mistakes must now expect 2.** Each tool's `--help` lists the
  statuses. See [exit status](docs/use/command-line.md#exit-status).
- Plug-in window (DIAG-33): when a refused file's fix is its own, the red
  box now gives the cause that fix answers, not only Technical details: in
  GarageBand, a `filter.cfg` chosen from Downloads now says that Apple's
  Audio Unit hosting process never lets a plug-in read the Downloads
  folder, above the advice to copy it into `Music/Convolver`. A refusal
  for the host's rate or channels, whose problem already says why, is
  unchanged. When the refused file and the filter that keeps playing have
  the same name, the note and the message name each with its folder
  ("Could not load “filter.cfg” from Downloads." and "The filter
  “filter.cfg” from Convolver keeps playing."), its whole path when the
  folders' names match too, or, for the same file, say that it plays "as
  it was last loaded". See
  [Convolver's window](docs/use/plugin-window.md#what-the-window-shows).
- README (DOC-87): the opening now says what Convolver is for, "Play the
  filter you intended", and four demonstrations follow it, each with the
  guide to repeat it and its evidence: lose the original files, change the
  design and hear it, play a 30-second reverb, and build a six-output
  crossover. "Accurate" becomes "accurate, and checkable", naming the
  faults the tests catch. See the [README](README.md#four-demonstrations).
- Plug-ins (AU-22): the release notes and the GarageBand guide say where
  the window explains a file refused in Downloads or on the Desktop. Its
  red box asks for a copy in Music, and Technical details give the reason,
  as jrp's 1.2.19 smoke test showed; they had said the red box gave the
  reason. See [GarageBand](docs/use/plugin-hosts.md#garageband).
- Plug-ins (REL-3): the window guide, the host-testing steps and the
  Convolver log example quote a refused file's message for another sample
  rate as 1.2.19 shows it ("filter.cfg cannot be used with this host: its
  sample rate is 44100 Hz, not 48000 Hz"). The window guide's screenshot
  still shows the earlier wording; retaking it joins PLUG-76.

### Fixed

- Plug-in window (ROBUST-22): Auto-Reload While Window Is Open reloads an
  edited `.cfg` or list even when a file it named before has gone, and then
  watches the files it names now. Before, a `.cfg` edited to name another
  IR, with the old IR then removed, was never reloaded, nor were any later
  edits, until Reload was pressed. A file that has gone, with nothing else
  changed, still leaves the playing filter alone, and a reload that fails
  keeps it playing. On Windows, a symbolic link whose file has gone no
  longer counts as there, and on every system a link whose destination
  cannot be read counts as missing rather than as pointed elsewhere. While
  a drive does not answer, the checks left waiting on it are capped (eight
  in all), rather than one more per reload or window opened; once eight
  wait, no window starts a new check, on any drive, until one ends. Found
  by two outside reviews on 13 December 2026. See the
  [plug-in window](docs/use/plugin-window.md).
- Plug-in window (PLUG-100): Recent Filters entries that would read the
  same, such as an installed example's `filter.cfg` and a downloaded copy
  of it, now show as many of their folders as tell them apart
  (`filter.cfg — Convolver/examples/echo`), as a saved list entry's label
  does; other entries still show the file's name and its folder's. Found
  in GarageBand on 1.2.19, where several entries read alike. See
  [the plug-in window](docs/use/plugin-window.md).
- Plug-in state (PLUG-98). Saving now rejects an invalid gain, mix, latency
  or gain mode before writing a state that could not be opened again.
- [Recent Filters](docs/use/plugin-window.md) (PERF-74) skips damaged
  names and limits how much it reads, even if the file contains only blank
  lines or one very long line.
- Plug-ins (DIAG-36) now keep the engine's reason when it rejects a filter
  during preparation. Very large mixes show route counts in the
  [window](docs/use/plugin-window.md) and copied diagnostics, so repeated
  routes can no longer turn a small configuration into megabytes of routing
  text. Each output keeps its own delay and playback information.
- Guides (DOC-93): the 12 December 2026 review of the user guides found
  statements the code contradicts, now corrected. A kept filter that does
  not fit (Mismatch) is silent in bypass and at any Mix on every page
  ([how the plug-ins behave](docs/use/plugins.md)); a configuration list
  with no entry for the host is kept or refused exactly as a single filter
  that does not fit, also when chosen before the host plays
  ([when a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit),
  [Audacity](docs/use/audacity.md)); a preset from the host's preset menu
  replaces the playing filter and plays silence until it fits, so the stereo
  walkthrough's step 5 now chooses files during playback and says what a
  preset does ([check a stereo filter](docs/use/check-a-stereo-filter.md#5-choose-a-filter-that-does-not-fit)).
  Also: the example reverbs under **Try an Example**; Equalizer APO's exact
  sample-rate match and a `.cfg` for a true-stereo IR file, which otherwise
  silences a stereo device ([Equalizer APO](docs/use/equalizer-apo.md#a-true-stereo-ir-on-a-stereo-device));
  two paths, not one, for a mono IR file on both channels, and a delay
  example that is truncated ([configuration](docs/use/configuration.md));
  which dither options float output refuses, and 2.9 dB at 22.05 kHz
  ([output formats](docs/use/command-line-formats.md));
  `--gain-db no-clip` and `auto` described as what they are
  ([your first filter](docs/use/first-filter.md)); the silence of a
  filter with no gain figure ([settings](docs/use/plugin-settings.md#settings));
  the full Gain mode names on the first pages; and stale strings (an output
  count no plug-in reaches, the old Audio section name, a 256-frame default
  latency, `--block-size` with `--tune-fft`, a broken step reference).
- LV2 (LV2-14): after a filter file is refused, the plug-in now tells the
  host which file still plays, without being asked, so a host's file
  chooser goes back to it. In Jalv's window the chooser used to keep
  showing the refused file while the previous filter played on. See
  [LV2 filter files](docs/use/plugin-lv2.md#lv2-filter-files).
- Configuration files (DIAG-35): a `.cfg` whose sample rate has a
  fraction, such as `48000.5 2 2 3`, is refused with a message that the
  sample rate must be a whole number, instead of being read as a
  configuration list whose first entry is the header line. It is told
  apart from a list only when its first line cannot be anything else: a
  number with a fraction, two whole channel counts and a hexadecimal mask,
  followed by a line of delays. See
  [fields and their checks](docs/use/configuration.md#fields-and-their-checks).
- Plug-ins (PLUG-94): the window points to **Try an Example** with no
  filter loaded only when its Choose Filter menu lists the examples, so a
  build without them no longer names a menu item it lacks; copied
  diagnostics, which cannot see the menu, no longer name it. A Try an
  Example list, which never changes inside the plug-in, is no longer
  watched: Reload and Auto-Reload are dimmed while one plays, the window no
  longer says "Reloads when echo.txt changes.", and it no longer checks
  the example's files every second. Found in two external reviews of
  12 December 2026. See
  [Convolver's window](docs/use/plugin-window.md#what-the-window-shows).
- Command line (IO-25): a render could write over a filter that a
  configuration list names after the entry it plays. With a list of a
  48 kHz IR then a 44.1 kHz IR, rendering 48 kHz audio with the output
  named as the 44.1 kHz IR replaced that IR; with the entries the other
  way round it was refused. The output is now refused when it is any file
  a list names, after the chosen entry too: an IR, a configuration, the
  IRs a configuration names, or a nested list. Entries after the chosen one
  may still be missing. Found in an external review of 12 December 2026.
  See [output safety](docs/use/command-line.md#output-safety).
- Plug-ins (DIAG-34): while a chosen filter waits after a start that may
  have been at a host's placeholder rate (Audacity's window copy), Mix's
  note and Bypass's help no longer say that the filter does not suit the
  host, which Status and the message rightly leave unsaid; the log still
  records what that start found.
- Plug-ins (DIAG-34): a configuration list that no entry of suits the host
  now names every rate or channel count its entries play at, in Status
  ("Silent, waiting for 44100 or 96000 Hz: the host runs at 48000 Hz."),
  the window's Host sample rate and channels notes and the message about a
  kept list, rather than only the entry it suggests.
- Plug-ins (DIAG-34): a Status line over its 127 characters now gives up,
  in turn, the Latency note, the pointer to the log and the Gain mode's
  figure before it cuts anything, so a warning such as "The filter plays as
  silence" stays whole.
- Plug-in window (DIAG-34): the Gain mode and Theoretical peak tooltips no
  longer say that Estimated passes test noise through the filter; since
  PLUG-87 it is worked out from how loud noise would come out of it.
- Plug-ins (DIAG-34): Copy Diagnostics now includes what the Windows window
  logs about a file dialog that would not open, and what any window logs
  about Recent Filters, which before were logged under tags it left out.
  See [status](docs/use/plugin-status.md) and
  [reporting a problem](docs/use/report-a-problem.md).
- Gain (GAIN-6) retains more precision when Auto (Estimated) works out
  the chance of a peak very close to the filter's maximum. The static
  bound and Manual gain are unchanged.
- Plug-ins (ROBUST-21): hardening from the external review of 1.2.24.
  - VST3: a host whose last read of the saved state also reports the end
    of the stream no longer loses the filter's name; an infinite parameter
    value is refused, as a value that is not a number already was; running
    out of memory in a call from the host to the plug-in or its Windows
    window fails that call instead of ending the host.
  - VST3 on Windows: typing left in a Gain or Mix box when the window
    closes is dropped, and the closed window's controls are forgotten;
    Choose Filter's dialog and menu no longer have a filter reloaded or the
    window resized underneath them; in high contrast the message's box is
    no longer tinted; an unchanged scale from the host no longer rebuilds
    the window.
  - Audio Unit: input buffers too small for the frames asked for, or
    holding more than one channel, are refused and logged instead of read;
    an input-is-silent flag left over from the host no longer silences
    real input; a restored Latency is reported at once while the unit is
    not initialized; parameters are refused outside the global scope.
  - LV2: an option meant for a port no longer sets the instance's block
    size; saving still succeeds when only the filter file's path could not
    be stored (the filter itself is saved), and the log says so.
  - Audio Unit and VST3 on macOS: typing left in a box when the window
    closes is dropped, as on Windows.
- Files (ROBUST-21): a Wave64 file cut short while it is read (being
  written or replaced) is refused instead of read as shorter; a
  `.vstpreset` whose list of contents overlaps its header is refused as
  damaged.

### For contributors

- Releases (REL-45): the release's loading-responsiveness qualification
  now also requires each timing run to exit as its records say. A run that
  wrote passing records and then crashed, was stopped by a signal or exited
  with an error no longer qualifies the candidate; the job's error and
  summary name the signal or exit code. A run whose exit matches its
  records (1 for failed, 77 for not qualified or reported only) is
  explained by its records alone. Found by an outside review on
  13 December 2026 with a simulated run that aborted after passing records;
  no published release was affected. See
  [responsiveness qualification](docs/develop/releasing.md#responsiveness-qualification).
- CI (CI-104): `scripts/apt_install.sh` runs under the Bash 3.2 that macOS
  supplies, so `tests/apt_install_tests.py` passes there (checked with Bash
  3.2.0 on Linux; on a Mac the tests need GNU `timeout`, and CI runs no
  Bash 3.2). Under `set -u`
  that Bash called an empty array unbound, which stopped the script when it
  was given no apt options, or on its third try, which has no time limit.
  Found by an outside review on 13 December 2026.
- Plug-ins (DIAG-40): `HostStatus::silent` (7) and a
  `host_status_value()` overload that takes the settings, since Silent
  depends on the Gain mode and Mix. The VST3 controller passes each Mix to
  the processor (`show_mix()`, as `show_bypass()` does) and rebuilds the
  Status when Mix moves between 0, in between and 100%, and passes a Mix
  or Bypass the host set before the halves paired when the pairing
  finishes (an outside review found Silent shown while Mix 50% played the
  dry signal), so hosts that show
  the Status without the window see Silent or Active at once; the Audio
  Unit refreshes its Status when Mix crosses 100%, as it already did for a
  Gain mode change. Tests: `status_lines` in
  `native.host`, `window_warnings` in `native.host_report` (Silent at Mix
  100%, Active with an orange box at 50%, Bypassed, a refusal while the
  silent filter is kept, and both Gain modes for a filter with no gain),
  `native.window_model`, `silent_follows_mix` in `vst3.adapter` (fails
  without the controller's Mix refresh), `silent_mix_set_before_pairing`
  (fails without the pairing step), and the Status value counts in the VST3 and Audio
  Unit adapter tests.
- Measurements (PERF-68): a second design for a lone instance's costliest
  callback, doing each spread unit once half its cost is due, lowered long
  reverbs' by 12–18% but left a stereo room correction's unchanged or up to
  17% worse; it is not in the engine, and PERF-68 is parked. See
  [staggered instances](docs/develop/fft-measurements.md#staggered-instances).
- Plug-in tests (DIAG-38): the VST3 adapter test of Audacity 4.0.2's order
  for its window's copy now checks that, while a filter chosen before
  playback waits after the copy's start at 44.1 kHz, the note under Mix and
  Bypass's help say nothing of a mismatch, and that the note says the
  filter does not suit the host once playback at the project's rate
  confirms it. With 1.2.19's rule, which called every kept, unsuited filter
  a mismatch, the test fails with the message jrp saw in Audacity on
  13 December 2026; DIAG-34 (pull request #624, after 1.2.19) had already
  fixed the rule.
- CI (CI-59): under the full CI rules (DOC-32, then CI-90), pull requests
  spent 50 macOS runner-minutes a day on runs cancelled part-way, against
  94 between CI-54 and those rules and 450 before CI-54; 2.8 minutes for
  each merged pull request against 4.3. Counted from every pull request
  run of 21 November to 12 December 2026. See the
  [record](docs/archive/reviews/2026-12-13-ci-59-cancelled-macos-minutes.md).
- Tests (DIAG-39): `window_warnings` in `tests/native/host_report_tests.cpp`
  covers a silent filter's warning tone and symbol, a filter that plays
  staying green, and the message for a Gain mode with no gain, including
  Clip-safe naming Auto (Estimated). The refusal tests now expect the
  cause in the window, none once the host has changed, and both mono-track
  remedies; `filter_file_tests.cpp` checks a stereo `.cfg` on a mono track.
- Win32 window and drawing resources live in a separate header (PLUG-95).
- Tests (TEST-1). Check the problem, playback, cause and remedy in the
  corresponding fields of the plug-in report. Check the CLI verdict,
  exit status and output stream together. Exercise the comparison limit
  and combined gain, polarity and tail errors. Reject non-finite samples
  on either side of audio comparisons and detect unwritten plug-in output.
  The latency, FFT and fault tests share their repeated setup.
- The adapters share the log queue directly. Activation failures take one
  path, and the save tests use the same filter snapshot as the plug-ins.
  State sizing counts the filter or list separately from the space reserved
  for the name and settings. Existing state versions read and write as before.
- The macOS window's gap under Mix (PLUG-77): 12 pt after Mix while its
  note is hidden and 4 pt above the note when shown. jrp closed it on
  screenshots of 1.2.19 in REAPER (a crossover, note shown) and GarageBand
  (stereo, note hidden), 13 December 2026
  ([record](docs/archive/reviews/2026-12-13-mac-todo-session.md)).
- Tests (GAIN-6): `native.engine` checks one tap's saddle-point exponent
  for Auto (Estimated) gain against high-precision references where every
  term of the closed form matters (t = 0.1 to 30), and checks the series
  used below t = 0.01 directly, so a wrong or missing series term now
  fails. The earlier check used only values where the changed terms
  vanish. The gain calculation is unchanged.
- The [inspection CLI](docs/use/command-line-checks.md) (DIAG-37)
  writes each JSON field with its value and shares one loop for arrays
  of objects. A single flag now tracks commas at every nesting depth.
- The installed engine header leaves the prechecked planar path and
  instance scheduling to the private host interface (API-1).
- Tests (ROBUST-1): a sixth libFuzzer harness, `fuzz_host_transitions`,
  drives filter changes and the controls around them in any order through
  the layer every plug-in format shares: filters built from the input
  loaded and published while audio plays, restores of the filter that
  plays, callbacks of 1 frame to the block with any input, resets, bypass,
  Gain, Mix, Gain mode, mutes and collections, at every Latency. Every
  callback must succeed, every output sample be finite, and the output be
  exactly silent from a reset until input arrives. Its seeds replay on
  every compiler (`fuzz.replay.host_transitions`), CI's campaigns run it
  with the other five, and inputs it finds go in
  `tests/fuzz/regressions/host_transitions/`. See
  [the fuzz guide](tests/fuzz/README.md).
- Tests (ROBUST-1): `native.transition_stress` loads filters of 1 tap to
  5 s repeatedly from a control thread while an audio thread plays at 64
  and 512 frames under an allocation guard, changing bypass, Gain, Mix and
  Gain mode and resetting; every output must be finite and within the
  filters' bound, and each block size's callback times are reported. See
  [native production tests](docs/develop/testing.md#native-production-tests).
- Evidence (ROBUST-1), 12 December 2026, a 4-CPU Linux cloud machine: a
  30-minute campaign of `fuzz_host_transitions` ran 140,971 inputs from
  the four seeds (coverage 5200 to 6101) and the other five targets ran
  600 seconds each (169 thousand to 5.0 million inputs), with no failure.
  `convolver_transition_stress --seconds 30 --seed 7` in a Release build
  made about 4,700 loads at each block size with none refused; callbacks
  took a median 1.2 µs, 99.9th percentile 35 µs at 64 frames and 7.6 and
  236 µs at 512, and the worst at each size 5.7 and 6.8 ms. The worst are
  of the order of the longest callbacks already measured on these machines
  for long filters at full history (8 to 12 ms for 30 seconds,
  [subnormal numbers](docs/develop/architecture.md#subnormal-numbers)),
  which the test reports but does not judge; HOST-17 part 1 judges them.
- Load timing (PERF-16): `HostFilter::load_times()` times each stage of a
  load on the calling thread, never on the audio path. The load-timing
  tests print the plug-in's stages under each load with the rest of the
  hold (reading, decoding, logging), name them when a hold is over its
  limit, and report when the new filter is heard in full (preparation and
  the crossfade); the JSON records keep both. On a 4-core Linux machine the
  30 s filter's `setState` held the thread 126.5 ms, half of it the gain
  figures. See [load timing](docs/develop/load-timing.md).
- Tests (HOST-17): `native.journeys` plays a boosting room-correction
  filter (12 dB at 60 Hz on the left, 9 dB at 3 kHz on the right, 16,384
  taps, read from a WAV as a window reads it) with its worst full-scale
  input, the signs of its taps time-reversed. At the Manual gain the window
  recommends (−13.7 dB), with Mix at half and in Clip-safe the output stays
  within full scale up to float rounding (1e-5), and 0.1 dB above the
  recommendation it clips, so the advice is safe and no lower than it needs
  to be; a full-scale 60 Hz sine peaks at −1.7 dB at that gain. No defect
  was found. See
  [native production tests](docs/develop/testing.md#native-production-tests).
- CI (HOST-17): a VST3 workflow run started by hand with `small_blocks`
  also times a full-history 30 s filter at 64 and 128 frames on macOS
  (`--small-blocks --warm`), as evidence rather than a gate; its records
  join the job's load-timing artifact. See
  [load timing](docs/develop/load-timing.md).
- Tests (HOST-17): when a load-timing phase has a callback over half its
  period, its reason also names the longest call: its place in the phase,
  its time and CPU time, and the callback a reset ran in. The first macOS
  run found a reset at 64 frames taking 2.03 ms of a 1.33 ms period; the
  second placed that slow call 163 callbacks after the reset, and the
  runner's slow calls do not recur where Convolver's costliest callbacks
  are (0.23 ms at 64 frames on Linux), so they are the virtual machine's.
  See
  [load timing](docs/develop/load-timing.md).
- Host testing (LV2-4): Jalv 1.6.8, 1.8.2 and 1.10.0, Carla 2.5.8 without
  its window, PipeWire 1.6.11's `filter-chain` and Jalv through `pw-jack`
  were tried on JACK's dummy driver on 12 December 2026; the results are in
  the [host matrix](docs/develop/host-testing.md#jalv-and-carla). HOST-20
  to HOST-22 file a JACK client, a PipeWire device and ALSA, for users
  whom Jalv and `filter-chain` do not serve.
- Build (PLUG-94): `check` and `convolver_vst3_suite` depend on
  `convolver_try_examples`, which `release.stage` installs as
  `examples/try`; on Linux no bundle copy built it first, so a build of
  only those targets could fail to install.
- Tests (PLUG-94): `native.window_model` checks the note with and without
  examples and that a bundled example is followed as no file; the
  `vst3.editor` tests check that an example has no Reload or watch note.
- Tests (LV2-13): for the three LV2 tests that failed in a sanitizer build
  on macOS (an external review of 12 December 2026; Linux, where CI runs
  them, passes). Under AddressSanitizer on macOS a library unloaded and
  loaded again fails, as a trivial library does too, so the LV2 test host
  keeps the plug-in's library loaded in those builds; and that sanitizer
  interposes `operator new` for every library, so `lv2.lifecycle` cannot
  count or refuse the plug-in's allocations there: it runs its sequences
  without the audio-thread checks and the out-of-memory restores, saying
  so. Other builds are unchanged. jrp ran them on macOS on 12 December
  2026, with sanitizers and in Release
  ([record](docs/archive/reviews/2026-12-12-pr624-mac-checks.md)). See
  [plug-in lifecycle tests](docs/develop/plugin-testing.md).
- API (IO-25): `load_configuration()`'s `source_paths` now names every
  file the filter names, those of a list's entries after the chosen one
  included, read without decoding; an entry that cannot be read is passed
  over, and one that is not an ordinary file (a pipe or a device) is named
  but not opened, so it cannot hold up the render. `native.cli` renders over each such file and checks it is
  untouched, and `native.io` checks the list of sources.
- Tests (DIAG-34): `native.host_report` checks a placeholder start's notes
  and a list at two rates; `native.host` checks a long Status line; the
  diagnostics test checks the windows' shared lines; `native.journeys`
  expects both of a list's rates. Found in an external review of
  12 December 2026.
- Tests (DIAG-33): `native.host_report` checks the cause in the box and
  the ways the names are told apart. jrp checked it in GarageBand 10.4.15
  on 12 December 2026
  ([record](docs/archive/reviews/2026-12-12-pr624-mac-checks.md)).
- Edges plan (DOC-87): a [by task](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#by-task-what-convolver-offers-and-what-comes-next)
  section says what each kind of user gets now and next, with jrp's
  summary of the 0.22.87 comparisons with ReaVerb and mcfx; the
  [ranked edges](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build)
  follow jrp's order of 12 December 2026, in the plan and in TODO's order
  after 1.0, and EDGE-19 (import IR collections without writing a
  configuration) is a new item. jrp's study of BruteFIR's users, the same
  day, adds a section of its evidence, re-ranks the edges with filter banks
  (EDGE-4, VST3-2) first, adds EDGE-20 to EDGE-24 (an Outputs panel,
  control from other applications, combining filters offline, a
  processing-load display, volume-dependent correction) and records the
  BruteFIR features he declined.
- Releases (REL-44): the release's macOS CI job qualifies loading
  responsiveness. A manual candidate run on a `vX.Y.Z` tag runs the new
  `responsiveness` job, which builds the candidate's own source with its
  recorded SDKs and runs all 24 cold and warm VST3 and Audio Unit timing
  cases on a hosted Mac. It enforces every entry's verdict, so a skipped,
  failed or unqualified timing test is never a pass, and it writes the
  release notes' sentence. "Draft preview release" takes that sentence, and
  needs a named reference machine's result only when the job, in any
  attempt of the run, did not qualify the candidate. The limits are
  unchanged. See
  [responsiveness qualification](docs/develop/releasing.md#responsiveness-qualification).
- Build guide (DOC-86): the dependency policy now says that a release is a
  tag upstream publishes as stable, never a branch head, an untagged commit
  or a beta; lists PFFFT, its 1.3.2 lower bound and where its version is
  recorded; names what is not taken from a newest release, and why (Ooura's
  copy, pinned actions and hooks, benchmark kits, `historical/`); and says
  that a published release's `Convolver-source.tar.gz` manifest is the
  lasting record of what it was built from. Configuration downloads PFFFT
  in a fresh PFFFT build, which the build guide's summary had denied. The
  FFT pages now say that PFFFT `237ffa283b17` is the commit the November
  review and Mac trial read, not what a build uses. See
  [supporting libraries](docs/develop/build.md#supporting-libraries).
- Robustness (ROBUST-21): the locks and caches a host's thread may still
  use while the process exits are never destroyed (`portable/immortal.hpp`);
  the reclaimer's close waits, outside Windows, for a processor that is
  ending its thread;
  frame counts a 32-bit build cannot hold saturate instead of wrapping, so
  the decoded-sample limit still refuses the file; LV2's message walk sums
  sizes in 64 bits, its file request is built in the instance rather than
  on the audio thread's stack, and it never throws from `instantiate()`;
  the LV2 description lists `state:mapPath` and `state:freePath` and no
  longer marks Gain mode expensive. A `.vstpreset`'s version and a list
  naming more entries than it holds are read as the VST3 SDK reads them
  (not checked; the list ends at its last whole entry). Tests in
  `native.presets`, `native.io` and `vst3.adapter` fail without these
  fixes.
- Plug-ins (PLUG-10, Codex reviews of 12 December 2026, before any release
  had the meters): only the audio thread writes the meters, inside a
  sequence lock, and `reset_meters()` asks it to start them afresh, so a
  Reset Peaks during playback can no longer leave readings that contradict
  themselves; `native.host` `meters_reset_while_playing` resets and reads
  against a playing thread (17,047 of 3.9 million readings contradicted
  themselves before the change, none after). The LV2 meter ports
  `output_peak` and `overs` are `lv2:connectionOptional`, as LV2 requires
  of ports added under existing URIs. The Audio Unit's window asks again
  for a Reset Peaks refused while a load holds the unit; on Windows the
  meter rows' screen-reader name no longer hides their text.
  `HostMeters::loudest()`, `total_overs()`, `overs_words()` and
  `loudest_words()` give the window and Copy Diagnostics one calculation.
- Host testing (HOST-19): the release smoke test (`scripts/mac_smoke.sh`)
  installs every package for the account only (`installer -target
  CurrentUserHomeDirectory`, and **Install for me only** in part C), so the
  installers no longer need a password. Before parts B and H it looks in
  `/Library` as well as `~/Library`. Copies for all users are listed, then
  removed with the uninstaller installed with them: the one step that runs
  `sudo`, asking once with a prompt that says what the password is for.
  The account's own plug-ins in `~/Library` are parked; at the end each
  one newer than the session's, or of unknown version, goes back in its
  place, and an older one (such as a candidate an earlier run left) stays
  parked. Asked for by jrp after the
  1.2.19 smoke test, 12 December 2026. See
  [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release).
- CI (CI-103): a scheduled overnight run tests nothing when `main` has had
  no commit since the previous night that saw one through (decided there
  was nothing to test, or ran every workflow to the end on it), even while
  an incident is open; a night cancelled or unable to start its workflows
  does not count. A night started by hand follows the earlier rules, so it
  retests a failed commit while its incident is open. A workflow that failed
  only outside the project (cancelled by a GitHub error, its runner lost,
  or failed in GitHub's own step or another party's action) has no verdict:
  its failed jobs are started again, twice at most, the incident lists each
  attempt, and if it still has none the next night tests the commit again.
  A failed project step or a job's time limit is a verdict and is not
  started again. Each incident report names the overnight run it
  reports, and the watchdog counts only that as a report, so an unrelated
  edit to an incident no longer hides a failed night; nor do the quiet
  nights after it, which the watchdog now looks past. The
  watchdog's morning check stops at once when `main` has had no commit
  since the previous morning's and the newest night, on that commit,
  finished with nothing to test; a push to `main` still runs it. See
  [overnight full CI](docs/develop/ci.md#overnight-full-ci).
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.2.19, its LV2 and Audio Unit state included, which match 1.2.7's byte
  for byte, their records apart, and a REAPER project jrp saved with the
  published 1.2.7 in the 1.2.19 smoke test, which `vst3.upgrade` restores
  and compares with 1.2.7's own render
  ([files from released builds](tests/upgrade/README.md)).
- TODO (DOC-84): jrp's spring-clean of 12 December 2026. Twenty long open
  items are cut back to what remains, why and when they are done, with
  their earlier text
  [archived](docs/archive/todo/2026-12-12-open-item-history.md);
  PLUG-83 merges into PLUG-88, its last open follow-up; PLUG-11, HOST-6,
  PERF-18, PERF-19 and CI-32 are closed; DIAG-33 and CI-59 move to Ready;
  the finished order step and the 22 done lines of 8 to 11 December
  [move to the archive](docs/archive/todo/2026-12-12-done-items.md).
- Releases (REL-3): 1.2.19 was published on 12 December 2026. The README,
  the status page, TODO and the signing guide name it; the status page keeps
  its results, and 1.2.7's moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
- CI (CI-99): the workflows install Ubuntu packages through
  `scripts/apt_install.sh`, which fetches them first and gives the
  runner's first mirror four minutes for the index and four for the
  packages before dropping it and trying the
  next; the third try has no limit of its own. On 8 December 2026 an Ardour
  job had spent 27 min 53 s fetching 80.9 MB from one slow mirror. See
  [dependency caches](docs/develop/ci.md#action-versions-and-dependency-caches).
- CI (CI-98): an overnight workflow runs every building workflow in full on
  `main` at 03:17 UTC after code or tests changed there. A failure opens, or
  adds to, an issue assigned to jrp with the failed jobs, their artifacts,
  the last commit that passed in full and the commits since; the next full
  pass closes it. A watchdog, each morning and on every push to `main`,
  opens an issue when the night did not start or finish. While an incident
  is open, investigate it before merging unrelated work. See
  [overnight full CI](docs/develop/ci.md#overnight-full-ci).
- CI (CI-97): the publication workflow's dry run on a draft pull request
  now runs the four Linux clean machines alone, and marking the pull
  request ready runs all nine, as a release does. From 7 to 11 December
  2026 the dry run ran 33 times on pull requests, drafts included, and
  spent 76 macOS and 125 Windows runner-minutes. See
  [publishing](docs/develop/releasing.md#publishing-an-unsigned-preview).
- CI (CI-96): a later run that carries an earlier result forward now
  compares the first-use commands of `README.md`, the first-use example and
  `docs/use/first-filter.md` with their text at the commits whose results
  stand, instead of counting any change to those pages as code. Two merges
  of prose in `README.md` (#590 and #599, 8 and 10 December 2026) each
  reran every workflow on `main`, about 90 macOS runner-minutes; with the
  comparison both would have run Lint alone, apart from a workflow whose
  last run had failed. A page whose commands differ, or cannot be read from
  GitHub, still runs everything. See
  [drafts and later pushes](docs/develop/ci.md#drafts-and-later-pushes).
- CI (CI-102): only runs on `main` save the compiler cache, and each job
  first drops every object it neither compiled nor reused. Tag and branch
  runs still restore `main`'s cache. Their saves could only be read by the
  same tag or branch, yet counted against the repository's 10 GB of caches:
  on 12 December manual runs on two branches pushed out the macOS VST3 cache
  `main` had saved 25 minutes earlier. A full `main` run saved about 4.5 GB,
  mostly older objects kept up to each cache's size limit; one cold Audio
  Unit build writes 48 MB of its 2 GB. See
  [compiler cache](docs/develop/ci.md#compiler-cache).
- CI (CI-100), a trial, open until it is measured: the native workflow's Linux Clang Debug job runs as
  two parts side by side, `fftw` and `backends`, with every test, flag,
  sanitizer, analysis and comparison as before. The one job finished last
  in all 24 passed pull request runs from 7 to 11 December 2026 that ran
  Linux jobs alone, at a median 10.8 minutes; by its steps' times the parts
  take about 5 and 6.5. See
  [which configurations run which tests](docs/develop/ci.md#which-configurations-run-which-tests).
- Load timing (PERF-69): the macOS load-timing tests qualify on CI. In the
  runs jrp examined (11 December 2026) none had: the audio thread, an
  ordinary thread, woke tens of milliseconds after each callback was due on
  the hosted Macs, so every baseline was late. On macOS it now runs as a host's audio thread does,
  with the time-constraint policy for the callback's period; the limits are
  unchanged. Each timing test first runs a bare scheduler probe, empty
  callbacks with no plug-in for each way the thread can wait, and
  `convolver_scheduler_probe` runs it alone. A qualification summary lists
  the entries passed, failed, not qualified and reported only, and warns,
  on GitHub Actions also on the run's page and in the job's summary, when
  an entry could not be qualified. See
  [the audio thread's scheduling](docs/develop/load-timing.md#the-audio-threads-scheduling).
- Releases (REL-3): 1.2.19's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates, is in
  `packaging/evidence/1.2.19.json` and its
  [record](docs/archive/reviews/2026-12-12-release-evidence-1.2.19.md).
  The smoke test's G3 prompt sends the tester to Technical details for the
  sentence about the Downloads folder, and its I3 prompt quotes the
  window's refusal of a file for another sample rate as it now reads;
  `tests/mac_smoke_tests.py` pins both texts to the plug-in sources.
- Releases (REL-3): the Mac smoke test saves and reopens a project
  holding the Reservoir example (about 63 MiB of saved state) in REAPER
  (F6) and GarageBand (G4), and G3 asks for the Cause line of the red box,
  where DIAG-33 put the sentence about the Downloads folder.
- Examples (PLUG-45): `examples/try/generate.py` writes the
  examples from fixed seeds into the build folder, which the build copies
  into the VST3 bundle (macOS and Windows) and the Audio Unit and the
  package installs under `examples/try/`; `native.try_examples` checks the
  entry each example plays at every rate for one, two and six channels and
  for mono to stereo, Identity's and Echo's exact taps, and that each whole
  list saves inside the state's 64 MiB limit (Reservoir about 63 MiB,
  Cathedral about 32 MiB, the others within 13 MiB).

## [1.2.19] - 2026-12-12

### Changed

- Plug-ins on macOS (AU-22): GarageBand runs plug-ins in Apple's Audio Unit
  hosting process, whose sandbox never lets them read the Downloads or
  Desktop folder, even a file chosen in the window. A filter, sound file or
  preset refused there now says so and asks for a copy of the filter's
  folder in your Music folder, for example `Music/Convolver`. See
  [GarageBand](docs/use/plugin-hosts.md#garageband).
- Diagnostics (AU-22): a file the system would not let Convolver read now
  gives the system's own reason, such as "Operation not permitted" or
  "Permission denied", at the end of its cause.
- Plug-ins (PLUG-91): when two entries of a configuration list have files
  of the same name, such as each folder's `filter.cfg`, the window's List
  entry and the log name the entry with the folders that tell them apart,
  such as `stereo/filter.cfg` and `crossover/filter.cfg`, not `filter.cfg`
  for both. See [Convolver's window](docs/use/plugin-window.md#what-the-window-shows).
- Plug-ins on macOS (AU-22): the window opens a file chosen in its dialog
  or dropped on it through the file's security scope, which a host that
  runs plug-ins in a sandbox may require; GarageBand's hosting process
  still never reads the Downloads or Desktop folder (above). See [Convolver's window](docs/use/plugin-window.md#what-the-window-shows).
- Guides (DOC-82): the plug-in guide is split by task. [How the plug-ins
  behave](docs/use/plugins.md) keeps the formats, channels, audio and
  older projects and lists the other pages: [loading a
  filter](docs/use/plugin-filters.md), [settings, latency and
  bypass](docs/use/plugin-settings.md), [status and the Convolver
  log](docs/use/plugin-status.md), [notes for particular
  hosts](docs/use/plugin-hosts.md) and [the LV2
  plug-in](docs/use/plugin-lv2.md).
- Guides (DOC-82): the [command-line reference](docs/use/command-line.md)
  keeps rendering, gain, input files, streams and limits; [output formats
  and dither](docs/use/command-line-formats.md), [inspecting and
  comparing files](docs/use/command-line-checks.md) and [FFTW plan
  tuning](docs/use/command-line-fft-tuning.md) have pages of their own.
  On every split page the wording is unchanged apart from its opening
  summary, and each section keeps its heading.

### Fixed

- The tools distinguish an inaccessible destination from a file that
  already exists. A failed write keeps the system error even when
  Convolver removes an incomplete preset. A comparison reports when it
  cannot write its verdict.
- The plug-ins give more detail when saving fails. Copy Diagnostics
  reports a failed copy and distinguishes an unreadable log from an empty
  one. A failed read no longer lets a new entry replace the Recent list.
- Plug-ins on Windows (ROBUST-20): when a host unloaded Convolver's
  library while it still had an instance open, after a filter change, the
  host could be ended at the moment the thread that frees replaced filters
  finished, as Convolver waited for that thread from itself. It no longer
  waits for the thread while the library unloads. A host that unloads the
  library while the thread is still running was never held up: Windows
  keeps the library loaded until the thread is done.

### For contributors

- Host tests (AU-22): the Mac smoke test's GarageBand part chooses a filter
  from a copy in a new folder in Downloads, which Convolver must refuse
  with the Music folder advice while the playing echo carries on, then
  removes that folder. See the
  [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release).
- The Mac smoke test fails if the log has no host evidence or the
  installer cannot put the original plug-ins back.
- Host layer (PLUG-92): a single filter and a configuration list share one
  fit check (`fit()`) in `HostFilter::load()` and `HostFilter::activation()`,
  so the two never decide differently, and a list that does not suit the
  host is refused before its entries are analysed; one dry-signal rule,
  `dry_signal_rule()`, takes the host as optional and keeps what holds
  before the host's settings are known (`dry_signal_before_host()` is
  gone). Nothing a user hears, saves or reads changes. See the
  [implementation map](docs/develop/architecture.md#components-and-source-of-truth).
- Plug-in windows (PLUG-93): the settings' edits (one host edit open at a
  time, the box typed in, a reset, a setting held while a Gain mode plays,
  typed text set or refused) are `SettingEdits` in the shared window model,
  which `native.window_model` now tests on every system; the macOS and
  Windows windows keep only how their controls report a drag, a click or
  typing. The labels both windows write (Copy Diagnostics, Recent Filters
  and the rest) are written once, in `words`. Nothing a user sees changes.
  See [the shared macOS window](docs/develop/architecture.md#the-shared-macos-window).
- Host tests (ROBUST-16): four more `reaper_check.py` runs with the
  published 1.2.7 VST3, under the load of 1.0.0's one silent render
  (`auval` in other processes), passed 8 of 8 with no silent render. That
  makes seven runs since 1.2.7, five of them under that load, so the item
  is closed
  ([record](docs/archive/reviews/2026-12-11-mac-todo-session.md#robust-16-reaper-from-one-command-under-load)).
- Packaging (REL-43): the 1.2.7 installer, opened again on jrp's Mac, named
  the installed plug-ins and tools 1.2.7, so the 0.23.2 shown on
  10 December was a one-off stale read, not the notice's script
  ([record](docs/archive/reviews/2026-12-11-mac-todo-session.md#rel-43-the-installers-notice)).
- Tests (COMPAT-1): the upgrade tests keep a REAPER project jrp saved with
  the published 0.22.87 (the 48 kHz echo at Gain −3.03 dB). `vst3.upgrade`
  takes the Convolver state out of it as REAPER stores it, restores it
  through this build's VST3 plug-in and compares the render with 0.22.87's
  own render of that state; `tests/upgrade/capture_reaper.py` keeps such a
  project, and the release steps now keep the one each smoke test saves with
  the previous release
  ([files from released builds](tests/upgrade/README.md)).
- Lint (CI-93): pre-commit checks the Lua that REAPER and Ardour run with
  Selene 0.33.0. `reaper_check.py`'s ReaScripts moved out of Python strings
  into `scripts/reaper/` (`common.lua` and one file for each stage), which
  the script reads from beside itself and the Mac smoke test downloads with
  it; the scripts it writes for REAPER are unchanged apart from two licence
  comment lines and the fixes Selene asked for: an unused pair of arguments and two names that hid
  others. Selene's crates.io build reads only Lua 5.1's syntax, so the
  REAPER scripts test the play state with `% 2` instead of `& 1`. See
  [lint checks](CONTRIBUTING.md#lint-checks).
- Scripts (CI-93): running `git`, reading GitHub's REST API, writing a
  GitHub Actions step's outputs, a file's SHA-256 and reading a
  `MAJOR.MINOR.PATCH` version each have one home,
  [`scripts/helpers.py`](scripts/helpers.py), tested by
  `tests/helpers_tests.py`; the scripts in `scripts/`, `scripts/release/`
  and `scripts/maintenance/` use it instead of their own copies. A failing
  `git` now says, in every script that runs it through `helpers.py`, which
  command failed and what git gave as the reason, without its hints.
  `host_doctor.py` no longer reads a version with leading zeros
  (`01.2.3`), which no Convolver version has. `reaper_check.py` keeps its
  own copy of `sha256`, since the Mac smoke test downloads that file alone;
  a test now runs it alone. See
  [where a script goes](docs/develop/architecture.md#where-a-script-goes).
- Workflow (DOC-83): a documentation-only pull request still gets only Lint
  CI, but its author first checks that each command or script it adds or
  changes, and each one naming something it renames or removes, still works
  on the branch. See the
  [verification table](docs/develop/workflow.md#verification-for-each-kind-of-change).
  `AGENTS.md` is shorter: its summary of taking on work and its list of
  pages now point to the workflow guide and the reading tables instead of
  repeating them, and keep every rule that applies everywhere.
- Cloud sessions (CI-95): Claude Code cloud sessions now build with the
  newest LLVM release's `clang++`, as CI does, in place of the older Clang
  the Ubuntu image carries, and with the newest CMake from PyPI in place of
  Ubuntu's. The setup hook installs Clang from apt.llvm.org when the
  session's network allows that host. When a step fails, the hook keeps
  what the image has and says so. It records what it installed, and each
  step that failed, in `~/.cache/convolver-setup.txt`, which `AGENTS.md`
  asks agents to read before building. See
  [compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines).
- Tests (ROBUST-20): `vst3.unload` plays a preset, restores another while
  it plays and unloads the bundle without releasing the instance, as a
  host that leaked it would; on Windows it then lets the freeing thread
  finish and waits for the library to unload on it. On the code before the
  fix it ended with exit code 0xc0000409 on Windows x64 and x86 (vst3 run
  48666642615); its first form, which stopped at the unload, passed there
  (run 48661185826), which is how the item's described hang was found not
  to happen with Microsoft's C runtime.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.2.7, its LV2 and Audio Unit state included. They match 1.0.0's byte for
  byte, apart from the records of the release, the new first-use formats
  example, and the crossover example's render in Gain mode Estimated, whose
  figure PLUG-87 changed
  ([files from released builds](tests/upgrade/README.md)).
- CI (CI-94): the pluginval step unpacks with Python's `zipfile` where the
  runner has no `unzip`, as the Windows image of 7 December 2026 has none in
  Git Bash; Linux and macOS still use `unzip`, which keeps the executable
  bit. The VST3 Windows job had failed at that step on PR #600.
- Repository checks (DOC-82): a tool's options may be described on any
  page of its split reference; `TOOL_GUIDES` in
  `scripts/check_repository.py` lists them all.
- Releases (REL-3): 1.2.7 was published on 10 December 2026. The README,
  the status page and TODO name it; the status page keeps its results and
  1.0.0's moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
  The finished EDGE-1 plan moved to
  [archived plans](docs/archive/plans/2026-12-05-edge-1-portable-filter-lists.md).
- Releases (REL-3): 1.2.7's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates, is in
  `packaging/evidence/1.2.7.json` and its
  [record](docs/archive/reviews/2026-12-10-release-evidence-1.2.7.md).
  The smoke test's check for Audio fault in the Convolver log leaves out
  `auval`'s lines, which come from calls it makes on purpose (a new test in
  `tests/mac_smoke_tests.py` covers it), and its GarageBand step chooses
  the installed example, as the guide does. The guides no longer say that
  GarageBand always keeps the Convolver log in its container: with
  GarageBand 10.4.15 on macOS 27.2 it was in the usual file.
- Agent setup (DOC-81): the rules jrp had given agents only in conversation
  now live in the repository: fewer, larger pull requests; listing a pull
  request's jobs by name before calling it green; reporting each CI failure
  when first seen; naming the surviving test before retiring one; commands
  for jrp written for an interactive zsh; user pages that let a capable
  reader skip the basics. The full CI rules in the
  [workflow guide](docs/develop/workflow.md#full-ci-runs) are shorter, a
  `release` skill links Claude Code sessions to the
  [releasing guide](docs/develop/releasing.md), and `AGENTS.md` asks agents
  to search the decisions log rather than read it whole.

## [1.2.7] - 2026-12-10

### Added

- Documentation (IO-2): how to play a filter at a sample rate it was not
  made for: export it again from the design program, or for a reverb
  convert a copy with a resampler and multiply it by the old rate over the
  new one, which keeps its level, then keep the copies together in a
  configuration list. Convolver still never resamples. See
  [a filter for another sample rate](docs/use/configuration.md#a-filter-for-another-sample-rate).
- Examples (EDGE-1): `examples/first-use/formats/` holds one configuration
  list, `formats.txt`, with a filter for each of three formats: the stereo
  example at 48 kHz, the same echoes at 96 kHz, and the crossover example
  for two inputs and six outputs. Its 96 kHz input and expected output, and
  the stereo and crossover examples' own, show which entry plays; packages
  ship it with `first-use-formats.vstpreset`, the whole list as a preset.
  See [configuration lists](docs/use/plugin-filters.md#configuration-lists).
- Plug-ins (EDGE-1): a configuration list is kept whole. Choosing one, or
  loading a project or preset holding one, keeps every entry that some
  sample rate the list names and 1 to 8 inputs and outputs would play, and
  each time the host starts the plug-in it plays the entry for the host's
  rate and channels, with that entry's own Clip-safe and Estimated gain. So
  a project switched between 44.1, 48 and 96 kHz, or given other channels,
  plays the matching filter without choosing the list again, also when
  reopened on a computer without the list's files. The Convolver log and
  the window's List entry line say which entry plays. See
  [configuration lists](docs/use/plugin-filters.md#configuration-lists).

### Changed

- Plug-ins and command line (PERF-8): Apple's FFT and the built-in Ooura
  FFT hand their spectra straight to the convolution engine in the layout
  it uses, instead of rearranging them twice on every transform. Output is
  bit-identical. On a GitHub macOS runner the Mac plug-ins' engine took
  about 4.5% less time per frame (7.4% with the other audio path change in
  this release, PERF-7); Linux and Windows plug-ins, which use PFFFT, are
  unchanged.
- Plug-ins (PERF-7): the audio path checks the host's samples once instead
  of twice, keeps them in one buffer for each channel all the way through
  the engine, works out its Gain, Mix and bypass shares once per callback
  when nothing is ramping, and notes which outputs it left silent while
  writing them, so the VST3 and Audio Unit plug-ins no longer read their
  whole output again to tell the host. Output is bit-identical. On a Linux
  machine (FFTW, AVX2), a stereo 65,536-tap filter at 64-frame callbacks
  took about 8% less time per frame, a 4,096-tap one at 256 frames about
  10% less, and a 6-in, 6-out 65,536-tap matrix at 512 frames about 7% less.
- Diagnostics (PERF-7): the "filter failed while processing" fault is gone.
  The engine could only fail on input the plug-in had already checked, so
  it never happened; the other three kinds of Audio fault are unchanged.
- Plug-ins (PERF-50): a filter replaced while audio plays (a new choice or
  a reload) is freed within about 25 ms of its crossfade's end, in every
  format and with the window closed. Before, it stayed allocated
  until the host saved the project or another filter loaded: about 45 MiB
  for a 30-second stereo reverb. Closing the plug-in waits for it only
  when it is the last instance and a filter is being freed at that moment.
- VST3 (ROBUST-19): a problem line that repeats the last line logged under
  another request number, such as the same refusal or the same restored
  failed load, is left out of the Convolver log, as the Audio Unit already
  did, so a host that retries the same preset does not push the useful
  lines out of Copy diagnostics. The line that says what a request loaded
  is no longer logged when it repeats the last line exactly, which needs
  the same request number; a note under a new number is still logged each
  time.
- Gain mode Auto (Estimated) and `--gain-db auto` (PLUG-87): the noise
  estimate is worked out from the filter's taps and spectrum instead of by
  filtering one run of noise, so it takes milliseconds instead of seconds
  (0.17 s for a 30-second true-stereo reverb, which took 1.7 s in stereo
  before) and comes out at the typical peak of many noise runs rather than
  one run's. Audible effect: a filter in Estimated, or rendered with
  `--gain-db auto`, plays at another level than before: reverbs within
  about 0.4 dB, the first-use crossover example 0.02 dB louder, and narrow
  filters, among those measured, from about 1.6 dB quieter (a 5 kHz
  resonance) to 2.3 dB louder
  (a 500 Hz low-pass; a 40 Hz band at 1 kHz 2.2 dB), where the old single
  run happened to peak low or high. Manual and
  Clip-safe are unchanged. See
  [gain and attenuation](docs/use/command-line.md#gain-and-attenuation)
  and [projects from earlier versions](docs/use/plugins.md#projects-from-earlier-versions).
- Plug-ins (PLUG-87): choosing Estimated, or opening a project saved in
  it, plays the filter's own figure at once in every format: no more
  Clip-safe level for a moment while the estimate was found, no wait when
  the host starts the plug-in, and the same render whether or not the
  filter was used before. Status no longer shows "No estimate yet", and
  the log no longer says the estimate is being found. See
  [settings](docs/use/plugin-settings.md#settings).
- Audio Unit (ROBUST-17): a render Convolver refuses while it runs (its
  input not connected or not fetched, missing or too many buffers, more
  frames than the host set up, buffers that do not match the output
  format, or an output bus it does not have) now shows Audio fault, as
  VST3's refused calls do since ROBUST-16, and the Convolver log says how
  often and what the last one held; before, the render failed with Status
  and the log as in a good run.
  See [Status and the Convolver log](docs/use/plugin-status.md).
- Audio Unit and LV2 (ROBUST-17): the Convolver log says, with how often,
  when the host sent audio while the plug-in was not running (the Audio
  Unit refuses it; LV2 plays silence), at the next start or stop, save or
  load. See
  [a plug-in plays silence](docs/use/troubleshooting.md#a-plug-in-plays-silence).
- Plug-ins (EDGE-1): the window's Auto-Reload tooltip names lists as well
  as `.cfg` files, and the guides say that a reloaded list is kept whole:
  an edit to an entry that is not playing is saved with the project, and
  the entry that plays, unchanged, plays on without a break. See
  [the window](docs/use/plugin-window.md#what-the-window-shows).
- Plug-ins (DIAG-31): Clip-safe now says when it plays a filter far quieter
  than music needs, as it does a long reverb. The note under the window's
  Gain row reads "Plays far quieter than music needs: try Auto (Estimated).", or
  gives Estimated's figure once it is known; the log line for choosing
  Clip-safe adds the same advice; and the Theoretical peak note in Clip-safe
  says the bound is rarely reached by music. Nothing that plays changes. A
  user who chose Clip-safe to tame occasional overloads on a 7 s cathedral
  reverb heard silence: its bound of +37.9 dB turned the reverb down by
  37.9 dB, about 35 dB below Estimated, and only the figure in the Gain box
  hinted why. See [settings](docs/use/plugin-settings.md#settings).
- Plug-ins (PLUG-84): every plug-in keeps a well-formed project or preset
  the host restores, whatever the host's sample rate and channels, and
  VST3 and the Audio Unit check it each time the host starts the plug-in.
  Before, VST3 and the Audio Unit refused one that arrived after audio had
  played, and LV2 refused it at once. So a project reopened at another
  rate, or a preset from the host's own menu, is kept and saved, shows
  Mismatch (Load failed on LV2's `status` port) and plays when the host's
  settings suit it; saving an LV2 session opened at another rate no longer
  loses its filter. An LV2 session's embedded filter for another rate
  first gives way to its saved file, whose configuration list may have an
  entry for the new rate. Damaged, unreadable or newer state, and a filter
  with more channels than the plug-in takes, are still refused at once, and
  so is a file chosen in Convolver's window (or given to LV2 through
  `patch:Set`) that does not suit the host while it plays another filter.
  See [when a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit).
- Plug-ins (PLUG-84): Mismatch, a kept filter that does not suit the host,
  now plays silence at any Mix and with Convolver's own bypass on, as Load
  failed does. Before, Mix's dry share and bypass passed the input where
  the host and the filter each had as many inputs as outputs. Status reads
  `Silent, waiting for …`, or `Silent, bypass too, waiting for …` while
  bypassed; the host's own effect bypass still passes the track. See
  [bypass](docs/use/plugin-settings.md#bypass).
- Plug-ins (EDGE-1): when no entry of a list suits the host, the list is
  kept, plays silence and shows Mismatch, as a single filter that does not
  suit is kept; the message lists the entries and says which rate or
  channels would play one. Before, such a list was refused when chosen, and
  a list chosen before the host had played was refused with "Play audio
  once…" and read again once the window saw the host playing (PLUG-40);
  both are gone, as the entry is now chosen at each start. A plug-in now
  reads the whole list when it is chosen, so a list is refused if any
  `.cfg` or IR file it names is missing or unreadable, even one after the
  entry the host plays (before, a plug-in stopped at that entry, as the
  command line still does), and if an entry some host would play has a
  missing or unreadable IR file; the IRs named by a `.cfg` no host would
  play (after one for the same rate and channels) still need not be
  there. A list keeping more than 256 entries,
  or none with 1 to 8 channels, is refused, saying why.
- Plug-in state (EDGE-1): a project or preset holding a list of two or
  more entries is saved as state version 6, which Convolver 1.0 and earlier
  refuse as saved by a newer version; a list keeping one entry is saved as
  that filter, as before. `convolver-preset` converts a `.vstpreset` holding
  a list to an `.aupreset`, and refuses to make an LV2 preset from it. See
  [plug-in presets](docs/use/presets.md).
- Fewer dropouts with many plug-in instances at small buffers (PERF-55):
  instances playing at the same time now spread their costliest callbacks
  apart instead of all having them on the same callback. With eight to 32
  instances on one host thread at 64-frame buffers, the slowest 1% of
  callbacks took 35–53% less time on a Linux machine, and 37% less at 128
  frames. An instance started while no other is playing plays exactly as
  before, and exactly as the command line does; one started beside others,
  or given a new Latency while playing, differs from it only by float
  rounding, far below anything audible (a few times 1e-7 of the peak).
- Less memory and quicker loading for a mono filter played on each channel
  (PERF-35): the filter is prepared once and shared by every channel
  instead of once per channel, with the same output bit for bit. A 30 s
  mono reverb on a 7.1 track prepared in about half the time, held 43% less
  memory and cost 16% less CPU on a Linux machine; on a stereo track it
  prepared in 30% less time and a quarter less memory. Each channel still
  keeps its own input history, as large as the filter, so totals fall by
  less than the channel count. Any configuration
  whose paths use the same filter shares it the same way.
- VST3 (ROBUST-16): a call that does not match the host's setup (more
  frames than its largest block, or other channels than it arranged) now
  shows Audio fault, as it does in the Audio Unit, and the log says how
  often and what the last such call held; before, the call was refused and
  Status and the log stayed as in a good run. See
  [Status and the Convolver log](docs/use/plugin-status.md).
- VST3 (ROBUST-16): the Convolver log says, with how often, when the host
  sent audio while the plug-in was not running, or gave it no input or
  nowhere to write its output, which played no filter and left Status
  unchanged. The first of each is logged at the next save, or within ten
  seconds while the window is open, and later ones every few minutes at
  most and when the host starts or stops the plug-in. See
  [a plug-in plays silence](docs/use/troubleshooting.md#a-plug-in-plays-silence).
- Plug-in performance (PERF-67): keep the cached report on repeated Manual
  gain-mode updates, and read fewer VST3 automation queues during audio
  processing. Mac plug-in windows reuse unchanged Audio rows. Windows
  VST3 windows reuse their drawing pens and brushes when painting.
- Documentation (REL-1): the README's download links and status now point
  to the published
  [1.0.0](https://github.com/jrp2014/convolver/releases/tag/v1.0.0) and its
  Mac smoke test.
- Installation guide (DOC-76): find the Windows VST3 plug-in, command-line
  tools, examples and guides for each host and Windows architecture. See
  [Windows installation locations](docs/use/install.md#where-the-windows-installer-puts-the-files).

### Removed

- Library (PLUG-87): `estimate_attenuation()` takes only the
  configuration; its `seed` and `lengths` arguments are gone with the
  noise run.

### Fixed

- VST3 (ROBUST-18): a host that calls `setProcessing(true)` on another
  thread while audio plays could reset the filter in the middle of a block,
  from two threads at once. It now asks for the reset, and the next block
  carries it out before it plays, as the Audio Unit's `Reset` does.
- VST3 (ROBUST-18): a host that terminates the plug-in without stopping it
  first, then sends one more block, no longer crashes it; initializing it
  again gives stereo buses, not the layout it had before.
- VST3 (ROBUST-18): in a host that keeps parameters as 32-bit floats (such
  as Ardour), Status showed a generic word such as "Audio fault" instead of
  its full explanation, because the value read back did not equal the one
  sent. Status values are now compared by the state they name.
- LV2 (ROBUST-18): a damaged message from the host (an object too short to
  hold its header, a path that runs past its message or a property of the
  wrong size) could read past the end of the message. It is now ignored,
  and the filter that plays stays.
- Audio Unit (ROBUST-18): a preset or project restored off the main thread
  told its property listeners on that thread; they are now told on the
  main thread, as the unit's other notices are.
- Windows window (ROBUST-18): a window the host destroyed without asking
  the plug-in first (some hosts close the parent window directly) left its
  tooltip window behind.
- macOS window (ROBUST-18): closing the window during a slider drag now
  ends the drag, so the host's undo history gets a whole change.
- Plug-ins (ROBUST-18): a list that names more than ten filters, none of
  which a plug-in can play, now names ten of them and counts the rest,
  instead of every one (up to 4096) in one message.
- VST3 (CI-87): a host call such as starting the plug-in could return
  before its line was in the Convolver log, when Estimated's background
  search, finishing at that moment, took the line to write it on its own
  thread. Each call now returns only once its lines are written, and the
  search writes only a line of its own. See
  [status and the Convolver log](docs/use/plugin-status.md).
- README (DOC-78): the download table gives macOS 15 or later for the
  linked 1.0.0, rather than macOS 14. See [the README](README.md).
- Audio output (ROBUST-15): a speaker map refused by libsndfile leaves an
  existing destination intact and a new destination absent.

### For contributors

- Host testing (HOST-15): the Mac smoke test of a release is one guided
  script in the repository, [`scripts/mac_smoke.sh`](scripts/mac_smoke.sh),
  run once per release with the candidate run's ID; it takes the previous
  release from GitHub, so it no longer needs a new copy for each release.
  It replaces the per-release smoke scripts and the 0.18 live-session
  helper kept outside the repository, and covers the four installer host
  results a release needs, the previous release's project reopened, a
  configuration list following 48 and 96 kHz and a six-channel track
  (EDGE-1), three REAPER runs from one command, the first while `auval`
  runs in another process (ROBUST-16's load), and last Mismatch and a
  refused file. It starts an empty
  Convolver log, keeps it with the results and checks it for Audio fault.
  `tests/mac_smoke_tests.py` checks in pre-commit that every example it
  names exists and that the Status and window texts it asks about are
  still the plug-ins' own. See
  [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release).
- Host testing (HOST-15): the host-testing page leads with that smoke test,
  then the steps in each first host, each host's common journey first and
  its corner cases last. The REAPER steps add a list that follows the
  host's format (step 8) and Auto (Estimated); the wrong host rate now comes
  before the refused file, so it shows Mismatch. The Audacity and GarageBand
  steps for a preset at another rate say that the host's preset menu keeps
  it and plays silence (Mismatch, since PLUG-84), and GarageBand's adds a
  file refused in the window. A short section gives the repeat runs for
  ROBUST-16 on their own. The status page's checks left follow the new
  step numbers. See [steps in each first host](docs/develop/host-testing.md#smoke-test-in-each-first-host).
- PERF-8: `RealFft::forward_split(to, scale)` and `inverse_split(re, im)`
  (`portable/fft.hpp`) read and write the engine's split spectra (all real
  parts, then all imaginary parts), bit-identical to `forward()` then the
  kernels' deinterleave and to interleaving into `sum()` then `inverse()`.
  Accelerate serves them from `vDSP_fft_zrip`'s split halves, Ooura
  transforms `time()` in place (the engine refills it before every
  transform); PFFFT and FFTW split their interleaved output
  (`split_spectrum`, `join_spectrum`), and FFTW keeps its plans so saved
  wisdom still matches. `native.fft` checks every backend's split entry
  points bit for bit. The evidence is in
  [Accelerate by default](docs/develop/fft-backends.md#accelerate-by-default-on-macos):
  compare Mac builds with `tests/native/benchmarks/compare_engines.py` in
  one job, as two workload runs on different macOS runners differed by
  far more than the change.
- PERF-7: `detail::process_checked` (`include/convolver/engine.hpp`) runs
  the engine on one buffer for each channel without `Engine::process`'s
  checks; a null input channel, or no input at all, is silence, never
  scanned. `HostProcessor` uses it, so its `try` and `HostFaults::processing_failure`
  are gone, and `HostProcessor::silent_outputs()` gives the outputs the last
  call wrote only zeros to, which the VST3 adapter's `mark_silence` and the
  Audio Unit's `Render` now use. New checks: `native.engine`'s
  `planar_entry` (bit for bit against `Engine::process`, in every oracle
  layout) and the silent outputs in `native.host`'s `unequal_channels`.
- PERF-50: `HostProcessor::Reclaimer` (`portable/host_processor.cpp`) is one
  thread for the loaded library that frees the filters the processors'
  audio threads retire. A publication that leaves a filter to retire wakes
  it, only if audio plays (a filter published while none does is retired
  at the first callback and freed by the next publication or `collect()`,
  as before); it looks every 25 ms until that processor has nothing more
  to retire (publications, less those replaced while pending, equal
  retirements) or its host stops it (`reset()`), and returns when it
  watches none. It takes retired filters under its lock and frees them
  outside it, so a publication, or the destruction of any processor but
  the last, never waits for the freeing (FFTW's planner lock included). The last living processor
  joins it, so no thread outlives the library; at exit or unload it ends
  for good even with processors alive (it lives in static storage and is
  never destroyed, so a processor destroyed later still finds it). No
  worker request is involved, so LV2's close cannot wait for one, which
  reverted #424. If the thread cannot start, `collect()` frees them as
  before. New: `HostProcessor::has_retired()`; `native.host`'s
  `retired_filters_freed` checks that a replaced filter is freed without
  `collect()`, also after a reset mid-crossfade, and that closing straight
  after a replacement, with audio stopped, does not wait; `native.host.exit`
  quits with a processor alive and a filter still to free. Cost:
  `lv2.lifecycle`, which loads the plug-in library about 24,000 times and
  starts the thread in about 6,000 of them, took 12.8–13.2 s in a Release
  build on the Linux cloud VM against 11.0–11.6 s without the thread (start
  and join about 40 and 65 µs each). The test's old "about as long as
  before" goal is not met, and needs jrp's acceptance.
- Plug-ins (ROBUST-19): log lines are built by the logging call itself,
  from a string or a callable (`detail::log_text()`, `HostLines`), which
  drops a line that cannot be built because memory ran out. The adapters'
  call sites lose most of their own try blocks (VST3's processor from 23 to
  8, the Audio Unit's three sources from 28 to 19, LV2's from 35 to 25), and
  new code cannot forget the guard. VST3 and the Audio Unit queue lines
  under a leaf lock and write them after the control lock is released; CI-87's ordering
  (a call that returns has its own lines in the file) moved with it.
- Tests (ROBUST-19): `native.host_instance` fails every allocation while
  lines are built and queued, and checks that logging returns, drops the
  line and goes on.
- Plug-ins (PLUG-90): one instance core for VST3 and the Audio Unit,
  `HostInstance` in `portable/host_instance.hpp`. It holds the filter, the
  playing processor, the host settling and the log lines, and takes the
  steps each adapter wrote out by hand: a start and stop, a request
  installed or refused, faults explained, and a new Latency or Gain mode.
  The adapters keep only their SDK's calls, threads and notifications, so a
  fix to one of those steps lands once. LV2, whose configuration is fixed
  and whose host has its own log, shares the log-line builder only. No
  change to sound, saved state or identities. Small changes in order:
  in the Audio Unit's Latency work, faults found while showing a new bypass
  are now logged after the Latency and Gain-mode lines of the same run, not
  before them, and a new Gain mode announces the status change even when
  its line ran out of memory; a failed Audio Unit state save now writes the fault lines
  queued with it; VST3's deactivation records the stop before it drops the
  processor, and publishes latency and tail after a failed start too.
- Tests (PLUG-90): `native.host_instance` drives the core in the order the
  formats call it: a start and stop, an accepted and a refused request, a
  start that cannot build its processor, and faults explained once. Of
  the formats' own suites, only `vst3.adapter`'s log-race test changed: it
  holds the shared queue's writing step (`HostLines::writing_for_tests`)
  instead of the processor's own. A start that fails with an exception
  other than running out of memory has no case here yet.
- Decisions log (DOC-80): the 54 entries that were carried out or wholly
  replaced by 1.0 (the version steps and preview cuts before it, the
  runtime freeze and its lifting, the first preview's scope and gates,
  PLUG-39's step decisions and the order of work leading to 1.0) moved
  unchanged to the [superseded decisions](docs/archive/releases/2026-11-20-superseded-decisions.md#carried-out-or-replaced-by-10),
  and the log says such entries move there. See
  [decisions](docs/project/decisions.md).
- TODO (DOC-80): the 48 items finished from 5 to 8 December 2026 moved
  to the [archive](docs/archive/todo/2026-12-08-done-items.md), and the
  summary and execution priorities describe the work after 1.0. See
  [TODO](TODO.md#execution-priorities).
- Status page (DOC-80): each host check and feature row keeps the
  published 1.0.0's result, or the newest where 1.0.0 did not run a step;
  the older packages' results, the signed Mac candidate runs and the
  earlier responsiveness runs moved unchanged to a
  [dated record](docs/archive/releases/2026-12-08-earlier-host-results.md).
  See [status](docs/project/status.md).
- Guides (DOC-80): the index, the README, the user and developer guides,
  `AGENTS.md` and the scripts index say package and release where they
  still said preview package or spoke of work before 1.0, and the
  releasing guide says the short smoke test stands for releases after 1.0
  until jrp decides otherwise. See
  [production gates](docs/develop/releasing.md#production-gates).
- Plug-ins (ROBUST-18): `PlayingProcessor` now has one reader in every
  format; VST3's `starting_reader` is gone. `HostFilter::load()` refuses a
  list that a saved state could not hold (`storable_host_list()`, the same
  check `encode_host_state()` makes) before reading any entry, so an
  adapter's mistake cannot reach a null filter or an empty list. The Audio
  Unit report decoder bounds each list's count by the smallest size its
  items can take (a fact takes 40 bytes, not 8).
- Tests (ROBUST-18): `vst3.adapter` races `setProcessing(true)` against
  `process()`, terminates an active processor and initializes it again, and
  reads a float-rounded Status value; `lv2.adapter`'s `damaged_messages`
  sends three damaged atom sequences (the old reader failed it under
  AddressSanitizer); `native.filter_file`'s list import refuses four damaged
  lists and caps the "no entry plays" message; `au.adapter`'s
  `restored_state_notices` restores off the main thread. The test of an
  odd IR-file entry played from a list built in memory now checks that such
  a list is refused: decoding refused it already, and `pick_list()` keeps
  its guard.
- Fuzzing (ROBUST-18): a fifth harness, `fuzz_vst3_preset`, reads
  `.vstpreset` files and VST3 controller states (`CVCS`), replayed as
  `fuzz.replay.vst3_preset` on every compiler. Its target brings the host
  code with the preset reader, so pull requests that change `host.cpp`,
  `host_log.cpp`, `host_report.cpp`, `host_processor.cpp`, the figure cache
  or `plugins/identities.json` now run the fuzz workflow too.
- Host layer (PLUG-87): `portable/host_estimator.*`, the figure cache's
  claims, PERF-54's search slots, `HostFilter`'s estimate search
  (`estimate()`, `estimating()`, `find_estimates_later()`,
  `estimate_wanted()`, `estimate_found()`, `take_estimate()`,
  `remember_gains()`), each adapter's estimator, `estimate_ready()` and
  `finish_estimate()` calls, LV2's `EstimatesInPlace`, the offline engine
  (`portable/offline_engine.hpp`, with `Engine`'s private constructor for
  it) and `convolver_estimates_at_once_benchmark` are removed. Every
  accepted filter carries both figures (`filter_gains()`), and
  `change_gain_mode()` only builds the log line.
- Tests (PLUG-87): `native.engine`'s `estimate_against_noise` compares the
  estimate with the median of seven noise runs through the `Engine` for
  direct sound with faint reflections, decaying noise, an 80 Hz low-pass,
  a 40 Hz band at 1 kHz, a 5 kHz resonance, a sharper one, four outputs
  of the resonance and a two-in, two-out matrix (largest difference
  0.96 dB, the sharp resonance; one run alone moves by up to 1.8 dB with
  the seed), and `attenuation` checks that trailing zeros leave the figure
  as it was, that a loud tap with faint echoes peaks near 1, that equal
  taps filling a whole transform still have a figure, and that a long
  linear-phase low-pass keeps its figure from one length to the next.
  Retired with the behaviour they tested: `native.host`'s
  `estimate_searched` and `estimates_limited`, `native.engine`'s
  `offline_blocks` and the offline-engine half of `layouts`, and the
  estimate-search halves of `lv2.adapter`'s `pending_settings_stay_active`
  and `activation_names_estimate`; `native.host_settings`'
  `estimate_keeps_history` and `restore_keeps_history_with_estimate`
  still check that a figure reaches the playing filter in place, with its
  history. `lv2.upgrade` and the Audio Unit's `run_upgrade.py
  --au-render` compare a state saved in Estimated after taking out one
  level, which must be within 1 dB (`harness_tests.py`'s
  `EstimatedLevel`).
- Plug-ins (ROBUST-17): `detail::SkippedCalls` (`portable/host_skipped.hpp`)
  counts calls that played no filter on the audio thread and decides when
  each kind is logged, for all three adapters; VST3's ROBUST-16 counts now
  use it. The Audio Unit's component routes its Render method through
  `Effect::render_entry()` (`EffectLookup` and `EffectFactory`, the
  SDK's `AUBaseLookup` and `AUBaseFactory` otherwise), the only way it sees
  `AUBase::DoRender`'s refusals before `Render` from its first render: a
  render notification reaches the unit only after a render the SDK
  accepted. The bundle's entry point keeps its name.
- Tests (ROBUST-17): `au.adapter`'s `refused_renders_logged` and
  `lv2.adapter`'s `skipped_runs_logged`.
- Plug-in adapters (PLUG-89): VST3's processor reads whether it is active
  from `HostSettling::active()` instead of its own copy; LV2's `closing`
  is folded into `stopping`, and its Latency and Gain mode requests share
  one `WorkerSetting` and one function that asks the worker. The flags
  that stay (LV2's `working` and `fault_report_queued`, the Audio Unit's
  `reset_requested_` and `applied_gain_mode_`) say why in the code, as the
  [PLUG-83 plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-89-outcome)
  records. Nothing users hear or see changes.
- Host layer (PLUG-86): the status, the log's wording and the audio side's
  held fault signal now derive from one precedence, `host_status_value()`.
  `HostFaultReport` carries the status and answers `held()` and `waits()`;
  `HostFilter::load()`, `fail_request()`, `fail_activation()` and the new
  `confirm()` hold the playing processor's fault signal themselves, so the
  VST3 and AU adapters no longer do it after each call. `failure()`,
  `shown_failure()` and `rejection()` stay separate records, for the
  reasons the [PLUG-83 plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-86-outcome)
  gives. LV2-12 asks whether LV2's status port should gain Mismatch.
- Host layer (PLUG-85): `HostFilter::next_request()`, which no adapter
  used, is removed; `HostRequest::number`'s comment gives the reason each
  other count that orders events stays (the publication count,
  `SupersededRequest`, LV2's generation records and VST3's generation and
  stamps), as the [PLUG-83 plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md#plug-85-outcome)
  records.
- Tests (CI-92): `native.engine` may run for 300 s instead of 120 s. After
  PERF-35 it took 76 s in Linux CI's Debug sanitizer build with Ooura and
  timed out once on a slow runner (pull request #582's first run); it
  measures no time, so the longer limit leaves it as strict. Its CTest
  cost is the 76 s it took there.
- Release candidates (CI-88): once every platform is built, a job installs
  each Windows package, x86-64 and 32-bit, on the newest Windows image and
  on Windows Server 2022. The installed plug-in loads, and the VST3 SDK
  validator built for the package's architecture processes audio through
  it, before the uninstaller removes everything. Each case's job summary
  records the image, the Microsoft C++ runtime installed, the files'
  SHA-256 and the result (`clean_machine.py --validator --summary`;
  [releasing](docs/develop/releasing.md#candidates)).
- CI (CI-79): each repeated workflow step has one home. The VST3 workflow
  fetches pluginval, the release and the pre-release, through
  `.github/actions/pluginval`, as the LV2 and Audio Unit workflows did,
  and that action now runs on Windows too. New composite actions hold the
  compiler cache (`compiler-cache`, the one place the ccache action is
  pinned), a failed job's test evidence (`test-evidence`) and fetching the
  SDKs a run's lock file names (`locked-sources`). Links that went through
  `testing.md`'s "Moved sections" anchors point at the pages the sections
  moved to, and that list is gone; dated records in `docs/archive/` keep
  their links, which now open the testing page at its top. The scripts'
  repeated helpers and the REAPER check's Lua are CI-93.
- Tests (HOST-17, its second check): the window's List entry line for a
  configuration list at the choice, after each rate change and after
  reopening without the files, in `native.journeys`
  `list_after_rate_change`, and in `vst3.adapter` `list_window_entry` in
  REAPER's order, with the list's name kept and a reopened project on two
  inputs and six outputs playing the crossover entry.
- Tests (EDGE-1): `native.journeys` `list_reload` checks what Auto-Reload
  watches for a list, that an edit to an entry that does not play is kept
  and saved while the playing entry keeps its history, and that a list
  with a kept entry's IR missing is refused when read. `examples.first_use` runs the list's
  documented renders, each against the `expected.wav` beside its input
  (`--output-channels` is now allowed there), and the package smoke test
  renders the list and compares its shipped preset.
- DIAG-31: `FilterGains::bound_far_above_music`, found with the bound from
  `bound_far_above_music()` (the PLUG-52 test, now shared with the report's
  Theoretical peak note), feeds `gain_note()` and `gain_mode_line()`.
  `vst3.adapter`'s `gain_modes()` adds a filter with a +54.2 dB bound:
  Clip-safe plays the same output as Manual at that gain, so a large cut is
  checked directly, not only a 0 dB one. Measured before the change, with a
  stand-in 7.13 s stereo reverb whose bound is +37.9 dB driven through the
  VST3 processor and controller (0.22.87 on x86-64 and 32-bit x86, and
  1.1.0): Clip-safe matched Manual at −37.9 dB within 3.8e-7 of the peak,
  and a unity impulse played bit-identically in Clip-safe and Manual at 0 dB.
- Host layer (PLUG-84): `HostSettling` follows one rule in VST3 and the
  Audio Unit: `HostBinding` and VST3's memory of audio from an earlier
  start are gone, the configuration is known while started and, stopped,
  while it matches the last start that processed audio, and `check()`
  answers `keep_unless_one_plays` only for a file chosen while the host
  plays. `HostDrySignal::mismatch` gives a kept unsuited filter no dry
  signal, which removed `unplayed_dry()` and the load's `kept_dry` and
  `dry_before`. LV2's `restore()` keeps mismatched state
  (`keep_until_suited`) and logs why; its `patch:Set` keeps
  `refuse_mismatch`. `suits_host()` is the shared suitability check. The
  log's restore sentence is `kept_restored_sentence`. See the
  [adapter contract](docs/develop/plugin-contract.md#loading-and-failure).
- Tests (PLUG-84): the cases that refused a wrong-rate restore now refuse a
  filter with more inputs than the format takes, which every format still
  refuses through the same call, and check that a wrong-rate restore is
  kept, saved and silent: harness `failed-replacement`,
  `failed-replacement-inactive` and `failed-initial-load` (the adapter
  capability `keeps_unsuited_when_nothing_plays()` is gone, as every format
  keeps), `vst3.sync` state X, and the `vst3.adapter`, `au.adapter` and
  `lv2.adapter` status and refusal cases; `lv2.adapter` `path_state` adds
  the embedded copy giving way to a list. The lifecycle model treats VST3
  as the Audio Unit (`Known::rendering`; `Known::played` is gone), keeps
  restored state in every format, and gives a kept unsuited filter no dry
  signal. Retired, with their
  survivors: `au.adapter` `layout_probe_before_restore`'s zero-frame probe
  (no restore depends on what rendered; the probe case before it still
  checks that a JUCE probe does not turn the project's filter into a
  failure, and `au.editor` `chosen_before_rendering`'s zero-frame render
  checks the same rule, `HostSettling::played()`), and Codex's "same bytes accepted at 44.1 kHz" in `vst3.adapter`
  `refused_state_keeps_parameters` (the 9-input refusal keeps the
  parameters through the same `setState` call). LV2's wrong-output
  refusals in `lv2.adapter` `status_and_log` now refuse a 9-input filter
  through the same `restore()` call, which still checks "the previous
  filter keeps playing" and its bypassed wording.
- Host layer (EDGE-1): `HostState::list` holds the entries kept
  (`HostListEntry`: position, kind, label, filter), saved as CNVS version 6
  ([state format](docs/develop/plugin-state-format.md#host-state)).
  `detail::pick_entry()` in `portable/list_selection.hpp` is the one rule
  the import and `HostFilter` share (the loader shares its default
  routings);
  `detail::import_configuration_list()` walks a list twice, reading every
  entry's counts and then decoding only the entries kept. `HostFilter`
  finds every entry's figures at load, keeps each estimate with its entry,
  chooses at `load()` and `activation()`, and adapters call
  `choose_entry()` before `finish_estimate()`. Removed with PLUG-40's
  retry: `HostFailureKind::settings_unknown`, `HostRequest::wider_entry`,
  `take_unsettled_list()`, `list_waits()`, `played_with()`,
  `settings_now_known()`, `shown_failure_message()`, `retaken_list()`,
  VST3's `Processor::unchanged_state()` and the argument of `confirm()`.
  A version 6 entry marked as an IR file must be shaped as one read as it
  is (`detail::read_as_is()`), or the state is refused, and `HostFilter`
  lays out no entry that is not, so damaged state cannot reach a default
  routing (the independent review; `native.state`, `native.filter_file`
  `list_import`, and the fuzz seed `list`). Before the host's settings are
  known, Status and the window name no entry and show no entry's tail,
  gain figure or dry signal (`native.host_report` `kept_list`).
  The resolver's chosen sources now include the IRs of every entry a
  visitor chooses, so a list's watched files leave out IRs of entries it
  never uses. See [configuration lists](docs/develop/plugin-contract.md#configuration-lists).
- Tests (EDGE-1): `native.filter_file` `list_import` (entries kept and
  passed over, nested positions, true stereo for a four-channel IR file,
  each host's entry with its own figures and estimate, a list imported
  again playing on, no usable entry, the 256 cap); `native.state` (a literal
  version 6 fixture, its refusals word by word, streaming, and the exact
  size boundary); `lv2.adapter` `restored_list`; `native.presets` (no LV2
  preset from a list). Retired, with their survivors, as the behaviour
  they pinned is gone: `vst3.adapter` and `au.editor` `list_read_again`
  (a list read again once the host plays) by `list_follows_host` in each,
  which chooses a list before the host plays and checks the entry for each
  start; `native.host_report` `unsettled_list` by `kept_list`; the
  lifecycle model's `settings_unknown` refusal, whose case, a list chosen
  before the host settles, `native.filter_file` `before_host_settles` now
  checks is kept whole; and `native.journeys` `list_after_rate_change`
  now plays each entry at its rate, before and after reopening without
  the files.
- PERF-55: `detail::stagger_schedule` starts an engine's schedule of
  spread blocks part of the way through its largest block, which matches
  having played that much silence first (bit for bit with one path, to
  rounding with several); each `HostProcessor` staggers its engines by its
  place among the processors living when it is built, kept across filter
  replacements, so the first living processor is unshifted. `native.engine`'s
  `staggered_schedule` and `native.host`'s `staggered_instances` check
  both. Checks that compare two instances living at once (`lv2.adapter`,
  `native.journeys`) allow 1e-5. New benchmark: `convolver_instances_benchmark`.
  Measurements:
  [staggered instances](docs/develop/fft-measurements.md#staggered-instances).
  A lone instance's peaks are PERF-68.
- PERF-35: `Engine` keeps each distinct filter's spectra and direct taps
  once, and skips delay lines of zero frames; `detail::disable_filter_sharing`
  builds the unshared engine `native.engine`'s new `shared_filters` and
  `shared_filter_memory` cases compare with. `convolver_callback_benchmark`
  gained `--layout each` and a `prepared_mib` column. The test oracle now
  skips zero-gain routes, which could write past its output. Measurements:
  [one filter shared by several paths](docs/develop/fft-measurements.md#one-filter-shared-by-several-paths).
- FFT guide (DOC-79): the summary now opens with which FFT each kind of
  build uses and the measured findings behind each choice: PFFFT against
  FFTW and Ooura on Linux, PFFFT against Accelerate on Apple silicon, and
  why the Mac keeps Accelerate. It also names the split and interleaved
  copies around each Accelerate transform as a probable, unmeasured part
  of Accelerate's gap (PERF-8). See
  [FFT backends](docs/develop/fft-backends.md).
- FFT measurements (DOC-79): the page's summary opens with the FFT library
  headlines, and each FFT library comparison opens with its result before
  its method. See
  [FFT and engine measurements](docs/develop/fft-measurements.md).
- Plans (PLUG-83): a [plan](docs/project/plans/2026-12-06-plug-83-host-state-review.md)
  that lists every state and transition between the hosts and the plug-in
  adapters, why each exists and which test pins it, a first verdict on
  each, a comparison with open-source convolvers on when they decide that
  an impulse response suits the host, and the follow-up items PLUG-84 to
  PLUG-89 in order beside EDGE-1. No code changes.
- Plug-ins (PLUG-72): `HostFilter` keeps its state as one value: what it
  holds (nothing, a failed first load or an accepted filter), how the last
  start left it (playing, kept unsuited or not started) and whether a
  chosen file awaits validation. Its predicates (`plays_suiting()`,
  `kept_unsuited()`, `waits_for_settings()`, `awaiting()`, `waiting()`,
  `failure_shown()`, `failure()`, `shown_failure()`, `failed()`) read that
  value, and a filter kept unsuited or awaiting validation cannot be
  recorded without a filter. The failure records stay apart from it. No
  change in behaviour: the host and adapter tests pass unchanged.
- Plug-ins (PLUG-71): a new Latency while a processor plays goes through
  one helper in every format, `change_latency()`: it builds the processor
  as an activation does, hands it to the audio side and gives the log line,
  which VST3, the Audio Unit and LV2 each built for themselves. VST3 and
  the Audio Unit also share the tail they publish for the host
  (`published_tail()`) and the steps their windows read a chosen file with
  (`chosen_file_check()`, `read_chosen_request()`) and read a waiting list
  again (`retaken_list()`). VST3 keeps its control lock across the file
  read, where the Audio Unit releases it: unchanged, so a chosen file is
  still checked against the state it is installed into. VST3 now clamps
  the published tail to its 32-bit field as the Audio Unit did; no filter
  the plug-ins accept comes near it. No change in behaviour: the adapter
  tests pass unchanged.
- Plug-ins (LV2-10): the LV2 plug-in hands its processor to `run()`
  through `PlayingProcessor`, as VST3 and the Audio Unit do, in place of
  its own handover (`host`, `retiring`, `handover`). `run()` holds the
  processor it plays until it returns, and tells a newly adopted one by
  `HostProcessor::serial()`, a number no other processor in the process
  has. A host that overlaps `deactivate()` or `cleanup()` with `run()`,
  which LV2 forbids, now has that call waited for before its processor is
  freed. No change in behaviour: the LV2 adapter, lifecycle and harness
  tests pass, and the adapter tests pass under ThreadSanitizer.
- Host tests (ROBUST-16): `scripts/reaper_check.py` records the track's and
  the master's peak meters and the device's block size while REAPER plays,
  and, on reopening, the device, whether Convolver is enabled or offline,
  whether the track or item is muted and the item's source, so that a
  repeat of the silent render after reopening shows whether REAPER played
  anything live. See
  [REAPER from one command](docs/develop/host-testing.md#reaper-from-one-command).
- Tests (ROBUST-16): `vst3.adapter`'s `skipped_blocks_logged` checks that
  refused calls show Audio fault and the other kinds are logged with their
  counts, once each.
- Tests (CI-87): `vst3.adapter`'s `log_written_on_return` holds another
  thread's write of the log at the moment that made `estimate_waits` read an
  empty log on the Windows runner, and fails without the fix in the same
  way. The other cases that read the log once after an action read lines
  written by the action's own call; the one line written on the estimator's
  thread is already waited for (`wait_for`).
- PERF-67: the VST3 restore benchmark can measure silent filters and filters
  that start with a long stretch of silence. The six load and window
  measurements are recorded in [PR #528](https://github.com/jrp2014/convolver/pull/528).
- Status, TODO and the workflow guide (DOC-78): the outstanding host checks
  use the published 1.0.0's files rather than 0.22.87's; a new TODO ID
  counts the open pull requests as well as `main`, after two pairs of pull
  requests took the same ID on 6 December 2026; REL-42 (Windows signing and
  Linux packaging after 1.0) and ROBUST-17 (the Audio Unit and LV2 calls
  that play no filter) are filed. See
  [checks left](docs/project/status.md#checks-left-before-publication)
  and [recording progress in TODO](docs/develop/workflow.md#recording-progress-in-todo).
- CI (CI-90): a pull request is marked ready as soon as its final commit is
  pushed and reviewed, with no limit on how many are in full CI at once.
  Only a pull request needing more than one Mac waits, while a release or
  tag run's macOS jobs are queued. Wait for a push's runs to start before
  marking ready. See [full CI runs](docs/develop/workflow.md#full-ci-runs)
  and [the measurement](docs/archive/reviews/2026-12-06-ci-throughput.md).
- ROBUST-15: share configuration-list selection between loading and inspection,
  bounded reads, command-line entry points, UTF-8 validation, FFT setup caches
  and window facts. The window watches the individual file names in the report.
- The VST3 window reads an ordinary report in one processor control-lock
  acquisition. Both windows use the published latency choices. The Mac
  window takes typed parameter metadata and edit callbacks from each
  adapter. The Windows window reuses its accessibility service and the
  system brush, and positions its controls in one batch (PLUG-81).
- Tests (COMPAT-2): the upgrade tests' guide and the publication steps say
  which releases to capture from 1.0: each formal release, and a preview
  only when it changes the saved state; every folder already kept stays
  ([files from released builds](tests/upgrade/README.md#rules)).
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.0.0, its LV2 and Audio Unit state included; every one matches 0.23.2's
  byte for byte, apart from the records of the release
  ([files from released builds](tests/upgrade/README.md)).
- Tests and builds (CI-80): share the VST3 test host setup, test assertions,
  allocation guards, temporary paths and WAV fixtures. Each build compiles
  the common plug-in harness, lifecycle and load-timing sources once.
  The native and plug-in targets share their compiler warning settings.
- TODO (DOC-77): the order of work after 1.0, with the configuration list
  that follows the host's sample rate and channels (EDGE-1) as its main
  feature. See [order after 1.0](TODO.md#order-after-10).
- CI spends about 5 fewer macOS runner-minutes on each full run, and
  about 2.5 fewer Windows minutes, without dropping a test from every job.
  Measured on `main` (14 runs before the change, 18 after, 29 November to
  8 December 2026): the native macOS job's PFFFT and Ooura steps fell from
  a median 435 s to 97 s, the job itself from 1000 s to 723 s; the removed
  Windows step took a median 157 s. The other macOS jobs changed by less
  than their run-to-run variation
  ([which configurations run which tests](docs/develop/ci.md#which-configurations-run-which-tests)):
  - The native macOS job builds PFFFT and Ooura in Release without
    sanitizers. The Mac ships neither, and native Clang on Linux still runs
    both with ASan and UBSan (PFFFT's SSE code; its NEON code now runs only
    in Release); Accelerate, which the Mac ships, stays Debug
    with sanitizers. Those two builds' tests took 186 and 219 s of the
    job's 15 minutes; in Release the core suite takes about a ninth of the
    processor time.
  - The Audio Unit job runs only `-L au`: its core and CLI suite was the
    VST3 macOS job's (Release, Accelerate, the same `macos-26-arm64`
    image), which keeps it.
  - `native.load_timing_harness` (label `backend-independent`) runs once in
    each native job's full build, no longer in the core-only builds, the
    Audio Unit job or VST3 on macOS and 64-bit Windows (15 to 29 s each on
    a Mac). VST3 for 32-bit Windows and the candidates keep it.
  - The candidates no longer run `versioning`, which builds disposable Git
    repositories; the native jobs and pre-commit run it.
  - The Audio Unit job's Release PFFFT build (about 53 s on a Mac) no
    longer runs on pull requests; pushes to `main`, the weekly run and the
    release tag's dispatch keep it.
  - The native macOS job leaves out the historical extraction tests
    (`regression.*`, about 40 s of processor time), which test only
    `historical/`; native Clang on Linux still runs them under the same
    sanitizers (only a local Mac build now runs the harness's Xcode
    `SDKROOT` setting).
  - The native Windows job no longer builds the core-only package with
    FFTW (150 to 206 s): the full MSVC build tests the package's FFTW
    dependency through vcpkg, and the core-only Ooura build the core-only
    shape.
  - `upgrade.cli`'s CTest `COST` is 20 (it took 3 to 17 s in the runs of
    5 and 6 December 2026, since CI-78 renders each distinct release file
    once), not 77.
- Records (REL-1): the status page and TODO describe the published 1.0.0
  and its [smoke test](docs/archive/reviews/2026-12-06-release-evidence-1.0.0.md#host-smoke-test).
- Branch cleanup (CI-89) warns when deleting a remote branch would leave a
  checked-out local branch unable to pull. The warning names the worktree.
- CI (CI-83): exercise the Win32 VST3 build in Hermann Seib’s x86 VSTHost.
- Releases (REL-1): `packaging/evidence/1.0.0.json` holds 1.0's production
  evidence, recorded in [the 1.0.0 release evidence](docs/archive/reviews/2026-12-06-release-evidence-1.0.0.md),
  and the release policy enables production releases. A full release's
  notes name a check its files ship without in plain words, such as
  "installing over an earlier version" for an upgrade.

## [1.0.0] - 2026-12-06

The [first release](https://github.com/jrp2014/convolver/releases/tag/v1.0.0) after the developer previews, treated as a beta: the guides and packages no longer call Convolver a preview, and the release notes list what its files were not checked with. Its programs are built from the same source code as 0.23.2's, apart from the version number.

### Changed

- Documentation (REL-1): the README and the user guides no longer call
  Convolver a developer preview. Their preview notices are gone, "preview
  package" is now "package", and three headings are renamed, keeping their
  old anchors: [what a package contains](docs/use/install.md#what-a-package-contains),
  [unsigned downloads](docs/use/install.md#unsigned-downloads) and
  [projects from earlier versions](docs/use/plugins.md#projects-from-earlier-versions).
  The issue form for what worked and what did not is now **Feedback**.
- Packages (REL-1): 1.0 is built on the release policy's `release`
  channel, so each package's `VERSION.txt` says "Release." rather than
  "Developer preview; production qualification incomplete." See
  [what a package holds](docs/develop/releasing.md#what-a-package-holds).

### For contributors

- Release (REL-1): a production host test needs to name at least one sample
  rate and one channel count it covered, rather than 44.1, 48 and 96 kHz,
  mono and stereo (REL-15), and a full release's notes give each host
  test's own rates and layouts (`host_covered()` and
  `host_rates_and_channels()` in `scripts/release/promotion_gate.py`,
  `coverage()` in `scripts/release/prepare_release.py`). The
  [production gates](docs/develop/releasing.md#production-gates) take
  the short [smoke test](docs/develop/host-testing.md#smoke-test-for-a-preview)
  on the exact files as 1.0's host evidence. On macOS an installer's host
  test also counts for its ZIP where the ZIP has none of its own
  (`counted_host_tests()`), so 1.0 needs four Mac host tests rather than
  eight.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  0.23.2: its examples, the audio its own command-line tool and VST3
  plug-in rendered, its LV2 state and its macOS arm64 Audio Unit state.
  Every render and state matches 0.22.87's byte for byte; only the
  examples' folder (`examples/`, not `presets/`) and a paragraph added to
  their README differ.
  See [upgrade tests](tests/upgrade/README.md).
- TODO: CI-87 is to make `vst3.adapter`'s `estimate_waits` case read the
  plug-in log reliably on Windows, after it captured an empty log once in
  CI on 6 December 2026; until then its signature is a recognised flake
  ([full CI runs](docs/develop/workflow.md#full-ci-runs)).
- A ready pull request that changes only portable code (`portable/`,
  `include/`, the VST3 and LV2 adapters and the tests beside them) now runs
  the Linux jobs and one Mac, the Apple silicon VST3 job with `AUTO`,
  instead of every platform; `main`'s post-merge run and the release tag
  still run everything. Changes to files one platform alone builds, to the
  build configuration, the toolchain or CI keep the full matrix; a change
  inside a platform branch of a portable file (`#ifdef _WIN32`,
  `__APPLE__`) is not detected, so its author starts that platform's
  workflows by hand before marking the pull request ready
  ([portable code](docs/develop/ci.md#portable-code-on-a-ready-pull-request)).
  Record the local sanitizer run in the pull request: the command, the
  CTest result and, for a DSP change, the worst oracle error
  ([full CI runs](docs/develop/workflow.md#full-ci-runs)).
- A guide that only shows an image another guide already shows, such as
  the VST logo, no longer builds the candidates; a changed marked command
  or an image of its own still does
  ([documentation-only pull requests](docs/develop/ci.md#documentation-only-pull-requests)).
- TODO: CI-85 is to compare, after a few weeks, these pull requests' macOS
  runner-minutes and the platform failures first found on `main`.

## [0.23.2] - 2026-12-06

The [published preview](https://github.com/jrp2014/convolver/releases/tag/v0.23.2) keeps its example filters in an `examples/` folder that the window points to, ships the listening clip in every package, keeps a focused Mix or Gain box in step with a preset, needs macOS 15 on a Mac, ships GPL-3.0-or-later where Apple's ALAC code is included, and has its guides as a website. Version numbers 0.23.0 and 0.23.1 were tagged but not published.

### Added

- Documentation (DOC-64): the user guides as a website, at
  <https://jrp2014.github.io/convolver/>, with a sidebar, search and tabs
  for macOS, Windows and Linux, built from the same pages in `docs/use/`.
  The README and the release notes link it.
- Packages (REL-41): the listening clip for checks by ear in a host,
  `examples/host-audio/transients-48000-stereo.wav`, with a 44.1 kHz copy,
  `transients-44100-stereo.wav`, for projects at that rate such as
  GarageBand's. Until now it was only in the source archive. See
  [what a preview package contains](docs/use/install.md#what-a-preview-package-contains).

### Changed

- Documentation (DOC-75): a new how-to page, add Convolver to a track,
  says how to get a host to list the plug-in (reopen it, turn the format
  on or rescan) and add it to an effect slot, with a one-line summary for
  experienced users and menu steps for REAPER, Audacity, GarageBand, Logic
  Pro, Ableton Live, Cubase and Nuendo, FL Studio and Ardour
  ([add Convolver to a track](docs/use/add-to-a-track.md)). The
  installation guide and your first sound in a host link to it.
- REL-39: C++ callers set the engine latency for inspection with `InspectionOptions::latency_frames` (formerly `block_frames`). The command-line option and inspection JSON keep their existing names.
- Documentation (DOC-74): the installation guide tells Windows users of the
  2006 Convolver that this one is a different plug-in, `Convolver.vst3`
  rather than `convolverVST.dll`: insert it from the host's VST3 plug-ins,
  and move projects over by choosing the same `.cfg`
  ([from the 2006 Windows Convolver](docs/use/install.md#from-the-2006-windows-convolver)).
  Troubleshooting points there when a host lists the old plug-in.
- The Mac packages now require macOS 15 on Apple silicon and Intel. For
  Windows 11 the clean-machine checks run on Windows Server 2025 and, for
  the x64 package, Windows 11 on Arm. For a full release the Intel Mac
  host evidence identifies native Intel or Rosetta on Apple silicon for
  each plug-in format and download (REL-40).
- Documentation (DOC-73): the configuration guide says what a
  configuration list is for: one filter file covering audio at several
  sample rates and channel counts, with the command line choosing the entry
  for each file and a plug-in choosing it when the list is chosen ([paths and configuration lists](docs/use/configuration.md#paths-and-configuration-lists)).
  The guide's summary, its IR file formats section and the glossary in
  [concepts](docs/use/concepts.md) mention it too.
- Licences (REL-1): the command-line tools on every system, the VST3 plug-in
  on Windows and Linux and the LV2 plug-in are now distributed under
  GPL-3.0-or-later, because libsndfile, which they are built with, includes
  Apple's ALAC code under the Apache License 2.0. Convolver's source code
  stays GPL-2.0-or-later, and so does the macOS VST3 plug-in. Every package
  now holds `licenses/GPL-3.0.txt`, `licenses/Apache-2.0.txt` and
  `licenses/Convolver-libsndfile.txt`, with Apple's attribution; the VST3
  plug-in's credits and the LV2 description say which licence covers them.
  See [licences](docs/use/install.md#licences).
- Messages (DIAG-29): errors about a saved project or preset, a
  `.vstpreset`, and a sound file that would not open now say what happened
  in plain words, with a Cause and a Fix. A project cut short says "it ends
  before all of its data" and that it was cut short; a damaged preset says
  which part is damaged, not which chunk; a sound file the macOS reader
  refuses names the Core Audio code only in its Cause; a sound file whose
  header gives an impossible sample rate or channel count says what range
  Convolver reads; a path that cannot be followed says why (a link to
  itself, a path too long, or the system's reason); a sound file, standard
  input or the output that fails part way names it, with the system's words
  in the Cause; an Audio Unit preset that Convolver refuses says why; and a
  `.vstpreset` from a newer Convolver still tells `convolver-preset` users to
  update. See [troubleshooting](docs/use/troubleshooting.md).
- Messages (DIAG-22): an Audio Unit preset (`.aupreset`) given as a filter,
  to `convolver --inspect`, `convolver-preset` or a plug-in window, is now
  named as one, with the advice to choose the IR file, `.cfg` or
  configuration list it was made from, and that `convolver-preset` converts
  only a `.vstpreset`. It used to be read as a list whose first entry was its
  XML declaration. A `.vstpreset` named where a filter is read, such as by
  `convolver --inspect`, is named as one too. Convolver goes by what the
  file holds, not its name, so a configuration list named like a preset
  still loads. See [presets](docs/use/presets.md#messages).
- Packages (REL-32): the 18 example filters and their presets are in
  `examples/`, beside `examples/first-use/`, rather than in `presets/`, since
  each example is an IR file and a `.cfg` as well as a preset. An upgrade
  with the Mac installer removes an example from `presets/` only when its
  contents match the previous installation's manifest. An example folder
  with a local edit or an added filter stays whole, including its IR. If the
  manifest is missing or unreadable, the examples stay. The Windows installer already
  removes the earlier version first. With no filter loaded,
  Convolver's window now says that the examples folder has filters to try.
  See [where the examples are](docs/use/first-sound-in-a-host.md#where-the-examples-are).
- Guides (DOC-67): [check a stereo filter in a host](docs/use/check-a-stereo-filter.md)
  and [check a crossover in a host](docs/use/check-a-crossover-in-a-host.md)
  start from the Mac or Windows installer, say where it put the tools and
  examples, and have you copy them into a working folder for the commands,
  which write files. The ZIP archive is the alternative, for Linux or by
  choice, with a warning that a plug-in copied into your own folder hides
  an installed one.
- Guides (DOC-72): screenshots of the 0.22.87 preview on macOS. Convolver's
  window in REAPER playing `echo-48000-stereo` replaces the older source-build
  picture in the README and in
  [your first sound in a host](docs/use/first-sound-in-a-host.md), which
  also shows where GarageBand's Plug-ins area opens the window.
  [Convolver's window](docs/use/plugin-window.md) opens with the same
  picture and shows a refused choice and GarageBand's generic controls;
  [troubleshooting](docs/use/troubleshooting.md#a-plug-in-plays-silence)
  shows a saved filter waiting at the wrong rate; and
  [install](docs/use/install.md#macos) shows the Mac installer's
  Destination Select step.

### Fixed

- On macOS, the Gain and Mix boxes now show a preset or host change after
  you press Return, even while the box keeps keyboard focus. A change while
  you are still typing preserves your unfinished text (PLUG-82).
- PERF-66: An Estimated gain search that already has a stop or hurry request skips the first 20 ms slot wait.

### For contributors

- Full CI runs: before marking a pull request ready, count the macOS jobs
  already waiting or running (from `main`, releases and other pull
  requests), not only the pull requests in full CI. A pull request that
  needs few macOS jobs may take a spare slot; one that needs all five waits
  until the Macs are nearly free
  ([full CI runs](docs/develop/workflow.md#full-ci-runs)). The Linux
  split trial of 5 December 2026 is archived
  ([Linux split trial](docs/archive/reviews/2026-12-05-linux-split-trial.md)),
  and CI-82, for after 1.0, is to spend fewer macOS runner-minutes.
- TODO: CFG-4, for after 1.0, is to consider YAML or another structured
  configuration format beside or in place of `.cfg`, at jrp's request.
- Window (REL-32): the examples-folder sentence reached only the copied
  diagnostics, since a window that chooses files leaves out the no-filter
  fix, which its Choose Filter button gives (found in jrp's smoke test of
  an unsigned 0.23.0 build, 6 December 2026, before any 0.23 was
  published). `host_examples_hint` in `portable/host_report.hpp` is now
  the one copy of the sentence, `window_content()` puts it in the window's
  note, and `native.window_model` checks both kinds of window.
- CI (CI-59): recorded [queue and run times on five release PRs](docs/archive/reviews/2026-12-05-ci-queue-and-run-times.md) and 30 earlier macOS VST3 jobs for comparison.
- CI (CI-81): an edit to a guide in `docs/use/` builds the plug-in
  distribution candidates only when it changes what they check in that
  guide: a marked command (with a refused example's quoted message), a
  marker, or which image files the page shows. Before, any edit to a guide
  that had such a command or image built all five packages. A new, removed
  or unreadable guide still builds them when it has either
  ([documentation-only pull requests](docs/develop/ci.md#documentation-only-pull-requests)).
- Host tests (EDGE-5): compare Convolver with bundled ReaVerb (retired by DOC-106)
  on the same filters in a private REAPER session, including a monitored
  signal, a six-output revision and project recall.
- LV2-11: The LV2 restored-state test reports both lengths when two renders differ in length.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  0.22.87: its example presets, the audio its own command-line tool and
  VST3 plug-in rendered, its LV2 state and its macOS arm64 Audio Unit state.
  Every one matches 0.22.79's byte for byte. See
  [upgrade tests](tests/upgrade/README.md).
- Documentation (DOC-64): `scripts/build_user_site.py` stages `docs/use/`
  and builds it with the latest stable MkDocs NG; lint's pre-commit builds
  it strictly when the guides change, and the `User-guide website` workflow
  publishes it from `main`. See
  [the user-guide website](docs/develop/documentation.md#the-user-guide-website).
- Release (REL-1): `verify_artifact.py` refuses a new package without those
  licences or whose VST3 credits or LV2 description give the wrong licence,
  and the package, macOS installer and Windows installer checks hold
  packages and installed copies to the same rule
  (`libsndfile_licence_problems()` in `scripts/release/contract.py`); a
  candidate built before this change passes without them. The final
  dependency and licence review of 0.22.87 is a
  [dated record](docs/archive/reviews/2026-12-05-licence-review.md).
- Host checks (HOST-1, AU-4, COMPAT-1): the
  [checks left](docs/project/status.md#checks-left-before-publication)
  use the signed 0.22.87 package as their baseline instead of 0.22.33,
  COMPAT-1's REAPER project is to be saved with 0.22.87, and check 2 says
  which part of REAPER's step 9 0.22.87's smoke test did not cover.
- Messages (DIAG-29): `detail::open_refusal()`, `read_failure()` and
  `unsupported_rate()` in `portable/sound_files.cpp` give both sound-file
  readers one wording, and `portable/io.cpp` uses `read_failure()` for the
  CLI's input. `portable/audio_toolbox.cpp` uses them too; `native.io`
  checks the wording on every platform, and `native.audio_toolbox` checks
  the macOS reader's codes, on macOS only.
- Release (REL-41): the build makes the 44.1 kHz clip with
  `examples/host-audio/generate.py --rate 44100`, the package checks require
  both clips, and the [smoke test](docs/develop/host-testing.md#smoke-test-for-a-preview)
  takes them from the package.
- Repository rules (DOC-71, from jrp's review): the
  [first-use examples' page](examples/first-use/README.md), which people
  building from source follow, is checked like the user guides for TODO IDs
  ([automated checks](docs/develop/workflow.md#automated-checks)).
- Lint (CI-79, first part): `.pre-commit-config.yaml`,
  `.markdownlint-cli2.yaml` and `.clang-format-ignore` no longer exclude
  `archives/`, `source/` and `review/`, folders that no longer exist. The
  rest of CI-79 waits until after 1.0.

## [0.22.87] - 2026-12-05

The [published preview](https://github.com/jrp2014/convolver/releases/tag/v0.22.87) uses plainer words in its window and Status, tells waiting for the host from a mismatch, gives advice that works where it is read, names more of its window for screen readers and saves the filter's name in VST3 hosts that take a project's data a part at a time.

### Changed

- Messages (DIAG-30): a file that cannot be opened or read reads "cannot
  open sound file" and "unsupported sound file" rather than "audio input",
  in the plug-ins and on the command line, and a channel a `.cfg` names
  past the end of its IR file reads "IR channel N out of range". A Latency
  change logs that "the filter engine restarted", the VST3 block-size
  refusal counts frames, and a refusal after the host's settings changed
  says "The host audio settings have changed." The Audio Unit's unreadable
  saved state asks to save "the project or preset".
- Plug-ins (DIAG-30): LV2's lines in the host's log name the instance
  (`Convolver LV2 #2:`), so two instances can be told apart; the VST3
  plug-in's Technical details give libsndfile's version, as the Audio
  Unit's give the reader's. On Windows the file dialog is titled Choose
  Filter, and its file name box is labelled "IR file, .cfg, list or
  .vstpreset:". See [status and the Convolver log](docs/use/plugin-status.md).
- Plug-in window (DIAG-30): screen readers call the filter's facts "Filter
  sample rate" and so on, apart from the host's; the typed Gain and Mix
  values carry their unit ("Gain (dB)"); the status box is "Filter status
  details"; Bypass reads what bypass plays now. On macOS the Host and signal rows'
  labels, the note's label and the watch note are read once, and VoiceOver says
  "Diagnostics copied" when Copy Diagnostics is pressed.
- Plug-ins (DIAG-28): the Status parameter splits Waiting in two. **Waiting
  for host** means the host has not sent its audio settings yet; the new
  **Mismatch** means it has, and the kept filter does not suit them, so it
  plays silence (or Mix's dry share) until they change. A filter chosen
  while the host's only start was a placeholder (Audacity's 44.1 kHz) stays
  Waiting for host. **Fault** is now **Audio fault**, in LV2's `status` port
  and at the start of the Status text too, and the window no longer has
  a Silent badge of its own: a refusal that leaves nothing playing reads
  Load failed, as Status does. The Gain mode menu reads Manual, Auto
  (Estimated) and Clip-safe (Static) in every format and host; the
  window's and the log's advice to choose a Gain mode uses the same words
  (log lines that say which mode plays keep Estimated and Clip-safe); the VST3
  short titles are GainMode and Latency. See
  [status and the Convolver log](docs/use/plugin-status.md).
- Plug-in window (DIAG-28): a refused file's box gives the reason in bold,
  then what plays and the quickest fix, with the whole explanation under
  **Failed load details**. A project or preset saved after a failed load
  reads "No filter is playing. The project or preset was saved after a
  filter failed to load. Choose a filter to hear audio again." Renamed:
  Audio to **Host and signal**, Host to **Host audio settings** ("✓ matches
  the filter"), Ring-out to **Tail**, Worst-case peak to **Theoretical
  peak** ("won't clip input up to full scale at this Gain and Mix"), File,
  software and log to **Technical details** (Filter file to **Filter
  source**), Reload When the File Changes to **Auto-Reload While Window Is
  Open**, Recent to **Recent Filters**, Show Log to **Show Log in Finder**
  (**in Explorer** on Windows), None and Restored filter to **No filter
  loaded** and **Saved filter (no name)**. A refused preset the host chose
  is listed as **Refused preset**. Routing names bypass when it is on, and
  the Latency row says a choice is "pending" or "applies when the host next
  starts the plug-in", wrapping rather than cut short. The fact labels are
  wider, to fit "Host audio settings", and screen readers call the details
  "Technical details". See
  [Convolver's window](docs/use/plugin-window.md).
- Guides (DOC-71): the README, the documentation index, the user guides
  and the release notes no longer name the project's internal work items,
  in their words or in their links. They say "GitHub's test machines"
  rather than "CI machines", "a test build" rather than "a candidate",
  "the maintainer's Mac" rather than a name, and describe where the VST3
  plug-in keeps a filter's name without the format's internal term
  ([Convolver's window](docs/use/plugin-window.md#in-vst3)).
- Guides (DOC-69): the diagrams in [concepts](docs/use/concepts.md) and
  [configuration files](docs/use/configuration.md#a-crossover-example)
  read at a normal size on GitHub. The concepts diagram groups the IR file,
  `.cfg` and configuration list as the three things you give Convolver,
  says that a list picks the entry for the audio's rate and channels in
  the command line as in a plug-in, and adds `convolver-preset` and
  reopening a saved project or preset. The crossover example draws its six
  outputs side by side and names routes `2.5` and `5.5`; the true-stereo
  diagram draws each IR channel as a box, so no labels cross.
- Guides (DOC-69): [how the plug-ins behave](docs/use/plugin-settings.md#settings)
  draws the order in which the filter, Gain, Mix and Bypass act on the
  sound, and says when there is no dry signal.

### Fixed

- Plug-ins (ROBUST-14): a fault met while a chosen filter waits for the
  host to play it (Audacity's window before playback) is now signalled and
  shown as Fault, as Status already showed it; the log said "Load failed"
  instead. While a kept filter waits for audio settings that suit it, the
  log now says the status shows Waiting, not Load failed, instead of Fault.
  See [the plug-in log](docs/develop/plugin-diagnostics.md).
- Plug-ins (ROBUST-14): a Gain or Mix value that is not a number, which an
  LV2 host or an Audio Unit host can send, is logged as what plays (0 dB,
  100% wet) rather than as "nan".
- Plug-ins (ROBUST-14): the VST3 plug-in saves its controller state through
  a host stream that takes fewer bytes per call than asked, as the SDK
  allows; it failed the save before. A save through a write that reports an
  error now fails, even when the write counts every byte; it passed before.
- Plug-ins (ROBUST-14): when two loads overlap on different host threads,
  the Audio Unit logs the refusal it made, not whatever the other load left.
- Plug-ins (ROBUST-14): the LV2 plug-in reads the host's maximum block
  length without assuming the host aligned it.
- Plug-ins (ROBUST-14): on macOS, pressing Copy Diagnostics twice keeps
  "Copied" for two seconds after the second press, as on Windows.
- Command line and plug-ins (ROBUST-14): a configuration beneath a folder
  that may not be searched, whether a file of that name is there or not,
  gets Convolver's own "cannot read this file" error, which says it cannot
  tell whether the file is there and to give the program access to the
  folder (on macOS, in System Settings) or check the permissions, not a bare
  file-system error ("cannot make canonical path") from `--filter` or
  `--validate`; so do an IR file a configuration names, an input, an FFTW
  wisdom file, a preset, a raw filter and a `--tune-fft` target there. An IR
  file or an input there was called missing.
- Plug-ins (DIAG-26): a project or preset saved after a failed load now
  says "no filter is stored in this project or preset, because a filter
  had failed to load when it was saved", with a cause in plain words, where
  it said "It records the failure, not a filter." The window's Host row reads "Not
  sent by the host yet" before the host's audio settings arrive, and its
  tooltip says hosts send them when they set the plug-in up. The Status
  parameter's text is cut at a word with "..." when it is longer than a
  host shows, not in the middle of a word; a list waiting for settings
  reads "Silent: settings now known (48000 Hz, 2 in, 2 out); choose the list
  again.", and where that is too long the log's pointer is dropped first. The log says "The filter does not suit the host's present audio
  settings, so Convolver keeps it until they do" where it said "It does
  not suit ..., so it is kept until it does." A file chosen now is called
  "the filter", not "the saved filter". The stereo refusal advice says
  "filter", which takes in a .cfg and a list, not "IR file". The window's
  Software line has no ".;", and Copy Diagnostics gives the status word
  once, leaves out the blank lines of an empty explanation and puts the
  filter's note on a line of its own. The Choose Filter tooltip says a
  preset also brings its Gain mode. LV2's Mix port says it has no effect in
  the layouts whose input and output counts differ. The Audio Unit logs a
  fractional sample rate with its fraction. See
  [Convolver's window](docs/use/plugin-window.md).
- Configurations (DIAG-26): an IR file name that leads to a folder says so,
  and one the system does not let Convolver read says permission was
  denied, where both said the file was not found (code `unreadable-asset`);
  so does a folder or an unopenable file with a raw filter's name (`.pcm`,
  `.raw`), which was reported as a damaged raw filter.
  A negative delay is told to be 0 or more, not "Use a smaller delay", and
  a delay over the limit is given the limit in milliseconds at the
  configuration's rate. See
  [inspecting and validating configurations](docs/use/command-line-checks.md#inspecting-and-validating-configurations).
- Plug-ins (DIAG-25): messages inside a host no longer name command-line
  options, files in the source repository or a libsndfile version. A raw
  (`.pcm` or `.raw`) filter that cannot be read says that plug-ins read raw
  filters as mono 32-bit float and suggests converting it to WAV, in place
  of `--raw-filter-format`; `convolver-preset` and
  `convolver-equalizer-apo`, which have no such option either, say the same
  of themselves. The command line's advice for a raw
  filter no longer mentions a channel count (raw filters are always mono)
  or `--raw-format`, which is for `--input`, and a sample that is not a
  number is no longer put down to a file cut short. The Gain mode tooltip explains
  Estimated and Clip-safe without `convolver --gain-db`. A file of no bytes,
  a `.wav` included, is called empty, not "the configuration is empty ...
  see docs/use/configuration.md". A Wave64 file with A-law or µ-law samples
  is refused without naming libsndfile 1.2.2, which the Mac plug-ins do not
  use, and a FLAC or Ogg file in a package without those codecs no longer
  suggests rebuilding Convolver. See
  [IR file formats](docs/use/configuration.md#ir-file-formats).
- Plug-ins (DIAG-24): when the filter's estimate cannot be found, the log
  and the window no longer say "choose Estimated again to retry". Choosing
  Estimated while it is already chosen changes nothing in any format, so
  the advice did nothing. They now say "to try again, choose another Gain
  mode and then Auto (Estimated), or load the filter again." See
  [settings](docs/use/plugin-settings.md#settings).
- Windows (DIAG-27): when the Convolver log cannot be written, the lines
  that go to the debugger output instead reach current debuggers with
  non-ASCII text intact, such as a file name with accents, rather than
  read in the ANSI code page.

### For contributors

- Plug-ins (DIAG-30): `lv2.adapter` checks that a log line names the
  instance; `au.editor` expects the unit in the value field's label and no
  label on the watch note. The Windows window's names and descriptions use
  `IAccPropServices` (`describe_for_screen_readers()` adds the description
  property); they are not compiled on Linux.
- Plug-ins (DIAG-28): `HostStatus::mismatch` is appended as value 6, so the
  VST3 Status parameter has seven steps and the Audio Unit's runs to 6;
  `gain_mode_label()` gives the menus' words, while the log keeps
  `gain_mode_name()`. LV2's port maps Mismatch to Load failed. Tests:
  `native.host_report`, `native.window_model`, `vst3.adapter`, and the
  Mac and Windows editor and adapter tests (`au.editor`, `au.adapter`,
  `vst3.editor`, the Windows window's test) expect the new words;
  `native.host_report` also checks a refusal during a placeholder start,
  a restored failure and a refused preset. The log's note on faults held
  behind a kept filter (ROBUST-14) now reads "The status shows Mismatch
  instead of Audio fault", and `native.host_report` checks that the word is
  the Status parameter's own.
- Code (ROBUST-14): the confirmed bugs of an external engineering audit of
  0.22.80, each checked against `main` first; the claims that did not hold
  are listed in the pull request. `HostFilter::failure_shown()` makes the
  same test as `host_status_value()`; `HostFaultReport` gains `waits`; the
  VST3 stream loop `transfer()` is shared by the processor and the
  controller; the Audio Unit's unused `Effect::error()` and
  `Effect::rejection_line()` are removed. The LV2 test host passes its
  maximum block length unaligned, so UBSan checks every LV2 test for it.
- Tests (CI-78): the upgrade checks render each distinct filter, preset or
  state with each input once in a run and compare that render with every
  release folder that expects it, each under its own release's name,
  latency and exactness: 312 command-line checks now take 54 renders, 273
  VST3 checks 48, 207 LV2 checks 29 and 207 Audio Unit checks 52. Every
  release folder stays. `vst3.preset` runs only the adapter test program's
  preset cases, as `vst3.adapter` runs the rest, and
  `packaging.consumer.source-no-ctest` ends once configuration has checked
  that Convolver left testing to a parent without CTest, since its build
  repeated `source-core`'s. In a Linux ASan and UBSan build `upgrade.cli`
  took 4.9 s instead of 19.9 s, `lv2.upgrade` 3.8 s instead of 23.4 s and
  `vst3.preset` 0.2 s instead of 9.8 s, with the same comparisons and
  largest differences. `vst3.validator.extensive` stays: it adds speaker
  arrangements and automation patterns to the default run, which takes
  about a second. See [the upgrade checks](tests/upgrade/README.md).
- Tests (DIAG-26): `native.cli` checks the folder (also under a raw
  filter's name), unopenable raw filter and delay messages;
  `native.host_report` checks the copied report has no ".;" and no run of
  blank lines, and that a long Status line drops the log's pointer before
  the reason.
- Tests (DIAG-25): `native.cli` checks the empty file and the raw filter's
  advice; `native.filter_file` checks a short and a NaN raw filter's
  message from a plug-in, `convolver-preset` and the command line;
  `export.equalizer_apo` runs the exporter on a short and a NaN raw filter.
- Checks (DOC-71): the
  [repository checks](docs/develop/workflow.md#automated-checks) reject
  a TODO ID on a page for users (`README.md`, `docs/README.md` and
  `docs/use/`), including in lower case in a link's anchor. Four headings in contributors' pages that user
  guides link to drop their IDs, and keep their old anchors for older
  links: [backend and wisdom comparison](docs/develop/fft-measurements.md#backend-and-wisdom-comparison),
  [32-bit Windows](docs/develop/load-timing.md#32-bit-windows),
  [a host's playback start](docs/develop/load-timing.md#a-hosts-playback-start)
  and [plug-in comparisons](docs/develop/plugin-testing.md#plug-in-comparisons).
- VST3 (VST3-35): text the plug-in gives the host reaches it as proper
  UTF-16 instead of one unit for each UTF-8 byte, which turned `é` into
  `Ã©`, and a line too long for the host's 127-unit field is cut after a
  whole character, never through one. Today's Status wording and list
  entries are ASCII, so nothing a user sees now changes. See
  [format notes](docs/develop/plugin-contract.md#format-notes).
- Tests (VST3-35): `vst3.adapter` `string128_text` checks accented letters,
  a character outside the Basic Multilingual Plane, the 127-unit cut with a
  surrogate pair just fitting and one unit short, and bytes that are not
  UTF-8, and that only exactly `Project` marks a project's state. The
  processor compares the host's state type with `Project` unit for unit
  (`is_token`) instead of converting it first; the
  Windows window's list copy was already exact and is unchanged.
- Documentation (DOC-70): a writing rule for typography. What someone types
  or a script reads stays ASCII (`-6`, straight quotes, `--option`, a
  decimal point); what someone sees is written as they see it (`−6 dB`,
  `2 in → 2 out`, **Choose File…**); the Status line stays ASCII; user file
  names are quoted exactly. See
  [writing rules](docs/develop/documentation.md#writing-rules).
- Configurations (CFG-3): closed without reading Windows-1252. A `.cfg` or
  list stays UTF-8 text, and Convolver does not guess Windows-1252. When a
  required file name is not valid UTF-8 and no file has exactly those bytes
  (Linux can hold such a name), the error names its line and the byte that
  is wrong; an IR of a list entry that is not chosen need not resolve. See
  [configuration](docs/use/configuration.md).
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  0.22.79: its example presets, the audio its own command-line tool and
  VST3 plug-in rendered, its LV2 state and its macOS arm64 Audio Unit state.
  Every one matches 0.22.68's byte for byte. See
  [upgrade tests](tests/upgrade/README.md).
- Documentation (DOC-69): the
  [implementation map](docs/develop/architecture.md#build-targets) draws
  which library each build target links.

## [0.22.79] - 2026-12-04

The [published preview](https://github.com/jrp2014/convolver/releases/tag/v0.22.79) moves older copies in your own account out of the hosts' way when you install for all users, checks a bundle in the all-users VST3 folder before replacing it, uses the guides' words in its messages and comes with guides rewritten for newcomers.

### Changed

- Release notes (REL-38): beside the download picker, a preview's notes
  now say to install the Visual C++ runtime for the Windows installer's
  architecture first, `vc_redist.x64.exe` or, for the 32-bit files,
  `vc_redist.x86.exe`; the known limitations no longer repeat it for the
  x64 package alone ([releasing](docs/develop/releasing.md#candidates)).
- README (DOC-65): the quick start names the Visual C++ runtime for each
  Windows download, `vc_redist.x86.exe` for the 32-bit installer as well
  as `vc_redist.x64.exe`, which each installer checks for; its links to
  the installation guide go to the guide of the release it links, so they
  describe the installer people download; it says how to reach the Mac
  Library folder that file dialogs hide; and "Try it" says the
  command-line tool is quickest from the ZIP package. The release steps
  move those links with each preview
  ([after publishing](docs/develop/releasing.md#after-publishing-make-it-findable)).
- Documentation (DOC-63): diagrams that GitHub draws from the page text:
  how IR files, `.cfg` files, configuration lists, the tools and a host's
  project fit together in [concepts](docs/use/concepts.md#where-each-comes-from),
  and a new [crossover example](docs/use/configuration.md#a-crossover-example)
  and the four paths of a true-stereo IR file in
  [configuration files](docs/use/configuration.md#mono-and-true-stereo-ir-files).
- Documentation (DOC-62): Install the plug-ins now starts with the
  installer for each system (macOS, Windows) and the three Linux commands,
  with Microsoft's runtime and the SmartScreen step in the Windows steps
  and the Audio Unit cache refresh as a fix for a host that does not list
  Convolver; copying by hand, checksums and unsigned previews follow. Your
  first sound in a host reaches step 1 sooner (Linux and the host caveats
  move to the end), and its Audacity steps move to their own page,
  [use Convolver in Audacity](docs/use/audacity.md). Your first
  filter starts from a downloaded package's `./bin/convolver`, with
  building from source a link. Using Convolver gains a table of three
  common setups. The README, report a problem, troubleshooting and the
  issue chooser point questions to Q&A in the project's GitHub
  Discussions, which jrp turned on. See [install](docs/use/install.md)
  and [report a problem](docs/use/report-a-problem.md).
- Releases (REL-33): a release's notes open their download section with
  "Which file should I download?", one file for each kind of computer (the
  installer where there is one) and how to tell an Apple silicon Mac from
  an Intel one; the table of every file with its SHA-256, and the checks
  and notes on earlier previews, are folded away under their own headings.
  See [releasing](docs/develop/releasing.md#publishing-an-unsigned-preview).
- Documentation (DOC-61): the README opens with a three-step quick start
  (which file to download, including how to tell an Apple silicon Mac from
  an Intel one, installing, and playing an example in a host) and the
  "Start here" table, ahead of the measurements; its download links name
  0.22.68, the latest preview, and the Windows column names the 32-bit
  package and links Microsoft's Visual C++ runtime page. Your first sound
  in a host says where the installers put the examples on macOS and
  Windows, and the user guides share a "Using Convolver" breadcrumb. See
  the [README](README.md#quick-start) and
  [where the examples are](docs/use/first-sound-in-a-host.md#where-the-examples-are).
- Command line (DIAG-21): `--speaker-map config` is now `--speaker-map cfg`,
  naming the `.cfg` whose channel mask labels the output; `config` is
  refused with the new spelling as its fix. See
  [speaker labels](docs/use/command-line-formats.md#speaker-labels).
- Messages (DIAG-21): messages and labels use the
  [words Convolver uses](docs/use/concepts.md#words-convolver-uses). An
  IR file a `.cfg` names is called an IR file, not a filter
  (`room.cfg:4:1: IR file 'irs/left.wav' not found`), and the gain advice
  says "Check how the IR files are scaled". The window's software line
  says "sound files read with", the log says a kept filter does not suit
  the host's present audio settings, and the stereo refusal suggests "a
  mono, stereo or true-stereo IR file". The LV2 Filter parameter's
  description names an IR file, a `.cfg` or a configuration list.
- Windows installers (REL-31): the installer reads the plug-in information
  (`moduleinfo.json`) of an older copy in your account's VST3 folder with
  the VST3 SDK's own reader, as hosts read it, rather than its own. A copy
  whose information cannot be read, or that has none, now stays with the
  installer's warning that hosts may keep using it, instead of staying
  without a word. See [installers](docs/use/install.md#installers).
- Documentation (DOC-60): the guides now explain up front what an impulse
  response, a FIR filter, a `.cfg`, a configuration list, a preset and a
  project are, that an IR and a FIR filter are the same list of numbers,
  and where each comes from, in a new
  [where each comes from](docs/use/concepts.md#where-each-comes-from)
  table; the README and the user guide's summary say so in a few lines. A
  new [one IR file per channel](docs/use/configuration.md#one-ir-file-per-channel)
  example shows the `.cfg` for a room correction written as one mono file
  per channel, which on its own would play on every channel, and
  [plug-in presets](docs/use/presets.md#make-a-preset) shows a preset
  made from each rate's entry of a configuration list and, in
  [save one in your host](docs/use/presets.md#save-one-in-your-host),
  where Logic, GarageBand, REAPER and Audacity save a preset of their own.
  The guides
  call the files a `.cfg` names IR files, not filter files (the
  configuration page's "Filter files" section is now
  [IR file formats](docs/use/configuration.md#ir-file-formats)), and
  say "saved project or preset" rather than "saved state".
- Installers (REL-30): installing for all users no longer leaves an older
  Convolver in your own account's plug-in folder, where hosts look first
  and would keep loading it. On macOS, the new choice **Move older copies in
  your account to the Trash** (selected) moves each of your own plug-ins that
  is no newer than the all-users one to your Trash, named with its version,
  and then removes your own tools with their uninstaller, leaving files you
  added and no empty folder or receipt behind. Before you choose a
  destination, the installer lists every copy it found and the rule each
  choice follows; its log then says what moved and what stayed. On Windows, an older copy in your account's VST3 folder moves,
  whole, to `%LOCALAPPDATA%\Convolver\Older copies` from a page that
  appears only when there is one; a newer copy, one of unknown version, and
  one that also serves the other kind of Windows host stay, with a warning
  at the end; and a bundle copied by hand into Common Files is replaced
  whole. See [installers](docs/use/install.md#installers).

### Fixed

- macOS installer (REL-37): the notice of existing installations marks a
  `Convolver.vst3` or `Convolver.component` with another identifier as
  "not Convolver" (one whose identifier cannot be read, "identity
  unknown") and says to move it before installing in its Library,
  instead of listing it as a Convolver version. With **Only for me**, it
  now gives the command that removes the all-users copies, as the
  installation guide said it did. The step that moves older copies also
  finds an account whose home folder's path has a space in it; before, it
  tidied nothing for such an account. See
  [older copies on macOS](docs/use/install.md#older-copies-on-macos).
- Windows installer (REL-36): an older copy in your account's VST3 folder
  is no longer moved when that folder, its `Convolver.vst3` or a folder
  above them is a junction or symbolic link. If the folder led to the
  all-users VST3 folder, the installer would have moved the copy it had
  just installed out of the hosts' way. Unless the linked copy is then the
  version just installed, the installer says at the end that hosts may keep
  using it. The macOS tidy step already made this check. See [Windows](docs/use/install.md#windows).
- Windows installer (REL-34): a `Convolver.vst3` already in the all-users
  VST3 folder is replaced only when its `moduleinfo.json` names Convolver
  and it holds no plug-in for the other kind of Windows host (32-bit or
  64-bit). Before, the installer deleted any bundle of that name there,
  including another product's or a hand-assembled one holding both
  architectures. Such a bundle now stays as it is, and the installer stops
  before changing anything and names it. What an upgrade interrupted by an
  open host leaves, with the previous installation still recorded, is
  still replaced. See
  [Windows](docs/use/install.md#windows).
- Guides (DOC-66): the [concepts](docs/use/concepts.md) diagram no
  longer draws two mono IR files (`left.wav`, `right.wav`) loading straight
  into the plug-in or the command line: a set of one file per channel is
  named together by a `.cfg`, and one IR file loads directly. The
  true-stereo diagram and text in
  [configuration files](docs/use/configuration.md#mono-and-true-stereo-ir-files)
  number the IR channels 0 to 3, as the `.cfg` below them does, and say
  which lines change for a reverb in the other order.
- LV2 plug-in (DIAG-23): when the host starts the plug-in in Estimated
  before the filter's estimate is known, the log names the estimate that
  plays from the first sample ("Gain mode set to Estimated: gain -1.4 dB
  (Estimated)."). It used to say the Clip-safe figure plays until the
  estimate is found, which never happened: the start waits for the
  estimate, and no line said so. A filter restored while the plug-in is
  stopped gets "The filter's estimate is ready" whether the estimate
  arrives before or after the start. The VST3 plug-in and the Audio Unit
  already named it in their "Started at" line. See
  [the Gain mode](docs/use/plugin-settings.md#settings).

### For contributors

- Records (DOC-68): the status page names the newest named-host results
  (the signed 0.22.68 in REAPER and GarageBand), the current oracle error,
  idle after the tail measured on the M5 Max as well, and Ardour 9 for the
  automated Flexible-I/O check. TODO is brought up to date with `main` at
  0.22.76, parks features and optimisation until after 1.0, and gains
  REL-39 (renaming `InspectionOptions::block_frames`), REL-40 (macOS 15 as
  the minimum and the Intel Mac's test under Rosetta) and COMPAT-2 (which
  released builds' files are captured from 1.0). See
  [status](docs/project/status.md) and
  [TODO](TODO.md#execution-priorities).
- Tests (REL-37): the identities check holds the notice's bundle
  identifiers to `plugins/identities.json`.
- Tests (REL-36): the Windows installer check makes the account's VST3
  folder, and then its `Convolver.vst3`, a junction to the all-users copy
  of the same version, and checks that an upgrade leaves the installed copy
  in place.
- Scripts (REL-35): the release scripts, the LV2 plug-in's Turtle generator
  and the repository checks run on Python 3.8 and 3.9 again, as the build
  guide says they do. Generating the macOS installer's tidy script raised
  `TypeError` on Python 3.9 (macOS's own `python3`), because
  `Path.write_text()` takes `newline=` only from Python 3.10, and the
  repository checks used `str.removesuffix` (3.9). They now write through
  `open(..., newline='\n')`, and the repository checks reject those calls,
  which ruff does not report
  ([automated checks](docs/develop/workflow.md#automated-checks)).
- Tests (REL-34): the Windows installer check gives its staged bundle a
  `moduleinfo.json`, as every published package's has, seeds the
  hand-copied bundle in Common Files as Convolver's, and checks that a
  foreign, mixed-architecture, version-less or unreadable bundle there
  stops the installer with the bundle and the installed version untouched,
  and that a retry after an interrupted upgrade, which left the bundle
  without its `moduleinfo.json`, goes ahead.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  0.22.68: its example presets, the audio its own command-line tool and
  VST3 plug-in rendered, its LV2 state and its macOS arm64 Audio Unit state.
  Every one matches 0.22.41's byte for byte. See
  [upgrade tests](tests/upgrade/README.md).
- Tests (COMPAT-1): `ci_scope_tests.py`'s check that only listed files name
  a plug-in format skips the releases' retained folders under
  `tests/upgrade/`, which from 0.22.68 record the build's compile options
  with the plug-ins' source paths; they are never edited, and a change there
  runs every format's workflow.
- Tests (DOC-62): `examples.first_use` runs the first-use commands that
  start with a package's `./bin/convolver` as well as a source build's
  `./build/convolver`, both with the built CLI.
- Tests (DIAG-23): `lv2.adapter` checks the log and the level of an
  activation in Estimated, both after the first restore and after a
  restore while inactive, with filters whose estimate no instance has
  cached; `vst3.adapter`'s `estimate_waits` checks that the activation's
  "Started at" line names the estimate. See the
  [adapter contract](docs/develop/plugin-contract.md#settings).
- Installers (REL-31): `convolver-moduleinfo-reader`
  (`plugins/vst3/moduleinfo_reader.cpp`), the SDK's `moduleinfoparser.cpp`
  behind a command line, replaces REL-30's 163-line JSON reader in
  `packaging/windows/installer.nsi`. Every VST3 build makes it; each Windows
  installer carries the one built for its architecture, unpacks it to its
  temporary folder and runs it before the Components page. `installers.py`
  refuses to prepare a Windows installer without it, and
  `windows_installer.py` now runs after the Windows candidate's build.
- Tests (REL-31): `vst3.moduleinfo_reader` runs the reader on every
  platform, on the layouts `moduleinfotool` and people write, another
  product's file, missing, malformed and unreadable versions and files, a
  folder outside the ANSI code page, a lower-case class ID and, where the build ran
  `moduleinfotool`, the bundle's own file. `windows_installer.py` seeds its
  per-user copies in the SDK's layout (`tests/vst3/moduleinfo_fixture.py`)
  and adds one whose file is not module information.
- Tests (CI-77): `lv2.adapter` no longer fails now and then with "settings
  carried in restored state are ignored, as the ports hold them". The test
  compared two renders that each started at a restore while active in
  Estimated, while the plug-in searched for the estimate on its own thread,
  as designed (PLUG-74), so under load the renders took it at different
  blocks. An instance restored before its activation now plays first and
  caches the estimate, so both renders take it at once, and the test also
  checks that they match that instance's render. The plug-in is unchanged.
  See [intermittent failures](docs/develop/ci.md#intermittent-failures).
- Tests (REL-30): `installer_tests.py` runs the macOS tidy script on Linux
  with stand-ins for its macOS commands; the macOS candidate's installer
  check installs for one account and then for all users and checks the
  Trash, the tools folder and the receipts; the Windows installer check
  seeds a hand-copied bundle and older (its `moduleinfo.json` on one line,
  classes first), newer, foreign, mixed-architecture, unknown-version and
  malformed-version per-user copies, each with a class version that would
  change the decision if read as the module's, and a second older copy of
  the same version in commented JSON5, and checks that each moved copy is
  whole under a name of its own.
- Host testing (DOC-59): the preview smoke test now says to move aside any
  other Convolver in the other Library folder before the host scans, since
  REAPER loaded a per-user 0.22.27 instead of the 0.22.68 candidate on 2
  December 2026; to answer macOS's microphone question and the host's own
  audio-device, start-up and download screens before the test, and record
  them (jrp); and to listen with the echo and repeat examples on the
  listening clip, which is in the repository and the source archive but not
  the binary package, rather than the identity example. See
  [smoke test for a preview](docs/develop/host-testing.md#smoke-test-for-a-preview).

## [0.22.68] - 2026-12-02

The [published preview](https://github.com/jrp2014/convolver/releases/tag/v0.22.68) brings lower CPU for long reverbs and less work loading, saving and restoring filters, with signed and notarized Mac downloads and the 32-bit Windows package.

### Changed

- Plug-ins (PERF-54): opening a project with many instances in Gain mode
  Estimated, each with a different long filter, uses less memory and leaves
  the host more of the processor while it loads. Across the instances of one
  plug-in format in a host, no more estimates are found at once than there
  are processors; the rest wait their turn, and an instance that starts
  playing finds its own without waiting its turn. With sixteen 30 s stereo filters on a 4-processor Linux
  machine, peak memory fell from 1,263 to 722 MiB and the host's own loading
  took 521 ms rather than 882, with the last estimate no later. The
  plug-ins also remember the figures of 64 filters rather than eight, so
  Audacity, which starts fresh plug-ins at every Play, no longer finds the
  estimates again for a project of nine to 64 different filters
  (sixteen took 7 s of every processor at each Play; now 0.2 s). The figures
  themselves are unchanged. See
  [many estimates at once](docs/develop/fft-measurements.md#with-a-larger-cache-and-a-limit-on-searches).
- Engine (PERF-49): long reverbs use less processor. The largest block the
  engine sums a filter in is 16,384 frames rather than 8,192, which cost 16
  to 47% less CPU on reverbs of 10 to 60 s on GitHub's Linux and Windows
  runners at 96 kHz in 64-frame callbacks, and 33% less on a 30 s reverb on
  an Apple M5 Max; filters of up to about 135,000 taps (1.4 s at 96 kHz,
  2.8 s at 48 kHz), such as room corrections, are summed as before. One
  callback in each 16,384 frames does a larger transform, so a 10 s stereo
  reverb's slowest callbacks take a little longer (99th percentile 31 → 48
  µs on Linux), still far within the period; a 60 s reverb's take less. The output changes by float rounding
  only (the oracle tests' worst error, 5.2 × 10⁻⁷ of the output peak, is
  the same at both sizes). See
  [on the x86-64 runners](docs/develop/fft-measurements.md#largest-block-on-the-x86-64-runners).
  Every filter that loaded before still loads: one so large that 16,384-frame
  blocks would take it past the 1 GiB storage limit, such as an 8×8 matrix of
  1,035,000-tap paths, uses blocks of up to 8,192 frames as before (found by
  jrp's review).
- Command line (PERF-49): a wisdom file from `--tune-fft` by an earlier
  version lacks the 32,768-point plans that longer filters now use, so a
  run with it refuses such a filter; run `--tune-fft` again. Latencies up
  to 32,768 frames, not 16,384, now lower the processor time before adding
  only delay.
- VST3 on Windows (VST3-33, part 1): the Gain and Mix sliders give screen
  readers their settings as their values, "-6 dB" and "50% wet", as on
  macOS, rather than the slider's position, also after a key, a drag, a
  typed value or the host's automation moves them; in a Gain mode other
  than Manual, Gain gives the gain the mode plays. What Narrator and NVDA
  announce from them waits for a check in a host.
- Plug-ins (PERF-64): an open window, which asks for its report twice a
  second, no longer has an unchanged report built, nor, in the Audio Unit,
  encoded, sent across processes and decoded. A count that moves whenever
  anything in the report may have changed (the filter's state, the host's
  rate and channels, Gain, Mix, Latency, bypass, faults) tells the window
  when to read it, so a change from the host or the window still shows at
  the next read. What the window shows is unchanged.
- Plug-ins (PERF-63): a single filter file chosen while the host plays is
  read once rather than twice when it plays by a default routing (a mono IR
  file on a stereo track, a four-channel one as true stereo), plays with
  fewer inputs than the host's (a mono IR file on a 2-in, 1-out bus, a
  1-in, 2-out `.cfg` on a stereo track) or is refused; the same layout
  plays and a refusal explains the same. A configuration
  list still tries its entries in the same order, so an entry for fewer
  inputs than the host's still plays before a mono entry on each channel.
- Plug-in windows (PERF-33): an open window reads the report twice a
  second; when it has not changed, the window no longer formats its text
  or sets its heading, Status, symbol and tooltips again, which the macOS
  window did every time. Only the settings and Bypass, which the host can
  change on its own, are read. The macOS and Windows windows' timers allow
  a tenth of their interval, so the system can wake for them with other
  timers. Numbers written for people (the window, the plug-ins' messages
  and log, the command-line tools' times and levels) are written with
  `std::to_chars` (about 50 ns each, against 350 ns with a string
  stream, on a Linux cloud machine), byte for byte as before. Building and sending the report while
  nothing changes is PERF-64.
- Command line (PERF-45): quicker tools, with the same output.
  `convolver-equalizer-apo` exports the filters its check decoded rather
  than decoding every IR again, so a file cannot change between the two;
  `--inspect` and `--validate` look for text that is not UTF-8 without
  writing a JSON report they will not print, and write the report once when
  they do; and `--profile portable-paths` lists each folder once for each way a
  reference spells it, and opens each raw filter once to check its header.
  Listing a whole folder once makes many references into a large folder
  much quicker, but one reference found early in it a little slower: with
  18,000 names, 25 references to a late one took 19.3 ms instead of 275,
  and one early exact match 12.5 ms instead of 6.7 (jrp's warm Release
  runs on a Mac, 1 December 2026).
- Presets (PERF-41): writing an Audio Unit or LV2 preset of the largest
  filter (64 MiB of state) needs much less memory: in `convolver-preset`
  converting a `.vstpreset` (a Release build on Linux), 211 MiB rather than
  477 MiB for an `.aupreset` and 209 MiB rather than 372 MiB for an LV2
  preset. The presets are byte-identical. A `.vstpreset` is read in a few
  large reads, never past its size limit, so a named pipe or other file
  whose size cannot be read is refused after 64 MiB rather than read to its
  end; a folder with a preset's name, or a read that fails part-way, is
  refused with advice rather than a library message.
- Library (ROBUST-12): `estimate_attenuation()` no longer fails with an
  overflow for a filter whose worst-case peak is finite because one of its
  paths has no input gain but taps whose transform overflows; such a path
  is left out, as its output is. Only the library can build one: a `.cfg`
  route of zero gain reads as ±1.
- Command line and plug-ins (PERF-42): headerless (raw) IR files and raw
  input (`--raw-format`, standard input included), and Wave64 and
  AudioToolbox files read the same way, decode a block at a time rather
  than one sample per call; native-order 32-bit float is copied as it is.
  For a 30 s stereo IR on a cloud Xeon (clang 18, `-O2`), decoding took 1.0
  to 5.2 ms rather than 7.2 to 23.5 ms, depending on the sample type.
  Samples are bit-identical.
- Command line and plug-ins (PERF-44): a file that is not a list and
  plays by a default routing (a mono IR file on each channel, a
  four-channel one as true stereo), or is refused, is read once rather than
  twice by the command line, `--inspect` and `convolver-preset`, and once
  fewer by a plug-in; a list is read a second time only when one of its
  entries could play by a default routing. The same entry is chosen and
  `--inspect` reports the same.
- Command line and plug-ins (PERF-46): an entry of a configuration list
  that is not chosen no longer stops a load when its IR's name cannot be
  followed (a symbolic link loop, or a folder that cannot be entered), as a
  missing IR already did not. The chosen entry's IRs are reported as
  before. See
  [paths and configuration lists](docs/use/configuration.md#paths-and-configuration-lists).
- Command line and plug-ins (PERF-46): loading and rendering do a little
  less work. A short `.cfg` no longer costs 1 MiB set to zero; a sound file
  a plug-in opens is known not to be a configuration list after its first
  64 KiB rather than 1 MiB; an IR's channels are copied whole rather than
  one sample at a time; the IR paths of entries a list passes over are
  resolved only when asked for, and a path named more than once once; and
  the command line no longer divides twice for each sample it writes.
  Output is bit-identical; none of this was timed.
- Plug-ins (PERF-61): a long filter loads a little sooner, most of all in
  32-bit hosts. A new filter's taps are read once fewer, and the 32-bit
  build works out the filter's identity in two thirds to four fifths of the
  time: for a 30 s stereo filter, those passes took 3.0 to 8.3 ms less on
  32-bit Windows CI runners, and 1.2 ms less in the 64-bit build. Sound, saved state and the
  filter's identity are unchanged. See
  [32-bit Windows](docs/develop/load-timing.md#32-bit-windows-perf-59).
- Command line (PERF-39): `--compare` reads both files a block at a time to
  find the largest difference, so it no longer refuses a file over
  67,108,864 samples; a three-minute 8-channel file compares with itself in
  about 13 MiB (20 MiB in a sanitizer build), where it had been refused. A
  rate or channel mismatch between files on disk is found from the headers
  before any samples are read, showing the lengths the files declare. Only when the files
  differ does it read them whole to look for a cause, within the old limit;
  past it, it says at once that it cannot look for one. Verdicts and
  explanations are otherwise unchanged. When either file comes from a pipe,
  each is still read whole in turn, within the old limit. See
  [comparing two files](docs/use/command-line-checks.md#comparing-two-files).
- Loading (PERF-40): a WAV filter, whether chosen directly or named in a
  `.cfg` or list, is opened twice instead of four times, and a sound file
  given to `--input` or `--compare` twice instead of three times: once to
  read its header and once to decode it. What is read, and what is refused,
  is unchanged.
- Plug-ins (PLUG-75): in Gain mode Estimated, an estimate's search reads
  its stop flag (set when the instance closes or its filter is replaced)
  before it claims the estimate and before each stage of preparing it:
  validating the filter, scaling a copy of it, and preparing the offline
  engine. A search stopped before it starts now ends at once, allocating
  nothing, where it had validated, scaled and prepared the whole filter
  first (32 to 43 ms and 291 allocations for a 120 s stereo filter); one
  stopped while validating or scaling ends before the engine is prepared.
  One stopped while the engine is being prepared still finishes that
  stage. Figures are unchanged.
- Command line (DIAG-20): `--compare` no longer prints "Warning:" before a
  nonzero difference that is within the limit, right before saying the
  files match. The line gives the difference and says "within the limit",
  then `Match:` follows. See
  [comparing two files](docs/use/command-line-checks.md#comparing-two-files).
- Command line (DIAG-18): when `--compare` explains a difference as another
  level or reversed polarity and the output also ends while the expected
  file's sound goes on, it now says both. A 6.02 dB quieter render that was
  also cut short had been told only to change its level, which would still
  have failed. A short render whose missing samples are all within the
  limit still names only the level. See
  [comparing two files](docs/use/command-line-checks.md#comparing-two-files).
- Plug-ins (PERF-53): saving and restoring a long filter's state holds it
  once. The VST3 plug-in writes its state to the host's stream as it
  encodes it, and decodes a restore from the stream as it reads it, instead
  of building the whole state in memory first; the Audio Unit encodes its
  state straight into the data it hands the host, instead of into a copy
  that was then copied again. Up to 64 MiB less memory each time a host
  saves or restores an instance, autosaves included. The saved bytes are
  unchanged, and the same damaged states are refused.

### Fixed

- 32-bit Windows hosts on some Intel processors load long filters that fade
  out several times faster. Checking that every tap of a filter was a finite number
  took about 100 ns for each very small (subnormal) tap there, and loading
  checks every tap several times, so a 30-second filter that fades out
  held the host for up to 390 ms; it now takes 63 to 80 ms. Loading,
  processing and output are otherwise unchanged
  ([32-bit Windows](docs/develop/load-timing.md#32-bit-windows-perf-59)).

### For contributors

- Tests (CI-75): `native.host_report`'s decimal text cases, added by
  PERF-33, built each check's failure message, with a second stream and
  printf rendering, for every one of about 375,000 texts in each locale,
  passing or not, and the printf rendering allocated a `std::vector` for
  each call, slow under libc++ (the library macOS uses) with sanitizers.
  They now build the message only on a failure and render into a buffer
  on the stack, and check the same texts. The program now takes 1.2 s
  instead of 5.3 s in a Linux sanitizer build, and one libc++ ASan and
  UBSan run in a de_DE locale measured 1.6 s, against 18.6 s on main; on
  macOS in CI it had taken 11 to 21 s since PERF-33, against under 0.7 s
  before. See
  [native production tests](docs/develop/testing.md#native-production-tests).
- Tests (CI-76): each VST3 and Audio Unit test writes its Convolver log in
  a folder of its own, `plugins/<format>/test-logs/<test>/convolver-tests.log`
  in the build folder, set by `convolver_test_logs()` for every test the
  folder adds. The plug-ins keep the recent filters beside the log, so the
  tests that shared one folder shared that list: `vst3.editor`, which
  counts it, failed now and then on macOS and 32-bit Windows when another
  test added a filter while it ran (`vst3.adapter` and `vst3.preset` load
  lists, and so write it), and `vst3.adapter` and `au.editor` were open to
  the same race. `au.lifecycle`
  and `au.load_timing`, which set no log, wrote to the user's own
  Convolver log, and so could add to the user's recent filters; they now
  write in the build folder too, as does `release.stage`, whose probe
  starts the staged plug-in. The call is deferred to the end of each
  plug-in folder, so a test added later is covered, and a test that sets
  `CONVOLVER_LOG` through `ENVIRONMENT` or `ENVIRONMENT_MODIFICATION`
  stops the configuration. See
  [evidence from failed CI runs](docs/develop/ci.md#evidence-from-failed-ci-runs).
- Release checks (REL-29): `verify_artifact.py` refuses a candidate whose
  global C or C++ flags ask for a particular processor: any `-march` or
  `-mcpu`, AVX in any width, FMA and the other extensions beyond the
  x86-64 baseline, or MSVC's `/arch:AVX*`. It used to catch only
  `-march=native`, `-mcpu=native` and `/arch:AVX*`. It now applies the
  same rule to the compile commands of everything the packaged binaries
  are built from, as CMake's file API reports them for Release:
  `candidate.py` asks for the report before configuring, and the check
  follows each binary's Release link line and the OBJECT libraries whose
  objects it takes. So options a library gives, even one linked only in
  Release, count, and options and libraries given only for Debug do not.
  `portable/kernels_avx2.cpp`, whose kernels are chosen at run time, may
  add AVX2 and FMA and nothing else
  ([candidates](docs/develop/releasing.md#candidates)). A test configures
  a small CMake project as a candidate is configured and checks the
  report, with cases for the ways options reach the compiler
  (`tests/release/compile_options_tests.py`). A prebuilt object among a
  target's sources is refused. Not covered: prebuilt libraries linked from
  outside the build folder, such as FFTW and libsndfile, which
  `build_dependencies.py` builds apart with their own options; what a
  response file given as an option holds; compiler wrappers; and
  processor-specific code that needs no option (`__attribute__((target))`,
  `#pragma GCC target`, assembly). The Linux command-line renderer's run
  without AVX2 covers some of that at run time, on Linux only.
- Release checks (REL-29): the Linux candidate's `convolver` runs on an
  emulated x86-64 processor without AVX, AVX2 or FMA (QEMU user mode, which
  stops a program at any such instruction), names the baseline kernels and
  renders the three first-use examples to their expected output
  (`tests/release/without_avx2.py`). A build with `-march=x86-64-v3` added
  stops there at once. It runs in a job of its own on Ubuntu 24.04: the
  QEMU of Ubuntu 22.04, where the candidate is built, ran an AVX2
  instruction without stopping, and Ubuntu 26.04's amd64v3 libraries need
  AVX2 themselves. Two probes refuse either kind of system, and the
  complete candidate waits for this job.
- Benchmarks (PERF-65): `compiler_flags.py --callback` compares Release
  compiler settings as the plug-ins run: `convolver_callback_benchmark`
  over stereo room correction, the 2-to-6 crossover and the 30 s stereo
  reverb at 48 kHz, Latency 0 and 64-frame callbacks, with the median mean
  time and 99th-percentile callback of each build, and each build's
  double-precision oracle tests with their worst error. Its defaults are
  the portable settings: `-O2`, `-O3` and `-O3` with link-time
  optimisation, or with MSVC `/O2 /Ob2`, `/Ob3` and link-time code
  generation. The Workload measurements workflow runs it by hand on the
  candidates' Linux and Windows images with PFFFT ("flags"), not in pull
  request CI. Its first run, on 1 December 2026, found GCC's `-O2` 1.2 to
  1.6 times slower than `-O3`, and link-time optimisation and MSVC's
  `/Ob3` and link-time code generation within the runners' noise, with the
  same oracle error for every build
  ([Linux and Windows runners](docs/develop/fft-measurements.md#compiler-flags-on-the-linux-and-windows-runners)).
- Host layer (PERF-54): `HostEstimator`'s threads take a slot, shared by
  the plug-in binary's instances, before each search (`host_estimator.cpp`,
  one per processor), with
  the search still queued meanwhile so that `wait()` runs it in place; a
  search gives its slot back while it waits for another instance's search
  for the same filter (`detail::SlotWhileWaiting`), and takes one again
  before it claims the filter, unless its activation is waiting for it;
  `detail::force_search_limit()`, `hold_search_slot()` and
  `searches_at_once_peak()` are for tests, and `native.host`'s
  `estimates_limited` checks the limit, the in-place run, a freed slot and
  `stop()` during the wait, and that a search waiting for another's claim
  holds no slot, that an activation never waits for a slot behind one
  (another instance's or its own), and `stop()` during that wait. The benchmark now moves each filter's state into
  `load()`, as the adapters do. `figure_cache_size` is 64. The new
  `convolver_estimates_at_once_benchmark` measures it.
- Engine (PERF-49): `PartitionLayout::largest` is 16,384. The offline
  engine's blocks stay at their measured 65,536 frames: `OfflineEngine`
  grows to four times the largest real-time block rather than eight.
  `fit()` in `engine.cpp` falls back to `detail::fitting_largest` (8,192)
  when the default stages pass the storage limit; `analyze_configuration`,
  `validate_configuration`, `configuration_tail_frames` and `Engine` all
  use it, `tune_fft` plans the 16,384-point transform it needs, and
  `native.engine`'s `fitting_layout` checks it at a lowered limit against
  the oracle.
- Tests (PERF-49): the larger blocks made `native.engine` time out at 120 s
  on the macOS and Linux Ooura runners after the merge (its default-layout
  `idle_after_tail` cases went from about 5 s each to 12 to 15 s); those two
  cases now run as `native.engine.idle_selected` and
  `native.engine.idle_baseline`, and `native.engine` takes its arguments
  through `select_cases()`.
- VST3 on Windows (VST3-33): the window gives each trackbar its value
  through `IAccPropServices` (`PROPID_ACC_VALUE`) with
  `spoken_setting()` (`portable/window_model.hpp`) and announces the change
  (`EVENT_OBJECT_VALUECHANGE`); `vst3.editor` reads it back through UI
  Automation and its MSAA bridge. The rest of VST3-33 stays open.
- Plug-ins (PERF-64): `HostFilter::revision()` moves with every call that
  may change what its getters give (calls a window makes at every read
  only when something changed), `HostReportFacts` compares equal, and
  `HostReportCount` (`portable/host_report.hpp`) gives a report's count.
  VST3's `ProcessorLink::view()` builds the report only for a count other
  than the controller's; the Audio Unit's private property 64003 gives the
  count, which its view reads before the report (property 64000).
- Tests (PERF-64): `native.host_report` (`report_count`), `vst3.adapter`
  (`report_and_files`: no report built for idle reads, one for each
  change), `au.adapter` (`report_count`) and `au.editor` (the window's
  idle refreshes build no report; a host's Gain change builds one).
- Tests (CI-74): the 30 s reverb journey at 64 and at 128-frame callbacks
  is now a CTest test of its own each, `native.journeys.long_reverb_64` and
  `native.journeys.long_reverb_128`, each in its own temporary directory,
  so CTest runs them side by side; both keep the full play, the live
  replacement and the comparison through the final tail tap.
  `native.journeys` runs the other cases. Test programs pick cases from
  their arguments through `select_cases()` in `tests/native/cases.hpp`.
  Each half peaked at about 280 MiB in a Linux sanitizer build, against
  about 450 MiB for the program playing both. See
  [native production tests](docs/develop/testing.md#native-production-tests).
- Tests (CI-74): the journeys' sample comparison now fails on a NaN
  output sample, which it had passed (any comparison with NaN is false),
  and so does the Estimated journey's largest-difference check, which
  `std::max` had let a later number replace. A new case checks both.
- Tests (CI-73): CTest's schedule in each native test run. The package
  consumer cases that only configure a consumer (a missing component's
  refusal) and the one that starts the installed tools now count one CPU
  instead of two; the four that build a consumer with `--parallel 2` still
  count two. CTest starts a two-CPU test only when two CPUs are free at
  once, so the checks had waited for the end of each run and then run
  alone. `upgrade.cli`, `versioning`, `native.compare_cli`,
  `native.load_timing_harness` and `native.fft` gain a `COST`, and
  `native.engine`, `native.cli` and `native.fft_planning` a higher one,
  from the slowest macOS and Windows runs on main of 1 December 2026, so
  that they start early instead of finishing last. Assertions, test
  programs and runner counts are unchanged. See
  [CI](docs/develop/ci.md).
- Tests (PERF-63): `native.filter_file` counts the sound files opened when
  a single filter is chosen on a playing host (once for each of six cases
  that opened twice before, plus a stereo IR, and a 1-in, 2-out `.cfg`
  visited once) and when a list is, which plays the same entry and opens
  no more than before.
- `native.host_report` compares `fixed_text()` and `general_text()` with
  the string stream they replaced and with `printf` in the C locale for
  0 to 8 places and 1 to 8 significant digits, both signs, the edges (zero, -0,
  subnormals, the largest double, infinities, NaN), every tenth from -100
  to 100 and 5,000 random values; the VST3 window test on macOS checks that
  an unchanged report leaves the title and Status as they are and a
  changed one shows, and the Windows window test guards the same, which
  that window already did. See the
  [plug-in contract](docs/develop/plugin-contract.md#format-notes).
- CI (CI-62): a pull request that changes only the release evidence
  (`packaging/evidence/`) or `scripts/release/prepare_release.py` and its
  tests no longer builds the candidates on all four platforms (about 25
  minutes): `candidate.py` reads none of them, the publish workflow's dry
  run checks them, and lint's pre-commit runs the tests.
  `tests/ci_scope_tests.py` covers it. See
  [when pull requests build the candidates](docs/develop/ci.md#when-pull-requests-build-the-candidates).
- CI (CI-63): the Windows jobs of the native, VST3 and workload workflows
  set up and cache vcpkg's binary archives through one local action,
  `.github/actions/vcpkg-cache`, instead of three copies of the same two
  steps. The cache keys are unchanged, so existing caches still restore.
  See [CI](docs/develop/ci.md).
- Tests (PERF-45): `native.inspection` checks that the filters inspection
  hands back beside its entries are those loading each entry gives, and
  that a list that will be refused keeps none of them.
- Tests (PERF-41): `plugins.presets` compares each `.aupreset` and LV2
  `preset.ttl` byte for byte with the form a plist writer and lilv lay out,
  refuses a folder named `.vstpreset`, and feeds a named pipe exactly the
  size limit (judged as a preset) and then more (refused, and not read to
  its end).
- Robustness (ROBUST-12): three defensive checks from the second release
  audit of 0.22.0. The Windows window moves the keyboard focus to itself
  for a click on a label only when the command came from a control, which
  `vst3.editor_win` now checks. The noise estimate zeroes a silent path's
  taps: they may all be subnormal, which a CPU that does not flush them
  would still play, and the engine's plan counts them, so a filter with
  such a path longer than its others now has the noise figure of the same
  filter with that path zeroed (on x86-64 a float rounding of the figure,
  about 1e-6 dB, changes); `native.engine` checks both.
  `scripts/maintenance/delete_merged_branches.py` takes the default branch
  from its tests' stand-in for GitHub (`CONVOLVER_PULLS_JSON`) too, which
  `tests/maintenance_tests.py` now checks.
- Releases (REL-26): a package's `VERSION.txt` names the release policy's
  channel. The developer previews keep "Developer preview; production
  qualification incomplete."; a package built for any other channel, as
  1.0's production candidates will be, says "Release." instead.
  `candidate.py` passes the channel to CMake
  (`CONVOLVER_RELEASE_CHANNEL`, written by
  `cmake/ConvolverVersionText.cmake`), and `verify_artifact.py` refuses a
  staged package whose file is not exactly its version's and channel's
  text, or one sealed for a channel other than the policy's. `release.artifact` holds the CMake script and the verifier to the
  same text for both channels, and `release.candidate` checks that the
  configure command passes the channel; every candidate's seal step reads
  its staged file, so a production one is first read for real by 1.0's
  first production candidate. See
  [what a package holds](docs/develop/releasing.md#what-a-package-holds).
- Tests (PERF-42): `native.io` checks that a block decodes as each sample
  did, bit for bit, for every sample type, both byte orders and the widths
  no reader keeps, and that an empty extensible float Wave64 file decodes
  nothing (also a fuzz regression input).
- Tests (PERF-44): `native.io` counts the sound files opened when a single
  IR file plays by a default routing or is refused, and for lists with and
  without an entry a default routing fits.
- Performance (PERF-32): closed without a change. A first block of 4,096
  frames instead of 64 for the noise estimate's offline engine saved
  nothing on the measured workloads: the estimate's stages, transforms and
  multiply-adds stayed the same, and the per-frame work does not depend on
  the step. Recorded in
  [offline blocks](docs/develop/fft-measurements.md#offline-blocks).
- Tests (PERF-46): `native.limits` checks that a configuration file of each
  size around a 64 KiB piece and the 1 MiB limit reads as it is, that a
  binary file read only to refuse it stops after its first piece, and that
  an IR that cannot be resolved stops nothing in an entry passed over and
  is reported at its line in one chosen;
  `native.inspection_cli` checks the same with a symbolic link loop;
  `native.cli` checks the frame and channel an overflow names on a later
  frame of the second channel.
- Tests (HOST-17): `native.journeys` checks five journeys reverb users
  report going wrong through the layer every plug-in format shares, with
  filters whose output is known at every frame: a 30 s filter's whole tail
  at 64 and 128-frame callbacks, also after a replacement; which entry of a
  configuration list plays after a rate change and after reopening;
  Estimated on a long diffuse reverb before and after its estimate, beside
  Clip-safe; a moved IR library; and routing (a mono file on each channel,
  true stereo and a general matrix). No defect was found. The load-timing
  tests take `--small-blocks` to time callbacks at 64 and 128 frames while
  the 30 s filter loads. What the shared layer cannot show stays in HOST-17.
  See [native production tests](docs/develop/testing.md#native-production-tests).
- Benchmarks (PERF-61): `convolver_vst3_restore_benchmark` times the
  identity's hash and the tail as HostFilter now finds them.
- VST3 tests (CI-61): the adapter, its window and the SDK's memory stream
  are compiled once, as `convolver_vst3_test_adapter`, for the eight test,
  probe and benchmark programs that each compiled them before; the
  restore benchmark now has the warning flags too. A Linux sanitizer build
  with the VST3 SDK and benchmarks went from 210 compile steps to 190 and
  from 81 to 66 s on 4 cores; the shipped bundle still compiles its own
  sources, uninstrumented. The ThreadSanitizer job's check that the
  adapter is instrumented now looks for its object in the library. See the
  [build targets](docs/develop/architecture.md#build-targets).
- Tests (PERF-62): the load-timing tests judge callbacks on Windows too.
  Their audio thread now sleeps on a high-resolution waitable timer there,
  instead of waking at the scheduler's 15.6 ms tick, as much as 12–15 ms
  after a callback was due, which had left every Windows entry not qualified. Both
  Windows VST3 jobs then passed all 6 entries, with no late callback
  ([load timing](docs/develop/load-timing.md)).
- `native.compare_cli` (PERF-39) compares a three-minute 8-channel 16-bit
  file with itself and, outside Windows, checks the child's peak memory
  stays under 100 MiB; it also checks the header-only rate refusal (a
  file whose samples cannot be decoded), a difference past the limit, a
  short render and a tie beyond the first block, a file through a pipe,
  and two pipes one program writes in turn (which hung when both were
  opened before either was read).
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  0.22.27, 0.22.33 and 0.22.41: each release's example presets, the audio
  its own command-line tool and VST3 plug-in rendered, its LV2 state and its
  macOS arm64 Audio Unit state. 0.22.27's and 0.22.33's were missed when
  they were published. See [upgrade tests](tests/upgrade/README.md).
- Tests (COMPAT-1): the upgrade check asks for identical samples only from a
  build of the captured release's own version, compiled and run as the
  capture was; later versions are held to the 1e-5 bound, since a later
  engine may round differently (PERF-52 changed one of 0.22.27's renders).
  See [the checks](tests/upgrade/README.md#the-checks).
- Sound files (PERF-40): `inspect_header()` in `portable/sound_files.cpp`
  reads a file's header with one open and one walk over its chunks, and
  gives what `validate_wave()`, `extensible_wave64_float()` and
  `ambisonic_b_format()` each found before; both readers (`io.cpp` and
  `audio_toolbox.cpp`) inspect a file once as they open it. One RIFF chunk
  walker remains, `walk_riff()`, which also serves the writer's check of
  the extensible fields libsndfile wrote (`declared_extensible()`, moved
  from `io.cpp`). `validate_wave()` and `ambisonic_b_format()` remain for
  the tests, built on the inspection. `native.io` now also checks two
  damaged B-format files libsndfile still reads (an RF64 format chunk whose
  size runs past the end of the file, and a WAV whose RIFF size ends before
  its format chunk), whose marking must still keep them from playing as
  true stereo.
- Engine (PERF-60): a block computed whole now goes through the same steps
  as a spread block, with one boundary, so the engine's separate whole-block
  routine and its tests-only cost count are gone. The `accumulate` kernel
  takes a range of partitions, so spread blocks sum each run of partitions
  due at a boundary in one call, as whole blocks already did. The output is
  bit-identical: it adds in the same order as before.
- Tests (PLUG-75): `native.host` stops a search in advance (with an
  estimate cached, and with no allocation allowed), and at each allocation
  an unstopped search makes, and checks that each stoppage ends at the next
  stage, caches no estimate and keeps no claim.
  `detail::estimate_claimed()` tells the tests whether a claim is held.
- Load timing (PERF-59): the 32-bit Windows VST3 job's 30 s load failures
  (271–385 ms on 30 November 2026, 246–394 ms on 1 December) came only on
  Intel Xeon Platinum 8573C runners, where `std::isfinite(float)` in a
  32-bit build costs about 100 ns for each subnormal sample, with or without
  flush-to-zero. Samples are now checked from their exponent bits
  (`detail::finite_sample()` in `portable/denormals.hpp`), which the
  denormal tests compare with `std::isfinite` for every sign and exponent,
  with flushing on and off. The item asked for three full CI runs within
  250 ms or a documented limitation; the cause, fixed and checked on the
  processor that failed (63–80 ms), stands in for those runs. PERF-61
  (fewer passes over the taps) and PERF-62 (Windows callbacks never
  qualify) were opened from it.
- State codec (PERF-53): `encode_host_state()` also writes through a
  callback or into storage of the state's size, and `decode_host_state()`
  also reads through a callback. `native.state` checks that each gives the
  same bytes, and that streamed decoding refuses every truncation and
  flipped bit that decoding in memory refuses; for a 4 MiB filter, streamed
  encoding allocated about 1 KiB and streamed decoding the filter once.
  What the codec adds is fixed (a 4 KiB buffer on the stack and the
  callback), so the same holds up to the 64 MiB limit. `vst3.adapter`
  checks the VST3 stream's length word and refusals, and that saving
  allocates almost nothing and restoring holds the filter once (both fail
  with the earlier buffered adapter). The host-state fuzz target also
  decodes through a callback and requires the same verdict.
- Tests (CI-72): `native.fft_planning` tunes every transform size
  patiently once instead of twice, as the default tuning, and its
  time-limited exhaustive search once, with a limit of 0.1 s instead of
  0.5 s. It checks the same mechanics, and now also that the default
  tuning is patient and that time-limited exhaustive wisdom is refused, in
  23 s instead of 52 s in a Linux sanitizer build; it was the
  longest test in CTest, ahead of `native.engine` (40 s).

## [0.22.41] - 2026-12-01

The [published preview](https://github.com/jrp2014/convolver/releases/tag/v0.22.41) adds a 32-bit Windows package for 32-bit hosts beside the signed and notarized Mac installers and ZIPs.

### Added

- Packages (REL-28): a 32-bit Windows package for 32-bit hosts,
  `Convolver-VERSION-windows-x86.zip` and its unsigned installer, with the
  same VST3 plug-in, tools, examples and guides as the x64 one. It needs the
  x86 Visual C++ runtime, installs to the 32-bit Program Files and Common
  Files folders beside an x64 installation, and uses more processor time
  than the x64 plug-in. See
  [32-bit Windows hosts](docs/use/install.md#32-bit-windows-hosts).

### Changed

- Documentation (DOC-51): Convolver's window has its own page, with a
  heading for opening it, what it shows, VST3 and Windows; the plug-in
  guide keeps a short summary that links to it
  ([Convolver's window](docs/use/plugin-window.md)).
- Documentation (DOC-51): the plug-in guide gathers what differs in
  projects from earlier previews into one section, and what sets Audacity,
  GarageBand, REAPER and Ardour apart into host notes
  ([projects from earlier previews](docs/use/plugins.md#projects-from-earlier-previews),
  [host notes](docs/use/plugin-hosts.md)).
- Documentation (DOC-42): the plug-in guide explains how several tracks
  that share one room can feed one Convolver on an auxiliary bus with Mix
  at 100%, and when each track still needs its own instance
  ([settings](docs/use/plugin-settings.md#settings)).
- Documentation (DOC-50): the limits page now lists the plug-ins' 64 MiB
  limit on a saved filter, rates that are not a whole number of hertz,
  FLAC and Ogg in preview packages, a four-channel IR file chosen before the
  host gives the plug-in two channels, the settings that cannot be
  automated, LV2's missing tail report and the lack of a system-wide route
  on macOS ([limits](docs/use/limits.md)).
- Documentation (DOC-49): installing a preview package now gives the
  commands that print a download's SHA-256 checksum on macOS, Linux and
  Windows ([what a preview package contains](docs/use/install.md#what-a-preview-package-contains)).

### Removed

- Documentation (DOC-57): the user guide no longer lists or links to other
  convolution plug-ins; [other programs](docs/use/other-programs.md)
  covers only the programs that share Convolver's configurations.

### Fixed

- Processing (PERF-58): builds for 32-bit x86 compiled for SSE2 arithmetic,
  as Visual Studio compiles 32-bit Windows code by default, now flush
  subnormal numbers to zero while processing, as x86-64 and AArch64 builds
  do. They had kept gradual underflow, so quiet tails and long filters were
  slower, and `native.engine` failed there. No package published before
  REL-28's was 32-bit, and 64-bit builds compile to the same code as before. See
  [subnormal numbers](docs/develop/architecture.md#subnormal-numbers).

### For contributors

- Documentation (DOC-58): the checks left, TODO and COMPAT-1 use the signed
  0.22.33 as their baseline. The status page's check 6 keeps only the newest
  preview's candidate runs; the earlier ones moved to the
  [archive](docs/archive/releases/2026-11-30-candidate-runs.md). The macOS
  signing plan is now the maintained
  [macOS signing](docs/develop/macos-signing.md) guide for setting up and
  renewing the credentials, since signed previews are built from it.
- Documentation (DOC-47): the [November macOS test results](docs/archive/test-results/README.md)
  preserve raw engine and loading timings, host render comparisons and
  REAPER state readings alongside the dated reports.
- Releases (REL-28): `windows-x86` in the release policy; the candidate
  workflow builds it on Windows Server 2022 with `-A Win32` (its libraries
  too), `verify_artifact.py` requires x86 (14C) binaries for it, the NSIS
  script takes the architecture from the generated `architecture.nsh`, and
  a clean-machine job installs it with a 32-bit Python. The installer no
  longer has `InstallDirRegKey`, which NSIS read in the 32-bit registry view
  and which the x64 installer never wrote there, and refuses to install into
  the folder the other architecture's installation records. See
  [candidates](docs/develop/releasing.md#candidates) and
  [32-bit Windows](docs/develop/build.md#32-bit-windows).
- Documentation (DOC-57): the plan
  [edges over the leading convolution plug-ins](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#sources)
  names its sources about other products, and the engines in its
  comparison table, by title, date and commit without links. Links to the
  algorithm papers stay. [Writing rule 8](docs/develop/documentation.md#writing-rules)
  now says so.
- Documentation (DOC-57): the plan
  [edges over the leading convolution plug-ins](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#limitations-users-cite)
  drops the forum and BruteFIR links that DOC-37 added, points its three
  checks from user reports to HOST-17, and reports what users said of
  other programs without quoting disparaging words. A new
  [writing rule](docs/develop/documentation.md#writing-rules) asks for
  neutral descriptions of other programs.
- Tests (PERF-58): `native.denormals` fails on an x86 or AArch64 build that
  has no flush control.
- CI (CI-71): the VST3 workflow builds everything for 32-bit Windows
  (`-A Win32`, vcpkg's `x86-windows-static-md`) and runs the core, CLI and
  VST3 tests there, without pluginval, whose Windows release is 64-bit only.
  No 32-bit package was built or published until REL-28. See
  [VST3 tests](docs/develop/plugin-testing.md#vst3-tests).
- Documentation (DOC-56): `AGENTS.md` keeps the rules that apply everywhere
  and links to the pages that own the details (pushing and full CI,
  dependencies, lint, versioning, change fragments, supporting libraries).
  `CONTRIBUTING.md` keeps formatting, analysis and the lint checks; its
  notes on GitHub Actions versions and CI's dependency caches move to
  [CI](docs/develop/ci.md#action-versions-and-dependency-caches), and its repeats of
  the verification table, versioning and the library guide become links.
- Documentation (DOC-55): the October 2026 measurements of the uniform
  engine move from the measurements page to a
  [dated record](docs/archive/reviews/2026-10-18-uniform-engine-measurements.md),
  with anchors that send older links on; the FFT guide keeps their
  conclusions and links the record. The sources behind the host-testing
  note on Audacity's ARM64 download move to
  [their own record](docs/archive/reviews/2026-10-23-audacity-arm64-note.md),
  and the closed host findings leave the host-testing page.
- Documentation (DOC-54): the plug-in adapter contract is split in three.
  Failure reasons and what the Status, window and log say move to
  [plug-in diagnostics](docs/develop/plugin-diagnostics.md), and host
  state and preset files to
  [plug-in state and preset files](docs/develop/plugin-state-format.md);
  the contract keeps loading, replacement, bypass, settings, threads and
  the format notes, with anchors that send older links on.
- Documentation (DOC-53): the testing guide is split in three. The plug-in
  comparisons, lifecycle sequences and each format's tests move to
  [plug-in tests](docs/develop/plugin-testing.md), and failed and
  intermittent CI runs and what CI runs when move to
  [CI](docs/develop/ci.md); the testing guide keeps the native,
  historical, fuzz and release tests, with anchors that send older links on.
- Documentation (DOC-52): the implementation map gains a table of build
  targets and what each links, and a section on each plug-in adapter's
  threads, its locks and their order, and its teardown, including the
  estimator's rules; the change and test map names the playing-processor,
  host-settling, settings, estimate and VST3 sync tests, and the release
  scripts that sign the macOS candidate and check a tag's CI are named
  ([threads and locks](docs/develop/architecture.md#threads-and-locks),
  [build targets](docs/develop/architecture.md#build-targets)).
- Documentation (DOC-51): what the plug-in guides describe but nobody has
  yet tried in a host moved from those guides to the status page
  ([status](docs/project/status.md#what-the-tests-do-not-establish)).
- Documentation (DOC-49): the plug-in identities page and the adapter
  contract no longer speak of the Audio Unit and LV2 as still to come: they
  name `Convolver-au.pkg` among the macOS package names, say how the Audio
  Unit and LV2 builds take their identities from the registry, and give
  every format its Status and settings
  ([plug-in identities](docs/develop/plugin-identities.md#how-the-build-uses-the-registry)).
- Records (DOC-48): TODO's execution priorities are current again after the
  signed previews. REL-1 now waits for a production candidate and jrp's
  authorization of 1.0 rather than for the first signed preview, DOC-42 is
  ready, and HOST-13, HOST-15, PLUG-43, PLUG-45, PERF-49 and PERF-50 each
  have a row. `scripts/check_repository.py` now fails when an open item is
  in no table there ([automated checks](docs/develop/workflow.md#automated-checks)).
- FFT (FFT-8): Accelerate, Ooura and PFFFT now share the checks for
  planning options and wisdom. They accept the same options as before.

## [0.22.33] - 2026-11-30

The [published preview](https://github.com/jrp2014/convolver/releases/tag/v0.22.33) includes signed and notarized Mac installers and ZIPs for Apple silicon and Intel.

### Changed

- Plug-ins (PLUG-79): the Latency menu shows “0 frames”. The window explains
  it once with “No added delay”.
- Plug-ins (PLUG-78): A refused file or preset is identified at Choose Filter. Each window keeps the status of its own filter. The host Status parameter still reports the failed load.
- Plug-ins (DIAG-19): The editor puts the quickest fix before the explanation of what plays. The full reason and alternatives remain in the file details and Copy Diagnostics.
- Plug-ins (PLUG-76): tightened the macOS (VST3 and Audio Unit) and Windows
  (VST3) plug-in window layout. **Choose Filter** now sits directly below the
  filter facts, aligned with the filter name, with the single-line watch note
  (`Reloads when … changes.`, full filename in its tooltip and for screen
  readers) beside it. Refusal notes and diagnostic messages appear immediately
  below **Choose Filter** only when there is something to say, collapse again
  on recovery instead of keeping the tallest previous height, and still scroll
  past 200 points. Ordinary dry-path bypass no longer opens a message box
  (Status and Copy Diagnostics still say the input plays unfiltered), while
  crossover bypass and unknown-host bypass keep their visible explanation. See
  [Convolver's window](docs/use/plugin-window.md).
- Each Mac installer offers a one-account or all-users installation. It
  shows existing copies and their versions, selects both plug-ins by
  default and removes shipped files from the chosen Library when uninstalled.
- Command line (PERF-57): the filter's samples are freed once the engine is
  prepared, so a render holds one copy of the filter fewer while it runs: 11
  MiB less for a 30-second stereo IR at 48 kHz (65 to 54 MB resident on
  Linux). The peak, reached while the engine is prepared, is unchanged, and
  so is the output.
- Plug-ins (PERF-56): an instance's working buffers no longer grow with the
  largest block the host says it may send. A callback longer than 1,024
  frames is processed in chunks of up to 1,024, so a stereo instance in a
  host that declares the largest possible block (2^20 frames) holds about
  50 KiB of scratch instead of 48 MiB. A filter with fewer inputs than the
  host's bus (a 2-in, 6-out crossover on a six-channel REAPER track) is no
  longer copied whole to widen it while it loads. The sound is unchanged:
  long callbacks play exactly what shorter ones do.
- Core and plug-ins (PERF-52): trailing zero taps of either sign in a filter
  can now use fewer FFT partitions, filter spectra and input-history buffers.
  Silent paths need no filter spectra. Tail length and storage-limit checks
  still cover the full declared filter. Shortening the FFT layout can change
  sample rounding within the existing numerical tolerances.
- `--inspect` reports the active FFT size and partition counts.
  `--compare` warns when a nonzero sample difference passes its tolerance.
  At least 120 dB below both full scale and the expected peak, the difference
  is expected to be inaudible at normal playback levels.

### Fixed

- Plug-ins (PLUG-77): fixed the cramped 4-point gap between Mix and Latency in
  the macOS window when Mix's explanatory note is hidden, restoring the
  12-point form spacing used between Gain and Mix (and tightening to 4 points
  only when the Mix note is shown). See
  [Convolver's window](docs/use/plugin-window.md).

### For contributors

- Window model and editors (PLUG-76): replaced `message_slot()`,
  `layout::least_message`, `tallest_` and `filter_note_line()` with
  `message_height()` and separate watch (`watchNoteField` / `win::watch_note`)
  and refusal (`filterNoteField` / `win::filter_note`) controls; `host_report`
  omits `plays` for ordinary dry-path bypass while keeping it for silent
  (mismatched I/O) and unknown-host bypass. Updated `native.host_report`,
  `native.window_model`, `au.editor`, `vst3.editor` and the Windows editor
  tests for the watch + refusal + recovery and bypass cases.
- `HostProcessor` (`portable/host_processor.cpp`) sizes `input`, `wet`,
  `old_wet` and the share vectors to `min(maximum, 1024)` frames and loops
  over chunks inside `process()`; ramps, the crossfade and the dry delay
  carry across chunks, and a replaced filter retires at the end of the chunk
  in which its crossfade ends rather than of the callback. An output that
  overflows still resets the processor once, at the end of the callback, as
  before. Each prepared
  engine keeps its filter's input count; when the host has more inputs,
  `process()` packs the first ones into a `narrow` scratch for it (PLUG-23),
  replacing `fitted_engine()`.
- Tests (PERF-56): `long_callbacks_chunked` in `tests/native/host_tests.cpp`
  checks, bit for bit, that one long callback and 1,500-frame callbacks play
  what 256-frame ones do through a replacement, Mix and Gain changes and a
  256-frame dry delay, that one long callback at 192 kHz, where the warm-up
  and crossfade cross a chunk's end, plays what 64-frame ones do, and that a 2-in crossover with input delays on six
  inputs, replaced by a 6-in filter, plays the same in one callback as in
  64-frame ones, with its expected outputs; no callback allocates.
- Planning uses each tap's magnitude bits, so even a trailing subnormal keeps
  its partition while arithmetic runs with subnormals flushed. Tests cover
  both signs, all-zero filters, and padded paths sharing an output against
  direct double convolution and a full-length FFT plan.
- Documentation (DOC-46): the edges plan records jrp's answer to its
  decision 8, which users the reference-convolver identity leads with: the
  ranked order stays as it is in the absence of better evidence
  ([decisions for jrp](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#decisions-for-jrp)).

## [0.22.27] - 2026-11-29

The twelfth [published preview](https://github.com/jrp2014/convolver/releases/tag/v0.22.27) includes signed and notarized Mac
installers and ZIPs for Apple silicon and Intel. Windows downloads remain unsigned.

### Added

- Release candidates (REL-1) can request Developer ID signing and notarization
  for the Apple silicon and Intel downloads. The release notes identify signed
  Mac packages. See [signing a candidate](docs/develop/releasing.md#sign-a-macos-candidate).

### Changed

- Filter loading (PERF-48) sizes the temporary gain-analysis kernel from
  the paths that share an input and output. An unrelated long IR no longer
  makes short shared paths allocate a long buffer.
- Plug-in window and Copy Diagnostics (DIAG-15): Worst-case peak rounds
  the peak up and the recommended Manual gain down, each to a tenth of a
  decibel: for a filter that doubles the input it shows "up to +6.1 dB" and
  "set Manual gain to −6.1 dB or lower". At the old recommendation of
  −6.0 dB, full-scale input peaked at 1.00237. When Manual cannot go low
  enough, the message offers Clip-safe if the filter has that figure.
- Core & plug-ins (PERF-51): each convolution engine now shares one
  64-byte-aligned FFT scratch workspace across all of its partition stages and
  reuses a single spectrum buffer for forward output and inverse input (which
  never overlap). This reduces per-instance scratch memory (~150–470 KiB per
  instance depending on filter length and backend) with bit-identical output
  and better L1/L2 cache locality.
- Core & plug-ins (PERF-43): read-only FFT setup tables (Accelerate's
  `FFTSetup`, PFFFT's `PFFFT_Setup`, and Ooura's twiddle and bit-reversal
  tables) are now cached once per power-of-two size (up to 2^20) across all
  engines in the process. On macOS (Apple M5 Max, Accelerate), preparing a
  65,536-tap stereo filter dropped from 0.85 ms to 0.36 ms (2.4× faster), and
  8 stereo room-correction instances dropped from 32.73 MiB to 25.40 MiB
  (−22%) when combined with PERF-51. Output is bit-identical and
  `Engine::process` still allocates nothing.
- Documentation (FFT-6): the limits guide's processor-load table was measured again
  at 0.22.17 on GitHub's Linux and Windows runners (PFFFT) and Apple M1
  runner (Accelerate), with jrp's Apple M5 Max beside them: one table of each
  workload's share of a core, slowest buffers, preparation and memory.
  Room correction now costs about half what it did on 21 November on the
  Linux and Windows runners (which also drew other CPUs), and a full 8 × 8
  matrix at 96 kHz fits there. Memory figures now come from the Windows
  runner: on Linux the peak a run reports includes the starting script's
  own memory, which understated what a large filter adds.
  The README gains a table of measured load and states the design aims
  with current figures (accuracy about −130 dB, Latency's trade-off, idle
  after the tail, subnormals, the background gain estimate), and the
  plug-in guide's Latency figures agree with the limits guide. See
  [processor load](docs/use/limits.md#filter-length-channels-and-processor-load).
- Documentation (DOC-39): the README's front door is shorter and plainer.
  A table gives each system's download, plug-ins, window, tools,
  system-wide filtering and the hosts a person has tried. Its processor
  figure is the one the limits page gives, at most 4% of a core on four
  measured machines, and its Mac comparisons name the builds measured. The download line links the
  install guide, Try it starts from a preview package, and the version
  history and test notes are left to the status page and changelog
  ([README](README.md)). The README and your first sound in a host
  show jrp's picture of Convolver's window in REAPER on macOS, playing the
  stereo example. Your first sound in a host mentions the Gain
  modes and says that the status symbol, not the word, is green
  ([first sound](docs/use/first-sound-in-a-host.md#3-play)). Concepts
  defines tap, full scale, dry and wet, and true stereo, and no longer
  calls `auto` and `no-clip` attenuation only
  ([concepts](docs/use/concepts.md#vocabulary)).
- Documentation (COMPAT-1): before 1.0, nothing promises that presets and
  saved plug-in state keep loading in later versions. Every published
  preview's presets still do, as the upgrade tests check. See
  [old and new versions](docs/use/presets.md#old-and-new-versions).
- Plug-ins (PLUG-74): in Gain mode Estimated, the filter's noise estimate (seconds
  for a long reverb) is found on a thread of the plug-in's own. Choosing
  Estimated in the VST3 window no longer freezes the host (a 30 s reverb
  held it 1.5 s, a 120 s one 15 s), and a restore returns at once, so
  instances of different filters find their estimates at the same time
  when a project opens (four 30 s instances: 5.8 s → 1.7 s on a 4-core
  machine), and instances of the same filter share one search. Until the
  estimate is ready, Estimated plays the Clip-safe figure, never louder,
  then fades to its own. The plug-in waits for it before it starts
  processing, so an export always plays Estimated's own figure from its
  first sample. While the host renders offline, the VST3 plug-in also
  waits when it restores a project, and LV2 finds the estimate in the
  host's worker, which hosts such as Ardour run inside an offline render,
  so Estimated chosen there plays the same audio whether or not the
  estimate was found before. The Audio Unit's
  Latency changes no longer wait for an estimate either.
- Plug-ins (PERF-47): a filter's gain figures, the noise estimate behind
  Gain mode Estimated among them, are kept for the last eight filters
  loaded while the host runs, so a filter among them is not measured
  again. Another instance of the same filter, a project reopened, or
  Audacity's next Play (a fresh plug-in at every Play) uses them at once:
  restoring a 30-second stereo filter in Estimated took 1.8 s every time
  on a Linux cloud machine, and now 49 ms after the first; a 120-second one
  took 20 s, now 0.3 s. Every figure is the same as before, bit for bit.
  See [settings](docs/use/plugin-settings.md#settings).
- Plug-ins on Linux and Windows (FFT-2): the FFT is now PFFFT, built in,
  instead of Ooura. Each instance needs 19–38% less CPU on a Linux x86-64
  machine (a stereo room-correction filter at 48 kHz falls from about 0.85%
  to 0.54% of a core), the worst callbacks are about half as long, and
  filters load faster (30 s stereo, about 40% less preparation). Output
  changes by float rounding only, under 7e-7. macOS keeps Accelerate, and
  the command-line tools keep FFTW where they used it. `convolver --version`
  and the plug-ins' log name it, with the instructions it uses: `PFFFT /
  1.3.1, SSE1`. Packages ship its licence as `licenses/PFFFT.txt`. See
  [PFFFT on Linux and Windows](docs/develop/fft-backends.md#pffft-on-linux-and-windows).

### Fixed

- Plug-ins (DIAG-16): when the selected filter could not start and a later
  preset or file is refused, the window and Copy Diagnostics say which
  filter is still selected and that the output is silent, even in bypass.
- Plug-ins (DIAG-17): the window's status word tooltip (VST3 and Audio
  Unit) and the VST3 window's Bypass checkbox tooltip follow what Status
  says bypass plays. They said the input passes whatever played, so with a
  crossover, after a failed first load, or with a filter the plug-in could
  not start, the window said bypass let the audio through while Status and
  the log said the outputs were silent. They now say the outputs are
  silent, and why. See [bypass](docs/use/plugin-settings.md#bypass).
- Documentation (DOC-40): step 6 of
  [check a stereo filter in a host](docs/use/check-a-stereo-filter.md)
  now refuses the 2→6 first-use crossover; the mono echo it named plays on
  each channel of a stereo track since 0.18.29, so it replaced the stereo
  filter instead of being refused. The plug-in guide no longer says that a
  `.vstpreset` opened in the Audio Unit loses its settings (only presets
  `convolver-preset` converts to another format do), describes the Windows
  window's orange status ring and gives the eight filters whose gain
  figures are kept ([plug-ins](docs/use/plugin-settings.md#settings)); it adds a
  table of which Gain mode suits which filter. The command-line guide says
  that the Mac plug-ins read FLAC IR files, and that the tools in the
  Linux and Windows packages use PFFFT and so cannot tune FFTW plans
  ([FLAC and Ogg](docs/use/command-line-formats.md#flac-and-ogg),
  [FFTW plan tuning](docs/use/command-line-fft-tuning.md)). The
  PipeWire guide lists the `gain_mode` control
  ([PipeWire](docs/use/pipewire.md#choose-a-filter-for-each-rate)), and
  troubleshooting adds three causes of silence: a fractional host rate, a
  filter whose taps are all too small to play, and a filter with no gain
  figure ([a plug-in plays silence](docs/use/troubleshooting.md#a-plug-in-plays-silence)).

### For contributors

- DOC-37 updates the reverb comparison with published previews and measured
  engine behavior. User reports point to checks for rate changes, clipping
  advice and projects reopened after their impulse responses move.
- FFT (FFT-9): fresh PFFFT builds select the maintained fork's newest stable
  release at configure time. Candidates build the exact source in their
  archive. PFFFT 1.3.2 includes the setup allocation fix previously carried
  locally. The allocation-failure test runs against the selected upstream
  sources.
- Documentation (DOC-45): the edges plan records the identity its edges
  build, a reference convolver that is verifiable, transparent, light on
  the system and hard to surprise, from an outside analysis jrp asked to
  have documented. It lists the traits Convolver has, each checked against
  `main`, the three pillars with the EDGE and PERF items behind them, what
  the analysis would not prioritise and the order it proposes, which is
  recorded but not adopted. Which users the identity leads with is a new
  open question for jrp
  ([edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#the-identity-these-edges-build)).
- Added `detail::AlignedFloats` and `detail::FftScratch` in `portable/fft.hpp`,
  implemented across all four backends (`portable/fft_accelerate.cpp`,
  `portable/fft_pffft.cpp`, `portable/fft_ooura.cpp`, `portable/fft_fftw.cpp`).
- `RealFft::frequency()` and `RealFft::sum()` now alias one spectrum buffer,
  and `Engine::Impl` owns a single `FftScratch` (declared before `stages` so it
  outlives all FFTW plans) passed to every stage's `RealFft`.
- Updated `validate()`'s `accounted_buffer_bytes` in `portable/engine.cpp` and
  added shared-scratch round-trip tests in `tests/native/fft_tests.cpp`.
- Added thread-safe function-local table caches (for powers of two up to 2^20,
  backed by `std::shared_ptr`) in `portable/fft_accelerate.cpp`,
  `portable/fft_pffft.cpp`, and `portable/fft_ooura_transform.hpp`.
- Added concurrent multi-threaded table-cache coverage in
  `tests/native/fft_tests.cpp`.
- Measurements (PERF-2): jrp's sweep of the partition layout on an Apple M5
  Max at 0.22.17. Uniform partitions drop out from 8,192-frame blocks up;
  in the shipped non-uniform layout a largest block of 16,384 frames cost
  33% less CPU than 8,192 on a 30 s reverb, with the p99.9 callback 48
  against 26 µs, while larger blocks saved little more for much longer
  callbacks; growth 4 beat growth 2; 1.4 s filters never reach the cap.
  PERF-49 tests 16,384 on the x86-64 runners. See
  [largest block and Latency on Apple silicon](docs/develop/fft-measurements.md#largest-block-and-latency-on-apple-silicon).
- Measurements (FFT-6): jrp's paired run of PFFFT, Accelerate and Ooura on
  an Apple M5 Max at 0.22.17. PFFFT cost 10 to 28% less CPU than
  Accelerate on every real-time workload measured and prepared every filter
  faster, with the same oracle accuracy (3.1e-7 and 3.6e-7 of the peak);
  Accelerate was about 9% faster only in the noise estimate for 10 to 30 s
  reverbs. The record also gives each workload's p99 callback and memory on
  that Mac, Latency 0 against 256, idle after the tail and subnormal
  immunity there. Mac builds keep Accelerate. The Workload measurements
  ran again at 0.22.17, the first full run with PFFFT on the Linux and
  Windows runners
  ([again at 0.22.17](docs/develop/fft-measurements.md#again-at-02217-with-pffft)).
  See
  [PFFFT, Accelerate and Ooura on Apple silicon](docs/develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon).
- Scripts (CI-70): `scripts/release/tag_ci.py` takes its tag, commit and
  candidate run through argparse, so `--help` explains them instead of
  failing with a traceback, and a missing argument or `GITHUB_REPOSITORY`
  is a usage error. `scripts/fold_changes.py` leaves a link written inside
  inline code as written instead of rewriting it for the page it lands in.
  `scripts/check_format.py --fix`, which the pre-commit hook runs, checks a
  clean tree in one clang-format run instead of one per file, and checks
  file by file only when something needs formatting; what it prints and
  its exit status are unchanged. From jrp's check of a scripts audit
  ([scripts](scripts/README.md)).
- CI (CI-69): when a later push carries a passed result forward, a changed
  guide in `docs/use/` is compared with its text at the commits whose
  results stand (the earlier run's commit, and on a pull request the `main`
  commit it was merged into), read from GitHub, instead of with the commit
  before the current one. A guide whose image was removed in one commit
  and reworded in the next no longer carries the candidates' result past
  the removal; when the earlier text cannot be read, the candidates run.
  From jrp's check of a scripts audit
  ([CI triggers](docs/develop/ci.md#ci-triggers)).
- `TODO.md` records the verified parts of an external resource-usage audit
  of 29 November 2026: PERF-53 (saving and restoring a long filter's state
  with one copy of it), PERF-54 (estimates for many different filters at
  once, measured first) and PERF-55 (smoother callbacks at small buffers,
  a design sketch for jrp first). PERF-7 gains the host's silence flags, a
  fixed-size scratch and output silence noted while mixing; PERF-33 a timer
  tolerance; PERF-34 the finding that spread blocks do not call
  `accumulate()`; EDGE-12 a smaller sample encoding for saved state.
- Documentation (DOC-43): the link checker now reads the READMEs of
  `examples/`, `scripts/`, the bundled third-party libraries and each
  `tests/` area, leaving out the files kept
  from published releases under `tests/upgrade/`; it found the first-use
  examples' link to a README section that no longer exists, which now
  points to the [everyday build](docs/develop/build.md#everyday-build).
  The testing guide gives the command that runs every release script test
  module, as CI does, since CTest runs seven of them
  ([plug-in candidate checks](docs/develop/testing.md#plug-in-candidate-checks)).
  From jrp's check of a scripts audit.
- Maintenance (ROBUST-13): `workspace.sh retire-dir` on a linked worktree
  now saves its HEAD, the branch it has checked out or its detached commit,
  in `NAME-kept/refs.bundle` and moves the folder only once that bundle
  restores it. Before, it moved such a worktree without a bundle, and the
  `tidy` it suggested next pruned the registration that was the last
  reference to a detached commit. It refuses a worktree with staged
  changes, which only the worktree's index records, and a folder whose
  `.git` Git cannot read. A backup step that stops part-way removes the
  temporary refs it made. Every backup step now checks its own result, so `backup`,
  `tidy --apply` and `retire-dir` stop, with an error, when the bundle's
  content hash cannot be recorded, instead of leaving an empty
  `BUNDLE.hash` and reporting success. From jrp's check of a scripts audit
  ([the local workspace](scripts/maintenance/README.md#the-local-workspace)).
- Maintenance (HOST-18): `host_doctor.py` counts a macOS plug-in as loaded
  only when a process maps the executable its `Info.plist` names
  (`CFBundleExecutable`) in `Contents/MacOS/`. Before, any file one folder
  below `Contents/` counted, so a process mapping a signed bundle's
  `Contents/_CodeSignature/CodeResources` was reported as having the
  plug-in loaded; that is now only "opened". On Linux the executable is the
  bundle's shared library. The time it prints is now labelled as the
  executable's modification time, read from the executable rather than
  the bundle folder, and no longer described as the package's build time.
  From jrp's check of a scripts audit, before the first signed preview's
  Mac walkthrough
  ([installed plug-ins before a host test](scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- Tests (DIAG-17): `native.host_report`'s `bypass_follows_status` checks
  both tooltips against Status for a crossover, a failed first load, a
  filter that could not start, an equal-count filter, and no filter on
  equal and unequal tracks. The report carries `bypass_silence` (report
  encoding 4).
- `TODO.md` records jrp's review of 0.22.17 before the first signed preview
  as new items and extends existing ones: PLUG-75 (an estimate that stops
  before it prepares a long filter), DIAG-18 (`--compare` naming a short
  render beside a level or polarity difference), HOST-17 (five host checks
  drawn from what reverb users report) and DOC-42 (one wet instance on an
  aux bus for a shared room), with PLUG-76 (Choose Filter under the filter's
  facts, messages only when there is something to say) and PLUG-77 (the gap
  under Mix) asked for the same day. PERF-35 and PERF-29 gain the review's
  measurements, what to share and keep private, and their benchmarks
  (PERF-29 also names PERF-43's FFT tables), and EDGE-1 points to HOST-17.
  None blocks the signed preview.
- Signing (REL-25): `scripts/maintenance/signing_secrets.py` checks and
  sets the eight secrets of the `macos-signing` environment from the Mac
  that holds the exported identities. `check` imports each `.p12` into a
  throwaway keychain with the typed password and names its Developer ID,
  Team ID and expiry, then lists the environment's secrets, reviewers,
  allowed branches and tags, and repository duplicates; `set` sets the
  secrets with `gh secret set` on standard input, only after every file
  passes and you type `yes`. Run without options, each asks for what it
  needs. Tested with fake `security`, `openssl` and `gh` in
  `tests/signing_secrets_tests.py`. See
  [the macOS signing secrets](scripts/maintenance/README.md#the-macos-signing-secrets).
- Documentation (DOC-38): the build guide no longer says that the VST3
  plug-in needs no sound-file library or that a plug-in build can turn I/O
  off: it reads the file chosen in its window with AudioToolbox on macOS and
  libsndfile on Linux and Windows, where `CONVOLVER_BUILD_IO=OFF` stops
  configuration. It says that the Audio Unit and VST3 plug-in can share a
  build tree, as the Mac preview recipe builds them; that the command-line
  tools use PFFFT when a plug-in is built beside them, as in the Linux and
  Windows packages; that pluginval validates all three formats; and which
  formats each package holds. The library guide counts four FFT backends
  ([which libraries each build uses](docs/develop/build.md#which-libraries-each-build-uses)).
- Releases (REL-1): the release notes call a Mac file Developer ID signed
  and notarized only when its evidence records both, as their words say; a
  record that says signed alone counts as unsigned there. The promotion gate
  already refused such a record, so no notes change. From jrp's review of the
  signing pipeline. See
  [signing a candidate](docs/develop/releasing.md#sign-a-macos-candidate).
- FFT (FFT-7): PFFFT is a supported Mac build option beside Accelerate,
  which stays the default and what the Mac packages ship:
  `-DCONVOLVER_FFT_BACKEND=PFFFT` builds it into the CLI and every plug-in
  (NEON on Apple silicon, SSE on Intel). The Audio Unit then carries PFFFT's
  and Ooura's notices inside the component, as it does its own (an Ooura
  build carries Ooura's), and `au.bundle` checks them. The Audio Unit
  workflow builds and tests the component with PFFFT too. Its first run
  ended `au.adapter` once with an uncaught `std::bad_alloc` in its
  out-of-memory loop (the re-run passed), most likely a forced failure
  landing in AudioToolbox after the Latency work logged; failures are now
  forced only while the work holds the unit's lock. See
  [PFFFT](docs/develop/fft-backends.md#pffft-on-linux-and-windows).
- Upgrade tests (COMPAT-1): the published 0.19.21's and 0.22.10's files are
  kept in `tests/upgrade/0.19.21/` and `tests/upgrade/0.22.10/`: each
  release's example presets and first-use examples, the audio its own CLI
  and VST3 plug-in rendered from them, the state its LV2 plug-in saved, and
  the `ClassInfo` its Audio Unit saved (captured on a macOS 26 runner), so
  `upgrade.cli`, `vst3.upgrade`, `lv2.upgrade` and the Audio Unit
  workflow's state check test every later build against them. Their renders
  and LV2 state match 0.18.29's byte for byte; their `.vstpreset` files and
  Audio Unit state differ, since from 0.19.21 a preset carries its own name. See
  [files from released builds](tests/upgrade/README.md).
- CI (CI-68): the regression workflow's clang-tidy comment names both
  vendored FFTs in `portable/third_party/` (PFFFT, since FFT-2, and
  Ooura's), which the analysis leaves out. A check of every workflow found
  the other comments in step with what they run: action tags (ccache's
  pinned commit is the v1.2.26 its comment names), runner images and FFT
  backends.
- `HostEstimator`, `search_estimate()`, `finish_estimate()` and
  `estimate_ready()` (`portable/host_estimator.hpp`), with
  `HostFilter::find_estimates_later()`, `estimate_wanted()` and
  `estimate_found()`; `detail::estimate_attenuation()` takes a stop flag,
  read between blocks of noise, which changes nothing when unset. Every
  adapter keeps one estimator per instance and stops it before teardown.
  `detail::claim_estimate()` lets one search at a time find each filter's
  estimate. A search hands what it found (`HostEstimateFound`) straight to
  the instance that asked, through the estimator's callback and
  `finish_estimate()`, so other filters pushing it out of the cache
  cannot lose it; LV2's `work()` finds the estimate in place
  (`EstimatesInPlace`). `native.host`'s `estimate_searched` case checks the search,
  its answer for the right filter only, `finish_estimate()` (also under a
  lock the earlier search's callback waits for, with a watchdog), an
  estimator destroyed mid-search, one search for two instances of a filter
  and the stop flag; `vst3.adapter`'s `estimate_waits` case checks that an
  activation and a `kOffline` restore play the estimate from the first
  block with an empty figure cache; `estimate_searched` also delivers an
  estimate pushed out of the cache, and `lv2.adapter`'s `estimate_offline`
  renders Estimated chosen offline cold and warm and compares them (both
  reproductions from john's audits); the VST3 tests wait for the
  "estimate is ready" log line (`test_log::wait_for()`). Timings in
  [load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22).
- Releases (REL-24): drafting a release requires the latest manual run of
  each full CI workflow on the candidate tag and commit to pass. A failed,
  cancelled or unfinished run now blocks the draft even if an earlier run passed.
- `portable/figure_cache.hpp` keeps `HostFilter`'s figures (peak, noise
  gain, tail, silence, and the estimate once found) for the last
  `figure_cache_size` (8) filters accepted in the process, keyed by
  `configuration_identity()` and a second hash keyed at random once per
  process, both found in one pass (`detail::filter_key()`), which makes a
  file made to take another's figures impractical (FNV-1a alone can be
  made to collide). Unlike the same-filter test (PLUG-38), it keeps no copy
  of the filter to compare. In
  Manual a cached estimate stays out of `gains()`, as before, and choosing
  Estimated takes it from the cache. `native.host`'s `figures_cached` case
  checks the figures against `filter_gains()`, sharing between instances,
  the Manual-then-Estimated order, how many estimates are found, eviction
  and parallel loads; `allocation_failures` runs its limits with the cache
  cold and warm. Timings in
  [load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22).
- FFT (FFT-2): `-DCONVOLVER_FFT_BACKEND=PFFFT` builds PFFFT v1.3.1,
  vendored in `portable/third_party/pffft/` with its notices (`NOTICE.txt`,
  installed as `licenses/PFFFT.txt` in packages and in
  `share/doc/Convolver/licenses/` by `cmake --install`) and one local
  change: `pffft_new_setup` returns `NULL` when an allocation fails, where
  upstream writes through it, so running out of memory while a filter is
  prepared throws `std::bad_alloc` instead of crashing. Behind `RealFft` in
  `portable/fft_pffft.cpp`: ordered real transforms, SSE without FMA on
  x86-64, NEON on 64-bit ARM (which fuses multiply-adds, as upstream ships
  it), hidden symbols, transforms under 32 points through
  Ooura. `AUTO` chooses it for plug-in builds on Linux and Windows, and the
  release policy for the Linux and Windows candidates. `FFTW`, `ACCELERATE`
  and `OOURA` stay selectable; Ooura's transform moved into
  `portable/fft_ooura_transform.hpp`, shared by both built-in backends, with
  bit-identical output. A PFFFT build enables C and takes the C compiler
  beside the C++ one unless one is named. New `pffft` CMake presets. See
  [FFT backend](docs/develop/build.md#fft-backend).
- Tests and CI (FFT-2): every native Linux and macOS job builds and tests
  PFFFT and compares its CLI output with FFTW's, and clang-tidy checks the
  built-in backends' adapters; `native.fft` checks 32 points, PFFFT's
  smallest, and 131,072; `vst3.fft_symbols` and `lv2.fft_symbols` refuse an
  exported PFFFT symbol; `package_smoke.py` and `verify_artifact.py` require
  `licenses/PFFFT.txt` and `licenses/Ooura.txt` in a PFFFT package, and
  the consumer install test the same files in an installation;
  `native.pffft_allocation` fails each of PFFFT's allocations in turn;
  release candidates keep debugging symbols for PFFFT's C code, record its
  C flags and refuse nonportable ones there too; both sanitizer jobs
  instrument it; the workload job measures PFFFT on Linux and Windows. Measurements:
  [PFFFT, Ooura and FFTW on Linux](docs/develop/fft-measurements.md#pffft-ooura-and-fftw-on-linux).
- Tests (CI-67): the macOS and Windows window tests' Mix-note case take
  their shared host setup (a six-channel track, a saved 2→6 crossover
  restored, processing set up and activated, and the teardown) from
  `SurroundCrossover` in `tests/vst3/view_host.hpp`, beside the shared test
  host, instead of repeating it. Each test still attaches its own native
  view, refreshes it and checks its own Mix controls, note and Host
  channels row ([plug-in format tests](docs/develop/plugin-testing.md#plug-in-format-tests)).
- Tests (GAIN-5): `native.cli`'s check that a silent filter prints no gain
  figure looks for the labels GAIN-4 introduced, `no-clip gain` and
  `optimum gain`; it looked for "attenuation", which GAIN-4 removed, so it
  passed whatever was printed. From John's second external audit of
  28 November 2026.

## [0.22.10] - 2026-11-28

The eleventh published preview, for macOS, Windows and Linux, unsigned,
after two external release audits of 0.22.0: the command line picks the
output's file type from its name and reports its gain figures as gains; a
filter that plays as silence gets a warning; the Windows window gains the
macOS window's tooltips; fixes to VST3 and Audio Unit restores, bypass and
Status; `convolver-preset` names and redirected files; quicker gain figures
for long filters; the macOS uninstaller removes itself; and a smaller C++
library package
([release](https://github.com/jrp2014/convolver/releases/tag/v0.22.10)).

### Added

- Command line (IO-18): `convolver -h` is short for `convolver --help`
  (also after `--inspect` and `--compare`), and `convolver-preset --version`
  gives the tool's version, as `convolver-equalizer-apo --version` does
  ([command line](docs/use/command-line.md),
  [presets](docs/use/presets.md)).
- Documentation (DOC-29): a new page,
  [free impulse responses to try](docs/use/free-impulse-responses.md),
  lists free reverb collections (OpenAIR, EchoThief, the MIT IR Survey,
  Voxengo's free impulses, Queen Mary's C4DM room impulse responses, and
  the Aachen and BUT research databases) with their download pages,
  licences and file layouts, and says how Convolver plays each, including
  a `.cfg` that plays a B-format file's W channel as a mono reverb. The
  README points to it.

### Changed

- Command line (IO-24): without `--output-format`, the output's extension
  picks the file type: `.flac` writes 24-bit FLAC (FLAC has no float type),
  and `.rf64`, `.w64`, `.aif`, `.aiff`, `.aifc`, `.caf`, `.raw` and `.pcm`
  write 32-bit float in that container. `.wav`, `.wave` and names without a
  known extension are still 32-bit float WAV. `out.flac` was a WAV file
  before, with DIAG-14's warning; that warning now comes only when
  `--output-format` names another type than the name. A build without FLAC
  refuses an output named `.flac` before any file is created
  ([output formats](docs/use/command-line-formats.md#output-formats)).
- Command line (GAIN-4): `--gain-db no-clip` and `--gain-db auto` report
  `no-clip gain` and `optimum gain` instead of `no-clip attenuation` and
  `optimum attenuation`. The figure is a gain, as `--gain-db` takes it, so
  a positive one amplifies; "attenuation" read the sign the wrong way round.
  The figure and the samples are unchanged
  ([gain](docs/use/command-line.md#gain-and-attenuation)).
- Command line (PERF-38): a filter or configuration read from a pipe is
  written to its private temporary file as it arrives, instead of being
  held whole in memory first. The size limit and each message's wording
  are unchanged; when a pipe is too large and the temporary folder is also
  missing or full, the folder is now the one reported.
- convolver-preset (PERF-37): an output path that already exists is
  refused before the filter is read, so the message comes at once rather
  than after a long filter has been decoded and encoded.
- convolver-preset (PERF-36): writing a `.vstpreset` no longer copies the
  whole encoded filter an extra time; the file's bytes are the same.
- Documentation (DOC-33): the preset guide now says up front that a mono
  filter (one input, one output) plays separately on each channel of a
  track with as many outputs as inputs, so a mono reverb IR needs no
  stereo copy; its opening had said a preset's outputs must match the
  host's ([plug-in presets](docs/use/presets.md)). The command-line
  guide gives `--compare`'s size limit: 67,108,864 samples per file,
  counting every channel, about 2 minutes 55 seconds of 8 channels at
  48 kHz ([comparing two files](docs/use/command-line-checks.md#comparing-two-files)).
- Command line and plug-ins (DIAG-14): when a filter is refused only for its
  sample rate, an IR file's explanation no longer describes how channels are
  routed (which, for a mono IR file and mono audio, read "it needs audio with
  1 channel; a one-channel file filters every channel"); it says the file
  needs audio at its rate
  ([troubleshooting](docs/use/troubleshooting.md#filters-and-configurations)).
- Command line (DIAG-14): `convolver` warns when the output's name says one
  file type and `--output-format` (or the default, `wav-float`) writes
  another, such as a WAV file named `out.flac`; the file is still written
  as before ([output formats](docs/use/command-line-formats.md#output-formats)).
- Command line (DIAG-14): `convolver --validate` names an IR file or
  configuration once in a refusal for the requested rate or channels, not as
  "ir.wav: ir.wav cannot be used", and the note after a failure part way through standard output
  starts a sentence of its own.
- Equalizer APO export (DIAG-14): `convolver-equalizer-apo` refuses an
  argument that starts with `-` other than `--help`, `-h` and `--version`
  alone, instead of creating a folder named after it (such as `--output`);
  write `./-name` for a name that starts with `-`
  ([Equalizer APO](docs/use/equalizer-apo.md)).
- C++ library (IO-21): `worst_case_peak()` validates its configuration as
  every other public function taking one does: it throws
  `std::invalid_argument` for a non-finite tap (which gave a peak of 0), a
  route to a channel the filter lacks or a missing sample rate, and
  `std::length_error` for a filter beyond the storage or delay limits.
  `on_each_channel()` refuses more than `max_channel_count` channels before
  allocating for them, and `Route::channel`, `AudioInfo::sample_rate` and
  `AudioInfo::channels` start at 0 rather than undefined
  ([package guide](docs/develop/library.md#writing-files)).
- VST3 window on Windows (PLUG-73): it now gives the tooltips the macOS
  window gives: all of a long filter name, the filter's taps over its
  length, all of a long speaker list, and what each Audio fact means over
  its label, value and note. The status word is in the ordinary text
  colour, as on macOS, with the colour on its dot, which is filled for
  Active, Load failed and Fault and a ring for Waiting, Bypassed and No
  filter, as macOS draws filled and outline symbols. See
  [Convolver's window](docs/use/plugin-window.md).
- VST3 and Audio Unit (PLUG-69): a filter that plays as silence, because
  every tap of its IRs is zero or below the smallest normal float, now gets
  the same warning as on the command line (ROBUST-11). The Status text says
  "The filter plays as silence", and the window and the Convolver log say
  why and what to check. The filter still loads and plays, silently. LV2,
  which has no Status text or window, does not warn. See
  [plug-ins](docs/use/plugins.md#channels).
- C++ library (REL-19): from 1.0, `find_package(Convolver 1.x)` accepts any
  later 1.x version (CMake's `SameMajorVersion`); before 1.0 a version you
  ask for still matches only the same minor version. The package guide's
  examples no longer name the long-gone 0.13
  ([versioning](docs/develop/versioning.md#minor-and-major-versions)).
- Plug-ins (PLUG-70): saved state keeps 4 KiB, up from 256 bytes, of its
  64 MiB limit for the plug-in's settings and a preset name, so that later
  versions can save more beside the filter without refusing a filter this
  one accepts. The largest filter a plug-in accepts is 960 samples shorter:
  just under 16,776,192 samples counting every impulse response together.
  A project or preset saved by an earlier version (up to 0.19) whose filter is within
  960 samples of the old limit no longer opens: it is refused with the
  "too large to save" explanation, which now says so, and the filter
  already playing is kept; it is never shortened. Every other project and
  preset from earlier previews opens as before
  ([size limit](docs/use/plugin-filters.md#when-a-filter-does-not-fit)).
- Audacity: the guide now says that a long filter delays the start of
  playback. On an M5 Max with Audacity 4.0.2 and Convolver 0.19.21, a 30 s
  stereo filter added about 0.12 s from Play to first sound and a 120 s
  filter about 0.40 s, compared with no effect, on each Play
  ([in Audacity](docs/use/first-sound-in-a-host.md#in-audacity)).

### Removed

- C++ library (IO-20): the package no longer installs
  `libconvolver_configuration` or exports `Convolver::configuration`. The
  `.cfg` loader it held is now inside `libconvolver_io`, so the installed
  package exports only `Convolver::core` and `Convolver::io`. A consumer
  that linked `Convolver::configuration`, which had no headers of its own
  and which the guide said not to link, links `Convolver::io` instead
  ([package guide](docs/develop/library.md)).
- C++ library (IO-18): `io.hpp` no longer declares the `OutputFormat`
  shorthands, `output_encoding(OutputFormat)`,
  `container_bits(OutputFormat)`, the `AudioWriter` constructor that took an
  `OutputFormat`, or `Pcm16Quantizer`, which previews up to 0.19 installed.
  To move off them, use an `OutputEncoding` in place of each shorthand, and
  in place of `output_encoding(format)`:
  - `OutputFormat::wav_float`: `OutputEncoding{Container::wav, SampleType::float32}`;
  - `OutputFormat::wav_pcm8`, `wav_pcm16`, `wav_pcm24` and `wav_pcm32`:
    `OutputEncoding{Container::wav, SampleType::pcm8}` (still unsigned
    8-bit in WAV), and the same with `pcm16`, `pcm24` and `pcm32`;
  - `OutputFormat::raw_float`: `OutputEncoding{Container::raw, SampleType::float32}`;
  - `container_bits(format)`: `container_bits(encoding.sample)`;
  - `Pcm16Quantizer`: `Quantizer(channels, 16, options)`, whose
    `quantize()` gives `std::int32_t` values in the 16-bit range
    ([package guide](docs/develop/library.md#writing-files)).
- Presets (IO-18): `convolver-vst3-preset`, the older name of
  `convolver-preset` that source builds with VST3 still built, is gone;
  give `convolver-preset` the same arguments, naming the output
  `.vstpreset`, since it chooses the format from the extension and refuses
  an unknown one. Its success message also differs. Presets it made still load
  ([presets](docs/use/presets.md)).
- C++ library (REL-19): the installed CMake package no longer includes the
  plug-ins' host layer: the header `convolver/host.hpp` and the target
  `Convolver::host` (`find_package(Convolver COMPONENTS host)`). The
  previews up to 0.19 installed them; this is everything they declared,
  which preview users of the C++ library lose:
  - processing and loading: `HostProcessor`, `HostFilter`, `HostLayout`,
    `set_host_rate()`, `host_rate_text()`, `same_rate()`, `HostPlayback`,
    `filter_playback()`, `unfiltered_playback()`,
    `unfiltered_configuration()`, `HostRequest`, `HostRequestKind`,
    `HostFilterSource`, `HostLoadCheck`, `HostChange`, `HostActivation`,
    `SupersededRequest`, `filter_file_name()` and `max_filter_name_bytes`;
  - settings and gain: `HostSettings`, `min_gain_db`, `max_gain_db`,
    `host_latencies`, `default_host_latency`, `GainMode`,
    `gain_mode_count`, `gain_mode_name()`, `FilterGains`, `filter_gains()`
    and `applied_gain_db()`;
  - saved state: `HostState`, `HostStateView`, `view_of()`, `HostSnapshot`,
    `encode_host_state()`, `decode_host_state()`,
    `encoded_host_state_size()`, `host_state_size_error()`,
    `HostStateHeader`, `decode_host_state_header()`,
    `host_state_header_bytes`, `NewerHostState`, `same_host_state()`,
    `max_host_state_bytes`, `host_settings_room_bytes`,
    `max_preset_name_bytes` and `storable_preset_name()`;
  - routing and comparison: `same_configuration()` (both overloads),
    `configuration_identity()`, `routing_sentence()`,
    `true_stereo_routing()`, `plays_on_each_channel()`, `ignored_inputs()`
    and `speaker_notice()`;
  - status and faults: `HostStatus`, `HostStatusLine`, `max_status_text`,
    `host_status()`, `host_status_value()`, `HostDrySignal`,
    `dry_signal_rule()`, `dry_signal_before_host()`, `no_dry_reason()`,
    `HostFailure`, `HostFailureKind`, `HostFaults`, `HostFaultReport` and
    `fault_message()` (both overloads).
  They change with the plug-ins, so they are not a library API; asking for
  the `host` component now fails with a message saying so. The installed
  library is `Convolver::core` (`engine.hpp`) and
  `Convolver::io` (`io.hpp`, `inspection.hpp`). To move off them: a program
  that used `HostProcessor` for planar buffers can call `Engine::process`
  with interleaved buffers; `worst_case_peak()` and
  `estimate_attenuation()` in `engine.hpp` give what `filter_gains()` did;
  `Configuration`'s own fields give its routing. A program that needs the
  host layer itself can build Convolver from source with
  `add_subdirectory`, where `Convolver::host` remains, unversioned and
  unsupported as an API
  ([package guide](docs/develop/library.md#installed-package)).
- C++ library (REL-19): the installed package no longer includes
  `convolver/advice.hpp` and `convolver::Advice`, a message in its parts,
  which the previews up to 0.19 installed but no installed header uses. A
  program that read them can read the same parts from an exception's
  `what()`: the problem, then one labelled line each for the cause, fix and
  note ("Cause: ", "Fix: ", "Note: "). A structured diagnostic API may come
  in 1.x if a caller needs one.

### Fixed

- convolver-preset (IO-23): without `--name`, a preset's name drops only
  its format's ending, as the help says: `Concert.preset.aupreset` is
  named `Concert.preset` and `Only.preset.vstpreset` `Only.preset` (both
  lost `.preset`); only an LV2 bundle's `.preset.lv2` goes whole.
- `--compare` and convolver-preset (IO-23) read a file redirected to
  `/dev/stdin` (or given as `/dev/fd/N`) as that file, as rendering and
  `--inspect` already did. On every platform, a preset made so now keeps
  the filter file's name (it was `stdin`), finds a `.cfg`'s IR files beside
  it, and converts a redirected `.vstpreset`; on macOS, such a WAV is no
  longer reported as an unknown format.
- VST3 (VST3-34): a host that passed a parameter value that is not a number
  (NaN) could crash the plug-in: the Latency and Gain mode conversions
  turned it into an index far past their lists, for example when the host
  asked for Latency's or Gain mode's text, and Gain's and Mix's text read
  "nan". Such a value now counts as the parameter's default, as it already
  did on the Audio Unit, in every conversion and text the plug-in gives the
  host, and the controller refuses to store one. No change for any other value
  ([plug-in contract](docs/develop/plugin-contract.md#settings)).
- Audio Unit (AU-21): when a filter file is chosen in the window, the
  host's listeners are now told that the plug-in's state, present preset
  and chosen file have changed on the host's main thread, as the plug-in's
  other notifications already are. Before, a host that passed the choice
  on from another thread had its listener list read on that thread, which
  could happen while the host's main thread was changing the list.
- macOS installer (REL-22): `uninstall.sh` now removes itself, so
  `/Library/Application Support/Convolver` no longer stays behind, holding
  only the uninstaller, once everything else is removed. A folder holding
  files of your own is still kept ([install](docs/use/install.md)).
- C++ library (IO-22): a `Quantizer` moved from could write past its storage
  on the next `quantize()`, as the implicit move emptied its buffers but kept
  its channel count. A move now leaves the source with no channels, so it
  writes zeros until it is assigned again; moves still do not allocate or
  throw. `io.hpp` also says that the quantizer ignores
  `QuantizationOptions::valid_bits`
  ([package guide](docs/develop/library.md#writing-files)).
- C++ library (IO-19): a core-only installation over an earlier full one no
  longer satisfies `find_package(Convolver ... COMPONENTS io)` with the
  earlier version's I/O library left in the folder. The package file now
  records whether its own build included `io`, and a request for it fails
  saying the package was built without it
  ([package guide](docs/develop/library.md#what-verifies-the-package)).
- VST3 (VST3-32): a project or preset that holds a Latency the plug-in
  could not apply earlier (out of memory, say) now tries it again when it
  is restored, as the Audio Unit does; until now the plug-in took it as the
  Latency already in use and kept the old one until the next start.
- VST3 (VST3-32): with a host that pairs the plug-in's two halves on
  another thread than its window's, the plug-in's Gain, Mix and Bypass
  could keep values the plug-in was not playing until the next restore, and
  the halves' pairing raced with the host's own calls. Found by the
  pre-1.0 review of 0.19.21. See the
  [adapter contract](docs/develop/plugin-contract.md#status-and-log).
- VST3 (VST3-32): a host that moved the plug-in's controls to another
  instance was asked to restart it for that instance's latency as if it
  had changed.
- VST3 window on Windows (PLUG-68): clicking the Gain or Mix trackbar after
  typing a value in its box, without pressing Return, set the typed value
  first (or beeped at text that is not a number) and then the click's own
  value: two changes in the host's undo, or a beep and the change. The click now drops the unfinished
  typing, as moving a slider does on macOS, so it is one change.
- Audio Unit (AU-20): switching bypass while the plug-in was busy (for
  example applying a Latency or Gain mode change) could leave the
  host's Status display and Convolver's window saying the old bypass
  setting when no filter was loaded, a load had failed or the filter was
  waiting for the host's settings. The Status line is now refreshed and the
  host and the window are told once the plug-in is free, whatever the
  Status value.
- Plug-ins (ROBUST-9): when the host started the plug-in and its processor
  could not be built, and memory then ran out while Convolver recorded why,
  the Status could read Active although nothing played (an LV2 instance
  played silence, VST3 and the Audio Unit refused the start). The failure is
  now recorded before anything is allocated for its message, so the Status
  says Load failed, as ROBUST-7 already did for a failed load. Found by the
  pre-1.0 review of 0.19.21. See the
  [adapter contract](docs/develop/plugin-contract.md#states-and-transitions).
- Command line (ROBUST-10): with `--gain-db no-clip` and float output, a
  sample that the convolution's float rounding takes a hair over full scale
  (about 1.0000001 for full-scale DC through a filter of 9,600 taps of 1.0)
  is no longer put down to input beyond full scale. Up to 2^−16 over, the
  note says the overshoot can be that rounding and that 0.001 dB more
  attenuation keeps it within full scale. See
  [file rendering](docs/use/command-line.md#file-rendering).
- Command line, plug-ins and library (ROBUST-11): a filter that plays as silence,
  because every tap is zero or below the smallest normal float (which
  processing reads as zero), now gets a warning when the command line loads
  it, and `--gain-db auto` and `no-clip` give it no figure, so the gain
  stays at 0 dB. A filter of such tiny taps used to be given an
  "attenuation" of hundreds of decibels, worked out from taps that
  processing never uses. `worst_case_peak()` and `estimate_attenuation()`
  now count taps below the smallest normal float as zero, so the plug-ins'
  Estimated and Clip-safe figures for such a filter are 0 dB, as for any
  silent filter. See
  [gain and attenuation](docs/use/command-line.md#gain-and-attenuation).

### For contributors

- Tests (CI-66): the libsndfile and AudioToolbox reader tests take their
  hand-written mono 24-bit WAV layouts (IO-10's unpadded and unsized files)
  from one builder, `tests/native/riff_wave.hpp`, beside the Wave64 one,
  instead of each assembling the same bytes. A newly found layout can be
  tried on both readers from identical bytes; the builder stays independent
  of Convolver's writer, and each test still runs its own reader and checks
  samples and refusals itself
  ([native tests](docs/develop/testing.md#native-production-tests)).
- Release (REL-23): the production gate refuses evidence whose `record` is
  not an `https://` address with a host and no spaces; a bare `https://`
  passed as a GarageBand test's record, and the release notes then linked
  the test to nowhere. It also refuses a production release whose policy
  `channel` is `developer-preview`, or any platform whose files were built
  for another channel than the policy's: each candidate platform record now
  carries the channel from its artifact manifest (REL-21). Previews are
  checked as before. `gate_tests` covers both, and the new tests fail on the
  gate before this change. From John's external release audit of
  28 November 2026
  ([production gates](docs/develop/releasing.md#production-gates)).
- Gain figures (PERF-31): `detail::kernel_sums()`, which gives the
  worst-case peak and the noise estimate's gain for **No clipping**,
  **Estimate** and the plug-ins' gain figures at every filter load, sums an
  input and output joined by one path straight from its taps, as nearly
  every real filter is, and allocates its buffer as long as the longest
  impulse only when two paths join the same pair, still in one pass over
  the paths for each pair. The figures are
  bit-identical where the compiler does not fuse multiplies and adds by its
  own choice (Clang, and GCC without FMA); with GCC's default fusion and FMA
  the noise figure may differ in its last bit, far below the float gain's
  resolution, so no gain changes. Timed alone on a 4-core Linux cloud
  machine for a 120 s stereo filter at 48 kHz, it fell from 50–57 ms to
  17 ms, and a 32 × 32 matrix with two 256-tap paths for each pair stays at
  about 6.6 ms; `native.engine` now checks that one path for each pair allocates
  nothing and that such pairs give the same peak as summing each kernel
  whole, and the same noise gain to within 4 parts in 10^16
  ([load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
- Tests (CI-65): the CMake package consumer cases now say what they prove.
  A case that asks for a missing component (`packaging.consumer.missing-host`,
  `missing-io`, `missing-component`, `stale-io`) ends once configuration has
  refused it; it no longer builds an empty project and runs CTest on zero
  tests. Each such case now also requires that the package was found and
  that its refusal names the component, so a package that is not found at
  all no longer passes `missing-io` or `missing-component`, and the case
  fails unless the consumer project reports that every check passed. Every
  consumer that is built runs CTest with `--no-tests=error`, so losing
  `consumer.convolution` turns the case red instead of passing with nothing
  run ([package tests](docs/develop/library.md#what-verifies-the-package)).
- Saved state (PERF-30): `decode_host_state()` copies each impulse's
  samples in one `memcpy` on a little-endian system, the reverse of the
  encoder's single append (PERF-25), instead of one `push_back` per sample;
  other systems still read a word at a time. `same_configuration()` compares
  each impulse's samples with one `memcmp`, still by their bits, so a signed
  zero still tells two filters apart (`native.state` now checks one in a
  tap). The bytes saved and the filter decoded are unchanged. Timed alone
  on a 4-core Linux cloud machine for a 120 s stereo filter at 48 kHz,
  decoding fell from 38 ms to 33 ms and the comparison from 11 ms to 5 ms,
  too little to show in a whole plug-in restore
  ([load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22)).
- Tests (IO-24): `native.cli` renders each extension without
  `--output-format`, checks that the file matches the same render with the
  format named, that a `.flac` output accepts dither and a float one refuses
  it, and that a build without FLAC refuses `.flac`. The warning test now
  gives `--output-format`.
- Tests (GAIN-4): `native.cli` and `native.torture` read the figure from the
  new label.
- `PipedFilter::copy()` in `portable/main.cpp` creates the private folder
  first, then copies the pipe in 64 KiB reads with the same limit, removing
  the folder before reporting a read failure, a filter over the limit or a
  write failure. `tests/native/cli_tests.py` covers a missing temporary
  folder and, under a file-size limit, a copy that fails part-way; the
  read-failure and over-limit paths were checked by hand (a socket given as
  the filter, and a pipe of 513 MiB and one byte).
- `make_presets()` checks each output for an existing path as it checks
  the output's format; writing still creates each one only if it is new.
  `tests/plugins/preset_tests.py` gives a missing filter and an existing
  output and requires the existing-path message.
- `vst3_file()` in `portable/presets.cpp` appends the component state's
  length and the encoded state straight into the file buffer instead of
  building `component_bytes()` first. Checked byte-identical against main's
  `convolver-preset` for a 3-second stereo WAV, as well as by
  `tests/plugins/preset_tests.py`.
- `default_name()` in `portable/preset_main.cpp` takes the output's format;
  `make_presets()` and `compare_cli.cpp`'s `read()` go through
  `cli::readable_path()` (IO-17), and `convolver_preset_tool` now builds
  `portable/cli_files.cpp`. `tests/plugins/preset_tests.py`
  `default_name_tests` covers the names and a filter redirected to
  `/dev/stdin`; `tests/native/cli_tests.py` covers `--compare /dev/stdin`
  ([presets](docs/use/presets.md),
  [command line](docs/use/command-line.md)).
- CI (CI-64): the candidate workflow's release contract check runs
  `python -m unittest discover -s tests/release -p '*_tests.py'` instead of
  naming the 12 test files, so a new `tests/release/*_tests.py` runs without
  a workflow edit, one run reports every failure, and a run that finds no
  test fails. The same 176 tests pass as before
  ([candidate checks](docs/develop/testing.md#plug-in-candidate-checks)).
- `TODO.md` records the release audits' remaining performance and CI
  findings as PERF-39 to PERF-46, CI-61 to CI-63 and ROBUST-12, none of
  which blocks 1.0, and asks for PERF-30 and PERF-31 to be measured as
  Audacity's time from Play to first sound.
- Tests (VST3-34): `vst3.adapter` passes NaN to the conversions,
  `getParamStringByValue`, `normalizedParamToPlain`, `plainParamToNormalized`
  and `setParamNormalized` for every parameter; before the fix the sanitizer
  build stopped at an out-of-bounds read of `host_latencies`, and the SDK's
  list parameter threw `std::out_of_range` for Gain mode's text. From Claude's audit of 0.22.0.
- Tests (DIAG-14): `native.cli` checks each message and that RF64 named
  `.wav`, W64 named `.w64` and a name without an extension give no warning;
  `export.equalizer_apo` checks the refused options. From Claude's audit of
  0.22.0.
- Host testing (HOST-16): the host doctor no longer reports a program
  still running an earlier copy of another plug-in that is merely named
  Convolver; it checks only bundles whose identity is Convolver's, as its
  listing already said. A bundle whose identity cannot be read is still
  reported as a problem, but is no longer checked for running copies
  ([host doctor](scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
  `tests/host_doctor_tests.py`
  `test_another_bundle_still_loaded_is_not_a_problem` covers both cases.
- `Effect::load_file` sends `kAudioUnitProperty_ClassInfo` and
  `kAudioUnitProperty_PresentPreset` through `tell_listeners()` with two
  new notice bits, instead of calling `PropertyChanged` on the calling
  thread. `Effect` also overrides `PropertyChanged`, so that AUBase's own
  notice that `load_property` (64002) was set, sent by
  `AUBase::DispatchSetProperty` after `SetProperty` succeeds, goes the
  same way when it is raised off the main thread. `au.adapter`
  `chosen_file_notices` chooses a file from another thread and requires
  all three notifications, on the main thread only, then on the main
  thread at once. Compiled and run only by the macOS CI jobs. AUBase's
  notices for a host's calls to standard properties are unchanged
  ([plug-in contract](docs/develop/plugin-contract.md#status-and-log)).
- Tests (REL-22): `installer_tests` runs the generated script from its
  installed place and requires the folder gone, and `macos_installer.py`
  requires the same after a real install and uninstall. From the second
  audit of 0.22.0 (§2.1).
- Release (REL-21): a full release's notes no longer say "Each preview's
  changes" or send feedback to the Preview feedback form (they link the
  issue chooser), the artifact manifest records the release policy's
  `channel` rather than a fixed `developer-preview`, which the policy check
  now requires, and the debugging symbols' `README.txt` no longer calls
  every build a preview. Previews read as before. The packaged guides'
  developer-preview notices stay while Convolver ships previews; removing
  them is listed under REL-1. From the second audit of 0.22.0 (§1.4)
  ([releasing](docs/develop/releasing.md#production-gates)).
- Release (REL-20): the production gate and the release notes read the same
  validated host record. A release evidence file whose host test gives
  `host`, `host_version` or `os_build` as anything but non-empty text (the
  audit's `["7.86"]` passed qualification, then made the notes raise
  `TypeError`) is refused as it is read, naming the field; host evidence
  already in a candidate is not accepted by the gate, so the notes never
  name it, and a `record` must be an `https://` link given as text.
  `prepare_release_tests` takes such evidence through both steps. From the
  release audit of 0.22.0 (fix before release, item 2)
  ([production gates](docs/develop/releasing.md#production-gates)).
- Tests (IO-22): `native.io` quantizes with a moved-from and a move-assigned
  `Quantizer`, checks that moving allocates nothing and is `noexcept`, and
  reuses a moved-from one after assignment. From the second audit of 0.22.0 (§1.3).
- Tests (IO-21): `native.engine` checks both refusals. The command line's
  `no-clip`, `filter_gains()` and `estimate_attenuation()` validate once, as
  before. From the second audit of 0.22.0 (§1.1).
- Build (IO-20): the loader is compiled once, as an object library that
  `convolver_io` carries and that this build's own `convolver_configuration`
  (used by the Audio Unit and the filter-file library, not installed) is made
  from. From the second audit of 0.22.0 (§1.2).
- Tests (IO-19): `packaging.consumer.stale-io` stands for that upgrade with a
  core-only package file beside I/O files from a full build, and requires
  the request for `io` to fail with its explanation. From the release audit
  of 0.22.0 (fix before release, item 1).
- IO-18: `packaging.consumer.installed-tools` runs the installed
  `convolver -h`, `convolver-preset --version` and `convolver-preset -h` from
  the relocated package, and the CLI tests run `--inspect -h` and
  `--compare -h`. `vst3.preset` now makes its presets with
  `convolver-preset` and runs only where that tool is built. From the pre-1.0
  review of 0.19.21 (§1.4).
- Window model (PLUG-73): both windows take from `portable/window_model`
  what each used to write itself: the layout sizes and timer periods, the
  Bypass, Choose Filter, Copy Diagnostics and Show Log tooltips (and the
  Reload menu items' on macOS), the file dialog's words, Reload's title,
  the line under the name, the rule for when the Gain row shows what the
  Gain mode plays, and the file check that reads the report again before
  reloading (`FileWatch::reload_due()`). The Windows window reads the
  settings once a refresh, not twice. `native.window_model` and the Windows
  `vst3.editor` check them
  ([architecture](docs/develop/architecture.md#the-shared-macos-window)).
- TODO (VST3-33): the Windows window's remaining differences from macOS,
  from a parity check of both windows, as one running list, starting with
  a short check of its focus, tooltips and trackbar click in REAPER for
  Windows ([steps](docs/develop/host-testing.md#the-windows-window-in-a-host)).
- Host testing (HOST-14): `scripts/maintenance/host_doctor.py` lists the
  Convolver plug-ins installed on the test computer before a host test: each
  one's format, version, user or system scope and path. Only a bundle with
  Convolver's identifier counts as installed. It keeps found, opened and
  loaded apart: a program that only reads a bundle's files, such as an
  indexer opening `Info.plist`, is not reported as loading it; loaded means
  a running program has the current executable mapped (`lsof` on macOS,
  `/proc` on Linux), the only confirmation of the copy a host uses. It names
  duplicate installs, mixed versions, installs older than the newest
  download in `~/Downloads` or than `--expect`, and programs still running a
  copy that has since been replaced, and never changes anything. Its tests
  run on Linux; the macOS folders and `lsof` output are tested with fixtures
  only ([host doctor](scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- Maintenance (CI-60): `workspace.sh verify-backup` now counts the logs and
  results copied from a retired folder's build folders as local work, as it
  already did files Git never saw. A measurement from one machine or host
  session cannot be rebuilt, so `empty-retired` keeps such a folder unless
  given `--delete-local-work`. CTest's own run logs (`Testing/Temporary/`)
  are still copied and checked but do not hold a folder
  ([maintenance scripts](scripts/maintenance/README.md)).
- Release (REL-18): a source archive assembled with Git for Windows' default
  settings no longer turns every text file to CRLF: `build_sources.py` keeps
  the line endings `.gitattributes` sets, whatever the local Git settings.
- Release (REL-18): `tests/release/source_tests.py` now assembles a
  corresponding-source archive from a stand-in repository and checks what CI
  never exercises, because CI assembles from a clean checkout with
  `--latest`: a dirty checkout still yields only the committed tree; a
  release policy or `VERSION` that differs from the commit is refused, with
  an error that now names both files and the commit; and with `--lock` the
  archive holds exactly the recorded releases, refusing a missing record, a
  cached archive that is another release, or `--version` alongside it.
  `fetch_nsis.py` needed no test of its own; why is in
  [plug-in candidate checks](docs/develop/testing.md#plug-in-candidate-checks).
- REL-19: `packaging.consumer.installed-host` is replaced by
  `missing-host`, which requires the explanation; the installed consumers
  check that none of the package's include directories is in the source
  tree and that neither `convolver/host.hpp` nor `convolver/advice.hpp` can
  be found, so they build from the installed headers alone (jrp's
  acceptance test). The package guide no
  longer calls the engine uniform-partitioned (non-uniform since PERF-2);
  from the pre-1.0 review of 0.19.21.
- Repository checks (CI-58): `scripts/check_repository.py` now flags a
  binary file that a change adds, or enlarges, by 1 MiB or more, before it
  lands in Git history for good. It prints the path, the size and the three
  choices: keep it as a deliberate fixture (marked `large-fixture` in
  `.gitattributes`), generate it on demand, or attach it as test evidence.
  The commit hook checks the staged blobs, and Lint checks a pull request's
  merge commit against its base. Files the change does not add or enlarge,
  the existing audio fixtures included, and text files are never flagged
  ([large files](docs/develop/workflow.md#large-files)).
- Maintenance (CI-57): `workspace.sh tidy` removes a worktree or local
  branch automatically only when a merged pull request recorded that branch
  at that exact commit, under the branch's own name. Others whose commit
  GitHub has, such as a worktree just made from `main` or from a merged
  branch, a detached worktree or an in-source build, are listed under
  **Review** and never removed. The plan opens with `Remove: N · Review: N · Kept: N`,
  with the kept list behind `--verbose`. Each worktree is checked again just
  before removal and kept if it moved, changed or was locked, and a deleted
  branch's `branch.NAME` settings go with it. A backup stops unless its
  bundle restores, into an empty repository, every branch, tag and stash
  (and a retired clone's detached HEAD), and `retire-dir` refuses
  anything inside the active checkout or its Git data, folders holding
  another checkout, a clone whose linked worktrees keep their Git data in
  it, and in-source builds.
  The new `verify-backup` checks that each retired folder's bundles are
  unchanged and still restore, and that its copied files match, against
  what was recorded when they were made, fails if any is missing or
  damaged, and names what the
  folder holds that exists nowhere else; `empty-retired` keeps a folder that
  fails it, and one holding the only known copy of local work unless given
  `--delete-local-work`. `delete_merged_branches.py` prints and checks the
  repository it pushes to, every push URL included. Commands refuse words
  or folders they do not take
  ([maintenance scripts](scripts/maintenance/README.md)).
- Workflow (DOC-32): five rules for spending full CI runs. Push the final
  commit while the pull request is still a draft and mark it ready once;
  start with two pull requests in full CI at a time; group fixes only when
  they belong in the same review, with one commit and one fragment for each
  TODO item; re-run a recognised flake's failed job once, on the current
  commit; keep scope-based CI. A pull request with several IDs now has one
  fragment for each. CI-59 checks after a fortnight whether the rules
  helped. See [full CI runs](docs/develop/workflow.md#full-ci-runs).
- PLUG-70: `host_settings_room_bytes` is 4096; `host_state_header_bytes`
  follows. `native.host` `saved_state_limit` adds the largest accepted filter saved
  with the longest preset name, the settings and a Gain mode, reopened and
  loaded again, and a state a preview could save (filter 960 samples over
  1.0's limit) that decodes but is refused on load with the explanation,
  keeping the playing filter.
- VST3 (VST3-32): the controller keeps what it learned from the paired
  processor in one record (`Controller::Paired`), started afresh at each
  pairing, and remembers what a parameter read could not tell the host
  itself instead of marking the `Bridge` changed. A pairing answer off the
  UI thread finishes at the next call there (`finish_pairing()`).
  `vst3.adapter` adds `pairing_off_ui_thread` and
  `reconnection_starts_afresh` (also with the pairing answer off the UI
  thread followed by a restore of the controller),
  `unpaired_edit_survives_off_thread_pairing` (automation set while
  unpaired survives a restore and pairing answer that both arrive on
  another thread; from Codex's review), and `settings_parameters` checks
  the retried Latency; each fails without the change.
- Documentation (DOC-30): the [plug-in identities](docs/develop/plugin-identities.md)
  page no longer says that no release has used the identities (published
  previews have since 0.12.12), and names host-state version 5 (a preset's
  own name, PLUG-53) where it listed versions only up to 4.
- `Editor::control_key` drops a slider's typing on any left click on it,
  not only Ctrl-click (PLUG-67), before the trackbar takes the focus from
  the box. `vst3.editor` (Windows) clicks the Gain track after typing `-6` and
  `abc` and requires that nothing is set for the typing
  ([testing](docs/develop/plugin-testing.md#plug-in-format-tests)).
- `Effect::apply_latency` shows the bypass for every run woken by the
  bypass setter (`status_wake`), instead of only when the Status value
  differs between the two bypass settings; `au.adapter`
  `bypass_without_filter_while_latency_work_holds_lock` holds a run while
  bypass is switched with no filter and requires the report notification
  and the new Status text
  ([plug-in contract](docs/develop/plugin-contract.md#calls-that-do-not-wait-for-the-control-lock)).
- Releasing (REL-17): a full release's host tests are now per plug-in
  format. Each `host` entry in `packaging/evidence/X.Y.Z.json` names the
  `formats` it tested, and where a platform's host tests are required,
  every format its files ship needs its own passing test: a macOS ZIP or
  installer needs a VST3 test and an Audio Unit test. Until now one REAPER
  VST3 run passed the gate for an untested Audio Unit in the same file, and
  a second (GarageBand) test for that file was refused as a duplicate. The
  release notes name each test with its formats, and list what lacks one by
  format ("VST3 and LV2 on Linux"); a full release's LV2 limitation no
  longer says nobody used it in a desktop host, which a test now names.
  Found by the pre-1.0 review of 0.19.21. See
  [production gates](docs/develop/releasing.md#production-gates).
- `HostFilter::fail_activation()` is now `noexcept`; `native.host`
  `unrecorded_failures` checks both overloads with no memory left.
- Performance (PERF-22): `convolver_vst3_restore_benchmark`, built with
  `CONVOLVER_BUILD_BENCHMARKS` in a VST3 build, times a host's playback
  start step by step with a fresh plug-in pair per trial, as Audacity 4
  makes, and the library passes inside those steps. jrp's Audacity
  measurements and the cloud's split are in
  [load timing](docs/develop/load-timing.md#a-hosts-playback-start-perf-22);
  a quicker start for long filters (the benchmark on the Mac, then shared
  prepared filter data before parallel preparation) is PERF-29.
- Documentation (DOC-31): [where a script goes](docs/develop/architecture.md#where-a-script-goes)
  now says which folder a new script belongs in: `scripts/` for building,
  testing, checking, versioning and releasing Convolver,
  `scripts/maintenance/` for looking after a clone or the developer's own
  computer, and beside its test, example or record for a script that
  belongs to one. A new [`scripts/README.md`](scripts/README.md) lists
  every script there with what runs it and its test.
- Tests (ROBUST-10): `native.torture` renders filters that real IRs rarely
  reach, generated by the test rather than kept as files: a 60 s noise tail
  checked frame by frame, a unit impulse padded to 1,048,577 taps that must
  pass audio bit for bit, pure delays up to 10 s, full-scale DC through a
  filter of 9,600 ones and a tail decaying through the subnormal range. See [native tests](docs/develop/testing.md#native-production-tests).
- Maintenance (CI-56): the scripts for deleting merged branches and tidying
  a local workspace are now in the repository, under
  [`scripts/maintenance/`](scripts/maintenance/README.md), instead of
  being written afresh in the project's shared folder. Each script only
  reports what it would do until given `--apply`.
  `delete_merged_branches.py` reads the pull requests from GitHub and
  deletes only branches still at the head their merged pull request
  recorded, never one an open pull request comes from or merges into.
  `workspace.sh tidy` removes only worktrees and local branches whose
  commits GitHub has, never the main checkout, after saving a backup bundle
  and copying out ignored files such as fuzz crashes and logs;
  `find-clones`, `retire-dir` (which saves a clone's own branches and
  stashes first) and `empty-retired` deal with old clones and retired
  folders.
  `tests/maintenance_tests.py` (in pre-commit) checks both against
  throwaway repositories.

## [0.19.21] - 2026-11-27

The tenth published preview, for macOS, Windows and Linux, unsigned: a
named preset heads the window with its own name; the Gain mode choices
read Manual, Estimated and Clip-safe, and Estimated finds its figure up to
four times sooner for long filters; float Wave64 files with extensible
headers no longer play wrong without a message; the window and
Copy Diagnostics show every output's routes; the command line reads inputs
and filters from pipes on macOS and Linux; and fixes from jrp's reviews to
the window on macOS and Windows, VST3 restores, number formats and
messages ([release](https://github.com/jrp2014/convolver/releases/tag/v0.19.21)).

### Added

- Plug-ins (PLUG-51): the window's folded details and Copy Diagnostics now
  give a line for each output, with the inputs that reach it through the
  filter, their route gains and the channels' delays
  (`Out 3: (In 1 + In 2) ×0.5, output delayed 48 frames (1.0 ms)`), so a
  crossover's paths past the Routing line's first four show. An output that
  no path feeds says so and what plays there instead: silence, also in
  bypass, or, where there is a dry signal, its own input, only as Mix's dry
  share and in bypass. A filter that is not playing has each line marked
  `(not playing)`. See
  [Convolver's window](docs/use/plugin-window.md).

### Changed

- Documentation (DOC-28): the plug-in guide's entry for the window's
  folded File, software and log section, one sentence that covered source
  paths, refused files, list selection, crossover routes, delays, the dry
  signal, bypass, idle filters, the host's block size, the software and the
  log, is now three short entries, Files, Output routing and Host and
  software, with the worked `Out 3` example under routing. See
  [Convolver's window](docs/use/plugin-window.md).
- Plug-ins (DIAG-12): the Convolver log's start line for an instance with no
  filter reads `No filter. Audio passes unchanged.` (was `No filter, so
  audio passes unchanged.`): "No filter." and then the words the window
  shows under its None heading; likewise for a level set by Gain and Mix
  and for inputs and outputs that differ. The window's text is
  unchanged. See [status and log](docs/use/plugin-status.md).
- Loading (PERF-27): when the plug-ins accept a new filter, they find its
  worst-case peak (the window's Worst-case peak and Clip-safe) and its gain
  for steady noise in one pass over the filter instead of two, and Gain
  mode Estimated no longer works out the worst-case peak a second time. For
  a 30-second true-stereo filter at 48 kHz the two figures took 12 ms
  instead of 23 ms (four paths of 1,440,000 taps; a 4-vCPU Xeon cloud VM,
  Linux, Clang 18, `-O2`, best of 9). Both figures
  are the same, bit for bit.
- Plug-ins (PLUG-57): a mono filter playing on each channel is no longer
  copied for every channel when a host restores or chooses the filter that
  is already playing, which then plays on with its history. Until now a
  30-second mono filter at 48 kHz was copied in full every time: 11.5 MB on
  a stereo track and 46 MB on eight channels (jrp's measurements of
  `7bd024f` on his Mac: 0.23 ms and 0.84 ms). Nothing heard changes.
- VST3 (PLUG-58): restoring a project or preset no longer decodes the
  filter a second time in the controller, which keeps only the settings
  and bypass. With a large filter the controller had copied and decoded up
  to 64 MiB of it, on the UI thread and, during an offline render, on the
  render's thread, only to discard it. Nothing heard changes.
- Plug-ins (PLUG-62): the Convolver log's line after an accepted load reads
  the same in the VST3 plug-in and the Audio Unit (LV2 writes none). The
  VST3 plug-in now lists the settings restored with a project or preset
  (its state always holds them), as the Audio Unit did; the Audio Unit now
  says, for a filter kept that does not suit the host, what plays meanwhile
  (silence, Mix's dry share or what bypass plays), and, while the host may
  still change its rate or channels, that the filter is checked again, as
  the VST3 plug-in did.
- Library (PLUG-60), incompatible, hence 0.19.0: `HostProcessor` takes what
  to play only as a `HostPlayback`, which carries whether the filter has a
  dry signal; the constructors, `replace()` and `prepare()` that took a bare
  `Configuration` and decided it from the channel counts are gone. Give
  `filter_playback(configuration)` instead. The constructor taking any
  latency in frames, not only one the plug-ins offer, remains for tests and
  measurements; it takes a `HostProcessor::AnyLatency`, which a frame count
  converts to, so `HostProcessor(playback, frames, {})` means the default
  settings, not a latency of 0.
- Documentation (EDGE-17): the host quick start no longer says a filter
  plays only with its own channels; it names the two exceptions, a mono IR
  file or one-in, one-out `.cfg` on each channel and a four-channel IR file
  (not marked as B-format) as true stereo on stereo, and links to where the
  configuration guide explains them.
- Saving (PERF-26): when a host saves a project or preset, the plug-ins no
  longer copy the filter first, and they encode it without holding up the
  controls, a filter replacement or a restore. For a 12-million-sample
  filter (eight paths of 1.5 million taps), the copy took 25 ms and the
  encoding 54 ms, both while the controls waited; now neither holds them
  up, and the copy is gone (a 4-vCPU Xeon cloud VM, Linux, Clang 18,
  Release, best of 9). The bytes saved are the same.
- Saving (PERF-25): plug-ins write a filter's samples into a project or
  preset in one copy per impulse response on little-endian systems (every
  system Convolver ships for), instead of four bytes at a time. Encoding a
  12-million-sample filter took 39 ms instead of 54 ms (Linux x86-64, Clang
  18, Release, best of 9). The bytes saved are the same.
- `convolver-preset` (PLUG-54): a `--name` longer than 200 bytes of UTF-8,
  with control characters, or not valid Unicode text, is refused with the
  reason, for every format and before anything is written. 0.18.29 wrote
  an overlong name into AU and LV2 presets; the plug-in window now shows a
  preset's name as its heading, and its state keeps at most 200 bytes, so
  such a name is refused instead of being kept in one place and silently
  dropped from the other. A name taken from a file name keeps the
  documented fallback. `--help` now says that every format stores the name
  and the window shows it as its heading. See
  [make a preset](docs/use/presets.md#make-a-preset).
- Plug-ins and command line (PERF-23): Gain mode Estimated, and `--gain-db
  auto`, find their figure up to three or four times sooner for long filters:
  about 1.3 s instead of 4.1 s for a 30-second stereo filter on a test
  machine, 2.0 s instead of 7.7 s for 30-second true stereo. The figure
  changes only by rounding (about a millionth of a decibel at most). See
  [plug-in settings](docs/use/plugin-settings.md#settings).
- Release (REL-1): the release files no longer say "preview" in their names:
  each platform's ZIP is `Convolver-X.Y.Z-<platform>.zip`, from the next
  candidate on, and the installers drop it too. The `-unsigned` in the
  Windows and macOS installer names stays until those packages are signed.
  A preview is still a GitHub pre-release with "preview" in its title.
- Plug-ins (PLUG-53): the window heads a named preset with the preset's own
  name (`Stereo echo`), whether it came from the host's preset menu or from
  Choose Filter, and names the file it was made from in the file details
  (`Filter file: impulse.wav, from …`). Saving and reopening the project
  keeps the name, in every format. Choosing an IR file or `.cfg` directly
  shows that file's name, as before, and drops the preset's name. An older
  or unnamed preset still shows its filter file's name. See
  [the window](docs/use/plugin-window.md).
- `convolver-preset` (PLUG-53): every preset it makes carries its own name,
  in all three formats: `--name`, or the first AU or LV2 output's file name,
  or with only `.vstpreset` outputs the first one's. Converting a preset
  gives it the new name. An `.aupreset` also keeps the filter file's name.
  See [plug-in presets](docs/use/presets.md#make-a-preset).
- Audio Unit (PLUG-53): a preset you save through the host's own preset
  menu (in GarageBand or Logic Pro) now heads the window with the name of
  the preset that was loaded, or the filter file's name, as in VST3, not
  the name you gave it in the host; the host's menu still lists it by that
  name.
- **Opening in an earlier preview (PLUG-53):** a project or preset that
  holds a preset's own name cannot be opened by Convolver 0.18.29 or any
  earlier preview, which refuses it as saved by a newer version. That
  includes every preset `convolver-preset` now makes and any project whose
  filter came from such a preset. Projects whose filter was chosen straight
  from a file still open there, and everything earlier previews saved opens
  in this one.
- Plug-ins (PLUG-52): the Gain mode choices are now **Manual**, **Estimated**
  and **Clip-safe** (were Set, Estimate and No clipping), in the window, the
  hosts' own controls, Status and the log. Saved projects and presets store
  the choice by number, so they open unchanged. Estimated and Clip-safe are
  the command line's `--gain-db auto` and `no-clip`. See
  [settings](docs/use/plugin-settings.md#settings).
- Plug-ins (PLUG-52): the window keeps its height, and its controls their
  places, when a message comes, goes or changes (Bypass, a refused file, a
  reload): the message's space stays, and keeps the height of the longest
  message shown since the window opened. See
  [the window](docs/use/plugin-window.md).
- Plug-ins (PLUG-52): Worst-case peak for a long reverb says the bound is
  rarely reached by music and names Gain mode Estimated, with its figure
  once found, instead of only a Gain tens of decibels lower.
- Plug-ins (PLUG-52): a kept filter that does not suit the host, and so
  plays silence, shows Waiting in orange (on macOS, its symbol) with its
  message in an orange box, rather than in grey.
- Plug-ins (PLUG-52): in the Audio Unit window, a slider drag is one change
  for the host's automation and undo, and a typed value, a menu choice or
  Option-click one each, as in the VST3 window.
- Plug-ins (PLUG-52): most of the Gain slider's travel is now between −30
  and +12 dB; the setting and its automation stay in decibels.
- Plug-ins (PLUG-52): under the filter's name, the window says which file
  Reload When the File Changes watches (`Reloads when room.cfg changes.`).
- Plug-ins (PLUG-52): the window's Cause and Fix name a refused file by its
  name; the full path stays under File, software and log.
- Plug-ins (PLUG-52): with no filter, the window says "No filter" once (in
  the heading) instead of three times.
- Plug-ins (PLUG-52, from jrp's own look at the window): on macOS, the
  window's secondary text (captions, labels, notes) is darker, for
  contrast, and the status word is in the ordinary text colour while its
  symbol keeps the status colour. The Host block size line moves from Audio to
  File, software and log, saying it is the host's own and not delay
  Convolver adds, and the Latency row says "adds no delay" at 0 frames.
  The filter's facts no longer spread apart when the filter names no
  speakers.
- Plug-ins (PLUG-52): tooltips on the Gain and Mix sliders (what each
  does, and the click that resets it), their value boxes, the status word
  (what it means and when it clears) and the filter's facts.
- Plug-ins (PLUG-52): on Windows, Ctrl-click on the Gain or Mix trackbar
  puts its default back, as Option-click does on macOS; not yet tried in a
  Windows host. The arrow keys move Gain 1% of its travel.
- Release notes (REL-11): the notes now say where the packages were
  installed before the draft was made: the Windows package on Windows Server
  2025 and on Windows 11 on Arm, under the x64 emulation built into Windows, and the macOS
  packages on macOS 15, with nothing yet run on macOS 14 itself. See
  [publishing](docs/develop/releasing.md#publishing-an-unsigned-preview).

### Fixed

- Plug-in window on macOS (PLUG-67): the captions, labels and notes, and a
  problem's box, are worked out for the appearance the window is drawn in,
  so they stay readable in a dark host window on a light Mac (and the other
  way round) and after switching between Light and Dark while it is open.
- Plug-in window on macOS (PLUG-67): with no filter loaded, hovering over
  the blank space where the filter's facts go no longer shows their
  tooltip.
- VST3 window on Windows (PLUG-67): the status word's tooltip now says what
  the status means; it was empty.
- VST3 window on Windows (PLUG-67): Ctrl-click on a slider while a value
  typed in its box was not yet set resets the setting as one edit; it first
  set the typed value (or beeped at text that was not a number).
- VST3 window on Windows (PLUG-67): a window closed while it showed a
  refusal, reopened after the filter was fixed, no longer keeps the
  refusal's height as a blank gap; tooltips wrap at the same width after a
  DPI change.
- VST3 window on Windows (PLUG-67): closing the window no longer leaves its
  tooltips behind until the host closes its own window; they belong to the
  host's window, not Convolver's.
- Documentation (PLUG-67): Waiting with a kept filter that does not suit
  the host is orange, as the window section says, not plain; the upgrade
  fixtures' note names the Gain mode Estimated.
- VST3 (VST3-31): after a host restored a project or preset on another
  thread than the window's (an offline render), its first read of the
  parameters gave the values from before the restore until something else
  read the processor; it now gives the restored Gain, Mix, Gain mode,
  Latency and Bypass. The request to read the parameters again and a new
  Latency are still made at the host's next call, never inside its read.
- VST3 (VST3-31): playing a named preset that kept no filter file name
  (PLUG-53), the project saved beside it the filter name of the project
  reopened before, or of a preset the plug-in had just refused, which
  named another filter. It now saves no name for that filter.
- Audio Unit (VST3-31): a named preset with no filter file name, saved by
  the host as a user preset under another name, showed the host's name as
  its filter file and saved it so. Its file details now name no file.
  See [a preset in the window](docs/use/plugin-filters.md#a-preset-in-the-window).
- Command line (IO-17): a filter from a pipe named by a path, such as
  `--filter <(cat room.cfg)`, `/dev/stdin` fed by a pipe or a named pipe, is
  now read whole into a temporary file and loaded from there, so a
  configuration, a configuration list, a FLAC IR and an IR that plays on
  each channel or as true stereo all load as they would from a file; before,
  they were refused with misleading messages, such as a header line with too
  few values or an empty configuration. The copy is removed once the filter
  is loaded. A configuration from a pipe must name its files with full
  paths, and one with a relative name says that the pipe is the reason. An
  input from a pipe that libsndfile cannot read without going back in the
  file, such as FLAC, now says that the pipe is the reason and what to send
  instead, and `--inspect` or `--validate` adds a note when a filter from a
  pipe fails. A file redirected to `/dev/stdin` is read by its own path, so
  a configuration given so finds its IR files beside it on Linux too, and
  macOS no longer refuses such a WAV file. See
  [input files](docs/use/command-line.md#input-files).
- Command line (IO-16): an input, or an IR file given as the filter, can now
  come from a pipe named by a path, such as the shell's `<(command)` or
  `/dev/stdin` fed by a pipe, on Linux, in WAV or AIFF; before, it stopped
  with "filesystem error: cannot make canonical path". A path such as
  `/dev/stdin` that leads to the output's own file is still refused. A
  configuration, list or FLAC file, and an IR whose channels differ from the
  input's, must still be a file (IO-17). See
  [input files](docs/use/command-line.md#input-files).
- Sound files (IO-12): Convolver now reads 32- and 64-bit float Wave64
  files with extensible headers directly. libsndfile decoded such samples
  as integers, so a filter holding 1.0 and 0.0 played as 0.496 and 0.0,
  with every other value just as wrong and no message, as `--input`, as a
  filter and in the plug-ins; the 64-bit form did not open at all. An
  extensible A-law or µ-law Wave64 file, which was read as noise, is now
  refused with advice to convert it to WAV first. A Wave64 file with PCM
  samples read from a named pipe is refused, since its header cannot be
  checked first; float, A-law and µ-law Wave64 with ordinary headers still
  read from a named pipe. See
  [input files](docs/use/command-line.md#input-files).
- Command line and presets (EDGE-18): an IR file refused for as many
  output channels as input channels, such as a four-channel file marked as
  Ambisonics B-format asked for 2 and 2, no longer also suggests omitting
  `--output-channels`, which gave the same refusal. The message keeps the
  reason (a marked B-format response cannot be used as true stereo on
  stereo audio) and what to do about it. A four-channel IR file asked for
  2 inputs and 4 outputs is now told that true stereo has two outputs,
  instead of being told to use a four-channel true-stereo file, which it
  already is. See
  [configurations](docs/use/configuration.md).
- Presets (IO-15): when `convolver-preset` stops part-way through writing
  a preset, on a full disk for example, it now removes the unfinished file
  as well as the presets it had already made in that run, so the same
  command works once the problem is fixed. Before, the unfinished file
  stayed, a retry was refused because it existed, and the message still
  said that no presets were kept. If a file cannot be removed, the message
  names it, and its advice now says the disk may be full rather than only
  that the folder could not be written. `convolver --tune` and
  `convolver-equalizer-apo` remove an unfinished file in the same way, and
  `convolver-equalizer-apo` names its folder if it could not remove it
  instead of saying that nothing was kept. See
  [plug-in presets](docs/use/presets.md).
- Command-line tools on Windows (IO-13): when a write fails because the
  path is too long for Windows (a file's full path over 259 characters, a
  folder's over 247), `convolver`, `convolver-preset` and
  `convolver-equalizer-apo` now say so and give the path's length. Until
  now they said the folder exists but could not be written, or that the
  output must be a new path, which sent people to its permissions or to an
  existing file. A path that starts with `\\?\`, which Windows does not
  limit, is never blamed on its length. See
  [output safety](docs/use/command-line.md#output-safety).
- Audio Unit (PLUG-61): when you change Latency while Status shows Load
  failed, or Waiting for a filter that does not suit the host, a fault in
  the first blocks the new latency plays no longer shows Fault in its
  place, briefly or until the next status change; Load failed or Waiting
  stays, as it already did in VST3. See
  [status and the Convolver log](docs/use/plugin-status.md).
- macOS window (PLUG-56): Option-clicking a slider resets it to its default
  even when Option is let go before the mouse button, and the reset is one
  change, sent once. Before, letting go of Option first moved the setting
  to where the click landed. A click that AppKit reports only once the
  mouse moves or comes up still resets when it carries Option, and an edit
  a drag left open is closed before the reset, so a host never sees it
  still open. See
  [the window](docs/use/plugin-window.md).
- Plug-ins (PLUG-55): numbers in the window, Status, the report, the log and
  messages always use a decimal point, whatever number format the host
  runs in. In a host whose process follows a German or French number
  format the Gain box read `-6,0` instead of `-6`, `0` became `-0,0`, the
  LV2 plug-in's refusal in the host's log could give the rate with a comma,
  and on macOS the
  dimmed Gain slider in Estimated or Clip-safe sat at the wrong place
  (`-12,5` was read as -12). See
  [the window](docs/use/plugin-window.md).
- Documentation (DOC-27): the plug-in guide no longer says an instance with
  no filter passes its input "unchanged" whatever the settings: it plays at
  the level Gain and Mix give it, unchanged at their defaults or with
  bypass on. A kept filter that does not suit the track lets Mix's dry share
  and bypass through where the track and the filter each have as many
  inputs as outputs (a kept 4-in, 4-out filter on a 2-in, 2-out track
  does), not only where all four counts are equal; and in VST3 and Audio
  Unit a first filter whose rate or channel counts do not fit is kept
  rather than failed, while one too large to save is refused in every
  format. The quick-start says such a kept filter shows Waiting, not Load
  failed. See
  [when a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit)
  and [bypass](docs/use/plugin-settings.md#bypass).
- Filter files (EDGE-16): a four-channel file marked as Ambisonics B-format
  is refused on stereo audio wherever the marking is: in an RF64 or Wave64
  file, and in a WAV whose format chunk comes after 64 or more other
  chunks. Until now such a file played as true stereo with the wrong
  routing, `--inspect` reported it as true stereo and `convolver-preset`
  saved that routing without a warning. See
  [mono and true-stereo IR files](docs/use/configuration.md#mono-and-true-stereo-ir-files).

### For contributors

- Versioning (REL-16): changes under `packaging/` (installer sources,
  trademarks, the release policy and the release notes) now count as source
  changes, so the version bot tags them; a full release's evidence, read
  only from `main`, does not. Since REL-13 moved the notes' words into
  `packaging/release-notes.md`, a preview's release-notes pull request
  changed nothing the bot counted, and its merge made no tag: #350, the
  tenth preview's notes, left the newest tag on the commit before it,
  without the folded changelog. `tests/versioning_tests.py` checks that a
  change to the notes alone makes a tag and that evidence alone does not.
  See
  [source versioning](docs/develop/versioning.md#automatic-patch-versions).
- Tests (PLUG-67): `vst3.editor` on macOS checks that the secondary text
  follows the appearance it is drawn in and that the facts' headings have
  no tooltip without a filter; on Windows, the status word's tooltip (found
  by asking each tooltip window for the tool), that closing the window
  removes its tooltips, Ctrl-click after unset typing, and the height of a
  window reopened after a fixed refusal. The macOS and Windows window code and tests are built
  only on those systems.
- VST3 (VST3-31, jrp's review of `7bd024f`, §2.1): `Processor::unchanged_state()`
  compares the restored state with what `getState()` would save field by
  field (`same_host_state()`, borrowing the filter through
  `HostFilter::saved_view()`), instead of encoding both, so a large
  filter is neither encoded twice nor copied, and the answer no longer
  depends on memory. `same_configuration(Configuration, Configuration)`
  is public for it. `native.state` checks that `same_host_state()` agrees
  with comparing the encodings for every pair of 295 states covering each
  version and field, signed zeros included.
- Presets (VST3-31): an `.aupreset`'s filter file name with DEL in it is
  left out, as a control character is, matching every other name check.
- Tests (VST3-31): `vst3.adapter` checks the host's first read after an
  off-thread restore, without a window, that it asks for no restart, and
  that the next state save asks for the values and Latency;
  that a named preset without a filter file name saves no other filter's
  name after a reopened project or a refused preset. `au.adapter` checks a
  host-renamed named preset (built only on macOS).
- Tests (IO-17): `native.cli` loads a mono IR on a stereo input, a
  four-channel IR as true stereo, a `.cfg` naming its IR by full path, a
  configuration list and a FLAC IR from a pipe's `/dev/fd/N`, each checked
  against the same file read from disk, with the temporary copy removed
  afterwards; checks that relative IR names in a `.cfg` on `/dev/fd/N` or a
  named pipe, a copy with no temporary folder, and a FLAC input on a pipe
  are refused naming the pipe as the reason, and that `--inspect` of a
  piped `.cfg` notes the pipe; and filters a WAV file redirected to
  `/dev/stdin` as the input and as the filter, and a `.cfg` with relative IR
  names so. `portable/cli_files.cpp` holds what rendering and `--inspect`
  share: `is_stream()`, `named_descriptor()` and `readable_path()`.
- Releases: the tenth preview's notes
  ([`packaging/release-notes.md`](packaging/release-notes.md)) add, in a
  user's words, the changes merged since REL-14 wrote them: float Wave64
  files read correctly (IO-12), Linux pipes named by path (IO-16), no
  unfinished preset left behind (IO-15), the B-format message's remedies
  (EDGE-18), the restored VST3 values at the host's first read and no other
  filter's name saved (VST3-31), the macOS and Windows window fixes
  (PLUG-67), and filters read whole from a pipe (IO-17). Every fragment is
  folded, so the tag carries the whole changelog.
- Releases (REL-15): the production gate accepts host evidence that covers
  44.1, 48 and 96 kHz and mono and stereo among other rates or layouts
  (192 kHz, a 6-channel crossover); it required exactly those. Evidence of
  the wrong shape (no list, or entries that are not whole numbers) is
  reported as lacking coverage instead of stopping the gate with a Python
  error. Only `"production_enabled": true` turns production on, and
  `contract.validate_policy()` refuses a value that is not a JSON boolean
  (`"false"` in quotes read as on) and a `required_production_evidence`
  that is not a non-empty list of distinct names; both fields are now
  required, as every tag's policy has them and the gate reads them
  directly. A tag's policy from before the per-platform production rules
  still loads. `tests/release/gate_tests.py` and
  `manifest_tests.py` check each case.
- Tests (IO-16): `native.cli` filters a WAV piped to `/dev/stdin`, and a WAV
  input and a WAV filter on a pipe's `/dev/fd/N`, checking each output
  against the same files read from disk, and checks that `/dev/stdin`
  redirected from, or `/dev/fd/N` open on, the output's own file is refused
  and left untouched. The CLI's output check compares the file a
  `/dev/stdin` or `/dev/fd/N` has open (macOS did not recognise it by the
  path), then files by identity, then canonical paths,
  then, when either path has no canonical form, absolute paths. The
  configuration loader's default path lookup, which the plug-ins share,
  identifies a path that exists but has no canonical form by its absolute
  path, on every platform; a path that leads nowhere, such as a symlink
  loop, is still reported as unreadable.
- Host reports (PLUG-66): the window's line for each output decides its
  brackets from the routes, not by searching its own words. A path's
  inputs are bracketed before an output gain unless they are one input
  with neither gain nor delay, and an output's paths are bracketed before
  its own delay when more than one path reaches it; before, the first
  rule looked for a space after "In N" and the second for `"; "`.
  `route_word()` in `portable/host_report.cpp` writes one route, so a
  single input is no longer wrapped in a one-element vector. The window's
  text is unchanged: the crossover and matrix expectations in
  `native.host_report` `output_routes` are as they were, and a new case
  pins an input gain before an output gain (`(In 2 ×0.3) ×0.5`). A path
  with no inputs, which every loader refuses, now adds nothing to the
  line rather than an empty part.
- Sound files (IO-12): `extensible_wave64_float()` (`sound_files.cpp`)
  reads such a file's Wave64 header once, returning where its samples are
  and whether they are B-format, and `open_stored_samples()` decodes them
  with `decode_raw()`, needing no sound-file library. The libsndfile reader
  (`AudioReader`, and so every filter and `--input`) and the AudioToolbox
  reader both use them, so the two read such a file the same way whatever
  either library makes of it; the AudioToolbox reader's headerless files
  use the same class, which replaces its own `RawFile`. The Wave64 chunk
  walk and the extensible subtype GUID check are shared with the B-format
  check, and `validate_audio_info()`/`validate_file_info()` replace the
  readers' three copies of the rate and channel limits. The libsndfile
  version, the numbers and FFmpeg's version-dependent headers are recorded
  under [dependency choices](docs/develop/architecture.md#dependency-choices).
  Tests: `native.io` reads nine hand-made files (`tests/native/wave64.hpp`)
  as filters and as input, among them jrp's two-sample file, 64-bit and
  stereo float, audio followed by another chunk, PCM left to libsndfile,
  and four refusals; through a named pipe it requires extensible float and
  A-law to be refused and plain float, A-law and µ-law to be read;
  `native.audio_toolbox` (macOS) requires the same samples and refusals
  from both readers. The B-format Wave64 fixture now holds float samples,
  like the others.
- Presets (PLUG-59): `PresetData` keeps what its writers need besides the
  encoded state, the LV2 layout and the filter's identity for a
  `.vstpreset`'s filter name, instead of borrowing the whole `HostState`,
  which no longer has to outlive it unchanged. The LV2 layout is looked up
  once, after the check, and `convolver-preset` reports the layout the
  writer used (`PresetData::lv2_layout()`); the filter's identity is worked
  out once, when a `.vstpreset` is among the formats. The files written are
  the same.
  jrp's review of `d6d03ec9`, simplification 2.
- Files (IO-15): `write_new_file()` removes the file it created when it
  cannot write or close it in full (`unfinished()`), and says whether it
  did; `convolver-preset` names any of the run's presets it could not
  remove, as the LV2 writer names a preset folder it could not remove. `tests/plugins/preset_tests.py` cuts an `.aupreset` short with a
  file-size limit after its `.vstpreset` and checks that nothing is left
  and a retry works (POSIX only). jrp's review of `d6d03ec9`, finding 1.
- Releases (REL-14): the next preview's notes
  ([`packaging/release-notes.md`](packaging/release-notes.md)) name
  0.18.29, the last preview published, and list in a user's words what
  changed since it, from the change fragments merged after it; the 0.18.29
  items are gone from What changed, and Checked only by automated tests
  credits 0.18.29's own changes to its notes. The B-format item says such
  a file cannot be used as true stereo on a stereo track, as jrp asked,
  rather than that it is refused (it plays on four channels), and says
  what else was wrong before: `--inspect` and presets made from such a
  file. `prepare_release_tests.py` takes the previous preview from the page
  rather than a fixed version. jrp's review of `d6d03ec9` and of `9f9debed`.
- Plug-in windows (PLUG-65): the Gain mode and Latency menus' tooltips come
  from one place, `choice_help()` in `portable/window_model.cpp`, beside
  the sliders' `slider_help()`. The Audio Unit and VST3 macOS windows (in
  the shared `setting_rows.mm`) and the VST3 Windows window each kept their
  own copy of the two texts, so a change to one window's wording could miss
  the others. The words are unchanged. `native.window_model` checks that
  the Gain mode help names each mode and Latency's says the host is told
  the delay; the macOS editor tests check that both menus show it.
- Host reports (DIAG-12): the window no longer builds its no-filter message
  by recognising the log's sentence, removing its "No filter" lead and
  capitalising the rest: `no_filter_words()` in `portable/host_log.cpp`
  says what plays once, and `playing_words()` puts "No filter." before it
  for the log. `duration()` in `portable/host_report.cpp` formats the bare
  time itself ("5.3 ms"); `seconds()`, which added brackets for
  `duration()` to remove, is gone. `native.host_report` `log_agrees` pins
  the four no-filter messages in the window and the log.
- Presets (PERF-28): `convolver-preset` making one preset in several
  formats checks each format once and encodes the filter's state once,
  through `presets::PresetData`, before it creates any file; each writer
  then wraps those bytes. Exporting VST3, AU and LV2 together checked the
  state seven times and encoded it three times. The files are byte for
  byte the same as before; a 30-second stereo IR exported in all three
  formats took 140 ms instead of 153 ms (median of 15 Release runs, Linux).
  Exclusive creation and the removal of every preset after a failure are
  unchanged; every format is now checked before any output path, so with an
  existing output and a format that cannot hold the filter, the format's
  refusal is the one given. `write_preset()`, which nothing called once the
  tool used `PresetData`, is removed. `native.presets` checks that `PresetData` writes what the
  single-format writers give, never replaces a file, refuses a format it
  did not check, and refuses an unwritable format before creating anything.
- Plug-ins (PLUG-63): `HostFilter` keeps the accepted filter and the
  figures found for it when it was accepted (peak, noise gain, tail, gains
  and identity) in one private record, which an accepted load's commit
  replaces whole. A new figure is a member of that record, found in its
  `find_figures()`, with its accessor, where PLUG-52 had to add the noise
  gain to each step of a load. No behaviour changes.
- Releases (REL-13): the words of a release's notes that change from one
  release to the next (the preview published before, what changed and the
  known limitations) are now in
  [`packaging/release-notes.md`](packaging/release-notes.md) instead of
  in `prepare_release.py`, so a release-notes pull request edits a page
  rather than the script the production gate runs. A known limitation can
  be marked for previews only or for full releases only: a full release's
  notes no longer say that the Windows window was not tried in a Windows
  host, which its host evidence contradicts; the LV2 sentence stays, since
  a Linux host test does not say which format it used. The page refuses a
  section that appears twice and any comment or placeholder it does not
  define. The preview notes are unchanged, byte for byte.
  `prepare_release_tests.py` checks the page and its parser, pre-commit
  runs it whenever the page, the script or its tests change, and the draft
  release workflow's pull-request dry run runs when the page changes
  (jrp's review of `7bd024f`, §4.2, and the review comment on PR #314). See
  [publishing an unsigned preview](docs/develop/releasing.md#publishing-an-unsigned-preview).
- Tools (IO-13): the length is checked where creation fails, so every
  writer has it: `write_new_file()` and the new `create_new_folder()` in
  `portable/file.hpp` (presets of every format, the LV2 preset folder, the
  Equalizer APO folder and `convolver.txt`, `--tune-fft`'s wisdom file),
  and the sound-file writer (`open_or_throw()` in `portable/io.cpp`, before
  its check that the folder exists, which such a path's folder can fail
  too). `windows_path_length_problem()` in `portable/utf8.hpp` gives the
  cause; `convolver-preset` now keeps any failure's own reason instead of
  replacing it with its permission advice. The tools do not declare
  themselves long-path aware, so Windows refuses such paths even where long
  paths are turned on. Tests, run only on Windows (by CI): `native.cli`,
  `plugins.presets` and `export.equalizer_apo` write to paths over the
  limits and require a refusal that names the length and not the folder's
  permissions, and leaves nothing behind; the Equalizer APO case covers a
  folder too long and a folder that fits holding files that do not.
- Filter analysis (PERF-27): `detail::kernel_sums()` in the private
  `portable/attenuation.hpp` builds each output's combined kernel per input
  once and sums both its absolute taps (`worst_case_peak()`) and its squares
  (the noise gain, formerly `noise_gain()` in `host.cpp`), each in the order
  its own pass used, so paths that partly or wholly cancel cancel before
  either sum. `detail::estimate_attenuation(c, worst_case_peak)` takes the
  bound `HostFilter` already has instead of working it out again; it
  validates the filter itself, and the public `estimate_attenuation()`
  validates once before working out the bound, so each entry point
  validates once. `worst_case_peak()` and `estimate_attenuation()` keep
  their public signatures. `native.engine`'s `kernel_sums_one_pass` compares both
  figures with reference two-pass copies, exactly, for true stereo with
  shared input mixes, wholly and partly cancelling paths and silent
  routing, and the estimate given the bound with the public one. See
  [the implementation map](docs/develop/architecture.md).
- Host layer (PLUG-57): `HostPlayback::each_channel` carries the channel
  count a filter with one input and one output plays on, and `filter` stays
  the accepted filter, shared. `HostProcessor` lays it out with
  `on_each_channel()` only when it is built or replaced from the playback,
  for as long as building the engine takes, so `keep()` copies nothing.
  Test: `native.filter_file`'s `default_layouts` checks that what plays on a
  stereo track shares the mono filter, and that a processor built from it,
  one replacing its filter with it and one publishing it prepared each
  filter each channel on its own (1 and 2 in give 0.5 and 1 out through the
  0.5 tap); a processor that skips the layout in any of the three, or
  routes both channels from the first, fails it.
- State (PLUG-58, jrp's review of `7bd024f`, §2.2):
  `decode_host_state_header()` reads what a state says before its filter
  (bypass, failed load, settings, preset name, whether a filter follows)
  from its first `host_state_header_bytes`, with the same checks as
  `decode_host_state()`, which now uses it. The VST3 controller's
  `setComponentState()` reads states with `read_state_header()`, which
  reads the filter past a block at a time, so the stream ends where it did
  and a state cut short is still refused. One difference: a state whose
  start is sound but whose filter is damaged now gives an unpaired
  controller its settings, where it was refused, and one restored off the
  UI thread while paired now keeps its settings pending, where it was
  ignored, so a controller whose processor goes before the next call on
  the UI thread shows them. The processor still refuses the state.
  Tests: `native.state` checks that the header agrees with the full decode
  for every version, from the whole state and from its start, that for
  states without a filter both accept the same bytes under every
  single-byte change and truncation, and that a start longer than the
  state or a size past the limit is refused; `vst3.adapter`'s
  `component_state_header_only` restores a 100,000-tap state on and off
  the UI thread and checks the settings shown, the stream position and the
  refusal of a state one byte short, and that a state whose filter is
  damaged gives an unpaired controller its settings while the processor
  refuses it.
- Sound files (IO-14): `decode_raw()` takes the sample width the RAW
  readers already validated and keep (`raw_sample_bytes()`), instead of
  working it out again from the sample type with a second mapping. Each
  RAW format's width now has one definition. Decoded samples are unchanged
  (`native.io`, `native.cli`).
- Plug-ins (PLUG-62): `accepted_line()` in `host_log.cpp` composes that line
  for every adapter, instead of one copy in the VST3 processor and another
  in the Audio Unit. See [the adapter
  contract](docs/develop/plugin-contract.md#status-and-log).
- Plug-ins (PLUG-61): every adapter starts its processor, at a host start
  and for a new Latency, with `HostFilter::start()`, which builds it, sets
  its bypass, resets it, records the activation and holds its fault signal
  while a failure is shown, so ROBUST-8's ordering is written once instead
  of in six places (LV2's silent processor for a start that cannot be built
  keeps its own short sequence). The hold now comes before the audio thread
  can take the new processor: the Audio Unit held it only afterwards, in
  its status update, so a fault in the first blocks of a new Latency's
  processor could briefly show Status Fault over a load failure. See [the
  adapter contract](docs/develop/plugin-contract.md#status-and-log).
- Filter selection (EDGE-17, jrp's review of `547e2dd`, §2): loading,
  `--inspect` and the advice when nothing fits take each candidate's
  default routing from one decision, `detail::candidate_layout()` (the
  wanted rate, `default_layout()`, and the exclusion of a four-channel file
  marked as Ambisonics B-format), with `detail::b_format_refused()` for
  when the advice names B-format; before, each wrapped `default_layout()`
  in its own rate check and B-format exclusion. The four true-stereo routes
  are one table, `detail::true_stereo_routes` (`portable/true_stereo.hpp`),
  read by the loader, `--inspect` and the plug-ins' Routing line, instead
  of three copies. No selection or routing changes. `native.inspection`
  now checks, for six filters and the B-format files at eight wanted rates
  and channel counts, that `--inspect` calls a filter playable exactly when
  loading takes it, selects the entry loading plays, with the routing
  loading lays out (true-stereo routes written out in the test, apart from
  the table), and, when neither takes it, that both name B-format or
  neither does. See
  [the implementation map](docs/develop/architecture.md).
- Saved state (PERF-26): VST3 `getState`, the Audio Unit's `SaveState` and
  LV2 `save` take a `HostSnapshot` under the control lock: the accepted
  filter as a `std::shared_ptr<const Configuration>` from
  `HostFilter::snapshot()`, with the preset name, the failed-load marker
  and the format's own parts (VST3's bypass and settings, the Audio Unit's
  filter file name, LV2's source path), then encode it outside the lock
  through the new `encode_host_state(const HostStateView&)` and
  `encoded_host_state_size(const HostStateView&)`, which borrow the parts.
  `HostStateView` has no default, so `encode_host_state({})` still means
  an empty `HostState`. A new `save_overlapping_replacement` case in each
  adapter's tests restores another filter after the lock is released and
  before the encoding (through test hooks: `saving_for_tests` in VST3 and
  the Audio Unit, `WorkerPoint::saving` in LV2) and checks that what is
  saved comes from before it and the next save from after it: in
  `vst3.adapter` the taps, preset name and settings; in `au.adapter` the
  taps, preset name and filter file name (its settings are parameters
  `AUBase` saves); in `lv2.adapter` the embedded filter and the path (its
  settings are ports the host saves). The Audio Unit case is compiled and
  run only on macOS CI. See [host state](docs/develop/plugin-contract.md#host-state).
- Releases (REL-12): a full release's notes say what was tested from the
  evidence attached to the candidate, as the production gate accepts it.
  The gate judges each ZIP and installer on its own evidence, and so do
  the notes: each host test that holds for a file (passed, on those bytes,
  with its record, the platform's architecture, 44.1, 48 and 96 kHz and
  mono and stereo) is named with its host, version and system build, and
  with the files it holds for when not all of the platform's; only a kind
  the platform's `unverified` rules allow and a file's evidence does not
  cover is listed as not verified, naming the system, the architecture or
  the files that lack it (by file name when a platform has several
  installers). Before, the notes listed every platform the rules
  allowed to ship untested, even with accepted evidence for it, and said
  nobody had tested it in a host; now they say no host test of those
  files was accepted, and that each was checked automatically only when
  the evidence shows it. `prepare_release.py`'s
  `verification_facts()` gives, for each platform and each of its files,
  the kinds that hold, the host test that holds (host, version, system
  build, record) and the kinds still outstanding; the notes are written
  from it, and the tests check those facts and the facts each sentence
  carries (what is named, whether an automatic check is claimed) rather
  than whole sentences (jrp's review of `547e2dd`, §5).
  `promotion_gate.py` gains `evidence_holds()` and `platform_files()`,
  which the gate and the notes share. See
  [production gates](docs/develop/releasing.md#production-gates).
- Plug-ins (PLUG-64): a new Gain mode takes one shared step in every
  format, `change_gain_mode()` in `portable/host_log.cpp`: it asks
  `HostFilter::estimate()` for the filter's estimate when Estimated needs
  it, gives it to the playing processor in place, and returns the log line
  and whether it reports a problem. The Audio Unit, VST3 and LV2 adapters
  each repeated those steps; they keep their own scheduling, status and
  host notifications around the shared step. Nothing users see changes.
  `native.host_settings` plays Estimated through it (`estimate_keeps_history`)
  and checks that a failed estimate is explained, not thrown
  (`filter_estimates`).
- Saved state (PERF-25): `native.host`'s `saved_state_bytes` case pins a
  small filter's saved bytes word for word, negative zero and a subnormal
  sample included, and reads them back. Other byte orders keep the
  word-at-a-time path, which no CI platform runs; it passed once when
  forced on a little-endian build.
- Host text (PLUG-55): `portable/decimal_text.hpp` (`fixed_text()`,
  `general_text()`, `decimal_value()`) writes and reads numbers in the
  classic locale, in place of `snprintf` and `strtod` in `setting_text()`,
  the report, the window model, Status, sample positions and the LV2
  instance refusal; a row in [invariants to preserve](docs/develop/architecture.md#invariants-to-preserve)
  now says so.
  `HostReport::gain_played_db` and `WindowContent::gain_played_db` carry
  the gain Estimated or Clip-safe plays as a number, so neither window
  parses the box's text (report encoding 3). Tests: `native.host_settings`,
  `native.host_report` and `native.window_model` run their text checks
  again in a locale with a decimal comma when the machine has one
  (`tests/native/comma_locale.hpp`).
- Plug-ins (PERF-24): the plug-ins' mixing of Gain, Mix, bypass, mute and a
  replacement's crossfade is one sum per output sample, the filter's output,
  the old filter's and the dry signal each times a share computed once per
  frame, instead of three formulas chosen per sample. With no replacement,
  bypass or mute in progress the output is bit-identical, apart from the sign
  of some zero samples under full bypass; during those transitions it
  changes by at most one float rounding step of the signal level, about
  2e-8 of the output peak (1,451 of 345,600 samples in a scripted session).
  See [HostProcessor](portable/host_processor.cpp).
- VST3 (VST3-30): a Latency or Gain mode the host chooses while the
  controller is unpaired is kept as one record, the value with when and on
  which connection it was chosen (`Controller::Unsent`), instead of an
  optional value beside a separate record of when it was made. Taking or
  dropping the choice at pairing, or at a restore, now takes or drops the
  whole record. The rule is unchanged: a later restore the processor
  accepted wins over an earlier choice (`vst3.sync`, `vst3.adapter`).
- Engine (PERF-23): offline work gets an engine whose stages grow to eight
  times the largest real-time block (`detail::OfflineEngine`), and
  `convolver_estimate_benchmark` times the estimate. See
  [offline blocks](docs/develop/fft-measurements.md#offline-blocks).
- Host layer (DIAG-13): the failure record for a filter Convolver keeps
  although it does not suit the host (its kind, request, rate, channel
  counts, silence and reason) is built by one function,
  `unsuited_failure()` in `portable/host.cpp`, both when a load keeps such
  a filter (`keep_until_suited`, or PLUG-42 with nothing suiting playing)
  and when a start finds it (`HostFilter::activation()`).
  Each caller still decides what happens next, and a replacement refused
  while another filter plays keeps its own path. A later change to that
  diagnostic reaches both. No change to what plays or what Status, the
  window or the log say (`native.host`, `native.host_report`).
- Upgrade tests (COMPAT-1): the published 0.18.29's files are kept in
  `tests/upgrade/0.18.29/`: its example presets and first-use examples, the
  audio its own CLI and VST3 plug-in rendered from them, the state its LV2
  plug-in saved, and the `ClassInfo` its Audio Unit saved (captured on a
  macOS 26 runner), so `upgrade.cli`, `vst3.upgrade`, `lv2.upgrade` and the
  Audio Unit workflow's state check test every later build against them.
  Its renders and LV2 state match 0.14.0's byte for byte, except the echo
  presets, whose filter changed. See
  [files from released builds](tests/upgrade/README.md).
- Plug-in contract (DOC-27): the table of four states (empty, active, kept
  but unsuited, failed) in
  [states and transitions](docs/develop/plugin-contract.md#states-and-transitions)
  is the authoritative account of what plays, what is saved and what Status
  shows; the earlier table of three situations is now a short introduction
  to it, and the kept state's dry-signal rule is worded as the code
  applies it. The table now says a file chosen while the host is not
  playing is Kept when it does not suit a configuration the host is known
  to have (PLUG-27), and the PLUG-27 bullet names the answer
  `HostSettling::check()` gives while the host plays,
  `keep_unless_one_plays`. The lifecycle tests' reference model still writes its
  expected answers from the contract, not from production code.
- Tests (CI-55): `native.engine_stress` has 300 seconds instead of 120. In
  the Linux Debug sanitizer build with the Ooura backend it took 63 to 120
  seconds in recent runs, about twice as long on slow runners, and timed out
  on 26 November 2026, which turned `main` red. The test is unchanged: the
  same trials, and no timing in it. Its CTest cost is now 120, its longest
  time in CI. See
  [native production tests](docs/develop/testing.md#native-production-tests).
- Filter files (EDGE-16): each reader asks `ambisonic_b_format()` once, as
  it opens the file, and selection, inspection and the explanations read
  `SoundFile::ambisonic()`. The check walks every chunk of a RIFF, RF64 or
  BW64 file (sizes from `ds64`) and of a Wave64 file, up to the 65,536
  chunks `check_wave()` allows. Tests: `native.io` and `native.inspection`
  load and inspect the marking in six layouts, among them RF64 with the
  audio before the format chunk and Wave64 with a chunk of odd size, and
  `native.audio_toolbox` (macOS) checks that the Audio Unit's reader never
  plays them as true stereo (the shared fixture is
  `tests/native/b_format.hpp`).
- Host state (PLUG-53): version 5 adds `HostState::preset_name` after the
  flags (its byte length, then the UTF-8 bytes packed into zero-padded
  words), with the settings behind it when flag 8 is set. It is written only
  for a `storable_preset_name()` (at most `max_preset_name_bytes`, 200
  bytes); `HostFilter::load` sets `HostRequest::preset` from it, and the
  heading and the "Filter file" line come from `heading_name()` and
  `filter_file_name()`. The Audio Unit keeps the filter file's name under
  the new `ClassInfo` key `convolver-filter-name`. See
  [host state](docs/develop/plugin-contract.md#host-state) and
  [preset files](docs/develop/plugin-contract.md#preset-files).
- Tests (PLUG-53): `native.state` (version-5 fixtures, round trips and
  refusals), `native.host_report` (the heading, the file line and the kept
  filter's words with a preset name), `vst3.adapter` and `au.adapter`
  (`preset_name_heading`: from the menu and from Choose Filter, reopened,
  and cleared by a WAV), `vst3.preset` and `plugins.presets` (the tool's
  names).
- Releases: after publishing Convolver 0.18.29, jrp asked to move the
  baseline for the checks left, REL-3's walkthrough and COMPAT-1's REAPER
  project from 0.14.0 to 0.18.29
  ([decision](docs/project/decisions.md#releases)).
- Release (REL-1): `scripts/release/candidate.py` runs in two phases,
  `--phase build` (dependencies, compile, CTest, staging and the debugging
  symbols) and `--phase package` (the NSIS notice, seal, ZIP, package checks
  and installers), as two steps of each candidate job, so that the macOS
  signing step can run in the package phase with secrets the build and
  tests never see. See [candidates](docs/develop/releasing.md#candidates).
- Release (REL-1): the "Draft preview release" workflow and
  `prepare_release.py` have a production mode for a full release, which
  checks the production gates with the requirements on `main` and the
  evidence in `packaging/evidence/X.Y.Z.json`, and drafts a release that is
  not a pre-release. Production stays disabled (`production_enabled` is
  false), so a real run refuses; a pull request's dry run now also runs the
  production checks and lists every gate the newest candidate does not yet
  meet. The release policy says per platform what production needs: the
  macOS packages signed and notarized, the Windows packages unsigned, and
  named-host tests not required on Windows and Linux. See
  [production gates](docs/develop/releasing.md#production-gates).
- Window model (PLUG-52): `gain_position()` and `gain_at_position()` (the
  Gain slider's taper), `message_slot()` (the steady message height) and
  `watch_note()`, with `native.window_model` tests; `HostFilter` keeps the
  filter's noise gain (`filter_noise_gain()`), which Worst-case peak
  compares with the bound before any estimate is found. The Choose Filter
  button stays a pull-down because `NSComboButton` has no `bezelColor` for
  the fix's highlight ([format notes](docs/develop/plugin-contract.md#format-notes)).
- Tests (PLUG-52): `au.editor` checks the Audio Unit's change gestures, the
  taper, the steady height after a shorter message and the watch line;
  `vst3.editor` on Windows checks the taper, Ctrl-click and the steady
  height; report tests cover the long-reverb note and file names in the
  Cause.
- Releases (REL-11): the "Draft preview release" workflow's clean-machine
  jobs now also run the macOS packages, on GitHub's `macos-15` (Apple
  silicon, arm64 package) and `macos-15-intel` (x86-64 package): the checks
  on the unpacked ZIP and its VST3 library, then the `.pkg` installed and
  checked as on the build machine (`macos_installer.py`, with `auval
  -strict`), the installed VST3 library loaded, a first-use example rendered
  with the installed CLI, and `uninstall.sh` run. Windows is now also tried on
  `windows-11-arm` with an x86-64 Python, besides Windows Server 2025. Gaps,
  stated in the [publishing steps](docs/develop/releasing.md#publishing-an-unsigned-preview):
  GitHub has no macOS 14 image (retired 2 November 2026) and no Windows 11
  image for x86-64. The Audio Unit's version is checked against the
  package's own `VERSION.txt`, so the dry run on a pull request can check an
  earlier tag's files.

## [0.18.29] - 2026-11-26

The ninth published preview, for macOS, Windows and Linux, unsigned: a mono
IR file now plays on each channel, and a four-channel one on stereo audio as
true stereo, without a `.cfg`; the VST3 plug-in's window and audio halves
ask each other directly for the settings, so presets and later Latency,
Gain mode, Gain and Mix changes play, show and save the same in each order
of host calls its tests try; restores no longer copy the filter twice; and
REAPER's 64-channel layout offer is logged as a declined offer, not as a
refusal ([release](https://github.com/jrp2014/convolver/releases/tag/v0.18.29)).

### Added

- Filters (EDGE-3): a mono IR file, or any filter with one input and one
  output, now filters every channel of stereo or wider audio on its own, and
  a four-channel IR file on stereo audio plays as true stereo (left to left,
  left to right, right to left, right to right), without a `.cfg`. This is
  how REVerence, SIR3 and other convolution reverbs read these files. A
  filter that matches the channels exactly still wins, in a list too; a
  file marked as Ambisonic B-format is refused with the reason; a `.cfg`
  still routes any other layout. Status, the Convolver log, the window's
  Routing line, the command line's stderr and `--inspect` (`layout` in the
  JSON) say when a default routing plays. Convolver 4.4 refused such files.
  See [mono and true-stereo IR files](docs/use/configuration.md#mono-and-true-stereo-ir-files).
- README (DOC-24): a short **What to expect** section for the three uses
  Convolver is built around: room correction and crossovers, music at each
  track's own sample rate, and a reverb on a send. Each says what works
  today, with the measured load, and what you do. See
  [what to expect](README.md#what-to-expect).

### Changed

- Plug-ins (DIAG-11): the VST3 plug-in's log line for a channel layout it
  cannot take now reads as an offer it declined, not a failure: "The host
  offered 64 input and 64 output channels; Convolver takes 1 to 8 of each,
  so it declined.", with a note that hosts often offer several layouts and
  that the next "Started at" line gives the one in use. REAPER offers every
  instance 64 channels each way first, so every REAPER session logged a
  "Refused" line that looked like a fault (jrp's soak of 25 November 2026).
  On macOS the line goes to the unified log as information, no longer as an
  error. The command-line advice still appears only for a layout with more
  than 8 channels. See
  [status and the Convolver log](docs/use/plugin-status.md).
- Plug-ins (EDGE-3): in Ardour, a mono filter on a Flexible-I/O track now
  plays with the VST3 plug-in as Ardour sets it up, without setting its
  channels by hand. See [Ardour](docs/use/plugin-hosts.md#ardour).
- Documentation (DOC-25): the README no longer says that any mono or
  true-stereo reverb needs a `.cfg`, and the new
  [reverb responses](docs/use/configuration.md#reverb-responses) section
  explains how responses are routed (EDGE-3 then let mono and
  four-channel files play without one). The README's preview status now says what jrp ran in hosts on
  0.18.10, and the user guides no longer say the plug-ins are untried in
  named hosts, that every tool refuses to replace an existing output
  (`convolver` replaces it), or that a configuration list chosen before
  Audacity first plays always needs choosing again. Notes about how
  Windows previews before 0.13.12 had no window are gone, and the long
  paragraph on when a chosen file is checked is split by case.
- README (DOC-24): **What to expect** now says that in the VST3 plug-in the
  window, the host's controls, what plays and what the project saves end up
  agreeing in each order of presets, setting changes and reopened projects
  its automated tests try, even when the host is slow to pass a change from
  one part to the other, as VST3-26 made them; checked by automated tests but not yet in
  a host. See
  [what to expect](README.md#what-to-expect).
- VST3: the plug-in's two halves no longer pass settings and answers to
  each other in messages, which a host could deliver late or between the
  two calls of a restore. The controller now reads and asks the processor
  of its own instance directly (VST3-26, from jrp's step back on 24
  November 2026 after VST3-18, VST3-19 and the window-preset fixes), so the window,
  the host's parameters, what plays and what is saved agree in every order
  of host calls the tests try. A window preset chosen before a later edit or restore no
  longer comes back over it, a refused host preset no longer leaves the
  window showing its Bypass, and the host reads a restored latency even
  when it restores the same state twice. No change to the sound or to saved
  projects.

### Fixed

- VST3: Gain, Mix or Bypass that the host set in one instance's controls
  before its two halves had finished connecting no longer stay on screen
  after the host connects those controls to another instance; they show
  that instance's values. A host that restores a project on a background
  thread (an offline render) no longer changes the controls at the same
  time as the window or the host reads them; the restore takes effect at
  the host's next call on its main thread, before a Latency chosen or a
  Gain, Mix or Bypass set earlier can override it (VST3-29, found by jrp's review of
  25 November 2026 by reading the code and reproduced in the test harness;
  no host is known to do either). No change to the sound or to saved
  projects. See the
  [adapter contract](docs/develop/plugin-contract.md#settings).
- Plug-ins (EDGE-3): a four-channel WAVE file marked as Ambisonics B-format,
  chosen on a stereo track, is refused with the reason, also while the host
  is stopped or when no other filter plays. Before, it could be kept as a
  four-channel filter, silent, with advice to choose it again. See
  [mono and true-stereo IR files](docs/use/configuration.md#mono-and-true-stereo-ir-files).
- Filters (EDGE-3): when no entry of a configuration list matches, the
  explanation no longer says mono or true-stereo entries would be used for
  audio with unequal input and output counts, where they are not, and it
  says when a four-channel entry is marked as Ambisonics B-format on
  stereo audio, where it would otherwise play as true stereo.
- VST3: a Latency or Gain mode chosen in one instance's controls before the
  two halves had finished connecting can no longer be saved by another
  instance. When a host that passes messages late moved the controller to
  another instance before the first one answered, the pending choice went
  to the new instance and changed what it played and saved (VST3-28, found
  by jrp's review of 25 November 2026 in the test harness; whether a
  shipping host delivers that sequence is unknown; 0.18.12 and earlier did
  not keep pending choices, so they did not have it). A choice made before
  the controller first connects still applies; one made on a connection
  that never finished is dropped, and the controls show the instance's own
  setting. No change to the sound or to
  saved projects. See the
  [adapter contract](docs/develop/plugin-contract.md#settings).
- Estimate (FFT-5): whether a filter near the largest float gets a noise
  estimate no longer depends on the build. One tap of 3e38 got no estimate
  in one Linux build and an estimate in others, because the noise could
  overflow inside the FFT; now every filter with a No clipping figure has
  an estimate too, in the plug-ins and with `--gain-db auto`, which refuses
  only a filter that `no-clip` refuses as well. Ordinary filters' figures
  are unchanged, bit for bit. The plug-ins' `Too loud to estimate: No
  clipping's gain plays.` can no longer happen and is gone. See
  [gain and attenuation](docs/use/command-line.md#gain-and-attenuation).
- VST3 (VST3-19, jrp's review of 0.18.14): a Latency or Gain mode chosen
  just before a preset is restored no longer overrides that preset when the
  host delivers the choice late. The plug-in played and saved the earlier
  Latency (256) while its window and the host showed the preset's (512),
  so a project saved then reopened with 256. The restored preset now wins,
  and the host is asked to read the latency again. A host that restores
  the window's half first, or delivers messages late, is also asked again
  once the plug-in plays the preset's Latency. See the
  [adapter contract](docs/develop/plugin-contract.md).
- VST3 (VST3-22, jrp's review of 0.18.14): a status message whose report
  arrives damaged no longer sets the Status parameter to Active. When such a
  message also answered a restored preset, bringing the settings that play,
  Status showed Active although the preset had been refused; it now keeps
  the last status a whole report gave. See the
  [adapter contract](docs/develop/plugin-contract.md).
- VST3 on Windows (VST3-21, jrp's review of 0.18.14): the note under the
  Gain row in Estimate or No clipping is drawn in the small type of the
  window's other notes. It was drawn in the larger body type in space
  measured for the small one, so its lines could be cut off.
- VST3 (VST3-20, jrp's review of 0.18.14): a valid project or preset is no
  longer refused as "the saved project or preset could not be read:
  std::bad_alloc" when memory runs short after it was read. To tell which
  state an answer is about (PLUG-48), both halves of the plug-in encoded a
  second full copy of the filter, up to 64 MiB, at every restore; they now
  hash the bytes they read, which copies nothing. Restores are quicker too,
  including the one Audacity makes at every playback start: for a 120 s
  stereo filter, the host's whole round trip took 538 ms instead of 708 ms
  in a Linux release build ([PERF-22](TODO.md)). See the
  [adapter contract](docs/develop/plugin-contract.md).
- Windows (VST3-20, seen in the VST3 plug-in's tests): when memory ran
  out while a filter was being loaded, before Convolver could record why,
  the plug-in could later stop responding instead of reporting the failure,
  which may also have held up the host. The message for that case is now
  ready before it is needed. This dates from 0.17.4.
- VST3 (VST3-18, jrp's review of 0.18.12): after the plug-in refused a
  preset, a Latency, Gain, Mix or Gain mode changed before the host
  delivered the plug-in's answer to that preset no longer jumps back. The
  late answer set the shown Latency back to the 1024 that played at the
  refusal while the plug-in played the 256 just chosen, and reading Status
  again left them apart. A setting chosen or automated since the preset
  now keeps its value, also when automation sets the value the preset
  showed; the others still show what plays. See the
  [adapter contract](docs/develop/plugin-contract.md).

### For contributors

- VST3 (VST3-29): the controller records the connection on which the host
  set Gain, Mix or Bypass while unpaired, as VST3-28 does for a pending
  Latency or Gain mode, and keeps the host's value at pairing only on that
  connection or if set on none; both now use one `Made` record and test.
  `setComponentState()` off the UI thread keeps the state's values under
  `status_lock_` and marks the `Bridge` changed if paired;
  `take_restore_from_other_thread()`, called first by each host call on
  the UI thread that uses the controller's state (also `notify()`, before
  pairing), adopts them unpaired or lets the next read take the
  processor's, so every change to the controller's state is made on the
  UI thread. The controller's own parameter reads use
  `EditController::getParamNormalized()`, so a restore never lands inside
  another call. `vst3.adapter` `edits_follow_connection` (fails on `main`),
  `component_state_off_ui_thread` (four ThreadSanitizer reports on `main`)
  and `restore_elsewhere_before_pairing` (failed on the first version of
  this change).
- Host testing (HOST-12): the REAPER soak expects each return's own Active
  text: since EDGE-3, Status names a true-stereo filter
  ("Filter loaded: 48000 Hz, 2 in, 2 out; true stereo."), so on 0.18.25 and
  later the soak's true-stereo returns failed checks 2, 5 and 6 and gave no
  result (jrp's review of 25 November 2026). Check 6 now also needs the
  replaced return to read the true-stereo replacement's text, and the
  ReaScript waits for that text before reading it. See
  [a long REAPER soak](docs/develop/host-testing.md#a-long-reaper-soak).
- Inspection (EDGE-3): `--inspect`'s second pass stops at entries a list
  gained after the first pass read it, instead of reading past its record.
  Found in jrp's review of `a404df0`; tests in `native.filter_file`
  `default_layouts` and `native.io`.
- Host testing (HOST-12): done. jrp's first 30-minute REAPER soak, on
  25 November 2026 with the 0.18.23 candidate at a 128-frame block, had no
  new underrun and passed all six checks; REAPER reported no audio
  underrun time at all, so the run cannot tell no dropout from a device
  that does not report them
  ([record](docs/archive/reviews/2026-11-25-host12-reaper-soak.md)).
- Project status (DOC-26): identify the published preview, the independent
  walkthrough baseline and the source build used for the Mac host tests.
  The feature table now includes the REAPER, Audacity and GarageBand
  results from that session and links to the remaining checks.
- VST3 (VST3-28): the controller records the connection a pending Latency
  or Gain mode was chosen on (0 for none) and sends it when it pairs only on
  that connection or if it was chosen on none; reconnecting to the same
  processor therefore drops it too. `vst3.adapter`
  `pending_choice_follows_connection` checks jrp's sequence for Latency and
  Gain mode (both failed on `main`), A's held answer arriving afterwards,
  choices before any connection or between two still reaching the next
  processor, and the reconnection.
- Library (EDGE-3): `on_each_channel()` lays a 1→1 configuration out on
  several channels; `plays_on_each_channel()`, `true_stereo_routing()` and
  `routing_sentence()` in `host.hpp`; `detail::default_layout()` and
  `laid_out()` hold the rule, and `load_configuration()` selects in two
  passes so an exact match beats a default anywhere in a list. Plug-ins keep
  a mono filter 1→1 in their state and lay it out at each start. See the
  [plug-in contract](docs/develop/plugin-contract.md#default-routings).
- Tests (EDGE-3): `native.io`, `native.filter_file` `default_layouts`, the
  command-line tests, `vst3.adapter`, `lv2.adapter`, `au.editor` `files`
  and a new Ardour case (mono on a Flexible-I/O track with the VST3 plug-in).
- Host testing (HOST-12): the REAPER soak's buffer check now needs the
  audio device's block to be a whole number from 1 to 128 frames, read
  before and while playing; a block REAPER reported as 0 passed it before
  (jrp's review of 25 November 2026). See
  [a long REAPER soak](docs/develop/host-testing.md#a-long-reaper-soak).
- Measurements (PERF-21): `workloads.py` opens its summary with two
  verdicts: stereo room correction and the 2-to-6 crossover against the
  everyday budget (3% of one core at 48 kHz, Latency 0, 64-frame
  callbacks), and every workload measured at all four warm settings against
  the supported ceiling. It exits with status 1 when a budgeted workload is
  over the budget; the ceiling is reported only. `--budget` measures just
  the budget's two workloads, five rounds, in about ten seconds; the
  Workload measurements workflow has a matching "Only the everyday budget's
  workloads" option, and its job fails when a workload is over. The release
  steps run it on each preview's tag, and a result over the budget is
  investigated before publishing; the draft workflow does not require the
  run. `tests/native/benchmarks/workloads_tests.py` (pre-commit) checks the
  verdicts against a stand-in benchmark. On the cloud VM on 25 November
  2026: 0.90% for stereo correction and 1.95% for the crossover. See
  [the everyday budget](docs/develop/fft-measurements.md#the-everyday-budget).
- Status (DOC-25): the summary no longer says nobody has tried a build
  newer than 0.12.x in a host; it cites jrp's 0.18.10 session.
- Host testing (HOST-12): `scripts/reaper_check.py --soak` plays four
  sparse sources into four Convolver reverb returns (10 s and 30 s, stereo
  and true stereo, made by the script and `bin/convolver-preset`) for
  30 minutes with the audio device's block at 128 frames or fewer, replaces
  one return's filter halfway, and reports one of three results from
  REAPER's last-underrun times: no new underrun, at least one new underrun,
  or underrun reporting unavailable (or no result, when the soak did not
  run as specified). Its harness tests run in pre-commit against a stand-in
  REAPER; jrp's first run remains. See
  [a long REAPER soak](docs/develop/host-testing.md#a-long-reaper-soak).
- VST3 (VST3-27, a regression from VST3-26 that no published preview had):
  a late pairing message can no longer connect the plug-in's controls
  to another instance of Convolver. When a host that passes messages late
  moved the controller from one instance to another, the first instance's
  delayed message could pair the controller with it again: the controls
  showed that instance's settings, and a later Latency, Gain mode or chosen
  file went to it and changed what it saved, while the instance on screen
  kept its old settings (VST3-27, found by jrp's review of 25 November 2026 in the test
  harness; whether a shipping host delivers that sequence is unknown). The
  controller now pairs only with the answer to its current connection. No
  change to the sound or to saved projects. See the
  [adapter contract](docs/develop/plugin-contract.md#status-and-log).
- VST3 (VST3-27): the controller numbers each connection
  (`Bridges::stamp()`), starts it unpaired and sends the number in
  `ConvolverPairRequest`; the processor answers with its key and the number
  in `ConvolverPair`. Each time the processor connects it also sends
  `ConvolverPairAsk`, and the controller asks again, so a host that drops
  the request still pairs, on a reconnection too. The controller checks the number and
  keeps the `Bridge` under one lock, refusing an answer to any other
  connection and every answer while disconnected. `vst3.adapter`
  `pairing_follows_connection` checks jrp's two-instance sequence in 18
  variants through delaying proxies (three connection orders, whether the
  controller had paired with A, three arrival times), and that a pair the
  host disconnects and connects again, controller first with the request
  dropped, pairs again; on `main` the six in which A's answer arrives after
  B's failed ("a late pairing message from A changed the controller's
  Latency").
- Releases (REL-3): the preview notes no longer say the VST3 halves agree
  "whatever order the host delivers its calls in"; they name what the
  tests cover (host presets, window presets and later Latency, Gain mode,
  Gain and Mix changes, in every order the tests try), from jrp's review
  of 25 November 2026, and say that each window pairs only with its own
  instance (VST3-27 and VST3-28 fixed regressions no published preview
  had). They also list EDGE-3's mono and true-stereo routing, and the host
  checks still owed are introduced as "To retest on this preview", with
  what 0.18.10 showed
  ([publishing an unsigned preview](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- Engine (FFT-5): `estimate_attenuation()` filters the noise through a copy
  of the filter whose input gains, taps and output gains are scaled by
  powers of two to fixed levels well inside the float range, then scales
  the peak back in double,
  caps it at the bound and reads output below the smallest normal float as
  silence; it throws `std::overflow_error` only when that peak is beyond
  the largest float. `native.engine` `attenuation` checks that the estimate
  scales exactly from 2^-100 to 2^125, by taps or by route gains, and that
  a quiet route beside cancelling 1e38 routes is kept (from Codex's review);
  `native.host_settings` `filter_estimates` and `status_names_settings`
  check that 3e38 and largest-float taps have both figures. FFTW's plan
  changed output only by rounding at every level tested, and one tap above
  2^127 overflowed in the FFT stages with every plan
  ([extreme levels and the FFTW plan](docs/develop/fft-measurements.md#extreme-levels-and-the-fftw-plan)).
- Releases (REL-3): the release notes for the preview after 0.18.12 list,
  since 0.18.12, the VST3 plug-in's halves keeping in step whatever order
  the host uses (VST3-26, with VST3-18, VST3-19 and VST3-22), restores that
  no longer copy the filter (VST3-20), the Windows Gain note's type
  (VST3-21), an estimate for every filter No clipping can play (FFT-5)
  and the README's What to expect section (DOC-24). They say
  that every VST3 host check predates VST3-26 and that the new changes are
  checked only by automated tests
  ([publishing an unsigned preview](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- VST3 (VST3-26): `plugins/vst3/link.hpp`. The processor registers a
  `Bridge` under a random key and sends the key when it connects; the
  controller looks it up and calls the processor through `ProcessorLink`.
  The processor marks the `Bridge` and sends `ConvolverChanged`, which
  carries nothing, after host calls that change what the controller shows;
  the controller reads it again on the UI thread. Latency and Gain mode
  are always the processor's; Gain, Mix and Bypass are taken from the
  processor only when its generation moved. Removed: `RestoreFollow`,
  `StatusAnswer`, state digests, request numbers and eight message types
  (with `vst3.adapter` `damaged_report_message` and
  `damaged_report_keeps_status`, whose messages no longer exist). A
  configuration list waiting for the host's settings (PLUG-40) is now read
  again only by the window's report, no longer also by the report request
  that followed `setComponentState`. The controller never calls
  `restartComponent` inside another and compares Latency and Gain mode by
  their entry: Ardour reads parameters inside `restartComponent` and passes
  back float values (`convolver_vst3_sync` `float_host`). A Latency or Gain
  mode chosen before the halves pair is sent when they pair, unless the
  processor accepted a restore after it; so does Gain, Mix or Bypass the
  host set then, and a restored controller state's filter name. Bypass
  updates the Status parameter at once, without the window. `convolver_vst3_sync` passes every sequence and is
  registered as `vst3.sync`.
- Tests (VST3-25, from jrp's review of the shared-processor proposal, 24
  November 2026): `convolver_vst3_sync` generates sequences of host calls,
  window choices and message deliveries for one processor and controller
  pair, every sequence of one and two steps in every connection, delivery,
  restore-order and late-automation variant, seeded random longer ones
  and the 44 sequences jrp's reviews since VST3-19 found (pull
  request #281's `latest_action_wins`), also with a host that has no
  `setDirty` and hands edits back (Audacity), and judges each
  by one oracle: once the host has delivered everything, the controller,
  the host's view, the window's settings line, what plays, the latency the
  host last read, the save and a processor reopened from it all match the
  latest step that succeeded, and no `restartComponent` comes inside
  another. Named cases cover two instances, closing one, a processor with
  no controller, an offline restore on another thread, a save before a
  Gain edit is delivered, a choice made before the halves pair and a host
  that holds values as float (Ardour). On `main` at `3e3d5ef` 722 of 6,248
  sequences fail: a window preset whose answer a proxy delivers after
  a later edit or restore (the cases pull request #281 addresses), a
  refused restore after a Bypass change (the window and host show the
  saved Bypass while the processor keeps its own), and the same state
  restored twice controller-first with late delivery (the host is not
  asked to read the new latency), and Gain or Mix automation that reaches
  the processor after a refused restore (the window and host show the
  earlier value). It is built but not yet a CTest test;
  the change that makes it pass registers it. See
  [VST3 tests](docs/develop/plugin-testing.md#vst3-tests).
- Tests (VST3-19): `vst3.adapter` `accepted_restore_beats_queued_edit`
  replays jrp's sequence (Latency 256 and No clipping, then a preset with
  512 and Set) through forwarding and deferring connections, in the SDK's
  order and with the controller first, and checks what is shown, what
  plays, what `getState` saves and the latency the host last read, then
  restores the same preset again (no extra read in the SDK's order) and a
  1024 preset. On 0.18.14 it stops at "the host last read Latency 256
  (forwarding proxy, controller first)"; the deferring connection alone
  gives "shown 512, playing 256, saved 256".
- Tests (VST3-19, jrp's review of PR #279):
  `accepted_restore_follows_its_own_request` restores two presets with a
  Latency choice between them through a deferring connection (the request
  for the first must not make the processor forget the second), and
  restores a preset with the controller first, then a chosen file, then
  the same preset again, refused (its Latency must not come back). It also
  restores one preset twice and three times around a Latency choice
  through a deferring connection, and chooses 256, restores a 512 preset
  and then a refused one (512 still wins, and the saved filter is the 512
  preset's). Each sequence checks the filter saved as well as the Latency.
  On the first version of this PR it
  stopped at "shown 512, playing 256, saved 256, expected 512 (sequence
  1)" and "shown 512, playing 512, saved 512, expected 256 (sequence 2,
  controller first)"; on the second, at "... expected 512 (sequence 3)";
  on the third, at "shown 256, playing 256, saved 256, expected 512
  (sequence 5)".
- VST3 processor (VST3-19): what the processor knows about the restore the
  controller mirrored is one `RestoreFollow`, with one method for each
  event (a restore read, accepted or refused, any install, a report
  request, a status), so a path that changes what plays cannot forget to
  clear it.
- Tests (VST3-22): `vst3.adapter` `damaged_report_keeps_status` refuses a
  preset twice while a filter plays, the second time with every report
  damaged on its way, and checks that Latency still follows what plays and
  Status still says Load failed. It failed on 0.18.14 (Status 0, Active).
- Tests (VST3-21): `vst3.editor` on Windows checks that the Gain row's note
  uses the Mix note's font and that its wrapped text fits its height.
- Tests (VST3-20): `vst3.lifecycle` `restore_short_of_memory` restores a
  valid state with memory running out once at each allocation after the
  read, and fails if any refusal calls the state unreadable. It failed on
  0.18.14 at the first allocation after the read. On Windows it also hung
  there until CTest's timeout. The diagnostics and the fix point to
  `failure_message()`: its function-local static was first built for a
  failure recorded without a message, with no memory left, and the next
  call most likely waited on that static under the processor's lock. The
  message is now a namespace-scope constant in `portable/host.cpp`, and the
  test passes on Windows.
- Tests (VST3-18): `vst3.adapter` `edits_survive_late_answer` replays jrp's
  sequence through the deferring proxy: a refused preset, the user's
  Latency, Gain and Gain mode before the answer arrives, and a second
  refusal with only Mix changed. It failed on 0.18.12 ("the parameter shows
  Latency 1024 while the processor plays 256").
  `edits_before_controller_first_restore` covers a host that restores the
  controller first, with Latency and Gain mode chosen between the two
  calls. The status after a mirrored state carries the numbers of the last
  Latency and Gain mode messages the processor had heard (only choices
  made since the restore count, so a lost message cannot block later
  corrections), and Gain mode messages are numbered now, as Latency's
  were. `edits_survive_late_answer` also replays jrp's review of PR #278:
  automation setting Gain and Mix to the refused preset's own values.
- CI (CI-53): a later push to a pull request runs only the workflows that
  the files changed since that workflow's last full passed run need,
  counting what has landed on `main` since that run tested against it, and
  not when a newer run of that workflow failed; the `scope` job names the
  run whose result stands. On `main`, a merge that
  changes anything but documentation still runs everything; one that
  changes only documentation runs Lint. Every release and preview gets the
  full CI: the draft-release workflow refuses a tag on which the native,
  VST3, LV2, Audio Unit, fuzz and Lint workflows have not passed when
  started by hand. See
  [drafts and later pushes](docs/develop/ci.md#drafts-and-later-pushes).
- CI (CI-54): a draft pull request runs Lint and the Linux jobs only;
  marking it ready, or starting the workflows by hand on the branch, runs
  macOS and Windows.
- Process (DOC-21): fewer pushes and review rounds for simple changes.
  Merge `main` into a branch only on a conflict or when jrp asks; answer a
  review round in one push and never push only to record a pull request
  number; an independent review is needed only for code, DSP, plug-in,
  saved-state, `.cfg` and release changes, and its wording findings never
  block or start another round; a ready pull request's handoff note keeps
  only its State line; the status page changes only at milestones. See
  [while working](docs/develop/workflow.md#while-working).
- TODO (DOC-24): new items from jrp's usage review of 22 November 2026
  (summarised in PR #277): PLUG-51 (every output's routes in the window
  and Copy Diagnostics), HOST-12 (a 30-minute REAPER soak with four reverb
  returns, checking for new underruns) and PERF-21 (the everyday load budget); PERF-16 also reports
  the time until a chosen filter is fully heard, and EDGE-4 suggests
  preparing the second filter only when a comparison starts. See
  [TODO](TODO.md#execution-priorities).
- Measurements (DOC-23): [performance then and now](docs/develop/fft-measurements.md#performance-then-and-now)
  records jrp's comparison of the 2006 release with the current engine on
  his Apple M5 Max. With a 65,536-tap stereo filter in large blocks the 4.3
  and 0.18.8 engines both ran at about 1,540 times real time, against 40
  times for 2.19 on a 2006 Pentium 4; at a Latency of 256 frames (5.8 ms)
  the 0.18.8 engine was 4.5
  times as fast as the historical one with the same FFTW 3.3.11 build, and 3.4
  times as fast with Accelerate. The README's "Light on the system" point
  links it. The benchmark kit, the commands to rerun it and all 185 original
  measurements are in
  [`docs/benchmarks/2026-11-22-macos-stereo/`](docs/benchmarks/2026-11-22-macos-stereo).

## [0.18.12] - 2026-11-23

The eighth published preview, for macOS, Windows and Linux, unsigned: a
configuration list chosen before Audacity first plays now loads when it
plays with the window open, and exports hold it; a refused preset no longer
changes the settings shown; one Choose Filter menu replaces the window's
Choose…, Recent and Reload controls; and the Gain mode menu starts the Gain
row ([release](https://github.com/jrp2014/convolver/releases/tag/v0.18.12)).

### Changed

- Plug-ins (PLUG-50): in Convolver's window on macOS and Windows, the
  **Gain mode** menu now starts the Gain row, so the cut-off "Gain mo…"
  label is gone and one row says which gain plays. With Estimate or No
  clipping, the Gain slider and box are dimmed and the box shows the gain
  that mode plays; Gain keeps its value and plays again when you choose
  Set. A note under the row appears only when the box cannot say what
  plays: no filter loaded, a filter with no figure, or No clipping playing
  until the filter is estimated. See [Convolver's
  window](docs/use/plugin-window.md).
- Plug-ins (PLUG-50): one **Choose Filter** menu replaces the Choose…,
  Recent and Reload buttons and the "Reload when the file changes" box. It
  holds Choose File…, Reload (named for the file, as `Reload room.cfg`),
  Reload When the File Changes, the recent files and Clear Recent. On
  Windows it is a split button: its main part chooses a file and its arrow
  opens the menu. It is highlighted when choosing a filter is the fix, and
  dropping a file on the window still loads it. See [Convolver's
  window](docs/use/plugin-window.md).
- Plug-ins (PLUG-50): the Worst-case peak note says "(won't clip at this
  Gain and Mix)" instead of "(cannot clip …)".

### Fixed

- VST3 (PLUG-49, jrp's live session of 22 November 2026): in Audacity
  4.0.2, a configuration list chosen before the first playback now loads
  by itself when Audacity plays with Convolver's window open, as PLUG-40
  intended, and the export holds it. Before, Audacity handed the plug-in
  its own saved state back as playback started, which forgot the list:
  Status stayed Load failed and every export was silent until the list was
  chosen again. See [loading a filter](docs/use/plugin-filters.md#loading-a-filter).
- VST3 (PLUG-48, jrp's live session of 22 November 2026): a preset the
  plug-in refuses, such as one for 44.1 kHz chosen from REAPER's preset
  menu while a 48 kHz filter plays, no longer changes the Gain, Gain mode,
  Mix and Latency the host and the window show. Before, they took the
  refused preset's values (Latency 0) while the plug-in went on playing its
  own (Latency 1024).

### For contributors

- Plug-ins (PLUG-50): the window report has a new `gain_played` field
  (`gain_played()`), and `gain_note` now holds only what the Gain box
  cannot say; the report's encoding number is 2. The Windows window takes
  the Choose Filter menu's commands as `WM_COMMAND` (`win::menu_reload` and
  the others), which its test sends instead of opening the menu.
- Releases (REL-3): the release notes for the follow-up preview to 0.18.10
  list, since 0.18.10, the two VST3 fixes from jrp's live session (PLUG-49
  in Audacity, PLUG-48 for a refused preset) and the window's Choose Filter
  menu and Gain row, credit what jrp's live session checked on 0.18.10 to
  0.18.10 only, and say the new changes are checked only by automated
  tests ([publishing an unsigned preview](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- Tests (PLUG-49, PLUG-48): `vst3.adapter` `list_read_again` replays
  Audacity's playback start (its own state handed back, then a start)
  before the window reads the report; `refused_state_keeps_parameters`
  restores a preset for another rate while a filter plays at Latency 1024
  and checks the parameters, then an accepted preset's. Each failed before
  its fix; the second also gives the controller the state first, as a
  host against the SDK's order would, including the same preset refused
  at 48 kHz and accepted at 44.1 kHz. `HostFilter::list_waits()` and
  `Processor::unchanged_state()`; the controller's report request names
  the state it mirrored (`state_digest()`), and the status after the
  processor's outcome for it carries the settings that play
  ([adapter contract](docs/develop/plugin-contract.md)).
- Tests (HOST-11): done. jrp's second REAPER run passed all eight checks on
  0.18.10 built from the published tag, with Status read while the
  transport ran; jrp accepted that run as closing it ([record](docs/archive/reviews/2026-11-22-host11-reaper-run2.md)).
  The host-test automation plan is archived; the rest of its step 3 (the
  other presets, the refused preset, the wrong rate, Latency and the Audio
  Unit in REAPER) is HOST-13.

## [0.18.10] - 2026-11-22

The seventh published preview, for macOS, Windows and Linux, unsigned: a
filter chosen before the host plays is kept, a configuration list loads by
itself once the host plays (with the window open), a filter that does not
suit the host waits for a start that suits it, plainer wording in the window
and Status, the tail reported after a stop is the current filter's own, and
audible echo examples
([release](https://github.com/jrp2014/convolver/releases/tag/v0.18.10)).

### Added

- Documentation (PERF-3): the [limits guide](docs/use/limits.md#filter-length-channels-and-processor-load)
  states what one plug-in instance handles, from measurements of
  Convolver's processing, run as its plug-ins run it, on four shared
  machines (an Apple M1 virtual machine and Linux and Windows x86-64
  servers): room correction for up to 8 channels, stereo reverbs up to 60 s
  and true-stereo reverbs up to 60 s at 48 kHz or 30 s at 96 kHz kept up
  with room to spare, a full 8 × 8 matrix only at 48 kHz; and the memory
  and preparation time a filter takes.
- Releases: jrp published Convolver 0.14.0, the sixth unsigned developer
  preview, on 19 November 2026
  ([release](https://github.com/jrp2014/convolver/releases/tag/v0.14.0)).
  After publishing it he asked to move the baseline for the checks left,
  REL-3's walkthrough and COMPAT-1's REAPER project from 0.13.24 to 0.14.0
  ([decision](docs/project/decisions.md#releases)).

### Changed

- Plug-ins (PLUG-44): a filter kept because it does not suit the host's
  sample rate or channels now shows the Status **Waiting**, not Load failed,
  with what it waits for: `Silent, waiting for 44100 Hz: the host runs at
  48000 Hz.` (or `Only the dry signal plays, waiting for …` where Mix lets
  the input through). Nothing was refused, and it plays once the host starts
  the plug-in with settings that suit it. Load failed now always means a
  request was refused or a filter could not start; after a refusal it stays
  until a load is accepted, as before. The window shows Waiting in plain
  grey rather than red. LV2's `status` port keeps Load failed for it. See
  [status](docs/use/plugin-status.md#the-status-parameter).
- Plug-ins (PLUG-44): the window says each fact once. When the host's rate
  and channels suit the filter, the Audio section shows one line, `Host
  48000 Hz, 2 in → 2 out ✓ suits the filter`, instead of two; before the
  host has sent its settings it says `not known yet` once; Routing shows
  only with a filter; Ring-out shows only when it
  says more than the filter's Length (delays, a Latency, another rate);
  channels read `2 in → 2 out`
  everywhere. The reminder that a file can be dropped on the window is
  gone from under the name (the Fix and Choose…'s tip still say it). When
  a file is refused, the message now explains that file first and says
  once what becomes of the filter in the heading, by name: `room.cfg keeps
  playing.` while the host plays it, `room.cfg is still selected.` after
  Stop, and, for a kept filter that does not suit the host, `room.cfg is
  still selected and will play at 48000 Hz.` instead of telling you to
  change the project's rate (jrp's review). The note under the name says
  only `broken.wav was refused.`, and now also shows when a file is
  refused while a kept filter waits (before, only the log and the host's
  beep said so); the message no longer repeats the Latency row's "not in use yet"; the
  title gives the release number without the build's source revision,
  which the Software line keeps. Loudest peak is renamed **Worst-case
  peak**, so that it cannot be confused with the level meters planned
  under PLUG-10. See [Convolver's
  window](docs/use/plugin-window.md).
- Plug-ins (PLUG-44): for hosts that show only their own controls, Status
  ends with the gain that Estimate or No clipping plays (`Estimate plays
  -7.3 dB.`); Latency values read `0 frames (none)` for 0 in every format
  and, in VST3 and the Audio Unit once the host has started the plug-in,
  `256 frames (5.3 ms)`, and a VST3 host that types a
  Latency must give one of the listed frame counts; the VST3 parameters
  have short names (Gain, Mode, Mix, Lat, Bypass, Status); and LV2's
  latency output is named Reported latency, so hosts no longer show two
  controls called Latency. See [settings](docs/use/plugin-settings.md#settings).
- Packages (REL-10): the `echo` example presets and filters now sound like an
  echo: each sound comes back three times, 0.3 s apart, each repeat 6 dB
  quieter, where before a single copy 5 ms later only made the tone hollow.
  The three examples (identity, echo and repeat) now sound clearly different
  and show differently on a level meter. See
  [the plug-in examples](examples/plugin-presets/README.md).
- Plug-ins (DIAG-10): the VST3 and Audio Unit Status text also says when a
  setting does not play as chosen: a Latency not in use yet (`Latency 1024
  frames not in use yet.`), Estimate without an estimate for the filter
  (`No estimate: No clipping's gain plays.`, or `Too loud to estimate: …`)
  and a filter with no gain figure (`Silent: no gain figure for this
  filter.`, or `… only the dry signal plays.` where Mix lets it through),
  as the window's report does. LV2's `status` port keeps its
  five values (jrp, 21 November 2026): while a new Latency is applied or
  Estimate's figure is found the filter plays on and the port stays at
  Active, and the host's log now says so before saying what happened.

- Plug-ins (PLUG-39 step 6, which finishes PLUG-39): the latency and tail
  the host reads are written in one place in each of VST3 and the Audio
  Unit, from the newest processor or, with none, from the accepted filter
  (`HostFilter::filter_tail()`, which replaces `HostChange::inactive_tail`).
  One reading changes, while no audio runs: once the host has stopped the
  plug-in, the tail the host reads and the window's Ring-out row are the
  accepted filter's, where they stayed at the longest filter the last
  processor had played (or at 0 for a filter that did not suit the host).
  `vst3.adapter`'s `edge_cases` and `au.adapter`'s `timing_in_seconds`
  check it. Audio, saved state and every other message are unchanged.
- Library (PLUG-39 step 6), in 0.18.0: `HostChange::inactive_tail` is
  removed; `HostFilter::filter_tail()` gives the accepted filter's tail
  instead, found when the filter is accepted. An incompatible API change,
  so a minor version step. The
  [plan](docs/archive/plans/2026-11-13-load-restore-consolidation.md) is
  archived with its recount.
- Documentation (HOST-10): the plug-in guide has an Ardour section, by the
  track's Pin Mode (tried with Ardour 8.4 and 9.0). On a Strict-I/O track,
  Ardour's default, a mono or stereo filter plays in the VST3 and the LV2
  plug-in, but a crossover cannot (the track keeps its channel count). On a
  Flexible-I/O track, the LV2 plug-in plays its mono, stereo and 2→6
  layouts, while the VST3 plug-in gets 2 inputs and 2 outputs whatever the
  track has, so a mono or crossover filter plays silence; the guide gives
  Pin Connections steps that should let a mono filter play there (the same
  settings, made from a script, played it; a filter chosen before the
  channels change plays once they do, since PLUG-42), and a crossover
  cannot be set up that way. Ardour also leaves Gain mode and Latency out of its controls
  for the VST3 plug-in, and names all four of the LV2 plug-in's settings.
  The LV2 ports table now lists `gain_mode`.
- Plug-ins (PLUG-40, from jrp's Audacity pass of 21 November 2026): a
  configuration list chosen in Convolver's window before the host has
  played is no longer something to choose again. With the window open, it
  loads by itself, as if chosen, when the host plays, and the project is
  marked changed (it is not added to Recent). Checked by automated tests,
  not yet in a host. Once Convolver has seen the host play, Status and the
  window say "The host's settings are now known (48000 Hz, 2 in, 2 out):
  choose the configuration list again." (Status in short) instead of still
  saying the settings are unknown; a brief start without playing, such as
  Audacity's after a parameter edit, does not count. The window no longer
  suggests dropping a file beside any refusal. VST3 and the Audio Unit; the
  Audio Unit's part is checked only on macOS CI
  ([when a chosen file is checked](docs/use/plugin-filters.md#loading-a-filter)).
- Documentation (VST3-17): in Audacity, Convolver's **Choose…** and
  **Recent** are now checked routes alongside Audacity's preset menu. jrp
  checked the 0.16.14 candidate in Audacity 4.0.2 on macOS on 21 November
  2026: a filter chosen before playing was in the export with the window
  open and, after saving, quitting and reopening, in the next export; a
  configuration list chosen after one playback took its 48 kHz entry
  ([record](docs/archive/reviews/2026-11-21-vst3-17-audacity-pass.md)).
  The guides, status and the release notes' text say so; **Reload**,
  reloading when the file changes and a `.vstpreset` chosen in the window
  remain checked only by automated tests.
- Library and tools (PLUG-39 step 5b): exceptions keep their message's
  parts (problem, cause, fix, note) typed beside their text, and every catch
  block reads the parts rather than parsing the "Cause: ", "Fix: " and
  "Note: " lines back. The exception types and their `what()` text are
  unchanged, so nothing a user reads changes. `HostFilter::fail_activation()`
  gains an overload taking the exception, which keeps only its problem as
  the reason, and the string form is documented to take the reason as a
  phrase. One LV2 log line differs, and only when memory runs out twice:
  when recording an activation failure itself runs out of memory and an
  earlier load failure had been recorded without its message, the log now
  says that memory ran out before Convolver could record why, where it
  logged nothing.
- Plug-ins (PLUG-39 step 5a): the window's report travels as one typed
  value. `encode_report()` and `decode_report()` in
  `portable/host_report.hpp` encode it once for the VST3 message between the
  processor and the controller and for the Audio Unit's report property
  (64000, now a `CFData` instead of a dictionary of strings), and read it
  back whole or not at all; the windows no longer parse tab-separated
  lines back. The VST3 controller derives the Status text and Copy
  diagnostics from the report it holds rather than keeping copies.
  `report_fields()` is removed, and `HostStatusLine` gains `operator==`.
  Nothing a user sees or hears changes.
- Library (PLUG-39 step 4a), incompatible, hence 0.17.0: the accepted
  filter is shared rather than copied, as jrp chose on 20 November 2026.
  `HostFilter::filter()` returns a `std::shared_ptr<const Configuration>`
  (null while no filter is accepted) instead of a
  `std::optional<Configuration>`, and `HostPlayback::filter` is the same
  shared, immutable filter, so activation and a copy of the `HostFilter`
  no longer copy the filter's samples; `filter_playback()` also takes the
  shared filter. Output and saved state are unchanged.
- Audio Unit (PLUG-39 step 4a, PLUG-30): the Status and the window's report
  are built from one diagnostics snapshot that every control change
  publishes whole, together with the Gain, Mix, bypass, latency and tail
  set when they are read. The report cache and the copies of the status
  are gone, so the window no longer waits for a load or the Latency work
  when it had no earlier report, and the report follows a bypass switched
  while that work holds the control lock. The contract lists every call
  that does not wait for the control lock, with a held-lock test for each.
- Plug-ins (PLUG-39 step 1b): in LV2, choosing the file of the filter
  already playing again keeps it and what it is playing, so its tail rings
  on, as choosing it again in the VST3 and Audio Unit windows already did
  (jrp's choice, 13 November 2026). The decoded filter decides, never the
  file name: a file of the same name whose contents changed loads as before.
- Library (PLUG-39 step 1b), incompatible, hence 0.16.0: `HostFilter::load()` decides
  what an accepted request changes besides the filter and returns it as a
  `HostChange` (the settings to apply, restored state's bypass, and the
  filter's tail while no processor plays), from the request's new `kind`
  (`HostRequestKind`: restored state, a session the host is opening, which
  replaces even the filter already playing, or a file chosen in the
  plug-in). `set_estimating()` is removed: a load whose state holds settings
  finds the estimate their Gain mode needs, and a refused one leaves
  `estimating()` as it was. `fail_request()` takes the processor that plays
  and silences it after a failed first load, and `HostProcessor::play()`
  keeps the processor or replaces it, as an install callback needs.
- Library (ROBUST-8), incompatible, hence 0.15.0: `HostFilter::activate(const
  HostLayout&)` is split in two. `activation()` returns a `HostActivation`
  (what to play, as `playback`, and the failure and notice it would record)
  and changes nothing; `activate(HostActivation&&)` records it and cannot
  fail. Build the processor from `activation().playback`, then call
  `activate()` once nothing can stop that processor from playing.

- Builds (CI-43): the Mac preview packages are built with the newest Xcode
  on GitHub's macOS 26 images (Xcode 26.6 today, was 16.4 on macOS 15), still
  for macOS 14 and later, and the Linux packages with GCC 12 (was 11), still
  on Ubuntu 22.04 for glibc 2.35. CI tests with the newest GCC and Xcode the
  images have, the newest LLVM release branch (Clang 23 today, was 21) and the newest
  stable Python (3.15, was 3.12); the Audio Unit job runs on macOS 26, and the
  LV2 tests run on the newest Ubuntu image with its lilv (the Ardour test
  stays on Ubuntu 24.04 until it works with Ardour 9).
  Output may differ within the tested tolerance. Contributor guidance now
  says to keep every external dependency, compilers and CI machines
  included, on its newest formal release
  ([compilers and CI machines](docs/develop/build.md#compilers-and-ci-machines)).
- Plug-ins (PLUG-39 step 4): with bypass on, the window's report and the
  Convolver log say what bypass plays instead of saying that the filter
  plays: a fault reads "Bypass is on: the input plays unfiltered." instead
  of "The filter keeps playing.", a refused replacement "The previous
  filter is kept. Bypass is on: the input plays unfiltered.", and the start
  log line "Bypass is on: the input plays unfiltered. Loaded: …", as Status
  has done since PLUG-36. VST3's log line for restored state kept until the
  host suits it says what plays meanwhile (silence, Mix's dry share or
  bypass) instead of always "plays silence", and the log says a list entry
  chosen for a wider bus "is used" rather than "plays". A fault counted
  before the host stopped, with bypass off, reads "The filter is kept and
  plays when the host starts again." instead of "The filter keeps
  playing.", since no processor runs then, even when the host's rate and
  channels stay known after it stopped (`HostReportFacts::running`, from
  jrp's review). The audio is unchanged.
- Plug-ins and Library (PLUG-39 step 4b): one rule in the library shows a
  filter's saved name only while that filter plays (`HostFilter::offer_name()`).
  VST3 offers the name from its controller state there instead of keeping
  two name pairs in the processor and two in the controller, and the report
  gains `filter saved name`, which the VST3 controller state saves. A
  refused preset still never renames the playing filter. The Audio Unit
  now names restored state that brings no name of its own (an "Untitled"
  preset) after the same filter's earlier file or preset name instead of
  "Restored filter", as VST3 already did. One rare VST3 order shows
  "Restored filter" where it showed the name before: a refused preset, then
  another preset, then the first filter's component state alone with no
  controller state, since only the last offered name is kept.
- Plug-ins and Library (PLUG-39 step 4c): one function,
  `host_status_value()`, orders a plug-in's status (a load failure, then a
  fault, then Bypassed, then the filter, then a failed load, then no
  filter). `host_status()`, the window's report and LV2's status port all
  follow it instead of ordering the record again. Nothing shown changes.
- Audio Unit (PLUG-39 step 3c): as in VST3, a new Latency and
  uninitializing no longer wait for `Render` to let go of the processor
  they replace; the next control call frees it. Nothing heard or reported
  changes.
- VST3 plug-in (PLUG-39 step 3b): choosing a new Latency while audio plays
  no longer holds the host's control call until the audio thread finishes
  its block. The new processor is offered and reported at once, as before;
  the one it replaces is freed by the plug-in's next control call once the
  audio thread has let it go. What plays, the latency reported and the
  pause while the new processor fills are unchanged.

### Fixed

- Plug-ins (PLUG-47, jrp's reviews of 21 and 22 November 2026): a
  configuration list chosen in Convolver's window before the host had
  played, which Convolver then loads by itself once the host plays with the
  window open (PLUG-40), now joins Recent when it loads, as a chosen file
  does, also when the window was closed and opened again meanwhile.
  Before, it was never added. See
  [loading a filter](docs/use/plugin-filters.md#loading-a-filter).
- Plug-ins (PLUG-46, jrp's review of 21 November 2026): while the host has
  the plug-in stopped, the tail it reports and the window's Ring-out are the
  filter's own length when the filter's sample rate differs from the host's.
  Before, the filter's frames were counted at the host's rate: a 48 kHz
  filter with a 1 s tail, after the host started the Audio Unit at 96 kHz
  and stopped it, reported a 0.5 s tail and the window showed 500.0 ms. The
  VST3 plug-in now gives that tail in the host's samples at its last rate,
  rounded up. See the
  [adapter contract](docs/develop/plugin-contract.md).
- Audio Unit (AU-19, jrp's reviews of 21 and 22 November 2026): a Latency
  changed while the host has the plug-in uninitialized no longer leaves
  Status and the window saying it is "not in use yet". Uninitialized, the
  choice is selected for the next start, as the VST3 plug-in already said,
  and the window is told once the change is applied. Until then, for a
  moment, the latency the host reads can still be the previous one. In
  both formats, the window's Latency row now says "selected for the next
  start" while the host has the plug-in stopped. See
  [Convolver's window](docs/use/plugin-window.md).
- Plug-ins (PLUG-42, jrp's decision of 21 November 2026): in the VST3 and
  Audio Unit plug-ins, a filter that does not suit the host's sample rate or
  channels, as a preset, an IR file or a `.cfg`, is refused only while
  another filter that suits the host is playing. With nothing playing it is
  kept and saved with the project, plays silence with the reason in Status,
  and plays when the host next starts the plug-in at its rate and with its
  channels; the log says it waits for audio settings that suit it. Until
  then Mix's dry share and bypass pass the input where the host's and the
  filter's counts are all equal, as for any filter kept that way, where a
  refused first filter played silence. A filter or the input that played
  before it mutes within 1.3 ms; a filter kept that way before is replaced
  without a gap in the dry share or bypass where the new one passes them
  too. Before, it was refused and
  the project saved the failure: in Ardour 8.4, a filter chosen just
  before Ardour restarted the plug-in with the outputs set in Pin
  Connections was refused and the export was silent. A configuration list with no entry for the host is still
  refused. A filter refused while another plays stays refused, and the
  refusal now says the filter Convolver has stays selected when the host
  restarts the plug-in, even with settings that suit the refused one. The
  LV2 plug-in, whose settings never change, refuses as before.
- Plug-ins (PLUG-41, from jrp's review of 21 November 2026): a filter file
  chosen in Convolver's window waits for audio in the current start in both
  formats. The VST3 plug-in refused a file chosen just after the host
  stopped and started again with the same settings, before any audio of
  that start, from audio played in the earlier start. The Audio Unit
  counted a render of zero frames as the host playing, so after one it
  refused a chosen file that should wait, and refused restoring a 48 kHz
  project after a 44.1 kHz probe (error -10851). No change to the sound.
- Plug-ins (PLUG-27): a filter file chosen in Convolver's window before the
  host plays is kept and saved with the project, and checked when the host
  plays audio through the plug-in; until then Status says "Filter selected.
  Waiting for the host's audio settings." rather than judging it against a
  brief start at a placeholder rate. In Audacity 4.0.2, which sets up the
  plug-in at 44.1 kHz until it first plays whatever the project's rate, a
  48 kHz filter chosen before playback was refused, and the project then
  saved that failure, so exports were dry or silent (jrp's run of 0.14.0,
  20 November 2026, [record](docs/archive/reviews/2026-11-20-vst3-17-audacity.md)).
  A configuration list needs the host's rate and channels to choose its
  entry: before the host has started the plug-in it is not loaded, and the
  window says to play audio once, then choose the list again; a list with
  no entry for the rate the host last ran at is refused naming it, with
  the same step added to the advice while the host is not playing. While the
  host plays, a file that does not suit it is still refused and the working
  filter keeps playing. VST3 and the Audio Unit
  ([when a chosen file is checked](docs/use/plugin-filters.md#loading-a-filter));
  checked in Audacity 4.0.2 on macOS with the 0.16.14 candidate (jrp, 21
  November 2026, [record](docs/archive/reviews/2026-11-21-vst3-17-audacity-pass.md)):
  Status said it was waiting, both exports had the filter, and a list
  chosen after one playback took its 48 kHz entry. The Audio Unit's part
  is checked only by automated tests.
- Documentation (DOC-18, from an outside audit of 20 November 2026): the
  user guides no longer contradict the plug-ins. **Choose…** opens a
  Convolver `.vstpreset` (the first-sound guide said it read no presets);
  the concepts page describes the non-uniform engine of 0.13.0 and lists
  Gain mode among the settings; the pages that named only macOS for
  Convolver's window include the VST3 window on Windows, with its Copy
  Diagnostics for a problem report; the package list names the Linux LV2
  plug-in, and presets and the plug-ins table name Gain mode; and TODO IDs
  no longer appear in the user guides.
- Plug-ins (PLUG-36): while bypassed, Status and the window's report say
  what bypass plays when no filter is heard. A kept filter that does not
  suit the host (another sample rate, say) showed "Silent:" while bypass
  passed the input; it now shows "Load failed. Bypass is on: only the dry
  signal plays." and the reason. With no filter loaded and Gain or Mix
  changed, Status gave the level they set, though bypass plays the input
  unchanged; it now says "No filter. Bypass is on: audio passes
  unchanged." Where bypass plays silence (after a failed load with no
  filter kept, or with unequal counts) both still say so. The audio is
  unchanged. The plug-in contract now lists each
  loading state against every request and host event, with its tests.

- Plug-ins (ROBUST-8): when a new Latency cannot be applied because memory
  runs out, the status and the window's report stay as they were. Before,
  Status could show Fault again for faults a later filter load had cleared,
  and, if memory ran out while the filter was checked against the host,
  read Active over a filter playing silence. Now a new start is recorded
  only once its processor plays. What plays is unchanged.

### For contributors

- Tests (PLUG-47): `vst3.adapter` `list_read_again` and `au.editor`
  `list_read_again` check Recent before and after the list is read again;
  the Audio Unit test chooses the list in a window that then closes.
- Tests (PLUG-46): `au.adapter` `timing_in_seconds` follows jrp's sequence
  (a 48 kHz filter, the host's rate changed to 96 kHz, a start and a stop);
  `vst3.adapter` `edge_cases` checks the inactive tail at 44.1 and 96 kHz;
  `native.host_report` checks Ring-out at the filter's rate.
- Tests (AU-19): `au.adapter` `timing_in_seconds` changes the Latency while
  uninitialized and checks the Status text before and after the Latency
  work, and that the window is told; `native.host_report` and
  `native.window_model` check the report's `latency_next_start` and the
  Latency row's note.
- Host layer (PLUG-44): `HostFilter::waits_for_settings()` (Kept, unsuited
  with no refused request) gives the Waiting value; `latency_value_text()`
  in `host_report.hpp` names a Latency for every format. Tests in
  `native.host`, `native.host_report`, `native.window_model`,
  `vst3.adapter`, `au.adapter` and the macOS window tests follow the new
  text ([contract: status and log](docs/develop/plugin-contract.md#status-and-log)).
- Host testing (DOC-22): the Mac walkthrough no longer assumes Latency
  starts at 256. GarageBand's settings step sets 256 and checks it is in use
  before the change to 1024, and REAPER's log line reads `from 0 to 1024`.
  Audacity's configuration-list check loops for at least two seconds, so
  the 85 ms example cannot end before the window sees the host's settings,
  and keeps the list selected for the export. The GarageBand preset steps
  delete each old preset first, so one left from an earlier preview cannot
  stand in under the same name, and the Latency checks name the menu value,
  not the detail beside it, which shows the time added. jrp found all three in his 21 November
  review.
- Tests (REL-10): the package probe checks every tap of each example against
  its own independent list, so it follows the echo's four taps.
- Packages (REL-10): `examples.json` gives each example's latency as 0, the
  default since PERF-2, where it said 256. The echo examples are longer
  (0.9 s), so the generated `presets/` folder grows from about 1.2 MB to
  5.2 MB, and each future upgrade capture (`tests/upgrade/X.Y.Z/`) to about
  13 to 15 MB, from 4.4 MB for 0.14.0.
- CI (CI-52): the fuzz and version jobs have time limits, so a hang stops
  instead of running for GitHub's six hours. The fuzz job stops after 45
  minutes (the Monday run's four 600-second campaigns, two at a time, take
  about 20 after the build); a manual fuzz run sets its own length, so it
  keeps the six hours. The version job stops after 10 minutes.
- Releases (REL-3): the draft release's notes describe the seventh
  unsigned developer preview, made for jrp's live host testing and the
  independent walkthrough: `PREVIOUS_PREVIEW` is 0.14.0, and `CHANGES` in
  `scripts/release/prepare_release.py` lists in users' words what changed
  since (a filter chosen before the host plays is kept, a configuration
  list loads by itself once the host plays, a filter that does not suit the
  host waits for a start that suits it, Status names a setting not in use,
  the tail after a stop, bypass wording, and the new Ardour and limits
  guides). The known limitations add the host checks not repeated on this
  version, Ardour's VST3 channels, and the features new since 0.14.0 that
  only automated tests have checked
  ([releasing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- Records (DOC-20): pull requests no longer edit the top of `CHANGELOG.md`,
  TODO's done list, the decisions log or `VERSION`, the places where two
  open pull requests used to conflict whenever one merged. Each adds its
  own file, `changes/<ID>.md`, with its changelog entries, its finished
  item's done line and any decision of jrp's
  ([form](changes/README.md#the-form)), and `scripts/fold_changes.py` folds
  the fragments into those pages, in the order they merged, and deletes
  them: in the release-notes pull request before each preview, or sooner
  in a pull request of its own. Pre-commit refuses a fragment that could
  not be folded, and the repository checks count an ID ticked in one as
  done. A minor or major version step is now a `version:minor` or
  `version:major` label on the pull request, which the version workflow
  reads through the GitHub CLI on merge; an explicit `VERSION` edit is
  still honoured. A new rule clears whatever a change has processed:
  folded fragments and scratch files are deleted, finished plans and dated
  evidence archived
  ([change fragments](docs/develop/workflow.md#change-fragments),
  [clearing processed records](docs/develop/workflow.md#clearing-processed-records),
  [source versioning](docs/develop/versioning.md#minor-and-major-versions)).
  Pre-commit now also runs the versioning tests when the version helper
  or its tests change, as CTest's `versioning` test already did. A pull
  request that changes only the record checks, the fragment folder or their
  tests now runs Lint alone, and one that changes the version helper adds
  only the native workflow, instead of every plug-in workflow
  ([CI triggers](docs/develop/ci.md#ci-triggers)).
- Code (PLUG-24): `HostProcessor`, the plug-ins' audio path, moved out of
  `portable/host.cpp` into `portable/host_processor.cpp` unchanged; the
  gain, Mix and dry-signal rules it shares with `HostFilter` are in
  `portable/host_common.hpp`. Public APIs, saved state, messages and audio
  are the same.
- CI (CI-51): the Audio Unit workflow's two
  sanitizer jobs, the AU tests with ASan and UBSan and the fallbacks, and
  `au.adapter` under ThreadSanitizer, run as steps of its `au` job after the
  Release build and tests, each in its own build folder and even when an
  earlier part failed. A pull request that changes the core takes three of
  the account's five macOS runners instead of five, or five instead of seven
  with the candidates, and every test still runs
  ([CI triggers](docs/develop/ci.md#ci-triggers)).
- Tests (CI-50): `vst3.lifecycle` has a 600-second CTest limit, as
  `au.lifecycle` and `lv2.lifecycle` have, instead of 300. The Intel macOS
  candidate took 124 to 221 seconds in ten passing runs on 20 and 21
  November 2026 and timed out at 300 on a slow runner (run 44934007168).
- CI (CI-49, from an outside CI analysis jrp passed on on 21 November
  2026): pull requests no longer run the advisory **Newest upstream lilv**
  job, which builds the newest lilv, zix, serd, sord and sratom from source;
  like the advisory pluginval pre-release (CI-38) it still runs on pushes to
  `main`, the weekly and manual runs
  ([pre-releases](docs/develop/build.md#pre-releases-and-newer-upstream-versions));
  `tests/ci_scope_tests.py` accepts that extra condition only for the
  advisory jobs it lists, and requires it of them. The Monday runs with macOS jobs now start half an hour apart
  (candidates 06:23, Audio Unit 06:53, VST3 07:23 UTC) instead of together,
  so they no longer queue for the same five macOS runners. The analysis's other
  proposals were not taken: the Accelerate and Ooura builds keep the
  package consumer tests, because the installed package's configuration
  differs for each FFT backend and those builds are the only check of the
  Accelerate and Ooura packages; the Ardour and LV2 tools jobs stay without
  a compiler cache (builds of 17 to 35 s, never the last job, and the
  repository's cache space is shared).
- Tests (HOST-10): the headless Ardour test plays the mono and stereo
  examples on Strict-I/O tracks too, as Ardour's window adds by default
  (`CONVOLVER_STRICT_IO`), and the mono example in the VST3 plug-in on a
  Flexible-I/O track with its channels set by hand, as the Pin Connections
  window's Manual Config does: outputs only (all Ardour 8's window can set
  for a VST3) and outputs and input pins (Ardour 9's). It prints the
  track's Pin Mode, Ardour's
  natural streams, the insert's channels and the name Ardour gives each
  input parameter, the layout lines the Convolver log gained in each case,
  and the whole log when an export does not match the oracle. After
  setting the channels it waits until the log says the plug-in started
  with them: Ardour 8.4 restarts the plug-in a little later, and a preset
  loaded before that was refused and saved as a failure (PLUG-42).
- Benchmarks (PERF-3): `tests/native/benchmarks/workloads.py` measures
  callback times, peak memory and preparation for long and multichannel
  filters through `HostProcessor`, and the manual Workload measurements
  workflow runs it on GitHub's Linux, macOS arm64 and Windows runners. The
  first runs (21 November 2026) are in [FFT measurements](docs/develop/fft-measurements.md#supported-workloads):
  no supported workload needs FFT-2, PLUG-11 or EDGE-11's other candidates;
  cost grows in proportion to length beyond about 30 s, the first target for
  PERF-2's tuning; VST3-5 may be needed for 60 s and large 96 kHz
  multichannel filters. No shipped code changed.
- Tests (COMPAT-1, in progress): LV2 state saved by the published 0.14.0's
  own LV2 plug-in is kept in `tests/upgrade/0.14.0/lv2-state/`: for each of
  the 21 cases, a session lilv saved after the plug-in chose the case's
  filter through its filter parameter, and two more with Gain, Mix, Latency
  and Gain mode away from their defaults. The new `lv2.upgrade` restores
  each through lilv, ports included, in today's bundle and checks the
  reported latency and the render against the release's own (within the
  `upgrade.cli` bound; identical where built as the release was). The
  release's plug-in rendered every default-settings case exactly as its CLI
  did. `capture_lv2.py` captures later releases. The 0.14.0 macOS arm64
  Audio Unit's state is kept too (`au-state/`): for the same cases and
  settings, the `ClassInfo` the release's unit gave after restoring an
  `.aupreset` from the release's `convolver-preset` and taking the
  settings. The Audio Unit workflow restores each in today's unit through
  AVAudioEngine (`run_upgrade.py --au-render`) and checks the latency and
  the render within the bound; `capture_au.py` captures later releases,
  and the AVAudioEngine renderer gains `--parameter` and `--save` for it.
  Changes to `tests/upgrade/` now run the LV2 and Audio Unit workflows too.
  The Audio Unit check requires every sample before the reported latency
  to be finite; it had checked only their largest value, which a NaN
  passes, before dropping them. `tests/upgrade/harness_tests.py` (in
  pre-commit) feeds it a NaN, an infinity and sound there. `capture_au.py`
  no longer uses `str.removesuffix`, which needs Python 3.9.
- Tests (HOST-11): `scripts/reaper_check.py` accepts a Status reading only
  when it is exactly the stereo example's Active text, `Filter loaded: 48000
  Hz, 2 in, 2 out.`. From jrp's review of 21 November 2026: the waiting text
  ("; waiting for audio settings from the host.") and the Mix 0% text start
  the same way, and passed checks 3 and 7 before.
- Tests (HOST-11): `scripts/reaper_check.py` repeats the project's first
  seconds while REAPER plays, so that Status is read with the transport
  running, and counts that reading only when REAPER reports it running; in jrp's first run, on 21 November 2026, REAPER had
  stopped at the end of the 85 ms example before the reading. Checks 3
  and 7 now need that reading too, and track and master pan laws are set to
  0 dB. The first run passed all eight checks on the 0.16.14 candidate.
- Tests (HOST-11, first version): `scripts/reaper_check.py` runs part of
  the REAPER host check from one command on a Mac. REAPER renders the
  stereo example through its `.vstpreset`, saves, quits, reopens the
  project in a new process and renders again; both renders are compared
  with `convolver --compare`, and one `result.md` holds what a host report
  needs. It needs REAPER, so no workflow runs it; its tests run in
  pre-commit against a stand-in REAPER.
- Tests (HOST-9): the headless Ardour test plays the VST3 plug-in too, in
  the VST3 workflow, on Ardour's own VST3 host, and saves sessions at a
  larger Latency (LV2 at 256 and 1024, VST3 at 1024): Ardour must be told
  the new latency without reopening the session, report it again after
  reopening, and export in time, within 1e-5 of the oracle. The test moved
  to `tests/plugins/`.
- Tests (AU-18): the AVAudioEngine render of the Audio Unit also follows
  the hosts' other orders of events: GarageBand's, which starts the unit at
  its defaults and restores the project while it runs (at 44.1 kHz on a
  mono track, and with a Latency chosen after it); a Latency chosen while
  the engine runs, which the host's property listener must hear of; and a
  project's round trip into a second unit through `ClassInfo`. Each must
  report the expected latency and match the oracle within 1e-5.
- Builds (CI-48): the Linux package, built with GCC 12.3 on Ubuntu 22.04,
  builds without warnings from Convolver's own sources (libsndfile's and the
  VST3 SDK's remain theirs). That compiler wrongly warned `-Wrestrict` at nine
  places in the core and the tests that put text in front of a temporary
  string; they now build the string front to back. No output changes.
- Builds (CI-47): the Audio Unit component's own sources (its factory and
  the window it shares with the VST3 plug-in) and the Audio Unit and LV2
  tests build with `-Wall -Wextra -Wpedantic`, as everything else now does;
  what they found is fixed in the code. No output changes.
- Builds (CI-46, from an outside audit of 20 November 2026): the VST3
  plug-in and the programs that compile its sources build with the warnings
  the core, the Audio Unit and the LV2 plug-in already had
  (`-Wall -Wextra -Wpedantic`, or `/W4 /permissive- /utf-8` with MSVC); the
  SDK's headers are system headers. Everything they found is fixed in the
  code, none silenced: on Windows, a bounded copy of the window's font name,
  the accessibility IDs passed as the type the interface takes, a copied
  environment variable in the tests, shadowed names, and compile-time
  branches for `convolver-vst3-preset`'s differences; on macOS, standard
  `std::min`/`std::max` and a full conditional in the window instead of GNU
  extensions; on Linux, an unused variable in `host_report.cpp`, a
  signed/unsigned comparison and two partly initialised timing results in
  the VST3 tests, and an unused test helper. No output changes.
- Records (DOC-19, from an outside audit jrp accepted): `TODO.md`
  holds open work only, each item in a line or two, and its documented
  limitations one line each, pointing at the page that owns the detail; the
  48 finished items and the items' earlier text moved unchanged to
  `docs/archive/todo/`, and PLUG-39's step 1b is no longer listed as both in
  progress and done. The [status page](docs/project/status.md) is rewritten
  for 0.14.0, with the first preview's gates in
  `docs/archive/releases/`; the [decisions log](docs/project/decisions.md)
  is a list of dated entries, with those later decisions wholly replaced
  archived beside it; and each published release in this file lists what
  users see first and contributor-only entries under **For contributors**,
  none removed.
- Tests (COMPAT-1, in progress): the example presets of the published
  0.14.0 and the audio its own CLI and VST3 plug-in rendered from them are
  kept in `tests/upgrade/0.14.0/`, beside those of 0.13.2, 0.13.12,
  0.13.20 and 0.13.24; `upgrade.cli` and `vst3.upgrade` check later builds against all
  five. Every preset, filter, input and expected render matches 0.13.24's
  byte for byte: EDGE-11's change of a -0 sample to +0 did not occur in
  these renders.
- Tests (HOST-7): the headless Ardour test runs Ardour 9 on the newest
  Ubuntu image instead of Ardour 8.4 on Ubuntu 24.04. Its session script
  gives Ardour 9 the empty route group it expects (`nil` crashed it), and
  the test accepts Ardour 9.0's known abort as `new_session` exits once the
  session is written (that version and message only). Every first-use
  example matches the oracle (worst error 3.42e-8).
- Builds (CI-45): Convolver's own sources build without the warnings GCC 12
  to 15, Xcode 26.6 and Visual Studio 2022 gave in CI. No output changes.
- Releases (CI-44): the Linux candidate's check refuses libstdc++ symbol
  versions newer than GCC 12's (GLIBCXX_3.4.30, CXXABI_1.3.13), as it
  already refused glibc ones newer than 2.35: a newer GCC on the build
  image now fails the candidate instead of shipping a package that does not
  load on Ubuntu 22.04 or Debian 12.
- Plug-ins (PLUG-39 step 2): VST3 and the Audio Unit decide when the
  host has settled its sample rate and channels in one shared record
  (`HostSettling`), which each feeds with the host's starts, stops and
  played audio, instead of in fields of their own. Each format keeps its
  rule: VST3 binds a start and refuses restored state only once audio
  has played; the Audio Unit binds an initialization only once it has
  rendered. Nothing heard, saved or reported changes.
- CI (CI-42, from jrp's audit of v0.14.0): a pull request that changes
  only `tests/upgrade/`, the files kept from published releases and their
  checks, runs the native and VST3 workflows, whose `upgrade.cli` and
  `vst3.upgrade` read them, instead of every workflow: the Audio Unit and
  LV2 builds no longer run for it. The Audio Unit job's run of
  `upgrade.cli`, the only Release Accelerate one with the Xcode of
  `macos-15` (the macOS candidates' image), is left to `main`; the VST3
  macOS job (newer Xcode) and the native macOS builds still run it against
  the same bound. The saving was not measured
  ([CI triggers](docs/develop/ci.md#pull-requests-for-one-plug-in-format)).

- Benchmarks (PERF-20, from jrp's audit of v0.14.0):
  `tests/native/benchmarks/compare_engines.py` refused to compare two
  revisions whose `portable/engine.cpp` was the same, so a change confined to
  the partitioner, the kernels or an FFT backend could not be measured
  against its baseline. It now compares any two commits, warns when nothing
  under `portable/` or `include/`, nor the CMake files or the benchmark's
  source, differs between them (the warning asks to check the latency
  settings and benchmark changes when reading the timings), and refuses
  the same commit before building either revision instead of after
  building both.

## [0.14.0] - 2026-11-19

The sixth published preview, for macOS, Windows and Linux, unsigned:
quicker restores of the playing filter, less CPU once the input has been
silent past the tail, the command-line tool's clipping report and clearer
messages for a sample-rate refusal and a `.cfg` file name that is not UTF-8
([release](https://github.com/jrp2014/convolver/releases/tag/v0.14.0)).

### Added

- Engine (EDGE-11, first candidate): once the input has been exactly
  silent for longer than anything can stay in the engine (the latency, the
  filter and its delays, plus an additional interval determined by the
  partition layout; approximately half a second or less in the measured
  48 kHz workloads), each further silent callback writes zeros without
  convolving. The output stays bit for
  bit what processing the silence gives, and the next sound resumes at
  once. The saving applies only to silence after the tail has ended, not
  to normal playback: on the Linux cloud VM such silence costs 93 to 99%
  less CPU (11 s stereo reverb: 173 to 2.2 ns per frame), and music costs
  the same as before within the measurements' spread
  ([measurements](docs/develop/fft-measurements.md#idle-after-the-tail)).
  Only Linux was measured; Apple silicon and Windows are not yet.
  `convolver_benchmark` gained `--silent` to time it. So that this holds
  exactly, the engine never outputs -0: where sound cancelled to a value
  too small for a normal float, the frame used to come out as -0 and is now
  +0. The two are numerically equal and inaudible, but those output bits
  differ from earlier versions.
- CLI (DIAG-5, from the BruteFIR comparison): after a render in which any
  sample went beyond full scale, `convolver` warns on stderr with each
  affected channel's clipped-sample count and peak in dBFS, and suggests
  `--gain-db no-clip` or how far to lower `--gain-db`. Before, `--gain-db 20`
  could clip most of a 24-bit output without a word. Float output, which
  keeps such samples, gets a note that a later conversion to integer samples
  will clip them. A clean render prints nothing, and the samples and exit
  status are unchanged. The C++ API gains `Quantizer::clipped()` and
  `AudioWriter::clipped_samples()`, which count the clipped samples of each
  channel.
- Releases: jrp published Convolver 0.13.24, the fifth unsigned developer
  preview and a patch of 0.13.20 with LV2-9's fix, on 16 November 2026
  ([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.24)).
  Before publishing it he asked to move the baseline for the checks left,
  REL-3's walkthrough and COMPAT-1's REAPER project from 0.13.20 to 0.13.24
  ([decision](docs/project/decisions.md#releases)).

### Changed

- Releases: version 0.14.0, a minor step in place of the next 0.13.x
  patch, for the sixth unsigned developer preview, which jrp asked for on
  19 November 2026 ([decision](docs/project/decisions.md#releases)); C++
  consumers request `find_package(Convolver 0.14)`. Its draft notes list
  what changed for users since 0.13.24: quicker restores of a filter that
  is already playing, less CPU once the sound has stopped (measured on
  Linux only, with -0 output samples now +0), the command-line tool's
  clipping report, the Fix line of a sample-rate refusal, the error and
  inspection code for a `.cfg` file name that is not UTF-8, the plug-ins
  guide on Reload when the file changes, the wider static analysis and the
  longer weekly fuzz run. The known limitations say that the quicker
  restores and the saving once the sound has stopped are checked only by
  automated tests. After jrp's review of 19 November 2026, they also say
  that LV2-9's 100 ms wait on closing mitigates the JUCE host crash rather
  than ruling it out (also now in TODO's documented limitations), and that
  the idle starts after an interval set by the partition layout, about
  half a second or less in the measured 48 kHz workloads. No change to
  what the packages run or hold beyond the version number.
- Documentation (DOC-16, from jrp's review of 18 November 2026): the
  plug-ins guide no longer promises that Reload when the file changes never
  reads a file part-way: waiting until a change has held for a second makes
  it less likely, and the guide recommends that tools writing filters
  write each file under a temporary name and rename it into place. For
  contributors, TODO's execution priorities sort open work as in progress,
  ready, depends on, needs a decision or parked, in place of
  columns written for the freeze lifted on 10 November, with jrp's parking
  decisions kept and the items he brought forward that day shown in
  progress until they are done. jrp
  decided that day that lifting the freeze also ended the hold of
  6 November on optional features
  ([decision](docs/project/decisions.md#releases)). The
  workflow guide's verification table decides what to run when starting,
  picking up and finishing work, with results for an exact commit carried
  forward; a review's later rounds read the commits since the reviewed one;
  older CI failures that a later commit explains need only a line. The
  status page and TODO point to the changelog and decisions log instead of
  retelling each preview's publication, CONTRIBUTING no longer calls
  bundled dependencies future work, and the documentation guide says what
  a source comment should hold.
- Configurations (CFG-3, first part): a file name in a `.cfg` or list that
  is not UTF-8 text, as in a file saved in Windows-1252 (Notepad's old
  "ANSI"), now stops with an error that says so: its line, the byte that is
  wrong, the likely cause and how to save the file as UTF-8. Before, on
  Linux, it stopped with "IR file not found" and a garbled name. Its
  inspection code is the new `not-utf8`, where it was `missing-asset` (or
  `unreadable` for a list entry). On Linux a file with exactly those bytes
  in its name still loads. Convolver still reads only UTF-8; whether it should
  also read Windows-1252 is open for jrp.
- Plug-ins (PLUG-25, first part): a refusal because the filter's rate
  differs from the host's ends its Fix with the sentence jrp agreed on 8
  November 2026, "The host may play at a different rate from the one it
  exports at.", in every format and wherever the Fix is shown: the window,
  Status details and the Convolver log, or LV2's host log. Audacity, for
  one, plays at its Default sample rate while it exports at the project's.
- Plug-ins (PLUG-39 step 1a, from jrp's review of 0.13.28): a restored
  project, preset or undo step that holds the filter already accepted no
  longer analyses that filter again. Its peak bound and, under Estimate, its
  noise estimate are kept from when it was accepted, so a restore that
  changes only the settings no longer filters ten filter lengths of noise
  again: with a 10-second stereo filter under Estimate, the shared load step
  took about 590 ms before and 2 to 5 ms after (Linux, optimised build). An
  estimate is found only when Estimate is chosen and the filter has none
  yet. What plays, what is saved and the figures shown are unchanged.
- Documentation (DOC-15): the README's opening says what sets Convolver
  apart, in a "What sets it apart" section under jrp's four emphases:
  accurate (checked against an independent double-precision convolution),
  light on the system (no added delay at a measured cost), robust (the
  shared lifecycle tests, safe failure and upgrade checks) and behaves as
  you'd expect (smoothed changes, exact latency, Status and log); then
  routing, the Gain mode, measured dither defaults and free source for
  macOS, Windows and Linux. Each claim links to the guide, test or
  measurement behind it; the preview's limitations follow in their own
  section.

### Fixed

- CLI (DIAG-8, from jrp's review of 19 November 2026): the clipping report
  after a render said that a sample of +1.0 always clips, which is not so
  with dither: dither can take such a sample down within range, and jrp's
  render of 4,096 samples at +1.0 with triangular dither counted 3,556
  clipped yet still printed that sentence. It now says that +1.0 is above the
  largest representable positive integer sample, so leave headroom for
  quantization. Only the wording changed; the counts, samples and exit
  status are as before
  ([file rendering](docs/use/command-line.md#file-rendering)).

### For contributors

- Tests (COMPAT-1, in progress): the example presets of the published
  0.13.24 and the audio its own CLI and VST3 plug-in rendered from them are
  kept in `tests/upgrade/0.13.24/`, beside those of 0.13.2, 0.13.12 and
  0.13.20; `upgrade.cli` and `vst3.upgrade` check later builds against all
  four. Every preset, filter, input and expected render matches 0.13.20's
  byte for byte, as expected of a patch that changed only the LV2 plug-in.
- Documentation, for contributors (DOC-17, from jrp's edits of
  19 November 2026): the documentation guide's
  [current claims](docs/develop/documentation.md#current-claims-and-dated-evidence)
  section says how claims in the README, user guides and release notes stay
  current. The README and release notes cite a guide, test or dated
  measurement; user guides do so only for quantitative performance,
  accuracy or comparative claims. Each claim keeps its evidence's scope, is
  updated in the change that affects it and is narrowed when the evidence
  no longer supports it. The workflow's while-working
  list, the definition of done, the review checklist, the pull request
  template and AGENTS.md link to it, and the release steps check a draft's
  notes and download links against its tag and files before publishing.
- CI (CI-34, finished; chosen by jrp on 18 November 2026): a pull request
  runs the fuzz workflow only when it changes what the four fuzz targets are
  built from: their harnesses, seeds and regression inputs, the parsers,
  audio reader and state decoder with the code compiled in with them, the
  build configuration or the workflow. Pushes to `main` and manual runs
  still run it, a new Monday run gives each target 600 seconds, and every
  native build still replays the committed fuzz inputs. Each run checks
  that the list names every repository file compiled into the targets
  ([when pull requests run the fuzz targets](docs/develop/ci.md#when-pull-requests-run-the-fuzz-targets)).
- CI (CI-38, jrp's request of 16 November 2026 for safe speedups without
  restructuring): `native.engine_stress`, `native.engine` and `native.host`,
  the longest core tests under sanitizers, carry a CTest `COST`, so they
  start first
  ([test order](docs/develop/ci.md#build-targets-and-test-order)).
  Pull requests no longer run the advisory newest-pluginval pre-release in
  the VST3, Audio Unit and LV2 workflows, nor with it the macOS real-time
  check (`--rtcheck relaxed`); pushes to `main`, the weekly and manual runs
  still do, and a VST3 pull request still runs the required acceptance test
  with it ([pre-releases](docs/develop/build.md#pre-releases-and-newer-upstream-versions)).
  Parallel MSVC compiles (`CL=/MP`) were tried and dropped: no measured gain.
- CI (CI-41, from jrp's review of 19 November 2026): the load-timing
  harness's self-test, `native.load_timing_harness`, which no FFT backend
  or core-only shape changes, runs once for each compiler and build type
  in a native job instead of in every build: no longer in the Accelerate
  and Ooura builds, nor in the core-only builds of g++ and MSVC, whose
  full builds are already Release. The Clang jobs keep it in their
  core-only Release build. On `main`'s run of 19 November it ran four
  times in the macOS job (20.7 to 23.8 s each) and now runs twice, saving
  about 45 s of test time there; how much of it shortens the job depends
  on the tests running beside it. Every FFT-dependent test, backend
  comparison and plug-in timing test still runs where it did
  ([which configurations run which tests](docs/develop/ci.md#which-configurations-run-which-tests)).

- CI (CI-40, from jrp's review of 18 November 2026): clang-tidy ran on a
  hand-kept list of portable sources, repeated in CONTRIBUTING, that had
  missed `portable/partitions.cpp`. CI and the documented command now
  analyse every portable source the build compiles, chosen from its
  `compile_commands.json` with the vendored `portable/third_party/` left
  out, so a new file is covered without editing a list
  ([lint checks](CONTRIBUTING.md#formatting-and-analysis)).
- CI (CI-39): the native Windows job's two core-only steps run configure,
  build and CTest in one PowerShell script, which went on after a failed
  command, so a failed configure (leaving no tests) or a failed build of a
  target no test runs still passed the step. A failed command now fails it.
  Found by CI-38's independent review.

## [0.13.24] - 2026-11-16

The fifth published preview, a patch of 0.13.20 for macOS, Windows and
Linux, unsigned: it mitigates a host crash in the LV2 plug-in after a Gain
mode change; the VST3 plug-in, the Audio Unit and the tools are unchanged apart
from the version number ([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.24)).

### Added

- Releases: jrp published Convolver 0.13.20, the fourth unsigned developer
  preview, on 16 November 2026
  ([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.20)).

### Changed

- Releases: the patch preview's draft notes list what changed since 0.13.20,
  LV2-9's fix alone, and say that the VST3 plug-in, the Audio Unit and the
  tools are unchanged from 0.13.20 apart from the version number. The known
  limitations now say that the features checked only by automated tests are
  new in 0.13.20, and that it is the previews before 0.13.20 that refuse or
  play louder a project saved with Gain mode Estimate or No clipping. jrp
  asked on 16 November 2026 for this patch preview so that 0.13.20's Linux
  LV2 users get the fix ([decision](docs/project/decisions.md#releases)).
  No change to what the packages run or hold.

### Fixed

- LV2 plug-in (LV2-9): in hosts built on JUCE, pluginval among them,
  changing the Gain mode just before the host closed the plug-in (which
  JUCE's LV2 host does whenever the sample rate or block size is set) could
  crash the host. Closing now waits briefly (up to 100 ms) for a queued
  Gain mode change or fault report, as it already did for a Latency
  change; this mitigates the crash rather than ruling out every late
  call. Present since the Gain mode arrived in 0.13.20. No
  change to the sound or to saved state.

### For contributors

- Tests (COMPAT-1, in progress): the example presets of the published
  0.13.20 and the audio its own CLI and VST3 plug-in rendered from them are
  kept in `tests/upgrade/0.13.20/`, beside 0.13.2's and 0.13.12's;
  `upgrade.cli` and `vst3.upgrade` check later builds against all three.
  Every preset, filter, input and expected render matches 0.13.12's byte
  for byte, so 0.13.20 renders those presets exactly as the two earlier
  previews did.

## [0.13.20] - 2026-11-16

The fourth published preview: macOS, Windows and Linux, unsigned, adding
the Gain mode, opening a Convolver preset from the window, **Choose…** on
wider input buses and a preset or undo that keeps the playing filter's tail,
published before any of them was tried in a host
([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.20)).

### Added

- Plug-ins (PLUG-10, AU-7): a **Gain mode** setting in every format.
  **Set** plays Gain as before and is the default. **Estimate** plays the
  filter's own estimate of how far to turn it down, from noise played
  through it, as `convolver --gain-db auto` does, and **No clipping**
  plays the gain at which no input within full scale can clip (up to float
  rounding), as `--gain-db no-clip` does; it is not a limiter. Each
  filter plays at its own figure, so loading another one changes the level
  to suit it, and Gain keeps its value for Set. The macOS and Windows
  windows have a Gain mode menu with the gain it plays beside it, and the
  Convolver log names the mode and the gain. Estimate takes a moment for a
  long filter (about 0.6 s for a 10-second stereo filter); until it is
  ready, the No clipping figure plays. Saved as VST3 parameter 1002 (host
  state version 4, written only when the mode is not Set, so builds before
  this one refuse only such a project), Audio Unit parameter 1002 and the
  LV2 control `gain_mode`. Set mode plays every sample exactly as before;
  the other modes match the double-precision oracle within 1.3e-7 of the
  output peak. Not yet tried in a host.
- Releases: jrp published Convolver 0.13.12, the third unsigned developer
  preview, on 11 November 2026
  ([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.12)).
- Plug-ins (PLUG-26): **Choose…** and dropping a file in Convolver's window
  (the Audio Unit, and the VST3 plug-in on macOS and Windows) also open a
  Convolver `.vstpreset` from any folder, so a preset no longer has to be
  installed or imported through the host first (Audacity 4's preset menu
  cannot import one). Its filter loads as from the host's preset menu, with
  the Gain, Mix and Latency saved in it; the host's controls and saved
  project show them. A preset from `convolver-preset`, which holds only a
  filter, leaves them as they are. Another plug-in's preset or a damaged
  file is refused with a message saying what to choose instead. Not yet
  tried in a host
  ([a preset in the window](docs/use/plugin-filters.md#a-preset-in-the-window)).
- Documentation: [system-wide filtering with PipeWire](docs/use/pipewire.md)
  sets up a Room correction device on Linux that runs the LV2 plug-in in
  PipeWire's `filter-chain`, with a filter per sample rate from a
  configuration list, and says what Convolver adds over PipeWire's own
  convolver. It needs PipeWire 1.6.2 or later: versions before 1.6 start
  the plug-in without its filter (LV2-4, in part).

### Changed

- Releases: the next preview's draft notes list what changed since 0.13.12
  (the Gain mode, a `.vstpreset` chosen in the window, settings saved at
  their defaults, **Choose…** on wider input buses, a preset or undo that
  keeps the playing filter (PLUG-38) and the PipeWire guide) and add two
  known limitations: those features are checked only by automated tests;
  and what earlier previews refuse (0.12.12 a
  VST3 project saved at Latency 0, every earlier preview one saved with
  Gain mode Estimate or No clipping). The LV2 limitation names the PipeWire
  trial. No change to what the packages run or hold.

### Fixed

- Plug-ins (PLUG-38): during playback, a preset or undo that holds the
  filter already playing, with Latency unchanged, and changes only Gain,
  Mix or the Gain mode now keeps the filter and its history in every format: the settings ramp over
  1.3 ms and a sounding tail rings on. Before, the filter restarted and
  the tail fell silent after the 5.3 ms crossfade. The filter must be the
  same in every value, not just by name. A different Latency, reopening a
  VST3 project, a reset or the host restarting the plug-in still starts
  afresh. A Gain change on
  the same filter matches the uninterrupted tail within 2.1e-7 of the
  output peak in `vst3.adapter`; the plug-in harness's `same-filter-restore`
  case, a known deviation until now, passes in every format. Not yet tried
  in a host.
- Plug-ins (PLUG-35): the VST3 plug-in now saves Gain, Mix and Latency in
  projects and presets even at their defaults, so a preset a host saved at
  0 dB, 100% and 0 frames sets them back to the defaults when chosen in the
  window, as it does from the host's preset menu; before, it left the
  current settings as a filter-only preset does. Presets saved at the
  defaults by earlier versions still leave the current settings, and
  presets `convolver-preset` makes from a filter still hold only the
  filter. Projects and presets saved now open in every published preview
  from 0.13 on; the first preview, 0.12.12, refuses those at Latency 0 (the
  default) as damaged.
- Plug-ins (PLUG-33): a file chosen with **Choose…** (or dropped on the
  window, or set through LV2's file parameter) follows the same channel rule
  as a preset: the host's outputs exactly and at least the filter's inputs.
  On REAPER's six-channel track, which gives the VST3 plug-in 6 inputs,
  choosing the 2→6 crossover's `filter.cfg` was refused with a Fix asking
  for 2 inputs while its preset played; it now plays, reading inputs 1 and
  2. From a configuration list, an entry with exactly the host's inputs
  comes first, otherwise the entry for the host's rate and outputs with the
  most inputs below the host's (jrp's
  [decision](docs/project/decisions.md#plug-in-behaviour)); the Convolver
  log (for LV2, the host's log) and the window's File, software and log
  lines name that entry and say why. With no filter, Status says "Choose a filter
  or load a Convolver preset." where the plug-in has a window (macOS, and
  VST3 on Windows); on Linux, where the VST3 plug-in has no window, the
  Convolver log's advice no longer tells users to choose a file or drop one
  on the window, and names the host's preset menu. The guides no longer send
  REAPER users to the preset for the crossover. Filters that loaded before
  load and sound the same.

### For contributors

- Tests (COMPAT-1, in progress): the example presets of the published
  0.13.12 and the audio its own CLI and VST3 plug-in rendered from them are
  kept in `tests/upgrade/0.13.12/`, beside 0.13.2's; `upgrade.cli` and
  `vst3.upgrade` check later builds against both. Every preset, filter,
  input and expected render matches 0.13.2's byte for byte, so 0.13.12 renders those presets exactly as
  0.13.2 did.
- Backlog (DOC-14, jrp's review of 12 November 2026): one consolidation
  pass over [TODO](TODO.md). Open items now say what remains, what would
  justify doing it and what counts as finished, and the progress
  narratives moved, word for word, to
  [`docs/archive/todo/`](docs/archive/todo/2026-11-12-open-item-history.md).
  REL-1 is the one production-release checklist (PLUG-5 and AU-5 are done
  for the previews); PLUG-10 is the meters, starting with the output peak
  and clipping (PLUG-9 and AU-7 are done); LV2-5 is done for Linux; PERF-3
  is one measurement exercise (PERF-1 joined it, EDGE-5 publishes it);
  EDGE-10 and EDGE-11 investigate a candidate only when a measured
  limitation justifies it; IO-2 starts from the rate-mismatch workflow
  before EDGE-1; CI-32 is dormant. Typed `Advice` errors, VST3's
  `"refused"` throw and typed report facts are notes for when that code
  next changes. The workflow guide's rule for recording progress follows.

- Plug-in contract (PLUG-37, jrp's simplification review of 12 November
  2026): a new section, [scope of each change](docs/develop/plugin-contract.md#scope-of-each-change),
  states that each change does only the work it needs. Gain, Mix, the Gain
  mode and bypass ramp on the playing filter and keep its history; names and
  diagnostics change only what is shown; only a different filter is prepared
  and crossfaded; only a different Latency or host configuration builds new
  processing; saving leaves playback alone. `native.host_settings` now
  checks that a Gain and Mix change keeps a long filter's history, latency
  and tail (`settings_keep_history`). History is kept for changes during
  playback; a session restored after a host reset starts clean. The one
  place that did not follow the rule, restored state holding the filter
  already playing, is fixed by PLUG-38 (below); the plug-in harness's new
  `same-filter-restore` case checks it in every format.

## [0.13.12] - 2026-11-11

The third published preview: macOS, Windows and Linux, unsigned, adding the
VST3 window on Windows and the LV2 plug-in in the Linux package, published
before either was tried in a host and before VST3-17's Audacity fix was
checked in Audacity ([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.12)).

### Added

- Releases: the draft release's notes list what changed for users since
  the previous preview, 0.13.2 for the next one, before the link to this
  changelog; each preview's release-notes change updates the list
  ([publishing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
  jrp decided on 10 November 2026 to publish a third preview, a 0.13.x tag,
  without the checks left, once the changes in flight are in, VST3-17's
  Audacity fix among them without a check in Audacity
  ([decision](docs/project/decisions.md#releases)).
- LV2 plug-in (LV2-7): Gain, Mix and Latency, as the control inputs `gain`
  (dB), `mix` (%) and `latency_frames` (frames), after the existing ports so
  those keep their numbers. They work as in the other formats; a new Latency
  plays once the host's worker thread has built it, and the `latency` output
  reports it from then on (its maximum is now 4096). Defaults leave the
  sound unchanged. Sessions saved before open at the defaults.
- Releases (LV2-5): the Linux preview package holds the LV2 plug-in,
  `LV2/convolver.lv2`, built against the lv2 headers in the corresponding
  source (new CMake option `CONVOLVER_LV2_SDK`) with its debugging symbols
  kept. The candidate runs the LV2 tests, and the package checks, on CI and
  on the clean machines, load its library and check its plug-ins against its
  manifest. Linux only; no change to the plug-in itself.
- VST3 plug-in on Windows (VST3-12): Convolver's window, the same as on
  macOS, built from Windows' own controls: the status, why it is silent and
  what to change, Choose…, Recent and Reload, a dropped file, Gain, Mix and
  Latency, the Audio facts, Copy Diagnostics and Show Log. It follows the
  screen's scaling and high-contrast mode, moves between controls with Tab,
  and names its controls for screen readers. `vst3.editor` opens it on
  Windows CI and keeps a picture of it, and pluginval's editor tests now run
  there. Not yet tried in a host or with a screen reader. The Windows and
  Linux plug-in reads filter files with libsndfile (WAV, RF64, W64, AIFF,
  CAF and headerless files), and on Linux exports only its entry points. No
  change to the sound.
- Releases: jrp published Convolver 0.13.2, the second unsigned developer
  preview and the first for Windows and Linux, on 9 November 2026
  ([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.2)).
- Problem reports: a new page, [report a problem](docs/use/report-a-problem.md),
  says what to collect on macOS, Windows and Linux (Copy Diagnostics, or
  where the Convolver log is and how to attach or copy it) and how to keep
  private paths out. A **Preview feedback** issue form asks what worked,
  what was hard to follow and what is missing; the **Problem report** form
  asks for the system and points Windows and Linux users to the log, and the
  release notes link both. No change to the plug-ins or tools.

### Changed

- Source (PLUG-34): what Convolver's window does, apart from drawing it,
  moved from the macOS window's Objective-C into shared C++
  (`portable/window_model.hpp`), so the coming Windows window behaves the
  same; `native.window_model` tests it on every system. The macOS window
  looks and behaves as before, except in typed values nobody would type:
  `0x10` now reads as 0 rather than 16, and `5e` is refused rather than
  read as 5.
- Command line and plug-ins (DIAG-6, from the whole-project review of 9
  November 2026): a sound file refused as a filter is reported with the
  reader's reason, for example "truncated or invalid RIFF/WAVE size" or
  "channels 1..256", where Convolver used to say only that the file was
  neither a configuration nor a sound file it can read. This applies to
  files that start like a WAV, RF64, BW64, W64, RIFX, AIFF, CAF, AU, FLAC or
  Ogg file.
- Command line (DIAG-6): a new `--inspect` code, `unreadable-asset`, for a
  sound file that is there but cannot be read, also with `--syntax-only`.
  A file refused as the filter itself used to get `syntax`, and an IR file
  named by a configuration used to get `missing-asset`, as if it were
  absent ([decision](docs/project/decisions.md#diagnostics)). The
  [command-line guide](docs/use/command-line-checks.md#inspecting-and-validating-configurations)
  now lists every code.

### Fixed

- WAV files (IO-10, IO-11): two kinds of WAV file that other programs read
  were refused as cut short, by the command line and by the plug-ins, and as
  a filter were reported as "neither a configuration nor a sound file". Both
  are now read. One has a last chunk with an odd number of bytes and no
  padding byte after it, as Python's `wave` module writes mono 24-bit files
  with an odd number of frames; a file whose header counts the missing byte
  is still refused. The other has sizes that were never filled in, as FFmpeg
  writes a WAV to a pipe, and is read to the end of the file. FFmpeg stopped
  half way through writing a file leaves the same header, so that file is
  now read as if it were complete, unless it is PCM or float audio that
  stops inside a frame. A file without sizes of 4 GiB or more is still
  refused, because nothing says where its audio ends, with a message that
  says why and what to do. On a Mac the plug-ins read a file without sizes
  as the command line does: macOS's own reader, left to open one, read some
  of them a frame short, so it is shown the file with its sizes filled in
  ([input files](docs/use/command-line.md#input-files)). Found by the
  project review of 9 November 2026; jrp chose to read files without sizes
  on 10 November 2026.
- Windows (DIAG-7, from the whole-project review of 9 November 2026): a
  file whose name holds characters outside the Windows ANSI code page is
  named correctly in messages, where Convolver used to report a text
  conversion error in place of the reason; a configuration naming an IR
  whose extension holds such characters now loads; and the plug-ins read
  the UTF-8 path a window passes as UTF-8. One shared helper replaces the
  copies that did these conversions.

- VST3 (VST3-17): in a host that cannot be told the project changed
  (no `IComponentHandler2`, such as Audacity 4.0.2), a filter loaded from
  Convolver's window (Choose…, Recent, Reload or reloading when the file
  changes) is now reported as an edit of Latency that keeps its value, so
  that such a host stores it for exports and saved projects. The sound,
  Gain, Mix and automation do not change, and hosts that can be told see no
  edit.
  Checked by automated tests only, not yet in Audacity, so the guides keep
  Audacity's preset menu as the checked route.

### For contributors

- Tests (COMPAT-1, in progress): the example presets of the published 0.13.2,
  with the audio its own CLI and VST3 plug-in rendered from them, are kept in
  `tests/upgrade/0.13.2/`. `upgrade.cli` and `vst3.upgrade` fail if a later
  build stops loading them or renders different audio (beyond 1e-5, or by any
  amount where it builds and runs as the capture did: a newer compiler may
  change the samples within 1e-5).
- Benchmark documentation (PERF-1): distinguish the older FFTW/Accelerate
  comparison from the Accelerate-only PERF-2 engine results. Add a matched
  new-engine comparison of Accelerate, native NEON FFTW estimation and
  patient wisdom, with raw timings and practical CPU/tuning trade-offs;
  explain that explicit CLI wisdom tuning does not configure the Mac plug-in.
  Add paired Ooura measurements and review portable FFT alternatives (FFT-2),
  including the real-time integration limits of PocketFFT and an isolated
  ordered-PFFFT Mac experiment. No production backend or default changes.
- Tests (CI-36): the VST3 workflow runs its tests under sanitizers, as the
  Audio Unit and LV2 workflows already did. The Linux FFTW job is now a
  Debug build with ASan and UBSan running every `vst3.*` test it can (the
  SDK validator and pluginval cannot load an instrumented bundle and keep
  running on the Release jobs, so no job now loads an FFTW bundle in them),
  and a new Debug build runs `vst3.adapter` under ThreadSanitizer with the
  shipped Ooura backend; a step checks that the test is instrumented.
  `vst3.preset` gets 300 s in sanitizer builds. Both passed on their first
  run, with no reports. From the whole-project review of 9 November 2026.
  No change to the plug-in
  ([VST3 tests](docs/develop/plugin-testing.md#vst3-tests)).
- Source (TIDY-1, from the whole-project review of 9 November 2026): small
  helpers that existed in two or three copies now have one: the SplitMix64
  generator and the little-endian readers and writers in `bytes.hpp`, and
  "2 in, 6 out" in `host_log.hpp`. The macOS window names its status
  values from `HostStatus`, and the FFT backends lose `fft_size()`, unused
  since the PERF-2 engine. No change in behaviour or output.
- Tests (CI-37, from the whole-project review of 9 November 2026): ten C++
  test programs, among them `native.engine`, `native.host` and the VST3
  and Audio Unit adapter tests, run every case and report each failure by
  name, where the first failed check used to end the program and hide the
  rest. The shared runner is `tests/native/cases.hpp`.

## [0.13.2] - 2026-11-09

The second published preview: macOS, Windows and Linux, unsigned, with the
new audio engine (PERF-2), published before anyone listened to that engine
in a host ([release](https://github.com/jrp2014/convolver/releases/tag/v0.13.2)).

### Added

- Releases: the notes of the second preview say that the new engine has
  not been heard in a host yet, that the earlier host results were from
  0.12.12, and that some 0.12.12 projects open at Latency 0, and link the
  changelog; jrp decided to publish the next 0.13.x tag for macOS, Windows and Linux
  without PERF-2's host session or the checks left from the first preview
  ([decision](docs/project/decisions.md#releases)).
- Windows and Linux previews (REL-9): from the second preview, the draft
  release attaches the Windows and Linux packages with the macOS ones: the
  VST3 plug-in (no window yet on those systems; filters load from the
  host's preset menu) and the tools, with a Windows installer. Its notes
  give each system's checksum command, what Windows and Linux lack and how
  to report a problem without the window. Before the draft is made, the
  exact files run on machines that never built Convolver: stock Ubuntu
  22.04, Ubuntu 24.04, Debian 12 and Fedora images and a fresh Windows
  runner, where the tools render the examples, the plug-in's library loads
  and lists its classes, and the installer installs and removes itself
  ([publishing](docs/develop/releasing.md#publishing-an-unsigned-preview)).
- Releases (REL-7): jrp decided to publish the first preview without the
  remaining host checks and the independent walkthrough; they stay open
  as follow-up, and the release notes list what was not checked
  ([decision](docs/project/decisions.md#releases)).
- Releases (REL-7): jrp published Convolver 0.12.12 as the first unsigned
  developer preview for macOS on 8 November 2026
  ([release](https://github.com/jrp2014/convolver/releases/tag/v0.12.12)).

### Changed

- Version 0.13.0 for PERF-2 (jrp, 8 November 2026): the next minor-version
  pre-release after the published `v0.12.12`. C++ consumers request
  `find_package(Convolver 0.13)`.
- Engine (PERF-2): non-uniformly
  partitioned convolution that adds no processing delay at Latency 0. A filter's first taps are
  summed directly and the rest by stages of blocks growing from 64 to 8192
  frames, whose larger blocks spread their work over the following
  callbacks. Long filters need far less processor time (a 480,000-tap
  stereo filter about 11 times less, a 30 s crossover 38 times less, on
  the Linux cloud VM; 10 to 17 times less at 10 and 30 s on an Apple M5
  Max at the same latency; see the
  [measurements](docs/develop/fft-measurements.md#the-non-uniform-engine))
  and the worst callback falls with them. At the same latency short filters
  cost no more than before; zero latency costs more for them (about 60 to
  85% more than the old default for 4096 taps, under 1% of a core). The
  Latency setting gains 0 frames, first in the list and the default, and the command line's `--block-size` and inspection default to
  0 to match, so default renders still equal the plug-ins' output.
  `--block-size 0` is accepted everywhere, and `--tune-fft` plans every
  transform size the engine uses, whatever the latency. Output differs
  from before by rounding only (worst oracle error 5.2e-7 of the peak).
  Projects keep the latency they were saved with, except some at the old
  default, 256, which open at zero: in VST3, a project that saved no
  settings (all at their defaults); in the Audio Unit, every project saved
  at 256. The C++ `Engine`, `analyze_configuration`,
  `validate_configuration` and `configuration_tail_frames` default to
  latency 0.

### For contributors

- Long-reverb experiment (PERF-2): `convolver_long_reverb_benchmark`
  compares today's engine with prototype non-uniform partitions (zero
  latency, large blocks' work spread over callbacks, or on a worker thread)
  and with KlangFalter's engine, checks each against the double-precision
  oracle, and `auto_gain.py` measures what automatic gain would do to
  reverb and room-correction filters. Results are in the
  [measurements](docs/develop/fft-measurements.md#long-reverbs-and-zero-latency)
  and the [edges plan](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#automatic-gain),
  with a review of eleven other open-source convolvers and of algorithms
  beyond partitioned convolution
  ([other convolvers](docs/project/plans/2026-11-06-edges-over-other-convolvers.md#other-convolvers-and-algorithms));
  the product is unchanged.

- CI (CI-35): a pull request that edits the README, the first-use
  examples' README or `docs/use/first-filter.md` without changing a
  command marked `<!-- first-use-example -->` now runs Lint (and, for the
  packaged guide, only what a guide edit runs) instead of every workflow;
  a change to those commands still runs everything
  ([CI triggers](docs/develop/ci.md#documentation-only-pull-requests)).

## [0.12.12] - 2026-11-08

The first published preview: macOS only, unsigned, published before its
last host checks ([release](https://github.com/jrp2014/convolver/releases/tag/v0.12.12)).

### Added

- Host checks (HOST-1, AU-4): jrp's 8 November 2026 checks of the v0.12.8
  candidate are recorded
  ([record](docs/archive/reviews/2026-11-08-v0128-host-checks.md)). In
  REAPER a render, save and reopen, a refused preset and a change of host
  rate passed against the CLI; in GarageBand a packaged preset with save
  and reopen, Recent and Reload passed. In Audacity 4 a filter chosen with
  Choose… was missing from the export, because Audacity stores a plug-in's
  state only after a parameter edit (VST3-17, open).
  For the first preview, Audacity is supported through its own preset
  menu only, and the release notes say so.
- User guides (REL-2): [check a crossover in a host](docs/use/check-a-crossover-in-a-host.md),
  the 2→6 crossover journey in REAPER with the VST3 plug-in or the Audio
  Unit, and [check file rendering with the command line](docs/use/check-files-with-the-command-line.md),
  the CLI journey from download to the three examples checked with
  `--compare` and the messages for a filter at another rate or channel
  count. With the stereo journey, the three first-preview journeys are
  written; none has yet been followed in a host. The release tests run the
  new guides' commands from the package and check that each refusal they
  quote (`<!-- refused-example -->`) fails with that message and writes no
  file; the package must hold the crossover's preset, input and expected
  output.
- CLI (IO-5): `--speaker-map config` also labels `rf64-` output, with any
  mask, in RF64's WAVE_FORMAT_EXTENSIBLE header (so `5.1(side)` and `7.1`
  files larger than 4 GiB can be labelled). W64, FLAC, CAF and AIFF still
  refuse a map before the output is created, now saying why: libsndfile
  cannot write labels in W64 or FLAC, and CAF and AIFF layouts would change
  the labels' meaning. The library's `AudioWriter` accepts a mask for
  `Container::rf64` the same way.
- VST3 (VST3-9): host rates that are not a whole number of hertz, such as a
  pull-down 48000 ÷ 1.001 ≈ 47952.04795 Hz, are accepted rather than refused
  by `setupProcessing` (which made hosts report the plug-in unusable). They
  are matched strictly, as jrp decided: no filter suits such a rate, so the
  plug-in plays silence (bypass still plays the input), keeps its filter,
  and Status and the log give both rates; it plays the filter again when the
  host returns to its rate. Only floating-point rounding of a whole rate
  (within 1e-12 of it) counts as that rate. Nothing is resampled.
- C++ API (VST3-9): `HostLayout::fractional_rate` (the host's exact rate
  when it is not whole hertz, else 0), `set_host_rate()`, `host_rate_text()`
  and `same_rate()` in `convolver/host.hpp`. Added, so existing code
  compiles unchanged.

- macOS preview packages (AU-5, PLUG-5) hold the Audio Unit,
  `Components/Convolver.component`, beside the VST3 plug-in, with its
  licence notices in `licenses/` (`Convolver-AU.txt`, `GPL-3.0.txt`,
  `audiounitsdk.txt`). The macOS installer has a third package that puts it
  in `/Library/Audio/Plug-Ins/Components` (receipt
  `io.github.jrp2014.convolver.pkg.au`), and `uninstall.sh` removes it. The
  candidates keep its debugging symbols as `Convolver-au.dSYM`, require it
  in `verify_artifact.py`, `release.stage` and the promotion gate, and on
  each macOS runner install the `.pkg`, check every installed path and
  signature, and run `auval -strict` on the installed component.
- The VST trademark notice (PLUG-5), in the wording jrp approved: ® on the
  first mention of VST, "Convolver supports VST® 3." and "VST is a
  registered trademark of Steinberg Media Technologies GmbH.", with
  Steinberg's unmodified VST Compatible logo, in the README, every user guide
  that mentions VST, the VST3 bundle's new `Contents/Resources/NOTICE.txt`
  (its credits) and the macOS installer's text. One source,
  `packaging/trademarks/vst.json`; `scripts/trademarks.py` checks it in
  pre-commit and writes the guides' closing block with `--fix`. Packages ship
  `docs/use/images/`, and `package_docs.py` refuses an image a packaged
  guide could not show offline.

- `convolver --compare OUTPUT EXPECTED` (REL-5) checks a render, such as a
  plug-in host's, against the file it should match, sample for sample. It
  prints the largest difference relative to the expected peak, matches within
  -80 dB of it or two 16-bit steps, whichever is larger (rounding and 16-bit
  dither pass), and when the files differ says whether the output is silent,
  late (a host that did not make up for the plug-in's latency), ends before
  the filter's tail, is at another level or has its polarity reversed.
  Exit status 0 match, 1 different or unreadable, 2 invalid usage.
- Preview packages (PLUG-5, REL-2) ship the `convolver` command-line tool in
  `bin/`, and the first-use examples in `examples/first-use/` (mono, stereo
  and the 2→6 crossover: filter, `input.wav`, `expected.wav`) with a
  preset made from each filter. The release tests render each
  example with the packaged tool and compare it with `expected.wav`.
- User guide: [check a stereo filter in a host](docs/use/check-a-stereo-filter.md),
  the stereo journey from download and checksum to a host render checked
  with `--compare`, saving and reopening, and presets that do not fit (REL-2).
- VST3: **Gain**, **Mix** and **Latency** settings (VST3-4), with the
  Audio Unit's ranges, defaults and parameter IDs: Gain 0 (−100 to +24 dB),
  Mix 1003 (0 to 100 %, which hosts can show as the plug-in's dry/wet
  control through `kDryWetMix`) and Latency 1004 (64 to 4096 frames, not
  automatable). A new Latency asks the host to restart the plug-in
  (`restartComponent(kLatencyChanged)`) and plays from then on. The
  settings are saved in host state version 3, written only when one
  differs from its default, so projects at the defaults save the same
  bytes as before and older builds still open them; older builds refuse a
  version 3 state. The Audio Unit and LV2 read a version 3 state's filter
  and ignore its settings. The defaults leave the sound unchanged; Gain
  mode waits with PLUG-10's other deferred parts.
- VST3: the controller and processor exchange what a window needs
  (VST3-3). The processor sends the PLUG-9 report with each Status update
  and a fresh one when the controller asks; the controller builds Copy
  Diagnostics from it. A `ConvolverLoad` message carries a chosen file's
  path to the processor, which reads it as `convolver-preset` does (on
  macOS with AudioToolbox, so the bundle still needs nothing beyond macOS)
  and installs or refuses it as for a preset; an accepted file marks the
  project changed (`setDirty`). Other systems refuse the file with a
  reason until their windows exist.
- VST3 on macOS: Convolver's window (VST3-11, in progress), the same view as
  the Audio Unit's: the status and what to change, the filter with Choose…
  and drag and drop, Gain, Mix and Latency, the Audio facts, Copy
  Diagnostics and Show Log, and a Bypass checkbox (VST3 only; Audio Unit
  hosts show their own). It is the SDK's `EditorView` for an NSView, as
  the VST3 documentation describes an editor without VSTGUI; settings change
  through `beginEdit`, `performEdit` and `endEdit` (a slider drag is one
  edit), and the window asks the host to resize it when its folded lines
  open. Checked off screen by `vst3.editor`, and opened by pluginval's
  editor tests on macOS CI; not yet tried in REAPER or Audacity. Windows
  and Linux have no window yet (VST3-12, VST3-13).
- Convolver's window on macOS (VST3-11, and the Audio Unit's, AU-6):
  **Recent** lists the last ten filter files loaded in any Convolver window
  (kept in `recent-filters.txt` beside the Convolver log, never in the
  project), **Reload** reads the file again, and **Reload when the file
  changes** (ticked when the window opens) does so by itself while the
  window is open, a second after the file, or a file a `.cfg` or the list
  entry that plays names, has changed. Not yet tried in GarageBand, REAPER
  or Audacity.
- Audio Unit: a **Latency** setting (PLUG-10, AU-7), parameter 1004 and a
  menu in Convolver's window: 64, 128, 256, 512, 1024, 2048 or 4096 frames,
  default 256 (the old Convolver's partitions setting in modern form, and the
  command line's `--block-size`). Smaller is less delay and more processor
  load. It is not automatable and is saved with Gain and Mix. A new choice
  plays at once, also when GarageBand restores a project after starting the
  plug-in: the unit's own worker thread builds a new processor and hands it
  over without locking, with a gap in the sound (the new latency plus the
  filter's own delay), and the host is told the new latency. The log
  records each change and its settings name the latency. The default
  leaves the sound unchanged; the oracle tests cover gain and mix at each of
  the seven block sizes.
- Library (ROBUST-6): `convolver/engine.hpp` names the limits every part of
  Convolver checks: `max_sample_rate` (768000), `max_channel_count` (256),
  `max_block_frames` (2^20), `max_impulse_frames` and `max_engine_delay_frames`
  (2^26). The engine, the sound-file and configuration readers, saved state,
  the tools and the plug-ins use them in place of their own copies of the
  numbers; the limits and messages are unchanged.

### Changed

- Documentation (DOC-10, from jrp's file-loading review of 7 November 2026
  and his release-direction review of 8 November): [your first sound in a
  host](docs/use/first-sound-in-a-host.md) now runs choose a filter, check
  its rate and channels, play, save the project, with **Choose…** in
  Convolver's window and the package's `filter.cfg` files; host presets and
  `convolver-preset` are an optional section for plug-ins without a window
  and for preset libraries. It says that Choose… reads IR files, `.cfg`
  files and lists from any folder but not preset files. One table in [how
  the plug-ins behave](docs/use/plugin-filters.md#loading-a-filter) lists what each
  way of loading a filter reads, and one table in [plug-in
  presets](docs/use/presets.md#preset-folders) gives the host preset
  folders. The stereo and crossover checks choose `filter.cfg` in the
  window, with the `.vstpreset` as the route without one. A file chosen in
  the window must have exactly as many inputs as the host gives, unlike a
  preset (TODO PLUG-33), so the crossover check loads the preset where the
  host gives more inputs, as REAPER does. A new [In
  Audacity](docs/use/first-sound-in-a-host.md#in-audacity) section gives the
  route the first preview supports there, Audacity's own preset menu, since
  Audacity 4.0.2 does not keep a filter loaded from the window for exports
  or saved projects. The first-use guide gains a short "Before you start"
  list, and [report a problem](docs/use/troubleshooting.md#report-a-problem)
  and the GitHub problem form ask for Copy Diagnostics, the loading method
  and whether playback, an export or reopening is affected. No behaviour
  change.
- Plug-in presets (PLUG-31, from jrp's REAPER check of VST3-16, 8 November
  2026): a `.vstpreset` made by `convolver-preset` also holds the name of
  the file it was made from, with its extension and without its folder, and
  that filter's identity, as the VST3 controller state that a file chosen
  in the window saves (PLUG-22). Loaded through Steinberg's preset code, as
  the tests do, the VST3 window's heading then names the file
  (`impulse.wav`, `filter.cfg` for the packaged presets) while that filter
  plays. jrp checked this in REAPER 7.85 on 8 November 2026
  ([record](docs/archive/reviews/2026-11-08-plug31-reaper.md)). A restored filter with no name (an
  older project or preset, or another filter than the name's) is headed
  "Restored filter" in every format, in place of "From the saved project
  or preset", which named an origin the plug-in cannot know (jrp's choice). Converting a `.vstpreset` keeps its name only while it still
  matches the filter. The audio state is unchanged, so presets sound the
  same; VST3 builds from 0.5.0 on load them as before.
  `convolver-vst3-preset` still writes its original bytes, without the
  name. The controller state's reader and writer moved to
  `portable/vst3_controller_state.hpp` so the tool, which needs no SDK,
  shares them.
- Packages (PLUG-28, from jrp's file-loading review; jrp chose to do it
  before the first preview): the 18 example presets in `presets/` are named
  after their folder, such as `presets/repeat-48000-stereo/repeat-48000-stereo.vstpreset`,
  instead of each being `filter.vstpreset`, so hosts that list presets by
  file name, such as Audacity, show what each one is and copying them into
  a preset folder needs no renaming. The three first-use presets in
  `examples/first-use/` are likewise `first-use-mono.vstpreset`,
  `first-use-stereo.vstpreset` and `first-use-crossover.vstpreset`, and the
  stereo and crossover guides load them by those names. The presets'
  contents are unchanged.
- Documentation (DOC-10, from jrp's file-loading review of 7 November 2026,
  [recorded](docs/archive/reviews/2026-11-07-file-loading-review.md)):
  [plug-in presets](docs/use/presets.md) no longer says the plug-ins have no
  window or that the LV2 plug-in has no file chooser; it now starts from
  choosing the filter file itself, with presets as the other way, and the
  [plug-ins guide](docs/use/plugins.md)'s summary names **Choose…** beside
  presets. The
  Audacity preparation in [host testing](docs/develop/host-testing.md#prepare-the-mac)
  removes only the presets it copied into the system folder, not the whole
  folder. The review's other points are TODO items PLUG-26 (choose a
  `.vstpreset` in the window), PLUG-27 (read a chosen filter before the
  host's audio settings are known), PLUG-28 (packaged presets named after
  their filter) and PLUG-29 (the Recent list out of the log folder), and
  PLUG-25 records jrp's agreed wording for a rate refusal.
- Host checks (HOST-1): jrp's Audacity 4.0.2 session with the VST3
  plug-in (7 November 2026, candidate 0.10.13) is
  [recorded](docs/archive/reviews/2026-11-07-host1-audacity.md): the seven
  48 kHz stereo exports with a filter or bypass matched the CLI with
  `convolver --compare`, including after a refused preset and after
  restarting Audacity, and the export with no filter matched the original
  file. The guides now say
  what it found: Audacity plays real-time effects at its Default sample
  rate, which can differ from the rate an export uses, so set it, and the
  project's rate, to the filter's rate; Convolver's window shows with *Preset options ›
  Use vendor UI*; and, as Audacity's preset menu does not import
  `.vstpreset`, a filter can be chosen with **Choose…** in the window on
  macOS. [Your first sound in a host](docs/use/first-sound-in-a-host.md) no
  longer says the plug-in has no window or that preview packages lack the
  Audio Unit. PLUG-25 records the clearer playback-rate wording still to
  decide. No code or sound changes.
- Wording (DOC-9, from jrp's review of 7 November 2026): one set of words for
  filters, IR files, configurations, presets and projects, listed in
  [words Convolver uses](docs/use/concepts.md#words-convolver-uses) and used
  by the window, the Status text, the log, the tools' help and messages, and
  the documentation. A filter given as a sound file is an "IR file" (the
  window, `--inspect` and list messages said "sound file"; one reader message
  said "audio file"); a `.cfg` is a "configuration", never a "config"; a list
  is a "configuration list". `convolver --help` and `--inspect --help` name
  the filter argument `FILTER` (was `IR_OR_CFG` and `CONFIG`). Messages about
  unreadable saved data say "the saved project or preset" rather than "the
  saved state". Channel mismatches name the host's channels, as the window's
  "Host channels" does: "the filter has 2 in, 6 out, the host 2 in, 2 out"
  (was "the plug-in 2 in, 2 out"). The Status value "Not checked yet" is now
  **Waiting** ("Filter loaded: 48000 Hz, 2 in, 2 out; waiting for audio
  settings from the host."; was "checked when the host starts it", wording
  from jrp's Audacity walkthrough), with the same value and icon, and the
  window says "Waiting for audio settings from the host. The filter then
  plays if it fits the host's sample rate and channels." The LV2
  status port's first label is Active, as in the VST3 and Audio Unit (was
  Running); its value is unchanged. No sound changes.
- Plug-ins (PLUG-22, from jrp's review of 6 and 7 November 2026): the macOS
  window (Audio Unit and VST3) names the filter at the top, with its
  extension, and keeps the name after the project is reopened: the Audio
  Unit as its preset name, VST3 in its controller state, shown only while
  the filter saved with it plays. Beside the name is the status, now
  **Active** in place of Playing, plus a new **Bypassed**; the host's Status
  parameter reads the same. Under the name, the filter's own sample rate,
  channels, length and speakers as labelled columns; a problem and its fix
  sit in a box under them, without a second Choose Filter… button: the
  window's Choose… (or Copy Diagnostics) is highlighted instead. The Audio section gives the host's values with
  short labels (Host sample rate, Host channels, Host block size), says
  which inputs a wider bus leaves unused, and drops Filter length and
  Added delay, which the facts and the Latency row show. With no dry
  signal (a crossover, say) the Mix slider dims with a note saying why it
  has no effect, and Bypassed says the outputs are silent. VST3 shows
  Bypassed as soon as the host or the window changes Bypass. Projects saved
  by earlier versions open as before, without a name. No audible effect.
- Library (PLUG-22): `HostStatus::playing` is renamed `HostStatus::active`,
  and `HostStatus::bypassed` is added after `fault`; `host_status()` takes
  whether the instance is bypassed. Hence version 0.12.0.
- Plug-ins (PLUG-23): a filter now plays when the host gives more inputs than
  it has, reading the first inputs and ignoring the rest; its outputs must
  still match exactly. REAPER gives the VST3 plug-in six inputs on a
  six-channel track, so the 2→6 crossover was refused there (HOST-1). Status
  ends "plug-in inputs 3-6 ignored.", and the log and the window's report
  say which inputs the filter reads. Whether there is a dry signal now
  follows the filter's own counts, so a crossover still bypasses to silence
  and stays fully filtered at any Mix, whatever the host's counts. Each filter
  applies Mix by its own rule, so a replacement that changes whether there
  is a dry signal crossfades without a gap or a jump, playing or bypassed.
  The same in VST3, the Audio Unit and LV2 (an LV2 layout with more inputs
  than the filter now plays it too). The audio of a filter on exactly its
  own counts is unchanged.
- Plug-ins (PLUG-23): bypass and Mix pass nothing when no filter plays and
  passing the input could send full-range audio to a driver. A kept filter
  that does not suit the host (another rate, say) has a dry signal only if
  its own input and output counts are equal, so a 2→6 crossover kept at the
  wrong rate stays silent bypassed. After a failed load with no filter kept
  (a missing or unreadable file or preset, a first filter that does not fit,
  or a project saved after such a failure) bypass and Mix pass nothing at
  all, where they used to pass the input on a track with as many inputs as
  outputs, a mono instance included (jrp). An instance with no filter passes
  the input until a load fails, and again once a filter loads or an empty
  state is restored. A failed first load
  fades its dry signal out with it. Status, the log's settings and the
  window's report give the reason; Status no longer says "Load failed, no
  filter plays" before the host has started the plug-in, as nothing plays.
- Library (PLUG-23, jrp's review), incompatible: a prepared filter carries
  whether it has a dry signal. `HostFilter::activate()` returns a
  `HostPlayback` instead of a `Configuration`; the `HostFilter::load()`
  install callback takes `const HostPlayback&`; its last parameter is a
  `HostLoadCheck` (whether a filter that does not suit the host is refused
  or kept until it does) instead of a `bool`; and the three-argument
  `unfiltered_configuration()` is gone (use `unfiltered_playback()`).
  `HostProcessor`'s constructor, `prepare()` and `replace()` gain
  `HostPlayback` overloads beside the `Configuration` ones, and
  `same_configuration()` compares two layouts' rates and channels.
- CLI (GAIN-3): `--gain-db no-clip` now also reserves the headroom that
  integer output needs, so input within full scale cannot clip even after
  rounding, dither and noise shaping. **Integer output with `no-clip` is
  slightly quieter**: by at most 0.0002 dB at 24 and 32 bits, 0.0007 dB at 16 bits
  with the default dither (0.0097 dB with ninth-order shaping), and 0.14 dB
  at 8 bits with dither (2.86 dB with ninth-order shaping); this includes
  0.00013 dB for the convolution's float rounding. Float output and numeric
  gains are unchanged. `no-clip` and `auto` now print the applied gain in
  full (for example `-3.5314949508258078 dB`), so the figure can be given to
  `--gain-db` to make the same file, and `no-clip` says how much of it is
  headroom. The library adds `quantization_headroom()`.
- Inspection (ROBUST-2, jrp's answers on PR #118): when `--all-configurations`
  stops at a limit, the `limit` error now ends "The check is incomplete: this
  entry and every entry after it were not checked.", and the selection reason
  starts "incomplete:". The guides add that the sample limit is cumulative
  decoding work, not peak memory, and that the entry crossing it is checked
  in full. The decisions log records jrp's answers on the limits, CAF and
  AIFF speaker labels, the new GAIN-3 item (`no-clip` to reserve integer
  headroom, in its own pull request) and the crossover journey in HOST-1's
  REAPER session.

- Documentation (GAIN-1): the command-line guide states a safe bound for the
  headroom integer output needs after `--gain-db no-clip`: none for float
  output, beyond float rounding; for B-bit integers, H = (1 + S)(½ + D) + ½
  steps for the dither and noise shaping chosen, from 0.0003 dB (16 bits,
  no dither) to 0.0095 dB (16 bits, triangular dither and ninth-order
  shaping) and 2.9 dB at 8 bits, with half a step of margin; lower the
  reported gain by that and 0.01 dB more, as the report is rounded.
  `native.io` checks the bound for 8, 16
  and 24 bits with every dither and shaper, and the exact undithered
  endpoints; `native.engine` checks that the no-clip gain keeps the input
  that reaches the bound within full scale. The sound is unchanged.
- Processing (PERF-15, jrp's decision of 5 November 2026): numbers below the
  smallest normal float (about 1.2e-38, -758 dBFS) are flushed to zero
  while Convolver processes, in the plug-ins (the whole
  `HostProcessor::process` call, including conversion, gain and mixing),
  `Engine::process`, the CLI's render and while an engine is prepared. A
  long filter or a tail fading to silence produces such numbers, and
  arithmetic on them is much slower. On the Linux cloud VM (Release, Ooura,
  the LV2 plug-in, 512-frame callbacks), with a 30 s filter at full history
  and a host thread that does not flush, the longest callbacks took 37 to
  43 ms before and 8 to 12 ms after, as with a host that flushes, and a
  load held the plug-in's worker for 170 to 200 ms before and 63 to 93 ms
  after. The
  caller's floating-point mode is restored after every call, and a host
  that already flushes keeps flushing. x86-64 (MXCSR FTZ and DAZ) and
  AArch64, including Apple Silicon (FPCR.FZ); other processors are
  unchanged. Results differ from IEEE gradual underflow only within a few
  hundred `FLT_MIN` of zero, and a signal wholly below `FLT_MIN` becomes
  silence; the double-precision oracle tests pass unchanged. Tests:
  `native.denormals` (restoration on return, early return, exception and
  nested scopes; subnormal input; a decaying tail), and
  `native.kernel_divergence`'s 1e-35 case is held to an absolute limit
  (1000 times `FLT_MIN`, 1.2e-35) where flushing applies. `convolver_callback_benchmark` gains
  `--filter decaying` and `--thread-denormals gradual|flush`.
- The version is now 0.12.0, the minor step for PLUG-22's incompatible
  library change below, after PLUG-23's 0.11.0 (jrp, 7 November 2026) for
  its own, after 0.10.13. CMake consumers request
  `find_package(Convolver 0.12)`, and the first preview is cut from the 0.12
  series. The LV2 plug-in reports minor version 12, which LV2 accepts as a
  release; LV2 is not in the first preview.
- 0.10.0 (jrp, 5 November 2026) was the minor step for the library changes
  in DIAG-3 and DIAG-4 below, after 0.9.0; its LV2 plug-in reported minor
  version 10, which LV2 accepts as a release.
- 0.9.0 was the milestone step before jrp's host smoke tests (HOST-1), from
  which the first preview was first to be cut (jrp, 5 November 2026). Its
  CMake consumers request `find_package(Convolver 0.9)`, and its LV2 plug-in
  reports minor version 9, which LV2 reads as a development version.
- Library and plug-ins (DIAG-3, from jrp's simplification review): faults
  met while a replacement filter was being prepared are logged together with
  any met just after it, as "around a filter change", instead of in a
  sentence of their own. The status still shows only those after the new
  filter took over. `HostFaultReport` holds `faults`, `changed` and `held`
  instead of `current`, `earlier` and `held`.
- Library (DIAG-4, from jrp's simplification review): failure records keep
  a message in its parts instead of as text. `HostFailure::message`,
  `HostFilter::notice()`, `speaker_notice()` and `host_state_size_error()`
  hold a `convolver::Advice` (problem, cause, fix, note, in the new header
  `convolver/advice.hpp`), and `HostFilter::reject()` takes one.
  `HostFilter::error()` returns the failure's text by value. The log, the
  window and the tools format the parts where they leave the library, so
  the window's report no longer parses text it has just written; exception
  messages, and the text an adapter hands the log, are still read back. Every message's wording is unchanged.
- CLI (GAIN-2, from an external review of `91fcf1f`): `--gain-db no-clip`
  takes the largest possible peak directly instead of also filtering ten
  filter lengths of noise, so choosing it costs well under a millisecond
  rather than tens of milliseconds for long filters. The gain it chooses is
  unchanged; `--gain-db auto` still filters noise.
- Diagnostics (DIAG-2): every message a user can meet states the problem,
  its cause and the fix, with a note where an environment, host or design
  limit is the reason. `convolver`, `convolver-preset` and the other tools
  print `program: error: problem` and then labelled `Cause:`, `Fix:` and
  `Note:` lines; the Convolver log keeps one line per message. Messages that
  had no fix (a syntax error, a bad option value, a missing output folder)
  now have one. In the macOS window the problem is in bold, followed by what
  plays, Cause and Fix rows, a button that carries out the fix when the
  window can (Choose Filter… or Copy Diagnostics) and a Note row; Bypass
  moved to the end of the title row, and Copy Diagnostics and Show Log to the
  "File, software and log" row. The shared report (`portable/host_report`)
  replaces `headline` with `problem`, `plays`, `cause`, `fix`, `note` and
  `action`, which `report_fields()` also gives. Scripts that matched the old one-paragraph
  wording must match the new lines; exit codes are unchanged.
- Library (VST3-11): `HostRequest` gains `files`, the files an accepted
  file's filter was read from; the report gains the fields `filter path`
  and `filter files` for the window's Reload. Code that builds a
  `HostRequest` compiles unchanged.
- Library (VST3-4): `HostState` gains `settings`, an optional
  `HostSettings` that host state version 3 records (VST3 only), and
  `HostSettings` is declared before it in `convolver/host.hpp`. Existing
  code that builds a `HostState` compiles unchanged.
- The version is now 0.8.0, the minor step for the library change below
  (jrp, 1 November 2026: an incompatible API change before 1.0 needs one).
  CMake consumers now request `find_package(Convolver 0.8)`, and the first
  preview is cut from the 0.8 series (now the 0.9 series, above). The LV2 plug-in reports minor version
  8, an even (release) minor again, though odd patch numbers still give a
  micro version LV2 treats as a development one (LV2-5).
- Library (PLUG-10): `HostSettings` gains `latency` (one of the new
  `host_latencies`, default `default_host_latency`, 256), and
  `HostProcessor`'s settings constructor takes the block size from it,
  refusing any other value with `std::invalid_argument`; its separate block
  argument is gone. `settings_words()` adds the latency, and
  `HostReportFacts::latency_frames` is the running latency, so a report
  explains a chosen one that could not be applied.
- Audio Unit: Convolver's window is redesigned (AU-6, as jrp approved on 1
  November 2026 from a mockup). The status has a symbol, and what plays, why
  and what to change sits under it. A form follows: **Filter** with the
  file's name and **Choose…** beside it; **Gain** and **Mix** with a box
  for typing the value exactly (a value beyond the range stops at its end)
  and Option-click on a slider to reset it, Mix labelled Dry and Wet; and
  **Latency** with the delay it adds. An always-shown **Audio** section
  gives what plays in plain words, with the technical term in brackets and
  a tooltip for each line: sample rate, channels and speakers, routing,
  filter length, added delay, ring-out (the tail), the loudest possible
  peak and the Gain that rules out clipping (new), and the host's block
  size; a line that does not match (a filter for another rate) is marked
  with a warning sign and says what differs. The file path, software and log
  lines are folded away; Copy Diagnostics and Show Log use title case. The
  layout uses stack views (auto layout) and still fits its height to the
  content. Copy Diagnostics uses the same plain labels. A typed value
  accepts a decimal comma. A box sets a value only when you changed its
  text: leaving it untouched no longer sets the rounded value it shows, or
  one older than a change the host made meanwhile. Sound unchanged.
- Library: `worst_case_peak()` (engine.hpp) gives the guaranteed peak
  bound behind `--gain-db no-clip` without running the convolution, and
  now clears only the part of its work buffer each output and input use;
  `HostFilter::filter_peak()` holds it for the accepted filter, found when
  the filter is accepted. The editor report (`host_report.hpp`) replaces its
  `details` with `headline`, `filter_name`, `filter_note`, `audio`
  (`HostFact`), `settings`, `reference`, `sample_rate` and
  `latency_waits` (pre-1.0 internal API).
- Plug-ins (PLUG-17): the Gain, Mix, bypass and mute ramps last 1.33 ms and
  a replacement filter's crossfade 5.33 ms at every sample rate, rather
  than 64 and 256 frames. At 48 kHz the sound is unchanged (the oracle tests
  pass as before); at 44.1 kHz the ramps are 59 and 235 frames, and at
  96 kHz 128 and 512, so fades no longer get shorter as the rate rises.
- Command line (IO-9): `convolver-equalizer-apo` formats gains with
  `std::to_chars` instead of a search with `snprintf` and `strtof`. Every
  gain reads back as the same number; the text is the same for every float
  but ±2^-96 (about −578 dB), which now takes one digit fewer. Building it now needs macOS 13.3 or later (the
  default target is 14.0); the build guide says what building for an older
  macOS would need.

### Fixed

- Audio Unit (AU-17, a ThreadSanitizer report on `main` at `8af5efd`): the
  unit told the host's property listeners about a new latency, tail or
  window report from its own Latency queue, while hosts add and remove
  listeners on their main thread; the Audio Unit SDK keeps them in a list
  without a lock, so the two could collide and, at worst, crash the host
  just after a Latency change or a restored project. No host showed it.
  These notifications now reach listeners on the main thread, as the JUCE
  Audio Unit wrapper sends them; one still pending when the unit closes is
  dropped. No change to the audio. A test adds and removes listeners while
  Latency changes are applied, under ThreadSanitizer in CI.
- Releases (REL-7, from jrp's review of 8 November 2026): the draft
  pre-release notes say how to report a problem: Copy Diagnostics, the
  host and its version, how the filter was loaded, and whether playback,
  export or reopening is affected.
- VST3 (HOST-1, from jrp's v0.12.8 REAPER check): after a refused preset,
  the window's heading changed from the playing filter's name to
  "Restored filter", and a project saved then kept the refused preset's
  name, because the host sends that preset's controller state too. The
  processor and the controller now keep the pair that named the playing
  filter and use whichever pair matches it, in either order of the two
  states; audio was not affected.
- Guides (REL-8): the install guide now says how to open the unsigned macOS
  installer (**Open Anyway** in Privacy & Security); it described only
  clearing the quarantine of bundles copied from the ZIP archive. The limits
  page no longer says the plug-ins have no window: the VST3 plug-in and the
  Audio Unit have one on macOS.
- VST3 (VST3-16, from jrp's HOST-1 REAPER run and his trace with PR #134's
  trace build): in REAPER 7.85 a new Latency stayed unused until a render,
  FX Offline then Online, or reopening the project. Convolver asked REAPER
  to restart the plug-in (`restartComponent(kLatencyChanged)`), as the VST3
  SDK describes, but REAPER only reads the latency then and does not
  restart it, so it read the old one. While the host runs the plug-in, a new
  Latency now plays at once, as in the Audio Unit: a processor with the new
  block size is built off the audio thread and replaces the running one
  before the host is asked, so the latency the host reads is always the one
  that plays. A change during playback leaves a gap in the sound, as
  before ([latency and tail](docs/use/plugin-settings.md#latency-and-tail)).
  If the new processor cannot be built, the old Latency keeps playing and
  the log and window say so. jrp's check in REAPER 7.85 with the candidate
  at `7d6a8b4` passed: stopped and while playing, 256 to 1024 frames and
  back, the window and REAPER's delay compensation showed the new latency
  at once, and every impulse in the later renders lined up with the
  reference track
  ([record](docs/archive/reviews/2026-11-08-vst3-16-reaper-acceptance.md)).
- Audio Unit (AU-16, an intermittent au.adapter failure in CI on `2f3cb80`):
  switching the host's bypass could leave Status at Active while the audio
  was bypassed, and the reverse. The bypass setter does not wait for the
  control lock, and when a load or the Latency work held it, the setter
  left the Status to that call, which might already have set it or never
  set it. The Latency work's serial queue now updates the Status once the
  lock is free. No change to the audio. A test holds the Latency work
  while bypass is switched both ways; TODO PLUG-30 records the pattern and
  the other places that skip a busy lock.
- VST3 (PLUG-23, from jrp's REAPER crossover retest at `5d188a7`): a project
  saved with the 2→6 crossover on a six-channel track played silence after
  reopening, and after FX Offline then Online. REAPER starts the plug-in on
  stereo buses, restores the saved state, and only then gives it the track's
  six inputs and outputs; the plug-in refused the crossover against the
  stereo buses, so nothing was left to play on six. Restored state is now
  refused for not suiting the host's rate or channels only once the host has
  played audio with them, and never when the host says it is restoring a
  project (VST 3.6 `IStreamAttributes`). Until then a filter that does not
  suit is kept, plays silence with the reason in Status and the log, and
  plays as soon as the host starts the plug-in on buses that suit it. A
  preset that does not suit an instance that has played audio is still
  refused, and the previous filter keeps playing, also after the host
  restarts the plug-in on the same rate and buses. A preset loaded into a
  new instance before the host has played any audio, or just after the host
  changed its rate or buses, is now kept silent rather than refused, and
  replaces the filter that was loaded; saving then saves it. The log says
  whether the host had played audio and whether it said it was restoring a
  project. jrp's retest in REAPER 7.85 at `c3dbf0d` passed: the crossover
  came back after reopening and after FX Online, and survived a save, quit
  and reopen with the new build (REAPER does not say it is restoring a
  project).
- Plug-ins (PLUG-23): after a refused load, if the host later changes to a
  rate or channels the refused filter would suit, Status no longer shows
  counts that look as if they conflict ("the filter has 2 in, 6 out, the
  plug-in 6 in, 6 out"); it says "the filter has 2 in, 6 out; the channels
  have changed since." (or "the rate has changed since."), and the log keeps
  the counts the load was refused against.
- Inspection (ROBUST-2): `--inspect` and `--validate` with
  `--all-configurations` decode and prepare every entry of a list, so a
  small list naming one long filter thousands of times kept them busy for
  many minutes, and a list of configurations with thousands of paths made
  a report of hundreds of megabytes. One check now stops, with a `limit`
  error, before the next entry once it has decoded 1 Gi IR samples (16
  renders of the largest filter), or before an entry that would take it past
  16,384 reported filter paths or 131,072 reported routes (a path can have
  8192, so 128 one-path entries made a 37 MB report; now 4.6 MB). A
  message saying no list entry has the wanted sample rate now names at
  most ten of the list's rates, as it already did entries; it had named
  every rate, which a plug-in's log and window then showed. The `limit`
  error is kept even when the report's 256 diagnostics are already used.
- Plug-ins (ROBUST-7, from an external review of `91fcf1f`): when memory ran
  out while a refused first load was being recorded, VST3, the Audio Unit
  and LV2 could go on passing the unfiltered input, and saved state did not
  record the failure. The failure is now marked before anything is
  allocated, so the instance plays silence and saves the failure whenever
  its first load is refused; the log and window then say memory ran out if
  the reason itself could not be kept. An accepted filter still keeps
  playing when a replacement fails.
- Plug-ins (PLUG-18, from the same review): bypass and mute now end exactly
  at the dry signal or silence on their last frame. Since PLUG-17 they
  could leave about 2.4e-6 of the signal (-112 dB) for one frame at some
  rates (176.4 kHz, for example). At 48 kHz and 96 kHz the output is
  unchanged sample for sample; elsewhere it differs only by float rounding
  during the 1.33 ms ramp.
- Audio Unit (AU-13, from the same review): if the Latency work's
  semaphore could not be created when a unit opened, the unit released a
  dispatch source that had never been activated, which Apple documents as
  undefined. The source is now created last, so a failure there leaves
  nothing to undo, and opening the unit fails cleanly.
- VST3 (VST3-15, from jrp's review of `276c7dc`): with a host that puts a
  proxy between the plug-in's two halves and delivers their messages later,
  a new Latency asked the host to restart before the processor had it, so
  the old latency stayed in use, and a filter file refused in the window
  still marked the project changed. The controller now waits for the
  processor's answer: the restart is asked for once the processor has the
  Latency, and only an accepted file marks the project changed. Hosts that
  connect the halves directly, or forward messages at once, behave as
  before. Not seen in a host; found by new tests that connect through such
  proxies.
- Plug-ins (PLUG-13): a filter that filled the saved state at default
  settings could no longer be saved once a VST3 setting changed (jrp's review
  of `276c7dc`: Gain to −6 dB, then `getState()` failed), because settings
  add 20 bytes. The size check now keeps 256 bytes free for the settings
  whether or not they are in use (`host_settings_room_bytes`, room for
  settings added later too), so what loads still saves after any setting
  changes. The largest accepted filter is 64 samples shorter in every
  format, still just under 16,777,216 samples; `convolver-preset` refuses
  the same filters, and a state saved by an earlier build within 256 bytes
  of the limit is refused when restored, with the size explanation (no
  release has published such a state).
- Audio Unit window: a report read just after a load could show the state
  from before it, when the Latency worker happened to hold the unit's lock
  at that moment. The window's last report is now forgotten whenever what
  the unit plays changes, so it is shown only while it is still current
  (during a load or a Latency change, as before). Seen as an intermittent
  `au.editor` failure in the sanitizer job.

### For contributors

- Release evidence (REL-6, REL-7): jrp's responsiveness qualification of
  the 0.12.5 source on his MacBook Pro is recorded: all 24 combinations
  passed on the first run, with the longest hold of the host's thread
  43.2 ms and the longest judged callback 2.95 ms
  ([record](docs/archive/reviews/2026-11-08-rel6-qualification.md)). The
  status page now lists, once, the checks left before the first preview
  is published, keeping the host results jrp accepted
  ([checks left](docs/project/status.md#checks-left-before-publication)).
- Releases (REL-8): a "Draft preview release" workflow turns a passed
  candidate run on a `vX.Y.Z` tag into a draft GitHub pre-release. It refuses
  a run that was not started by hand on the tag or did not pass, or whose
  tag holds another commit or version, checks every file against
  `SHA256SUMS` and the candidate record, attaches only the macOS packages
  and the corresponding source, writes the release notes (each file's
  SHA-256, the run, the install guide, known limitations and the
  responsiveness result) and downloads the attached files again to compare
  them. Nothing is public until jrp publishes the draft. Pull requests that
  change it run a dry run on the newest tag candidate. jrp rehearsed it on
  8 November 2026 with the v0.12.5 candidate: the draft was right and was
  deleted. REL-8 is done.
- Tests (AU-3): the Audio Unit workflow runs `au.adapter` under
  ThreadSanitizer, in a Debug build with the defaults the packages use, on
  the runs where that workflow already runs. It switches bypass from another
  thread while rendering, sets the Latency from audio threads and holds the
  Latency work while bypass changes; a step checks that the test is
  instrumented. Its first runs reported four races, all in the test's own
  setup, which relied on a dispatch source's wake-up that ThreadSanitizer
  does not see as ordering; the test now sets its hooks before any unit
  exists and publishes each hold atomically. No plug-in code changed. AU-3
  is done, and with it first-preview gate 4.
- Host checks (HOST-1, AU-4): jrp's 8 November 2026 checks with the 0.12.5
  candidate are recorded. In REAPER, part C on the redesigned window
  passed its controls and state, including save, quit and reopen, and the
  latency renders lined up again
  ([record](docs/archive/reviews/2026-11-08-host1-reaper-window.md)). In
  GarageBand, the Audio Unit's presets, **Choose…**, a refused preset,
  settings kept after reopening and two exports matching the CLI passed
  ([record](docs/archive/reviews/2026-11-08-au4-garageband.md)). Listening
  was not checked in either. jrp decided these results stand for the final
  candidate after PLUG-31, where only what it touches and the unchecked
  steps are run.
- Preview qualification (REL-7): an acceptance plan with a fixed-candidate
  stop rule, required gates, blocker classification and deferred work.
  CI-34 proposes scheduling improvements separately; workflows and useful
  test coverage are unchanged.

- Host checks (HOST-1): a reusable 20-second, 48 kHz stereo listening WAV
  with quiet clicks and sustained tones, a standard-library Python generator,
  and [usage notes](examples/host-audio/README.md). The REAPER smoke-test
  guide links to it. This is source audio for manual checks, not a filter
  or a numerical reference; preview package contents are unchanged.
- Tests (LV2-3, AU-3): pluginval, at the VST3 job's strictness (10, the
  highest), validates each of the eight LV2 plug-ins in the Release bundle
  and the installed Audio Unit, its editor tests opening the window, in the
  LV2 and Audio Unit workflows. The newest full release decides; a newer
  pre-release runs afterwards as a warning only. Both formats share the
  command line with the VST3 tests in `tests/plugins/pluginval.py`. Given
  a bundle, pluginval tests only its first LV2 plug-in, so each is copied
  into a bundle of its own first.
- Tests (AU-15): the Audio Unit workflow plays the three first-use
  fixtures through the installed unit with Apple's AVAudioEngine (offline
  manual rendering, the filter loaded as an `.aupreset` through
  `ClassInfo`, block sizes 61, 300 and 1000) and checks the 256-frame
  latency and the output against the oracle within 1e-5.
- Tests (HOST-5): the LV2 workflow plays the three first-use fixtures in
  headless Ardour 8 sessions on the Dummy backend: the preset loaded from
  Ardour's preset list, white noise recorded, the session saved, then
  restored and exported by `ardour8-export` in a second process. Each
  export must match the oracle applied to the recorded take within 1e-5,
  with Ardour's latency compensation leaving no offset; the worst error was
  4.7e-8.
- Tests (FFMPEG-1): `native.ffmpeg_pipe` runs the
  [FFmpeg pipe](docs/use/command-line.md#with-ffmpeg) as the guide writes
  it, on a short film with two audio tracks: the second track is chosen,
  the 2-in/6-out crossover's six channels keep every frame and the filter's
  tail and match the expected output after FLAC, the video is copied, and
  audio that started late starts at time zero, as the guide warns. It runs
  where CMake finds `ffmpeg` and `ffprobe`; the Linux g++ Release CI job
  installs them.
- Tests (PERF-9): `vst3.load_timing`, `au.load_timing` and `lv2.load_timing`
  time each plug-in format's own load entry points (VST3 `setState` and the
  window's file, the Audio Unit's `RestoreState` and load property, LV2's
  `restore()` and worker) with filters of 1 to 30 seconds while another
  thread renders at the host's pace, and report how long the caller was held
  and how late audio callbacks were. In optimised builds they fail above
  jrp's limits for the loading-responsiveness gate: no late callback, and
  the host's thread held at most 100 ms with filters up to 10 s and 250 ms
  with 30 s; an entry that does not pass runs up to three times (how runs
  are judged: PERF-10, under Fixed). Tests only: no change to the plug-ins or the sound.

- CI (CI-34, first step, approved by jrp on 8 November 2026): a pull request
  builds the plug-in distribution candidates, whose macOS builds are the
  slowest jobs, only when it changes release files, packaged pages, the
  macOS window, the build configuration or a shipped dependency; for
  anything else, start the workflow by hand on the branch. A change only to
  `scripts/release/`, `tests/release/` or `packaging/` now runs only the
  candidates, and a change to a guide in `docs/use/` builds them only when
  the page has a command they run or shows an image. Pushes to `main`, the weekly run and
  manual runs still build them every time, and no test was removed.
- Documentation (DOC-13, from jrp's review of `main` at `21711c5`, 8
  November 2026): [TODO](TODO.md) holds open work only. The 122 finished
  items' one-line entries moved, with their IDs and links, to
  [`docs/archive/todo/`](docs/archive/todo/2026-11-08-done-items.md), whose
  IDs the repository checks (`scripts/check_repository.py`) now count as
  defined and done; the execution priorities no longer describe VST3-16 as an
  open draft. The plug-in formats and editor plans, whose state paragraphs
  dated from October, are [archived as superseded](docs/archive/plans/README.md);
  the risks, the PipeWire comparison and one owner's question they still
  held moved to HOST-2, VST3-6, AU-6, LV2-4 and LV2-5. Dated dependency versions, fixed intermittent failures and old
  timings moved from the [testing guide](docs/develop/testing.md) to an
  [evidence record](docs/archive/reviews/2026-11-08-testing-guide-evidence.md),
  leaving the two failure causes that still apply to new work.
- Documentation (DOC-11, from jrp's review of `main` at `bf6a207`, 8
  November 2026): the [status page](docs/project/status.md) agrees with the
  dated host records. It is dated 8 November 2026 against 0.12.1, no longer
  says there are no open fixes while the VST3 Latency finding in REAPER
  (VST3-16) is open, says which window each host run used (none yet the
  0.12 window), and gives the crossover's passing REAPER retest without the
  older refusal as a current result. [What still blocks the first
  preview](docs/project/status.md#what-still-blocks-the-first-preview) is now
  one table listing each remaining gate once, with its status and evidence:
  VST3-16, the VST3 smoke tests on the current window (HOST-1), the Audio
  Unit in GarageBand (AU-4), the Audio Unit's ThreadSanitizer build (AU-3),
  responsiveness qualified on a named machine (REL-6), one exact candidate
  (PLUG-5) and the independent walkthrough (REL-3). Every host
  step, those that passed on earlier candidates included, is run again on
  the preview candidate, as jrp decided on 8 November 2026. TODO's
  execution priorities now list VST3-16 as an open fix and PLUG-28 before
  the first preview. The dated records are unchanged. No code or sound
  changes.
- Development (DOC-8, from jrp's review of the agent guidance at `f6895f3`):
  the [workflow guide](docs/develop/workflow.md#verification-for-each-kind-of-change)
  says what each kind of change must run before a push (a prose-only change
  needs pre-commit, not a native build), and that a review is read-only
  unless asked otherwise, host testing records what was observed, and only a
  change gets a branch. The `todo-item` and `review-change` skills link to
  their sections and the link check now reads `.claude/skills/`; `AGENTS.md`
  lists the same entry points and a task-to-section index. The dated
  benchmarks move to [FFT and engine measurements](docs/develop/fft-measurements.md)
  and the load-timing method to [load timing](docs/develop/load-timing.md),
  with the old links kept. jrp's HOST-1 REAPER session is archived, and its
  two open findings (a new VST3 Latency not used until the project is
  reopened; no REAPER route for the 2→6 crossover) are listed in
  [host testing](docs/develop/host-testing.md#unresolved-host-findings)
  instead of the guides promising those results. Merged branches are kept
  for a while and deleted periodically by jrp from a list agents prepare.
- Documentation (DOC-7): finished items in [TODO](TODO.md#done) are one line
  each again, as the workflow guide asks: ID, title, date, pull request and
  the page that describes the result. Their earlier full entries, with the
  evidence they recorded, are kept unchanged apart from link paths in
  [`docs/archive/todo/`](docs/archive/todo/2026-11-06-done-entries.md).
  `TODO.md` is about 500 lines shorter.
- Development (DOC-7): `scripts/check_format.sh`, a wrapper kept only for old
  habits, is removed; run `python3 scripts/check_format.py` (or pre-commit).
- LV2 (LV2-8): closed without a change. Jalv, Ardour, Carla and PipeWire,
  read in their current source and in their normal configuration, do not
  drop a queued worker request and then reactivate the plug-in, so the
  status cannot be left at Loading in them.
- Planning (jrp's review of 0.10.8): the first preview is macOS-only, with
  the VST3 plug-in and the Audio Unit in the existing shared window and
  their Gain, Mix and Latency settings; the Windows and Linux windows, the
  other gain modes and the meters move to later previews. Its
  loading-responsiveness gate names a finite set of workloads, the stereo 1,
  10 and 30 s filters its test already runs; PERF-3's wider supported
  workloads come after the preview. TODO, the status page (whose summary
  now describes 0.10.8), the release steps and the decisions log say so.
  The Audio Unit's ThreadSanitizer build (AU-3) and the named-machine
  responsiveness qualification (REL-6) stay first-preview gates.
- Repository checks (DOC-2): `scripts/check_repository.py` now fails when a
  guide, workflow or script names a CMake `-DCONVOLVER_…` option the build
  does not define (or a value it does not allow, such as an unknown FFT
  backend), when the build guide leaves an option out, when a command shown
  with `convolver`, `convolver-preset` or `convolver-equalizer-apo` uses an
  option the tool does not parse, or when a tool's guide leaves out one it
  does. The presets and Equalizer APO guides now mention `--help` and
  `--version`.
- Tests (PERF-12, from jrp's review of `db54160`): the load-timing tests
  record each audio callback (when it was due, when the thread woke, when
  the plug-in was entered and returned, and the thread's CPU time where the
  platform gives it) and print the latest wake and the longest call into the
  plug-in. A callback late only because its thread woke late is not judged
  and leaves the run not qualified rather than failed; a slow call with
  little CPU time is judged, since a call blocked on a lock looks the same
  as a descheduled one. `native.load_timing_harness` tests the verdicts on made-up records
  instead of sleeping, in about 9 seconds rather than 40 to 60. Tests only:
  no change to the plug-ins or the sound.
- Tests (AU-14, from jrp's review of `db54160`): `au.adapter` waits for the
  Audio Unit's Latency work to finish, through a completion witness, instead
  of sleeping 100 ms and 20 ms before checking its notification and log
  line. Each unit counts its Latency requests with a lock-free increment
  for this, so one unit's finished work never satisfies another's check;
  no change to the sound.
- Tests (PERF-13, from jrp's review of `db54160`): each load-timing test
  writes every callback's record, each phase's summary and each run's
  verdict, with the Convolver version, build, compiler, FFT backend and
  machine, to `FORMAT-load-timing.json` in its work folder; the VST3 and
  Audio Unit Release jobs keep them as an artifact. Tests only: no change to
  the plug-ins or the sound.
- Releasing (REL-6, from jrp's review of `db54160`): a responsiveness
  qualification before each release, on a named machine with the
  candidate's source and an optimised build, cold and `--warm`; the release
  notes state whether it qualified
  ([releasing](docs/develop/releasing.md#responsiveness-qualification)).
- Tests (PERF-14, from jrp's review of `db54160`): the load-timing tests
  take `--warm`, which fills the filter's input history faster than real
  time before the replacement and the reset, so they start from a long
  filter's full cost, and shows half a second of each filter at that cost
  (reported only). Not in CI (filling takes minutes). Tests only; no change
  to the sound.
- Tests (PLUG-21, from jrp's review of `db54160`): teardown is tested at
  chosen stages instead of by repetition. `lv2.adapter` holds the worker's
  `work()` after reading the file, after preparation and after its last
  check, deactivates or closes the instance from another thread, and
  releases it once deactivation signals from inside that it is waiting for
  the held work; `au.adapter` holds a run of the Latency work while the
  unit closes, releasing it once closing has cancelled the work. With LV2's
  `deactivate()` lock removed, the staged case fails while the earlier
  repeated loop passes. Both plug-ins gain test-only hooks, null in the
  components; no change to the sound.
- Plug-in contract (PLUG-19, from jrp's simplification review of 5 November
  2026): a setting transition (bypass, mute, gain, mix) may end one frame
  after its ramp's last frame, which is inaudible (about 5.7 µs at
  176.4 kHz). It must still end exactly at its target and not click.
  `native.host_settings` allows that frame, so a later shared ramp helper
  need not reproduce PLUG-18's frame counting. Reported latency and channel
  alignment stay exact to the sample. The sound is unchanged.
- The macOS window's files moved from `plugins/au/` to `plugins/editor/mac/`
  (VST3-11), shared by the Audio Unit and VST3, which each build them with
  class names of their own. The setting rows can now mark the start and end
  of a slider drag for a format that asks (VST3 does); the Audio Unit's
  window behaves as before.
- Audio Unit window (AU-10): the Gain, Mix and Latency rows and their
  handling moved out of the window's layout code into their own file
  (`plugins/au/setting_rows.mm`), so the window can gain controls without
  growing one file further. No change in behaviour or sound.
- REL-5, the early macOS walkthrough, ran as a package and command-line
  check of the stereo journey on a macOS arm64 candidate, assisted for jrp
  rather than by an independent tester: the checksums,
  the package contents and the command-line render all matched, with no
  defect found. By jrp's choice its host steps moved to the REAPER smoke
  test (HOST-1) and the preview walkthrough (REL-3).
- The [status page](docs/project/status.md) is checked against `main` at
  0.8.6 (DOC-6, from jrp's review of `276c7dc`). It no longer calls the CLI
  and the journey presets missing, the journeys not started or the VST3 work
  unclaimed, and it now names only what remains, linking each TODO item;
  progress detail lives only in TODO's `Progress` lines
  ([recording progress](docs/develop/workflow.md#recording-progress-in-todo)).
  TODO gains VST3-14, VST3-15 and AU-11 from the same review.
- The [status page](docs/project/status.md) is checked again against `main`,
  now at 0.8.2 (DOC-5, from jrp's review of PR #98). It names the commit
  and the CI runs it relies on, the Audio Unit's Latency setting, window
  redesign and editor tests, jrp's GarageBand run of the redesign and the
  typed-box defects it led to, and what remains of the settings and windows.
- Continuous integration (CI-21): the one third-party action,
  `hendrikmuhs/ccache-action`, is pinned to the commit of its v1.2.24 release
  instead of the tag, so a moved tag cannot run other code in CI. Dependabot
  still proposes each new release. GitHub's own actions keep their major tags.
- Continuous integration (CI-26): a pull request that changes only the macOS
  window that VST3 and the Audio Unit share (`plugins/editor/mac/`) runs Lint,
  the VST3, Audio Unit and candidate workflows, and skips the native, LV2
  and fuzz builds, as a change to one format's own files does (CI-13).
  Anything else in the same pull request still runs everything.
- Continuous integration (CI-27, from jrp's review of `f2dc691`): the Audio
  Unit adapter and window tests write their Convolver logs to files in the
  build folder from the start, rather than private files copied there or
  deleted at exit, so the logs survive a sanitizer abort, crash or forced
  end. CI evidence now includes the window test's log, which was missing,
  and the `.old` file each test log rotates to. `au.log_evidence` checks
  collection after an abort and a kill.
- VST3 adapter (VST3-14, from jrp's review of `276c7dc`): the edit
  controller moved from `plugins/vst3/processor.cpp` to its own file,
  `plugins/vst3/controller.cpp`, unchanged, before the window gains more
  controls.
- macOS window (AU-11, from jrp's review of `276c7dc`): Reload When the File
  Changes, following the playing filter's files, moved from the window's
  layout (`plugins/editor/mac/diagnostic_view.mm`) to its own file
  (`plugins/editor/mac/file_watch.mm`), unchanged, before the window gains
  more controls.
- Continuous integration (CI-28, from CI-27's review): `vst3.adapter` and
  `vst3.preset`, which runs the same tests, write their Convolver logs to
  files of their own in the build folder (`convolver-adapter-tests.log`,
  `convolver-preset-tests.log`), set once at start, and the Status and log
  case reads what it added from there, rather than switching to a temporary file for that case and
  deleting it, so a crash in the case keeps its log. The Audio Unit and VST3
  tests share the log helper (`tests/plugins/test_log.hpp`).
- Build (PLUG-15): a new macOS build directory targets macOS 14.0 unless the
  first configure sets `CMAKE_OSX_DEPLOYMENT_TARGET` or
  `MACOSX_DEPLOYMENT_TARGET` says otherwise, the same for every target and
  the preview packages; an existing directory keeps the target in its cache.
  The VST3 and Audio Unit folders used to force 11.0 for their own targets
  after `project()`, so a developer's plug-in build targeted another macOS
  than the packages and the core it links.
- Build (FFT-4): the Apple vDSP kernel experiment
  (`CONVOLVER_EXPERIMENT_VDSP_MAC`, `portable/kernels_vdsp.cpp` and its two
  scripts) is removed; its timing program is now `convolver_kernel_benchmark`.
  It was off by default and its 24 October results kept the existing
  kernels; no build that ships changes.
- Plug-in contract (PLUG-16): a replacement filter plays for one Latency
  block, not always 256 samples, before its 256-sample crossfade, as it has
  since the Latency setting arrived; the page now says so. In
  `HostProcessor` the 64-frame ramps and the crossfade are named constants;
  the sound is unchanged.
- Continuous integration (CI-7): the VST3 and Audio Unit workflows resolve
  the newest SDK release once per run, in a first `sdk` job that uploads a
  lock file, and every build job of the run builds exactly that release
  (`sources.py --lock`), so one run can no longer mix two releases. Each
  job's summary still lists what it built with.
- Continuous integration (CI-8): the advisory checks (the newest pluginval
  pre-release in the VST3 jobs, the newest upstream lilv in the LV2
  workflow) keep CTest's output as an `advisory-evidence-…` artifact when
  they report a problem, as failed jobs keep theirs; the job still passes.
  `scripts/ci_evidence.py --advisory` collects it and lists the tests in the
  job summary as an advisory problem.
- Continuous integration (CI-29): static analysis runs LLVM's
  `run-clang-tidy.py`, installed with clang-tidy, in place of
  `scripts/clang_tidy.py` (removed with its tests and pre-commit hook). The
  checks and the file list are unchanged; a listed file the build does not
  compile is now skipped rather than reported.
- Audio Unit (AU-12): a new Latency is applied on a serial dispatch queue
  woken by a `DISPATCH_SOURCE_TYPE_DATA_OR` source, Apple's coalescing
  wake-up, in place of Convolver's own thread (`portable/request_worker.hpp`).
  Behaviour is unchanged: the choice still plays at once, wakes that arrive
  together run the work once, and closing the unit waits for work in
  progress. The worker's tests (`native.request_worker` and its watchdog
  check), `.github/workflows/watchdog.yml` and `scripts/ci_watchdog_probe.py`
  are removed, the Linux CI jobs no longer install gdb, and CI-24 and CI-25
  close without a cause; their evidence is archived.
- Tests (CI-33): `native.cli`'s no-clip case compared each pair of renders
  byte for byte, so its float case failed when the two files' `PEAK` chunks,
  in which libsndfile records the second a float WAV file was written,
  differed. It now checks the format, rate, channel count and frame count
  one by one and every sample exactly, with an explicit dither seed, and
  reports the first differing sample and the largest difference. The
  [command-line reference](docs/use/command-line.md) now promises
  byte-identical samples, not byte-identical files, for a given seed (with
  the default FFT planning or a wisdom file), as jrp
  [decided](docs/project/decisions.md#configuration-and-sound). The review
  checklist says assertions test contracts and invariants, not incidental
  metadata.
- Tests (PERF-10, from jrp's review of `59ac8e0`): the load-timing tests
  passed when they could not judge a run: a late baseline made every
  violation, an over-long load included, "inconclusive", which counted as
  a pass. The hold of the host's thread is now judged whatever the audio
  thread saw; a run whose late callbacks come with a late baseline (half a
  second idle before the phases and another after them), or that ran in a
  build that does not enforce the limits, is "not qualified", and the
  test then exits 77, which CTest reports as skipped, not passed. An entry
  no limit applies to (LV2's `restore()`) is "reported only" rather than
  passed. The summary lists every run that did not pass, also when a later
  run did, and counts entries that passed only after a run that did not.
  An entry passes only if one run met both limits; limits met in different
  runs leave it not qualified (or failed, when every run broke one), and the
  summary names the run that met each. A test in which nothing was judged is skipped, not passed.
  `native.load_timing_harness` checks these verdicts with a mock adapter.
  Tests only: no change to the plug-ins or the sound.
- Tests (PERF-11, from jrp's review of `59ac8e0`): the load-timing tests
  played input whose negative half wrapped round in unsigned arithmetic to
  about 1.8e15, instead of quiet noise from -0.1 to 0.1. The generator now
  subtracts in signed arithmetic, and `native.load_timing_harness` checks
  the input's range and sign. Tests only: no change to the plug-ins or the
  sound.
- Tests (CI-31): the shared double-precision oracle works out each route's
  invariant parts once, with the same arithmetic, so `native.host_settings`
  takes about 4 seconds rather than 90 under GCC's AddressSanitizer, where
  it had passed its time limit.
- Tests (CI-30): `native.engine` replaces `operator new` with the array and
  sized `operator delete` too, from one shared file, so GCC's
  AddressSanitizer build runs the oracle tests instead of stopping on
  alloc-dealloc-mismatch.
- Release scripts (CI-20): unpacking a ZIP (the downloaded NSIS release on
  Windows, and each candidate's own ZIP) now checks that every file lands
  inside the destination. Before, on Windows a member name starting with `/`
  passed the name check and could be written at the root of the drive, and a
  link already in the destination could lead a file outside it. Found in a
  Skylos scan (1 November 2026). Packages are unchanged.
- Continuous integration (CI-22): intermittent failures leave evidence and
  two causes are removed. Windows jobs set `VCPKG_DISABLE_METRICS=1`: an
  exiting vcpkg copied `vcpkg.exe` for its metrics upload with no sharing,
  which matches the "being used by another process" (exit 32) failures of
  parallel app-local DLL steps
  ([vcpkg-tool#2163](https://github.com/microsoft/vcpkg-tool/issues/2163)).
  `native.request_worker`'s watchdog still allows 10 s, now without
  progress rather than in all, and reports a timeout with the workers done,
  where the test's thread and the current worker were, and every thread's
  stack from cdb, gdb or lldb (the Linux jobs install gdb; cdb reads only
  local symbols);
  `native.request_worker.watchdog` passes only when that report comes with
  the stacks; the test is resumed (SIGCONT) however the debugger ends,
  until nothing traces it, since a stop from lldb's attach could outlast
  the debugger; a debugger that overruns is killed with its process group
  and, on macOS, lldb's `debugserver`; the package candidates leave that
  check out; and the build and test jobs have time limits, after the check
  ran on past CTest's timeout on the macOS arm64 candidate. Its waits are
  timed by the clock. The package consumer tests
  count two CPUs each in CTest (`PROCESSORS 2`). A failed test job lists its
  failures with the run attempt in its summary, its evidence artifact's
  name carries the attempt, and a job that passes on a re-run says "Passed
  on retry" with a link to the earlier attempt. `au.adapter` sets
  `CONVOLVER_LOG` once instead of per case, which raced with the Latency
  worker's read of it (ASan). `au.editor` reads the report
  after a held load until it says Playing, as the Latency worker the restore
  wakes may hold the lock a moment. The cause of the one Windows `request_worker`
  timeout is still open (CI-24). See
  [intermittent failures](docs/develop/ci.md#intermittent-failures).
  Tests and CI only: no change to the plug-ins, the CLI or the sound.
- Continuous integration (CI-23): `vst3.fft_symbols` now runs on Windows
  instead of always skipping, finding `dumpbin` through `vswhere` when it
  is not on PATH.

## [0.7.1] - 2026-11-01

### Changed

- Clearer failure messages everywhere (DIAG-1, from jrp's choices on
  31 October 2026). The CLI names the file, time, frame and channel of an
  invalid input sample (not a number, or infinite) and says to export the file
  again; an overflow names its time, frame and channel and says to lower
  `--gain-db` or use `no-clip`; and after any failure once the output is open
  it says the output is incomplete. Damaged, truncated or unrecognised sound
  files, incomplete RAW frames and binary files given as a filter now say what
  to do, in all three tools and in the Audio Unit. `convolver-preset` starts
  its messages with its name, names a file that is not a VST3 preset, points
  to the CLI for filters over 8 channels, describes a list that matches
  nothing in terms of the options given, and accepts options after the file
  names, `--help` included (an option written there without a value used to
  be taken as an output name). The VST3 plug-in logs a sample rate, block size, sample type
  or (once per instance) channel layout it refuses, LV2 logs why it refused
  to start, and all three formats log a failed save. Each message has a test.
  The CLI still replaces an existing output, now documented as deliberate.

## [0.7.0] - 2026-11-01

### Changed

- The version is now 0.7.0, a deliberate minor step at a milestone: the
  Audio Unit's window (AU-6) and the pre-preview fixes (PLUG-12, ROBUST-3)
  are in (jrp, 31 October 2026). The first preview is cut from the 0.7
  series. CMake consumers now request `find_package(Convolver 0.7)`; the
  package keeps its same-minor compatibility policy, so a consumer asking for
  0.6 no longer finds it. The LV2 plug-in now reports minor version 7,
  which LV2 treats as a development version until jrp decides the mapping
  (LV2-5). Nothing else changes: the library, plug-ins and their saved state
  are as in 0.6.10.

## [0.6.10] - 2026-10-31

The 0.6 series, from 0.6.0 (25 October 2026) to 0.6.10; its patch versions
have no entries of their own.

### Added

- Audio Unit: a small window of its own (AU-6, first version), so a user can
  see why the plug-in is silent or refused a preset without finding the log.
  It shows the status, what plays, why and what to change in full (a stereo
  preset on a mono track now also says to use a stereo track, as the log's
  start line does), the host,
  filter, settings and software details, and has Copy diagnostics (the report
  and this instance's recent log lines, as text) and Show log (the log file
  in the Finder), with Gain and Mix sliders, because hosts such as
  GarageBand show it instead of their generic controls. **Choose Filter…**
  (or dropping a file on the window) loads a `.cfg`, configuration list or
  sound file directly, as the old Convolver did, read as `convolver-preset`
  reads it, so the project then holds the same state a preset would, and
  the chosen file becomes the current preset, named after it, so hosts can
  mark the project changed. The
  Audio Unit reads sound files with macOS's own AudioToolbox, so the
  component still links nothing beyond macOS (jrp, 30 October 2026);
  `native.audio_toolbox` checks that it reads every format the tests write
  to the same samples as libsndfile. A build with
  `-DCONVOLVER_AU_FILE_READER=LIBSNDFILE` reads them with libsndfile instead,
  as a fallback; the window's Software detail names the reader. A refused
  file's short status names its own channels or rate (jrp's GarageBand run
  showed "the filter has 0 in, 0 out"); for a configuration list, whose
  entries differ, it names the host's channels or rate instead. Plug-ins
  explain a file that does not fit in terms of the host's settings and
  loading a file in Convolver, not command-line options (Audio Unit and LV2). While the host restores a filter on
  another thread the window shows the last report rather than waiting. No
  sound changes.
- Library (internal to the adapters): the editor report (PLUG-9) in
  `portable/host_report.hpp`, built from the Status line and the log's
  wording, and `playing_words()`, the part of the log's start line that says
  what plays, which the report shares; and `portable/filter_file.hpp`
  (PLUG-9), the one step from a filter file to plug-in state, now shared by
  `convolver-preset`, the LV2 plug-in and the Audio Unit. The `.cfg` loader
  moved into a private `convolver_configuration` library with no sound-file
  library of its own (`portable/sound_files.hpp`): `Convolver::io` gives it
  libsndfile, and the public `load_configuration()` reads as before.
  Installed packages gain `libconvolver_configuration.a`, which
  `Convolver::io` links.

### Changed

- The version is now 0.6.0, a deliberate minor step for the library changes
  below (jrp, 25 October 2026: old interfaces are not kept while the API
  settles). CMake consumers now request `find_package(Convolver 0.6)`; the
  package keeps its same-minor compatibility policy, so a consumer asking for
  0.5 no longer finds it.
- Library: `HostFaultReport` is again a plain struct of `current`, `earlier`
  and `held`. The 0.5.5 bridge to 0.5.0, where `HostFilter::observe()`
  returned `HostFaults`, is gone: read `current` and `earlier` instead.
- Library: `host_status()` takes the instance's `HostSettings` after
  `log_written`; without them it describes the default Gain and Mix.
- The log and the plug-in window give Gain and Mix to one decimal ("gain
  -76 dB, mix 56.1% wet"), not as the host's slider set them ("-75.967 dB",
  "56.1413%"); a value too small for one decimal keeps two significant
  digits, and a value near the end of its range keeps the decimals that
  show it is not the end ("99.96% wet", not "100% wet"). The window's
  sliders show the same text.
- Audio Unit: a failure identical to the line just logged is not logged
  again under a new request number (GarageBand restored one preset five
  times in a second on a mono track); accepted loads are always logged.
- Library (PLUG-12, ROBUST-3): new `encoded_host_state_size()`,
  `host_state_size_error()`, `HostFailureKind::too_large` and
  `HostProcessor::silence()`. `encode_host_state()` refuses an oversized state
  before allocating it and reserves the exact size otherwise.
- Continuous integration (CI-9): the Linux VST3 jobs and the Audio Unit
  sanitizer job build only what their tests run (the new
  `convolver_vst3_suite` and `convolver_au_suite` targets), the long tests
  carry a CTest `COST` so they start first, and `scripts/clang_tidy.py`
  analyses the portable files side by side. No test was dropped; on 25 October
  2026 the Linux VST3 jobs went from 76 s and 67 s to 39 s and 52 s and
  clang-tidy from 70 s to 49 s. See
  [build targets and test order](docs/develop/ci.md#build-targets-and-test-order).
- Continuous integration (CI-10): the Linux release candidate is built from
  the corresponding-source archive with networking disabled and CMake's
  default generator (Unix Makefiles), replacing the second, offline build of
  the same archive; the macOS candidates still use Ninja. Candidate builds
  also set `FETCHCONTENT_FULLY_DISCONNECTED`. See
  [candidate checks](docs/develop/testing.md#plug-in-candidate-checks).
- Continuous integration (CI-11): the native macOS job keeps its FFT
  backends in one job instead of splitting them, since the macOS runner limit
  would make the release candidates wait longer. See
  [CI triggers](docs/develop/ci.md#ci-triggers).
- Continuous integration (CI-14): builds and tests use every CPU of the
  runner (4 on the Linux and Windows runners, which ran 2 at a time before),
  through the new `use-every-cpu` action; the release scripts use the
  machine's CPU count. No test was dropped. On 27 October 2026 the macOS
  Accelerate and Ooura builds took 65 to 82 seconds instead of about 120;
  whole workflows vary too much from run to run to show a firm gain. See
  [build targets and test order](docs/develop/ci.md#build-targets-and-test-order).
- Continuous integration (CI-12): the four 60-second fuzz campaigns run two at
  a time, one per core of the Linux runner, so the step takes about 2 minutes
  instead of 4 and each campaign keeps about its usual number of executions.
  See [fuzz smoke tests](docs/develop/testing.md#fuzz-smoke-tests-and-longer-campaigns).
- Continuous integration (CI-13): a pull request that changes only one plug-in
  format's adapter and tests (`plugins/au/` and `tests/au/`, for example), or
  only one workflow file, runs Lint and that format's workflows and skips the
  others; VST3 changes also run the candidates. Pushes to `main` still run
  everything. See
  [pull requests for one plug-in format](docs/develop/ci.md#pull-requests-for-one-plug-in-format).
- Continuous integration (CI-15): the fuzz workflow's scheduler moved from the
  workflow into `scripts/fuzz_campaigns.sh`, and `tests/fuzz/scheduler_tests.py`
  (in pre-commit) runs it with stand-in fuzzers to check that a failing
  campaign, one that leaves no exit status, or a missing fuzzer fails the step,
  and that no more campaigns run at once than the limit. A status file left by
  an earlier local run can no longer stand in for a campaign that recorded
  none. From the external review of PR #86. See
  [fuzz smoke tests](docs/develop/testing.md#fuzz-smoke-tests-and-longer-campaigns).
- Release scripts (CI-16): `candidate.py`, `build_dependencies.py` and
  `tests/release/source_build.py` take `--jobs N`, which limits their builds
  and tests to N jobs at once for a machine with less memory; without it they
  still use every CPU. From the external review of PR #86. See
  [preview recipe](docs/develop/build.md#preview-recipe).
- Python tools (CI-17): removed 11 unused imports from the release scripts
  (`build_sources.py`, `candidate.py`, `symbols.py`, `verify_artifact.py`) and
  four test scripts, found by a Skylos scan on 29 October 2026 and confirmed
  with ruff. No behaviour changes. See
  [Python formatting and lint](CONTRIBUTING.md#python-formatting-and-lint).
- Python tools (CI-18): pre-commit, and so lint CI, now formats the maintained
  Python scripts and tests with the latest stable ruff (120 columns, single
  quotes) and lints them with every stable ruff rule except a short, explained
  list in `ruff.toml`. All 77 files were reformatted once, in a layout-only
  commit that `.git-blame-ignore-revs` lets `git blame` skip; the code then
  changed to meet the rules: f-strings instead of `%` formatting, explicit
  `check=False` on `subprocess.run`, keyword-only boolean options in the
  release and version scripts (`fetch=`, `push=`, `production=` and others), `Path.open`,
  comprehensions, sorted imports, and executable scripts that have a `#!`
  line. Like the Clang tools, ruff is not pinned, so a new release can turn
  Lint red. No behaviour changes. See
  [Python formatting and lint](CONTRIBUTING.md#python-formatting-and-lint).
- Build (FFT-3): on macOS the default FFT backend (`AUTO`) is now Apple's
  Accelerate for every build, the command-line tools and libraries included,
  as it already was for the plug-ins ([decision](docs/project/decisions.md#releases)). A Mac build
  therefore needs no FFTW installed. FFTW remains available with
  `-DCONVOLVER_FFT_BACKEND=FFTW`, and is needed for `--tune-fft`, FFTW wisdom
  and measured plans, which Accelerate builds reject. Linux and Windows are
  unchanged. Output differs from an FFTW build by float rounding only: at
  most 8.3e-7 of full scale in the recorded comparisons (about -122 dBFS),
  with no audible effect. The tools keep
  libsndfile for sound files on every platform. The native macOS CI job now
  builds FFTW explicitly and checks that the default build chooses
  Accelerate without FFTW. See
  [which libraries each build uses](docs/develop/build.md#which-libraries-each-build-uses).
- Continuous integration (CI-19): the Apple silicon (`macos-arm64`) release
  candidate is built on GitHub's `macos-15` runner instead of `macos-14`.
  GitHub retires the macOS 14 image on 2 November 2026; on 30 October its
  scheduled brownouts cancelled the candidate job before it ran
  ([runner-images#13518](https://github.com/actions/runner-images/issues/13518)),
  so pull requests showed the candidate workflow as cancelled. The package is
  still built for macOS 14 (`CMAKE_OSX_DEPLOYMENT_TARGET=14.0`) and the
  proposed minimum system is unchanged, but no CI job now runs a candidate on
  macOS 14 itself. See
  [candidate checks](docs/develop/testing.md#plug-in-candidate-checks).
- Audio Unit source (AU-8): `plugins/au/effect.cpp` is split by
  responsibility into `effect.cpp` (initialization, cleanup, stream formats,
  rendering, latency and tail), `effect_state.cpp` (preset checks, saved
  parameters, save and restore, a chosen file, installing or refusing a
  filter) and `effect_properties.cpp` (parameters, properties, the window's
  report, notifications and logging), still one `Effect` class (jrp's review,
  30 October 2026). The repeated "a failed first load plays silence" step
  and the refusals' logging are now one function each, and Core Foundation
  values are released by `cf_owned` (`plugins/au/core_foundation.hpp`)
  rather than by hand. No behaviour changes, except that the preset checks
  no longer create a string per key, which could crash if memory ran out.
  `au.adapter` now also checks that a state refused before it reaches the
  filter is logged.
- macOS plug-in source (AU-9): small simplifications with no change in
  behaviour. The AudioToolbox reader checks for a regular file in one place,
  the window builds its detail styles once, and the Audio Unit's property
  calls hand other scopes to `AUBase` first instead of testing the scope on
  every branch.

### Fixed

- Audio Unit (AU-9): the Status parameter's value names are refused,
  rather than crashing the host, if memory runs out while they are made.
- Plug-ins (PLUG-12): a filter too large for the saved state is refused when
  it is loaded, instead of loading and then failing every save. A `.cfg` may
  hold 64 Mi samples, but plug-in state holds at most 64 MiB (just under
  16,777,216 samples, all paths together), so a 16,777,216-sample WAV loaded
  in the Audio Unit and then its `ClassInfo` could not be saved (`-10851`);
  LV2's filter files had the same gap. `HostFilter::load` now checks the
  encoded size before installing anything, so the previous filter, or the
  silence of a failed first load, keeps playing and saving, and the failure
  (new kind `HostFailureKind::too_large`) explains the limit and what to
  change. `convolver-preset` refuses to write such a preset with the same
  explanation. Filters within the limit sound and save as before. Found in
  jrp's review of `6920a45`.
- Plug-ins (ROBUST-3): when an active instance's first load failed, VST3, the
  Audio Unit and LV2 built a silent filter to replace the unfiltered input; if
  memory ran out at that moment, the input kept playing while the status said
  the load had failed. They now call the new `HostProcessor::silence()`,
  which neither allocates nor fails, and the audio thread mutes at its next
  callback. Before any audio has played the output is silent from the first
  sample (the 64-sample ramp of `mute()` used to let the start of the input
  through there; LV2's run() refusing a first file met this); while audio
  plays it ramps to silence over 64 samples, as before. Otherwise the sound
  is unchanged. VST3's `setState` also no longer lets an out-of-memory
  exception escape while writing the log line. Found in jrp's review of
  `6920a45`; the lifecycle sequence `state-malformed-starved` reproduces it.
- Plug-ins: Status and the log's `Started at` line now say what Gain and Mix
  let through when no filter is heard. With no filter at Gain −20 dB the
  Audio Unit's Status said "audio passes unchanged" while the input played
  20 dB lower; it now says `No filter: audio passes at -20.0 dB (Gain and
  Mix)`. After a refused first load at Mix 50% it said "Silent" while the dry
  half played; it now says `Load failed, only the dry signal plays: ...`, and
  the start line says the dry signal still plays and at what level. A filter
  playing at Mix 0% adds `Mix 0%: only the dry signal plays`. The sound is
  unchanged. Found in jrp's review of 0.5.5.
- Builds: `CONVOLVER_SANITIZERS=ON` now compiles the Audio Unit adapter,
  AudioUnitSDK and their tests with ASan and UBSan, as it does the core;
  before, they were only linked with the sanitizer runtimes, so the adapter's
  parameter-state parser ran uninstrumented. The VST3 adapter's tests are
  instrumented too, and a VST3 sanitizer build no longer runs the SDK tools
  that load the bundle (as with `CONVOLVER_VST3_RUNTIME_VALIDATION=OFF`),
  since they cannot load an instrumented one: such a build used to stop at
  `moduleinfotool`. Found in
  jrp's review of 0.5.5.

## [0.5.6] - 2026-10-25

### Added

- Example presets: `repeat`, half the input at once and a quarter of it a
  quarter of a second later, so the filter is easy to hear (the `echo`
  example's 5 ms tap only colours the tone). The package now has 18 examples.

## [0.5.5] - 2026-10-25

### Fixed

- Supporting-library downloads (CI-6): a cached archive is reused only while
  it has the checksum of its first download. Before, `--latest` recomputed the
  checksum of whatever was in the cache, so an archive changed there was
  recorded as trusted under the original upstream commit; it is now refused,
  with how to download it again. Replaying a lock file already checked its
  recorded checksum. Found in jrp's review of 0.5.2.
- Supporting libraries and tools (CI-6): pre-releases are ordered by stage
  (alpha, beta, then release candidate), so a newer `2.0.0-rc1` is tried
  instead of `2.0.0-beta3`, which used to rank above it. Found in jrp's review
  of 0.5.2.
- Library: `HostFilter::observe()` compiles again in code written for 0.5.0,
  where it returned `HostFaults`. Its `HostFaultReport` now derives from
  `HostFaults`, counting every fault the call returns (current plus earlier),
  and a constructor takes `current`, `earlier` and `held` in that order, so
  code written for 0.5.1 to 0.5.4 compiles too, braces included. Two uses
  still do not: a pointer to `observe` as a member function returning
  `HostFaults`, and designated initialisers of `HostFaultReport`. Found in
  jrp's review of 0.5.2.
- Plug-ins: after a rejected replacement, a fault in the audio was logged
  saying that the status shows Fault, while the status rightly kept showing
  Load failed. The log now says that Load failed shows instead. Found in
  jrp's review of 0.5.2.

## [0.5.4] - 2026-10-25

### Added

- Audio Unit: Gain (−100 to +24 dB) and Mix (0 to 100% wet) parameters,
  saved with the project. Their defaults (0 dB, 100%) sound exactly as
  before.

## [0.5.3] - 2026-10-25

### Changed

- CLI (IO-7): integer output below 20 significant bits (pcm8, pcm16, `--valid-bits`
  17 to 19) now gets triangular (TPDF) dither unless `--dither none` is given,
  so fades and quiet passages turn into steady hiss rather than distortion.
  This changes the bytes of such files. From 20 bits output is still plainly
  rounded, since plain rounding is already inaudible there. A note on stderr
  says when dither was added.
- CLI: Convolver now warns when dither or noise shaping is pointless (from 20
  bits) or when another choice keeps the noise at least 3 dB less audible at
  the output sample rate, and names that choice.

### Removed

- CLI: `--dither rectangular`, `--noise-shaping second-order` and
  `--noise-shaping sony-sbm`, which another choice always beats; naming them is
  an error that says why and what to use. The library's `Quantizer` keeps them.

## [0.5.2] - 2026-10-25

### Changed

- Builds use the newest release of every supporting library and tool instead
  of pinned versions (CI-6), so security and bug fixes arrive without a pin
  being moved: the VST3 SDK, `lv2`, AudioUnitSDK, FFTW, libsndfile, NSIS for
  the Windows installer (now 3.13, was 3.11), pluginval, `lv2lint` and the
  `lilv` packages. Each build records exactly what it used (version, commit
  and archive checksum) in its job summary, the source bundle's
  `source-manifest.json` and the package's `artifact-manifest.json` and
  `licenses/DEPENDENCIES.json`, and a recorded build can be repeated with
  `sources.py --lock`. The VST3 and Audio Unit plug-ins name their SDK in the
  Convolver log. The VST3, LV2, Audio Unit and candidate workflows also run
  every Monday, replacing the weekly Dependency updates check. Formal tests
  use full releases only: pluginval moves from 2.0.0-beta3 to 1.0.4, and the
  beta runs as an advisory check whose findings are warnings (the acceptance
  test, which needs pluginval 2, still runs on it). A new advisory LV2 job
  tests against the newest upstream lilv and its libraries. See
  [supporting libraries](docs/develop/build.md#supporting-libraries).

## [0.5.1] - 2026-10-25

### Changed

- Library: `HostFilter::observe()` returns a `HostFaultReport` (`current` and
  `earlier` faults) instead of `HostFaults`, and `HostFilter::load()` takes
  the `HostProcessor` that plays (optional), for the fixes below. Code that used the
  result as `HostFaults` no longer compiled.

### Fixed

- Plug-ins: after a filter loaded, a processing fault from before it (for
  example from the audio played while the new filter was being prepared) could
  turn the Status back to Fault at the next status check, though the new
  filter played cleanly. An accepted load now takes one snapshot of the fault
  counts for both the audio thread and the control side: earlier faults are
  still logged, saying that the status does not show them, but no longer
  shown or signalled. Found in jrp's review of
  0.4.43.
- Audio Unit and VST3: the audio thread could set Status to Fault while a
  load failure was showing, hiding Load failed until the next status check.
  Load failed now stays ahead of Fault on the audio thread too, as LV2's
  status port already did. Found in jrp's review of 0.4.43.
- VST3 and Audio Unit: when an empty instance's first load failed, faults
  counted while that filter was prepared were left out of the log. They are
  now explained like any other. Found in the independent review of the fixes
  above.
- The plug-in and troubleshooting guides said the VST3 cannot show why a load
  failed and that the speaker check's note cannot be shown. Both now point to
  the Status parameter and the Convolver log. Found in jrp's review of 0.4.43.

## [0.5.0] - 2026-10-24

The series the first preview comes from. It includes the changes tagged
automatically as 0.4.1 to 0.4.46.

### Added

- Cheaper startup, reset and filter replacement (PERF-5): until the input
  history has filled, the engine multiplies only the filter partitions that
  can meet audio, and a reset marks the history empty instead of clearing it.
  Output is bit-identical (for filters whose spectra are finite, which is
  every filter that can produce finite output). With 65,536-tap filters in a 6×6 matrix and
  64-frame host calls, the calls after a start, reset or replacement cost
  about half as much on average while the history refills, and a reset itself
  takes microseconds instead of a time that grew with the filter
  ([measurements](docs/develop/fft-backends.md#startup-reset-and-filter-loading)).
  Steady processing is unchanged.

- Faster filter loading (PERF-6): a configuration that names one file in
  several paths, such as a crossover with one multichannel IR file, opens and
  decodes the file once instead of once per path. Diagnostics and limits are
  unchanged.

- The VST3 marks an output channel silent in each call that leaves it all
  zero (VST3-10), so hosts that honour the flags can skip work after it. A
  filter's tail that is still sounding is never marked, however silent the
  input. Bypass keeps the convolution running, as before.

- Faster processing on x86-64 (PERF-4): the partition multiply-accumulate,
  which takes 85-99% of the time for room-correction filters, is also compiled
  for AVX2 with fused multiply-add (FMA) and used on CPUs that have both (most
  Intel and AMD CPUs since 2013-2015). Release binaries still run on any x86-64
  CPU. Measured about 1.3 (Clang) to 1.4 (GCC) times faster on average for
  32k-128k-tap stereo and 2→6 crossover filters at B = 256, 1.1-1.6 per
  workload, with the Ooura FFT the plug-ins use; FMA gives 3-6% of that ([measurements](docs/develop/fft-backends.md#compiler-flags-and-avx2-kernels)).
  **Numerical effect:** output on CPUs with AVX2+FMA differs from other CPUs by
  float rounding only: at most 7.5e-7 of the peak (-122.6 dBFS) on 64k-512k
  filters, so 24-bit renders may differ in their lowest bits, with no change in
  accuracy against the double-precision reference (owner's decision,
  24 October 2026). A new test, `native.kernel_divergence`, fails on anything
  larger. `-DCONVOLVER_AVX2_KERNELS=OFF` leaves the AVX2 kernels out.
  `convolver_benchmark` gained room-correction cases and reports which kernels
  ran.

- The VST3 and the Audio Unit say why they are silent or refused a preset
  (DIAG-1): a read-only **Status** parameter, which hosts can list with the
  plug-in's controls, shows one line such as "Silent: the filter is for 44100
  Hz, the host runs at 48000 Hz", and the new Convolver log
  (`~/Library/Logs/Convolver/Convolver.log`, `%LOCALAPPDATA%\Convolver\Convolver.log`
  or `~/.local/state/convolver/convolver.log`; `CONVOLVER_LOG` overrides)
  records every load, start and failure with the full explanation, ready to
  send with a report. See [status and the Convolver log](docs/use/plugin-status.md).

- The plug-ins report problems met while playing (DIAG-1, jrp's review of
  24 October 2026): output too large to represent (extreme input or filter
  gain), invalid input samples, and (Audio Unit) buffers that do not match
  the host's setup. The Status parameter (and LV2's status port) shows a new value,
  **Fault**, instead of "Filter loaded" or "No filter", and the log explains what happened,
  how often and what to change. The audio is silenced as before; nothing is
  logged from the audio thread. The Convolver log also names the process and
  numbers each load and refusal, its first line in each process says what ran
  (version, FFT library, CPU kernels), and when the file cannot be written
  the Status text says so and the lines go to standard error.
  `convolver --version` and the JSON inspection report (`cpu_kernels`) name
  the CPU kernels.

- More output formats (IO-3): `--output-format` takes `CONTAINER-TYPE`, with
  `wav`, `rf64`, `w64`, `aiff`, `caf`, `flac` and `raw` containers and `pcm8`,
  `pcm16`, `pcm24`, `pcm32`, `float` and `double` samples (FLAC holds 8 to 24
  bits; raw has no 8-bit type). RF64, W64, CAF, FLAC and raw have no 4 GiB
  limit. The existing names, such as `wav-pcm24` and `raw-float`, are
  unchanged. In the library, `AudioWriter` also takes an `OutputEncoding`.
  FLAC needs a libsndfile built with FLAC. The preview packages stay without
  one (IO-6, decided): `--version` says whether it is available,
  `available(Container)` tells the library, and without it a `flac-` format is
  refused before any file exists; opening a FLAC or Ogg input or IR says the
  codec is missing and how to convert or rebuild. The command-line guide's
  **FLAC and Ogg** section describes both workarounds.
- Raw sample types (IO-4): `--raw-format` reads `--raw-input` streams as
  `s16`, `s24`, `s32`, `f32` or `f64`, little- or big-endian (`AudioReader`'s
  new `RawEncoding` argument), and `raw-pcm16`, `raw-pcm24`, `raw-pcm32` and
  `raw-double` write them.
- Raw filters (IO-4): a configuration's filter ending in `.pcm` or `.raw`, and
  not starting with a sound-file header, is read as mono at the configuration's
  sample rate, as little-endian float32 (`f32le`) by default, the type DRC and
  BruteFIR write. Rendering prints which type each raw filter was read as, and
  `--inspect` shows it (`raw_format` in JSON). `--raw-filter-format` (render
  and inspect) chooses another type with the `--raw-format` names; in the
  library, `ConfigurationSelection::raw_filter_encoding` and
  `InspectionOptions::raw_filter_encoding`, with `parse_raw_encoding()` and
  `raw_encoding_name()`. `--profile portable-paths` warns that other `.cfg`
  readers expect sound files (`raw-filter`).
- An LV2 plug-in for Linux (LV2-1), built with `-DCONVOLVER_BUILD_LV2=ON`: one
  bundle, `convolver.lv2`, with a plug-in for each fixed layout (1→1, 2→2, 1→2,
  2→4, 2→6, 2→8, 6→6 and 8→8). Filters load from presets written by
  `convolver-preset` and from saved sessions; bypass, 256-frame latency
  reporting and a status port; rejected loads are explained in the host's log.
  See [how the plug-ins behave](docs/use/plugins.md).
- LV2 filter files (LV2-2): a **Filter** parameter that hosts such as Ardour
  and Jalv show as a file chooser, loaded on the host's worker thread with a
  Loading status while it is prepared; rapid choices load only the newest,
  and an overtaken load is never heard. Sessions save the file's path
  (mapped with `state:mapPath`) beside the embedded filter, and restoring
  falls back on the file when the embedded copy cannot be used; a path alone
  restores too, as PipeWire's `filter-chain` `config` passes it. The plug-in
  now links libsndfile. For adapters, `HostProcessor::prepare()` and
  `publish()` split `replace()` in two, and `SupersededRequest` abandons an
  overtaken request.
- `HostProcessor::mute()`, an audio-thread call: the current filter ramps to
  silence over 64 samples until the next published filter fades in. The LV2
  adapter uses it when `run()` refuses a first filter file.
  `HostProcessor::publications()` and `mute(through)` let an adapter mute
  only what was published before it checked its own state.
- Lifecycle sequence tests (PLUG-7): `native.host_lifecycle`,
  `vst3.lifecycle`, `lv2.lifecycle` and `au.lifecycle` run every short
  sequence of host operations, and long seeded ones, against a reference
  model of the shared adapter contract, checking the saved filter, the failure
  record, what is audible and that audio-thread calls neither allocate nor
  lock ([testing](docs/develop/plugin-testing.md#lifecycle-sequences-plug-7)).
- An Audio Unit (AUv2 effect) adapter for macOS, `Convolver.component`
  (AU-1, AU-2): build with `-DCONVOLVER_BUILD_AU=ON` and the pinned
  AudioUnitSDK, then load `.aupreset` files from `convolver-preset` through the
  host's preset menu. 1 to 8 channels per side (counts may differ), latency and
  tail reported in seconds, bypass with the same 64-sample ramp and delayed dry
  signal as VST3 (left to the host to save, as is usual for Audio Units), and
  the shared rules for presets that do not fit. The component is distributed
  under GPL-3.0-or-later because it includes
  AudioUnitSDK (Apache-2.0). See the [AU guide](docs/use/plugins.md). Not yet tested in
  named hosts.
- `HostFilter`, `HostLayout` and `unfiltered_configuration` in
  `convolver/host.hpp`: the control side of the shared plug-in adapter
  contract (which filter a load replaces, what is saved and what plays), for
  every format adapter to reuse. `HostState::failed` marks a saved failed
  first load (encoded as host state version 2). `HostProcessor::replace` now installs a filter
  directly, without warm-up or crossfade, when no audio has been processed
  since construction or `reset()`.
- `HostFailure` and `HostFilter::failure()` (PLUG-8): every failed load, and
  every reason a plug-in plays silence, is kept as a value (what failed, the
  request it belongs to, whether a working filter still plays, and the
  explanation), not just a string. The VST3, LV2 and AU adapters record it
  on every failure path, including activation failures VST3 used to drop.
  Where it is shown is DIAG-1's decision. `decode_host_state` throws
  `NewerHostState` for state from a newer Convolver, and the message says to
  update Convolver rather than calling the state damaged.
- `speaker_notice` and `HostFilter::notice()` (VST3-1) compare the speakers a
  filter's outputs are labelled for (the `.cfg` channel mask) with the host's
  output speakers, now carried in `HostLayout`, and explain which outputs
  land on which speakers. Advice only: nothing is rejected, and channels stay
  routed by bus index. The VST3 adapter passes its speaker arrangements to it;
  it has no way to show the notice yet.
- `convolver-equalizer-apo` (HOST-4) exports an IR, `.cfg` or configuration
  list as an [Equalizer APO](docs/use/equalizer-apo.md) configuration, so Windows
  can apply the filter to everything a device plays. The device's sample rate
  and channel count choose the list entry (on a device with more channels,
  the largest entry that fits); a device that no entry fits, and device
  channels a filter does not use, are silenced rather than played unfiltered. Checked against a model of Equalizer APO and, on Windows CI, in
  Equalizer APO 1.4.2's own filter code through its `Benchmark.exe`.

- `convolver-preset` (PLUG-3) makes self-contained presets for VST3
  (`.vstpreset`), Audio Units (`.aupreset`) and LV2 (`NAME.preset.lv2`
  bundles) from one IR, `.cfg` or configuration list, several formats in one
  run, and converts an existing `.vstpreset` to the other formats. All carry the
  same encoded filter. It needs no plug-in SDK, so AU and LV2 builds can ship
  it. `convolver-vst3-preset` is now the same tool under its old name, with the
  same arguments and byte-identical output. See [plug-in presets](docs/use/presets.md).

- Pinned plug-in format dependencies (PLUG-6): AudioUnitSDK 1.4.0 and the
  `lv2` 1.18.10 headers by commit and checksum in the release policy, and the
  test tools `lilv` 0.24.22 and `lv2lint` 0.16.2 in new LV2 and Audio Unit CI
  workflows. A weekly Dependency updates workflow reports newer upstream
  releases of every pin and keeps one tracking issue current. See
  [pinned format dependencies](https://github.com/jrp2014/convolver/blob/v0.5.0/docs/develop/build.md#pinned-format-dependencies)
  (0.5.2 replaced the pins, see above).

- First-use examples (DOC-1) in `examples/first-use/`: a mono IR, a stereo
  configuration and a stereo-to-six-channel crossover, each with an input and
  the expected output. CI runs the documented commands as written and checks
  the results.
- A shared test harness for plug-in adapters (PLUG-2): every format is checked
  against a direct double-precision convolution and the CLI's renders of the
  same examples, with the lifecycle cases of the shared adapter contract. The
  VST3 adapter runs it as `vst3.harness`.
- One registry of permanent plug-in identities and channel layouts,
  `plugins/identities.json` (PLUG-4): VST3 class IDs, AU codes `aufx`/`Conv`/`CONV`,
  LV2 URIs and fixed layouts, macOS bundle and installer identifiers, Windows
  installer keys and the speaker meaning of each WAV channel-mask bit in VST3, AU
  and LV2. The build generates `convolver_identities.hpp` from it, and new tests
  (`identities`, `vst3.identities`) stop identities from changing or being copied
  elsewhere. See [plug-in identities](docs/develop/plugin-identities.md); modified
  builds should change the product identities it lists.
- VST3 CI loads the plug-in in an independent host as well as Steinberg's SDK:
  [pluginval](https://github.com/Tracktion/pluginval) at strictness 10 on
  Linux, macOS (with real-time-safety checks) and Windows, plus acceptance
  renders that load real filters through the host and match a direct
  convolution. Optional locally via `-DCONVOLVER_PLUGINVAL`.
- The SDK validator also runs in extensive mode (`vst3.validator.extensive`).
- Unsigned VST3 preview distributions: pinned dependencies and corresponding
  source, relocatable archives with synthetic presets, unsigned installer
  templates, and a read-only candidate workflow on Windows, Linux and both macOS
  architectures (`-DCONVOLVER_PACKAGE_PLUGINS=ON`, preset `release-vst3`).
  Production qualification (signing, clean machines, named hosts) remains open.
- macOS VST3 bundles are re-sealed with an ad-hoc signature after the SDK adds
  `moduleinfo.json`, and `vst3.signature` verifies the seal.

- `sound_file_header()` in `convolver/io.hpp`: whether a file's content is a
  sound file (libsndfile recognises it, or it starts with a container marker),
  opening regular files only.

### Changed

- The version is now 0.5.0. CMake consumers now request
  `find_package(Convolver 0.5)`; the package keeps its same-minor
  compatibility policy, so a consumer asking for 0.4 no longer finds it.

- Host testing names jrp's first hosts on macOS: REAPER and Audacity for the
  VST3 plug-in and GarageBand for the Audio Unit, each with a step-by-step
  [smoke test](docs/develop/host-testing.md#smoke-test-in-each-first-host)
  (HOST-1, AU-4); they replace REAPER and Carla. The
  [presets guide](docs/use/presets.md#load-it-in-a-host) now says where
  Audacity 4 finds `.vstpreset` files, since its preset menu cannot import
  them.
- Documentation for contributors and coding agents moved into `docs/develop/`
  (DOC-4, first step): one [build page](docs/develop/build.md) for every build,
  the [plug-in adapter contract](docs/develop/plugin-contract.md) taken out of
  the plug-in formats plan, and writing rules for each reader and kind of page.
  The `todo-item` and `review-change` skills now only point to the workflow
  guide, which holds the full procedures. The
  [index](docs/README.md#moved-pages) lists the old and new paths.
- User documentation moved into `docs/use/` (DOC-4, second step), written for
  people applying filters: a [start page](docs/use/README.md), two tutorials
  ([first filter](docs/use/first-filter.md), whose commands the
  `examples.first_use` test now runs, and
  [first sound in a host](docs/use/first-sound-in-a-host.md)), one
  [install page](docs/use/install.md) and one
  [plug-in page](docs/use/plugins.md) for VST3, AU and LV2,
  [troubleshooting](docs/use/troubleshooting.md) and [limits](docs/use/limits.md).
  The CLI guide is now the [command-line reference](docs/use/command-line.md);
  its engine API and limits moved to the [library guide](docs/develop/library.md),
  and test evidence from every user page to [testing](docs/develop/testing.md).
  Preview packages ship all of `docs/use/` instead of `docs/plugins/` and two
  copied guides. The tools' messages point at the new paths.
- Status, direction and decisions moved into `docs/project/` (DOC-4, third
  step). One [status page](docs/project/status.md) replaces `REVIEW.md`,
  release readiness and the modernization page; the dependency choices are in
  the [implementation map](docs/develop/architecture.md#dependency-choices). A
  new [decisions log](docs/project/decisions.md) lists jrp's decisions with the
  page that explains each. Releasing is a [developer guide](docs/develop/releasing.md),
  and the 18 October release record and the old review are archived. History,
  the convolverPipe page and open plans are in `docs/project/`.
- Shorter front pages (DOC-4, last step): the [README](README.md) is a start
  page with one example, `AGENTS.md` links to the guides instead of repeating
  them, and [TODO](TODO.md) holds open work, with finished items reduced to one
  line each under "Done". `check_repository.py` now requires every maintained
  page to sit in a reader folder, and fails when a page whose paths it checks
  is missing.
- Preview packages (PLUG-5) ship `convolver-preset` and
  `convolver-equalizer-apo` in `bin/`, with the presets and Equalizer APO
  guides in `docs/`, instead of `convolver-vst3-preset` (still built from
  source, for existing scripts). The example presets are made with
  `convolver-preset` (byte-identical). Release checks run both tools from a
  relocated package.
- The VST3 plug-in follows the shared adapter contract (VST3-7). With no preset
  loaded and different input and output counts (for example a 2→6 crossover)
  it plays silence instead of passing input *c* to output *c*. Once the plug-in has
  been activated, a preset at the wrong sample rate or channel counts is
  rejected while it is inactive too, keeping the last valid one; if none was loaded, it plays
  silence. A project restored at the wrong rate or layout now activates and
  plays silence, keeping its filter, instead of failing to activate. A preset
  loaded after activation but before any audio plays from the first sample
  without a crossfade. Saving after a failed first load records the failure,
  so reopening stays silent: host state version 2, used only for that state
  (other states are still written as version 1). The shared decisions are in
  the host layer (`HostFilter`), for LV2 and AU to reuse.
- Bypass with unequal input and output counts (for example a stereo-to-six
  crossover) now ramps every output to silence instead of passing input *c* to
  output *c*, so bypassing a crossover never sends full-range audio to a driver.
  Filters with equal counts bypass as before.
- The macOS VST3 bundle identifier is now `io.github.jrp2014.convolver.vst3` and the installer package
  identifiers are `io.github.jrp2014.convolver.pkg.vst3` and `.pkg.tools` (they were
  `org.convolver.*`, a domain the project does not control). No release used
  the old identifiers.
- The preserved 2005–2006 Windows source moved from `convolver/` to
  `historical/`, so the top-level folder named after the project is no longer
  the old code. Open plans moved from `docs/superpowers/` to `docs/plans/`.
  Nothing in the portable build, its targets or installed files changed.
- Plug-in builds (PLUG-1) no longer use FFTW by default. `CONVOLVER_FFT_BACKEND` now
  defaults to `AUTO`: FFTW for ordinary builds, and the built-in Ooura FFT
  (Accelerate on macOS) when `CONVOLVER_BUILD_VST3` is ON, because another
  plug-in or the host may use the same FFTW and its planner is not thread-safe.
  `-DCONVOLVER_FFT_BACKEND=FFTW` still selects FFTW (CMake warns in a plug-in
  build). A new `vst3.fft_symbols` test checks the plug-in binary, and the
  release candidates for Linux and Windows use Ooura. Output differs from FFTW
  builds only by floating-point rounding (worst error against the double oracle
  2.6e-7 with Ooura on Linux x86-64).
- `convolver --help` describes `--gain-db no-clip` as the filter's worst-case
  peak bound rather than a gain that can never clip, matching the CLI reference:
  it assumes input within full scale and leaves no dither or shaping headroom.
- When no filter matches the input (for example a mono IR given for stereo
  audio, a configuration for another sample rate, or a list with no matching
  entry), the CLI, inspection and the VST3 preset tool now say what each
  candidate offers, what differs and what to change. For a mono IR used with
  multichannel input the message includes a ready-to-save configuration that
  applies the IR to every channel. Missing IRs, out-of-range IR or route
  channels, IR sample-rate mismatches and `-` without RAW options also get
  fuller explanations.
- Documentation (DOC-0): the entry pages, status pages and guides were
  checked against 0.4.0's source and reorganised: a task-based index, one
  configuration reference, all three FFT backends described, and offline
  checks of local links in pre-commit
  ([review](docs/archive/reviews/2026-10-20-documentation-review.md)).
- Plans (DOC-3): the findings of the 21 October review of the adapter plans
  were resolved in the plans, and one in the maintained guide, before the
  plans were used as designs
  ([review](docs/review-2026-10/ooura-and-roadmap-2026-10-21.md#documentation-findings)).
- Ooura FFT (FFT-1): the built-in copy was compared with the author's
  newest release (28 December 2006); its transform code matches that
  release apart from the recorded local adaptations, and the archives'
  checksums are recorded
  ([provenance](portable/third_party/ooura/README.md#upstream-comparison-21-october-2026)).
- CI (CI-1): pull requests that change only documentation run Lint, and the
  workflows that build or package skip their other jobs
  ([documentation-only pull requests](docs/develop/ci.md#documentation-only-pull-requests)).
- CI (CI-2): shorter runs without losing coverage: the LV2 sanitizer stages
  run as parallel jobs building only their targets, each package consumer is
  its own CTest entry, the offline rebuild runs in parallel, ccache is used on
  Linux and macOS, and each kind of test runs only where it can change
  ([which configurations run which tests](docs/develop/ci.md#which-configurations-run-which-tests)).
- Formatting and analysis (CI-3) use the latest stable packaged Clang tools in
  CI and cloud sessions
  ([formatting and analysis](CONTRIBUTING.md#formatting-and-analysis)).
- Tests (CI-4): `native.engine` reports its worst error relative to the
  output peak for each group of cases and kernel set, and where the largest
  absolute error came from, so a louder new test no longer looks like a loss
  of accuracy
  ([native tests](docs/develop/testing.md#native-production-tests)).
- CI (CI-5): no actions on a deprecated Node.js: an inline step sets up the
  MSVC developer environment in place of `ilammy/msvc-dev-cmd`, and
  `ccache-action` uses its newest exact release
  ([GitHub Actions versions](CONTRIBUTING.md#lint-checks)).

### Fixed

- Out of memory while creating the integer-sample quantizer (ROBUST-4: every
  PCM output of the CLI) ended the program instead of reporting the error, because
  `Quantizer::reset()`, which cannot throw, allocated. The constructor now
  allocates everything. Found in jrp's review of 0.4.43.
- `--gain-db auto` (ROBUST-4) reported 0 dB for a filter whose coefficients are so large
  that convolving full-scale noise overflows single precision, because the
  peak search ignored the resulting NaN. `estimate_attenuation` now refuses
  such a filter with an explanation (`std::overflow_error`). Found in jrp's
  review of 0.4.43.
- Release candidates checked only the names of the kept debugging symbols, so
  an empty `.debug` file or a `.dSYM` holding only `Info.plist` passed. Each
  symbol file must now hold debugging information and match its packaged
  binary by GNU build ID, Mach-O UUID or PDB signature and age. Found in jrp's
  review of 0.4.43.
- A filter named `.pcm` or `.raw` that is a sound file with a header (Sun/NeXT
  AU, for example) was read as raw samples, header included, because only some
  headers were recognised. Now such a filter is read through its header when
  libsndfile recognises its content or it starts like a WAV, RF64, BW64, AIFF,
  CAF, AU, FLAC or Ogg file, and a header that cannot be read is an error that
  says so, not raw samples. Found in jrp's review of 0.4.37.
- `--inspect --syntax-only --profile portable-paths` opened `.pcm` and `.raw`
  filters to look for a header, so a named pipe with such a name blocked it.
  Syntax-only inspection now opens no filter file; its `raw-filter` warning
  goes by the name and says it did not check. Found in jrp's review of 0.4.37.
- LV2: after an empty state (or an empty state map) was restored while the
  plug-in was running, a filter file that `run()` refused in the same cycle (no
  worker, or a full worker queue) let the unfiltered input play until the
  next save or other control call, though the status said "load failed".
  `HostProcessor::mute()` now also silences a filter published before it that
  the audio thread had not yet picked up; only a filter published after it
  ends the silence. Found by the PLUG-7 lifecycle sequences.
- VST3 and AU: a filter state restored while inactive could be kept although
  `setState` or `RestoreState` reported a failure, when memory ran out while
  working out its tail after the load. The tail is now worked out first, so
  the request is rejected whole. Found by the PLUG-7 lifecycle sequences.
- VST3 (VST3-8, from the [VST3 API audit](docs/review-2026-10/vst3-api-audit-2026-10-23.md)):
  the reported tail now includes the 256-sample latency, so a host that stops
  or suspends the plug-in after its tail no longer cuts the last 256 samples
  (an instance with no filter used to report 0). Input that the host flags as
  silent is still read, so a host that flags audio by mistake no longer
  silences it. The Bypass parameter accepts its own "Off" and "On" text (and 0
  or 1) and refuses other text on every platform, and
  the controller's state calls succeed instead of reporting "not
  implemented". The filtered sound is unchanged.
- A filter loaded while the host had stopped processing in the middle of a
  crossfade now plays from the first resumed sample. Before, `HostProcessor`
  kept the interrupted transition after `reset()`, so the old filter went on
  playing until that crossfade finished (jrp's review of 0.4.19 measured 1.004
  where 3 was expected). Any reset now ends the transition and the newer filter
  plays at once; that includes the internal recovery reset after non-finite
  output, which used to bring the old filter back and repeat the crossfade.
- LV2: choosing a filter file in a host without a worker thread, or when the
  host could not queue the load, left an instance with no filter passing its
  input through until the next save or restore. It now falls silent within
  64 samples, as for any first filter that cannot be used; a filter that was
  already playing keeps playing. `HostProcessor::mute()` is the new
  audio-thread call that does this.
- LV2: restoring a state or preset with none of Convolver's properties now
  resets the plug-in to an empty instance (no filter, failure or path; a file
  still loading is abandoned), as the LV2 state specification requires. It
  used to keep the previous filter.
- `HostFilter::load` builds everything it keeps before its install callback
  publishes the new filter, so running out of memory can no longer leave one
  filter playing while another is saved (jrp reproduced a restored failed
  state saving the old filter while the output was silent).

## [0.4.0] - 2026-10-19

### Added

Features that only the historical engine had:

- Dither on every integer output format (PCM8, PCM16, PCM24, PCM32), with the
  historical engine's five error-feedback noise shapers: `--noise-shaping
  simple|second-order|third-order|ninth-order|sony-sbm`. Dither stays off by
  default. `convolver::Quantizer` generalizes `Pcm16Quantizer`, which remains.
- `wav-pcm8` output and `--valid-bits N`, which writes WAVE_FORMAT_EXTENSIBLE
  with fewer valid bits than the container (for example 20 bits in 24).
- `--gain-db auto` (the historical white-noise optimum-attenuation estimate,
  seeded so it is repeatable) and `--gain-db no-clip` (an exact bound that
  cannot clip), from `convolver::estimate_attenuation`.
- `--output-channels N` and `ConfigurationSelection` choose a list entry by
  output channel count as well as rate and inputs; inspection reports it.
- `--fft-plan exhaustive`, `--fft-time-limit SECONDS`, `FftPlanning::exhaustive`,
  `FftOptions::time_limit_seconds` and `tune_fft`.
- `-DCONVOLVER_FFT_BACKEND=OOURA`: Ooura's FFT built in (permissive licence),
  for a core, CLI and plug-in with no FFT library dependency. FFTW stays the
  default.
- VST3 buses of 1 to 8 channels each, with unequal input and output counts.
  `HostProcessor` accepts unequal counts. `convolver-vst3-preset` gains
  `--sample-rate`, `--input-channels` and `--output-channels`.

### Changed

- PCM24 output is now quantized by Convolver (round to nearest, ties up) instead
  of libsndfile's float conversion; samples can differ by at most 1 LSB.
- CMake consumers now request `find_package(Convolver 0.4)`; the package keeps
  its same-minor compatibility policy.

## [0.3.1] - 2026-10-18

### Fixed

- Inspection reports direct sound-file decoding and filesystem resolution failures
  as located diagnostics, and continues with later entries in `--all-configurations`.
- Invalid UTF-8 warnings now affect `--warnings-as-errors`, JSON validity, stderr
  and the exit status, including invalid bytes in diagnostic messages.
- Triangular PCM16 dither explicitly sequences random draws for reproducible output
  across compilers. Its noise distribution is unchanged; a compiler that previously
  evaluated the right operand first will produce a different seeded noise sequence.

## [0.3.0] - 2026-10-18

### Added

- Configuration compatibility corpus (`tests/compatibility/`): generated
  fixtures rendered through the CLI and checked against an independent
  direct-convolution reference at several block sizes and both latency modes.
- `convolver --inspect` and `convolver --validate`, with `--json` (report
  schema 1), `--syntax-only`, `--all-configurations`, `--sample-rate`,
  `--input-channels` and `--warnings-as-errors`.
- `convolver::inspect_configuration` (`convolver/inspection.hpp`, in
  `Convolver::io`) and `convolver::analyze_configuration` (core).
- `--profile portable-paths` (`InspectionProfile::portable_paths`): warnings
  for absolute references, references leaving the configuration's folder,
  letter-case differences from the names on disk, and names Windows cannot
  store. `docs/configuration-compatibility.md` records the evidence for each
  accepted feature and what is known about other readers of the format.
- A diagnostic for configurations in the format before 3.0 (no delay lines)
  that says which lines to add.
- Boundary tests for every configuration, list, IR and host-state limit
  (`native.limits`), and libFuzzer harnesses for configuration text, lists,
  host state and IR files (`tests/fuzz/`, `-DCONVOLVER_BUILD_FUZZERS=ON` with
  Clang). Committed seeds and regression inputs replay on every compiler as
  `fuzz.replay.*`; CI fuzzes each target for 60 seconds.
- `--speaker-map config` labels WAV output channels with the configuration's
  hex channel mask (WAVE_FORMAT_EXTENSIBLE), and `OutputMetadata` is an optional
  fifth `AudioWriter` argument, after `QuantizationOptions`. Masks must name
  one known speaker per output channel; samples keep their order. Without the
  flag output is unchanged.
- `AudioReader::declared_frames()`: the frame count a file header declares.
- Two new resolution limits: 16 MiB of configuration text read per load or
  inspection, and 256 inspection diagnostics followed by one
  `diagnostics-truncated` warning.

### Changed

- Configuration errors report the file, physical line and column, and the
  chain of enclosing lists. Rejected Windows drive, UNC and rooted paths name
  an existing relative replacement when one is found beside the configuration.
- `Convolver::io` now links `Convolver::core`. The package version is 0.3.0;
  consumers ask for `find_package(Convolver 0.3 ...)`.
- The configuration parser is separated from list resolution and IR decoding
  (`portable/config_parse.*`, private). Selection and rendered audio are
  unchanged, and so are accepted configurations, except that lists reading more
  than 16 MiB of configuration text in one load are now rejected (see Added).

### Fixed

- An IR whose header declares more than 64 Mi samples is rejected before any
  sample is read, instead of after decoding up to the limit.
- An audio file with an out-of-range sample rate or channel count in its header
  is reported as an unreadable file. Previously the exception escaped
  inspection and list traversal (found by fuzzing).

## [0.2.2] - 2026-10-18

### Added

- PCM16 dither. `Pcm16Quantizer` and `QuantizationOptions` define a deterministic,
  seeded policy with `none`, `rectangular`, `triangular` (TPDF) and
  `triangular_highpass` (the historical engine's "Triangular") modes.
  CLI options `--dither` and `--dither-seed`; dither is off unless requested.
- The benchmark reports p50, p99 and maximum single-block times and peak memory,
  and has two 6×6 matrix cases.

### Changed

- Paths with identical ordered input routes share one forward FFT and spectrum
  history. Output is bit-identical; dense routing matrices run 1.2 to 1.4 times
  faster and use less memory.
- PCM16 output rounds to nearest. libsndfile 1.2.2's float-to-PCM16 conversion
  with clipping enabled rounds down, which added a -0.5 LSB bias.

## [0.2.1] - 2026-10-18

### Added

- Automatic patch versions and annotated source tags on `main`, with one
  `VERSION` file shared by the CMake package, CLI and VST3 bundle.
- CLI and VST3 factory build identification including the Git revision and a
  marker for uncommitted changes. See [source versioning](docs/develop/versioning.md).

## [0.2.0] - 2026-10-18

### Added

- Portable host lifecycle (`Convolver::host`) and a VST3 adapter built against
  VST3 SDK 3.8.1, with adapter, preset and SDK validator tests in CI.
- Documented streaming contract for hosts.
- FFT backend notes and benchmarks (`docs/fft-backends.md`, `docs/benchmarks/`):
  FFTW build flags, planner modes, and packaging gaps on Apple Silicon and vcpkg.

### Changed

- Filter and history spectra are stored split per partition (real parts, then
  imaginary parts) so the multiply-accumulate vectorises. Output is unchanged;
  long filters run 1.15 to 1.3 times faster on x86-64.
- Windows CI builds FFTW with SSE2, AVX and AVX2.
- Windows VST3 builds link FFTW statically so hosts can load the plug-in.
- VST3 factory and macOS bundle versions now come from the CMake project version.
- The package version check accepts only matching minor versions, so consumers
  must now ask for `find_package(Convolver 0.2 ...)`.

## [0.1.0] - 2026-10-18

### Added

- Portable C++20 convolution core with FFTW and Apple Accelerate backends,
  FFTW wisdom support, and a libsndfile command-line tool.
- `.cfg` reader compatible with the historical Convolver format.
- CMake package exports (`Convolver::core`, `Convolver::io`), presets, and
  native oracle, sanitizer and historical regression tests on Linux, macOS and
  Windows.

### Fixed

- Windows FFTW DLL data imports, RAW pipe end-of-file handling, and portable
  documentation and config paths.

[Unreleased]: https://github.com/jrp2014/convolver/compare/v1.4.99...HEAD
[1.4.99]: https://github.com/jrp2014/convolver/compare/v1.4.82...v1.4.99
[1.4.82]: https://github.com/jrp2014/convolver/compare/v1.4.71...v1.4.82
[1.4.71]: https://github.com/jrp2014/convolver/compare/v1.4.53...v1.4.71
[1.4.53]: https://github.com/jrp2014/convolver/compare/v1.4.31...v1.4.53
[1.4.31]: https://github.com/jrp2014/convolver/compare/v1.4.14...v1.4.31
[1.4.14]: https://github.com/jrp2014/convolver/compare/v1.3.32...v1.4.14
[1.3.32]: https://github.com/jrp2014/convolver/compare/v1.3.22...v1.3.32
[1.3.22]: https://github.com/jrp2014/convolver/compare/v1.2.19...v1.3.22
[1.2.19]: https://github.com/jrp2014/convolver/compare/v1.2.7...v1.2.19
[1.2.7]: https://github.com/jrp2014/convolver/compare/v1.0.0...v1.2.7
[1.0.0]: https://github.com/jrp2014/convolver/compare/v0.23.2...v1.0.0
[0.23.2]: https://github.com/jrp2014/convolver/compare/v0.22.87...v0.23.2
[0.22.87]: https://github.com/jrp2014/convolver/compare/v0.22.79...v0.22.87
[0.22.79]: https://github.com/jrp2014/convolver/compare/v0.22.68...v0.22.79
[0.22.68]: https://github.com/jrp2014/convolver/compare/v0.22.41...v0.22.68
[0.22.41]: https://github.com/jrp2014/convolver/compare/v0.22.33...v0.22.41
[0.22.33]: https://github.com/jrp2014/convolver/compare/v0.22.27...v0.22.33
[0.22.27]: https://github.com/jrp2014/convolver/compare/v0.22.10...v0.22.27
[0.22.10]: https://github.com/jrp2014/convolver/compare/v0.19.21...v0.22.10
[0.19.21]: https://github.com/jrp2014/convolver/compare/v0.18.29...v0.19.21
[0.18.29]: https://github.com/jrp2014/convolver/releases/tag/v0.18.29
[0.18.12]: https://github.com/jrp2014/convolver/releases/tag/v0.18.12
[0.18.10]: https://github.com/jrp2014/convolver/releases/tag/v0.18.10
[0.14.0]: https://github.com/jrp2014/convolver/releases/tag/v0.14.0
[0.13.24]: https://github.com/jrp2014/convolver/releases/tag/v0.13.24
[0.13.20]: https://github.com/jrp2014/convolver/releases/tag/v0.13.20
[0.13.12]: https://github.com/jrp2014/convolver/releases/tag/v0.13.12
[0.13.2]: https://github.com/jrp2014/convolver/releases/tag/v0.13.2
[0.12.12]: https://github.com/jrp2014/convolver/releases/tag/v0.12.12
[0.7.1]: https://github.com/jrp2014/convolver/compare/v0.7.0...v0.7.1
[0.7.0]: https://github.com/jrp2014/convolver/compare/v0.6.10...v0.7.0
[0.6.10]: https://github.com/jrp2014/convolver/compare/v0.5.6...v0.6.10
[0.5.6]: https://github.com/jrp2014/convolver/compare/v0.5.5...v0.5.6
[0.5.5]: https://github.com/jrp2014/convolver/compare/v0.5.4...v0.5.5
[0.5.4]: https://github.com/jrp2014/convolver/compare/v0.5.3...v0.5.4
[0.5.3]: https://github.com/jrp2014/convolver/compare/v0.5.2...v0.5.3
[0.5.2]: https://github.com/jrp2014/convolver/compare/v0.5.1...v0.5.2
[0.5.1]: https://github.com/jrp2014/convolver/compare/v0.5.0...v0.5.1
[0.5.0]: https://github.com/jrp2014/convolver/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/jrp2014/convolver/compare/v0.3.1...v0.4.0
[0.3.1]: https://github.com/jrp2014/convolver/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/jrp2014/convolver/compare/v0.2.2...v0.3.0
[0.2.2]: https://github.com/jrp2014/convolver/compare/v0.2.1...v0.2.2
[0.2.1]: https://github.com/jrp2014/convolver/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/jrp2014/convolver/compare/82cf94b...v0.2.0
[0.1.0]: https://github.com/jrp2014/convolver/commit/82cf94b
