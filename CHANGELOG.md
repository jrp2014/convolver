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
items keep their entries until formal releases. The developer previews
before 1.0.0 are in the
[changelog before 1.0.0](docs/archive/releases/2026-12-06-changelog-before-1.0.md).

Pull requests add entries to this page only through their own
[change fragment](changes/README.md), and `scripts/fold_changes.py` folds the
fragments into `[Unreleased]` before each preview, and sometimes sooner
([change fragments](docs/develop/workflow.md#change-fragments)). Entries not
yet folded in are in [`changes/`](changes/README.md).

## [Unreleased]

### Added

- Packages (REL-68): a Linux package for 64-bit Arm systems,
  `linux-aarch64`, beside the x86-64 one. It holds the same VST3 and LV2
  plug-ins, plug-in window, tools, examples and guides, and needs glibc
  2.35 or later. See [Linux](docs/use/install.md#linux).
- **Width** (EDGE-26) makes a stereo reverb narrower, down to mono at 0%, or wider, up to
  200%, without touching the dry sound. It acts on filters with two inputs and
  two outputs whose outputs are each fed by their own input, and can be
  automated.
- **Match loudness** (EDGE-14) plays a reverb as loud as the sound going in, whatever
  level its file was made at, with Gain on top. It acts on sound files used
  directly, and on a `.cfg` that routes the sound as a direct load would,
  except in a list of two or more entries. Any other `.cfg` plays as it was
  designed. A project or preset saved with
  it, or with Width or Report filter delay, does not open in the VST3 plug-in
  of 1.6 or earlier, and in the Audio Unit and LV2 plug-ins of those versions
  the reverb plays at its full level.
- **Report filter delay** (EDGE-13) tells the host the delay of a filter that delays
  every frequency alike, such as a linear-phase crossover, beside Latency, so
  that the host can line up other tracks. The dry sound in Mix and Bypass is
  then as late as the filtered sound. For any other filter Convolver says why
  there is no delay to report.
- Plug-in window on macOS, Windows and Linux (EDGE-4): compare up to eight
  filters. **Add Filter to Compare…** adds one beside the filter that plays, and
  **Compare with…** (on Linux, the Choose Filter menu) chooses which of the
  others to hear next. **Match levels** makes them all equally loud. See
  [compare more than two](docs/use/compare-two-filters.md#compare-more-than-two).
- Plug-in window on macOS and Windows (EDGE-4): **Before** and **Now** work while
  you compare several filters, under the letter of the file you saved. See
  [compare a file before and after an edit](docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit).
- Plug-ins (EDGE-4, VST3-2): the host switches between the filters an
  instance holds, by a new control named **Filter Slot**, which can be
  automated. In VST3 it is also the program list **Filter Bank**, and in LV2
  the control `filter_slot`. A letter with no filter, or whose filter does not
  suit the track, changes nothing, and so does **No filter** while **Never
  play unfiltered sound** is ticked. Convolver says why. See
  [switch from the host](docs/use/compare-two-filters.md#switch-from-the-host-or-among-more-than-two).
- Plug-ins and `convolver-preset` (EDGE-4): a preset or project holds up to
  eight filters to compare, not two. `convolver-preset --bank` takes two to
  eight `--slot` options. Convolver's window shows two of them, and Filter
  Slot reaches them all. Two run at a time, so in steady playback more take
  memory but no processor time. Switching to an idle one can take more for a
  moment, while it catches up. Convolver 1.6 and earlier refuse a preset of more than two.
  See [presets](docs/use/presets.md#two-or-more-filters-in-one-preset).

### Changed

- Matrices (PERF-89). When a matrix shares inputs and several paths feed
  the same output at unity gain, Convolver can combine their results
  before transforming them back to samples. This reduces processing work
  during playback and filter changes. The wait when switching filters
  stays the same.
- Plug-ins (PERF-88). When you [choose two idle filters](docs/use/compare-two-filters.md#switch-from-the-host-or-among-more-than-two),
  they catch up one at a time. This reduces the peak processing load.
  You hear the first after its usual wait. The second is ready later.
- Plug-ins (PERF-87). [Switching to another filter of several](docs/use/compare-two-filters.md#switch-from-the-host-or-among-more-than-two)
  with many channels or impulse responses takes less processing time when that
  filter is long. A shorter one may take more for a moment, and is ready
  sooner. At Latency 0, an 8 × 8 matrix can start from the current input and wait
  for its tail without replaying earlier input. A 16-channel correction of
  1.4 seconds waits 0.27 seconds instead of 0.20 on the measured setup.
- Guide (ROBUST-71). [First sound](docs/use/first-sound-in-a-host.md)
  shows how to start on each system. New pictures show the window,
  comparison, Reverb, output settings and sample-rate messages.
- Plug-in window (EDGE-4): with two filters held, a file to compare with is added
  as a third. Before, it took the place of the one that did not play.
- LV2 (EDGE-4): a new control input, `filter_slot`, follows `overs`. Its
  first value, **As saved**, leaves saved sessions playing as they did.

### Fixed

- Plug-ins and command line (ROBUST-77). When several routes from the same
  input to the same output nearly cancelled, Clip-safe and
  [`--gain-db no-clip`](docs/use/command-line.md#gain-and-attenuation)
  could amplify the rounding error enough to clip a full-scale signal.
  Convolver now combines cancelling paths before processing where they
  fit. When they must stay separate, both automatic gain modes allow
  for their full levels. A shared multichannel filter may play quieter.
  A `no-clip` render to whole-number samples now stops with a message
  instead of clipping, if the input stays within full scale and the output
  would not.
- Plug-ins (PLUG-140). If the host resets playback while a
  [blind comparison](docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which)
  is being prepared, the previous filter no longer plays briefly and
  gives away the draw.
- Plug-ins (PERF-88). A blind round keeps the music silent until both
  filters are ready, even when preparing the comparison takes longer than
  half a second. The pause can therefore last longer than before. A switch that interrupts another while a longer filter
  loads takes effect at the same sample whatever the host's block size.
- Plug-ins (ROBUST-76). When a route was right at the −40 dB threshold,
  reordering the other inputs could change both the
  [reported delay](docs/use/plugin-settings.md#report-filter-delay)
  and whether [Bypass](docs/use/plugin-settings.md#bypass) passed the
  dry signal or faded to silence.
- Plug-ins (ROBUST-75). [Report filter delay](docs/use/plugin-settings.md#report-filter-delay)
  could tell the host a delay one sample off, or none, for some linear-phase
  filters with several routes. The order of the routes and nearly silent ones
  could change the answer. Now neither does, and no search is cut short.
- Plug-ins (ROBUST-74). Starting a [blind test](docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which)
  while a filter was still catching up could give away the draw. One side
  could start sooner, or a speaker delay could briefly play the previous
  filter after the pause.
- Plug-ins (ROBUST-74). A filter loaded during a crossfade or just after
  silence could take longer to start in hosts that process larger blocks.
- Plug-ins (ROBUST-74). Small changes to Gain, Mix or Width could overshoot
  and reverse on the last frame of the ramp.
- Plug-ins (ROBUST-72). In a [blind test](docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which),
  switching sides could give the change away by a longer pause, where the
  host processes audio in blocks of about half a second or more.
- Plug-ins (ROBUST-72). An overflowing filter could interrupt the dry
  signal at 0% Mix or reset its replacement as the crossfade ended.
- Plug-ins (ROBUST-73). At the minimum Gain,
  [Match loudness](docs/use/plugin-settings.md#match-loudness) can be
  cleared for a filter that already plays as loud as its input. In a blind
  test with Match levels off, the note under Gain says how far short of the
  earlier level Gain stops at +24 dB. The help for Match loudness says when a
  `.cfg` is matched.
- Guide (ROBUST-73). [Taking an aligned copy](docs/use/line-up-speakers.md#4-take-the-alignment-to-another-program)
  says to leave Width at 100% while you use the copy, as does the message
  when Convolver refuses one.
- Plug-ins (ROBUST-71). Choosing an aligned copy keeps the original playing
  when [Width would change the sound](docs/use/line-up-speakers.md#4-take-the-alignment-to-another-program)
  or the copy would start matching loudness.
  In the window, [Match loudness](docs/use/plugin-settings.md#match-loudness)
  stays on if clearing it would raise the level at minimum Gain. At maximum
  Gain the window reports the drop in level.
- Plug-ins (ROBUST-71). The [crossover guide](docs/use/crossovers-and-bypass.md#stay-safe)
  explains how to keep bass out of the tweeter when the protection switch is
  unavailable. Leave Width and Mix at 100% and Bypass off.
- LV2 (ROBUST-71). The metadata for all 15 layouts now declares the project
  type required for the maintainer field.
- The Mac installer (REL-69): its report on older copies in your own
  Library no longer loses its last line in the installation log. Now and
  then macOS drops the line that an installer's script writes just before
  it ends, such as the one that says your older tools were removed. The
  removal itself was not affected. The installer's scripts now stay for a
  second after their last line.
- User guides (DOC-115): a table says which earlier versions refuse a project
  or preset from this one, and which play it louder
  ([old and new versions](docs/use/presets.md#old-and-new-versions)). The
  crossover page explains how Width can send bass to a tweeter, with measured
  levels ([why it is a problem](docs/use/crossovers-and-bypass.md#why-unfiltered-sound-is-a-problem)).
- Linux VST3 (VST3-57). After a click or closing the file chooser, a slow
  host could take the keyboard back and receive the next Space press. Convolver
  now checks twice more for that move, the last time about a quarter of a
  second after taking focus.
- Plug-ins and presets (ROBUST-70). A preset saved after removing all but
  one filter can supply a slot in a new comparison. Loading three or more
  filters together in an open window now explains how to choose the pair.
  The preset tool explains usage errors and how to fix them without
  printing the whole manual.
- User guide (ROBUST-70). Settings and diagnostic tables wrap on small
  screens. The website follows the selected system for installation,
  examples, presets, logs and troubleshooting. The [comparison guide](docs/use/compare-two-filters.md)
  links directly to switching, blind tests and remedies.
- In the Linux window (EDGE-26), a number selected in the box of **Gain** or **Mix** to
  type over stays selected when the host changes a setting at that moment.
  What was typed could be added to the old number.
- Plug-ins (ROBUST-69): smaller faults that an outside audit of 1.6.15 found.
  - A left and a right file whose own names hold " + " after a sound file's
    ending, such as `Old.wav + Hall L.wav`, are read as those two files.
  - Two filters that differ only where both are quiet are no longer said to
    be as loud "at every frequency" in the Response view.
  - The arrow keys move the cursor on through the decay of a very short
    filter, where the right one stuck.
  - The decay times of a pair that is silent say so, and not that every band
    is "above the Nyquist frequency". With two filters compared they name the
    silent one, and still list the other's.
  - On Windows a screen reader reads a speaker's new name in the list as soon
    as you change it.
  - In the window on Linux a text longer than 128 bytes typed for a
    setting is refused, where part of it could be taken as another number.

### For contributors

- Plug-ins (PERF-87). An idle filter catches up within a budget of operations
  counted from its engine's partitions
  ([measurements](docs/archive/reviews/2027-01-01-catching-up.md)).
- Tests (ROBUST-76). Check which routes count either side of the threshold
  and compare the delay with a direct measurement at every half sample.
- Tests (ROBUST-75). Check that the delay stays the same when channels and
  paths are reordered, paths are split, delays are written as silence, and
  quiet routes are added.
- Tests (ROBUST-74). Replay the same playback changes across fixed and
  varying callback sizes. The transition fuzzer now reaches 4096 frames
  per call and can play through a blind pause. Check FFT partition coverage,
  deadlines and buffer sizes separately from the rendered audio.
- Tests (TEST-44): `fuzz_host_transitions` restores a pair at most twice when
  one of its filters is louder than a saved state can record (+200 dB). Such a
  pair is measured again at every restore. An overnight input with a filter of
  +612 dB and 62 restores passed the 2-second limit on 1 January 2027. That
  input is now a regression input
  ([overnight fuzzing](docs/develop/testing.md#overnight-fuzzing)).
- Plug-ins (ROBUST-72). Gain, Mix and Width share one ramp implementation.
  Playback, diagnostics and alignment check Width against the same channel
  layout. Slot changes keep the mapping and permissions in one atomic word.
- The Mac installer check (REL-69): when it fails on what the tidy script
  did, it also prints the end of the installation log. It failed overnight
  on 31 December 2026 because that script's last line was missing. The
  failure of 15 December that TEST-12 put down to a late line may have been
  the same: that check did not wait, so it cannot tell.
- Tests (TEST-43): the Linux window tests move the pointer away from a
  control only once the window manager has passed the click on. On 31 December
  2026 a release candidate's test timed out waiting for a click on Bypass.
  With Openbox stopped for 0.4 s as the test clicks, that step failed every
  time with both window programs; the Qt one fails so on `main` too.
- Tests (TEST-42): `lv2.adapter` fails when a new LV2 port would make Jalv
  crash as a filter is chosen. Jalv mistakes a port's index for its place in
  a list, so it can store a control's value as the Filter path. Filter Slot
  moved that known fault from 1 in, 2 out to stereo, which stopped the
  overnight run of 30 December 2026. With the ports added after it, no
  control's default sets it off, so the headless Jalv test no longer accepts
  a crash. No published release crashes Jalv in stereo at the controls'
  defaults, and the plug-ins are unchanged. See
  [Jalv, headless](docs/develop/plugin-testing.md#jalv-headless).
- Releasing (HOST-31): the Mac release smoke test is now a short walk:
  the scripts, eight steps by hand in the installer, REAPER and
  GarageBand, and the look list. What a script found in REAPER stands
  for a person's answer, and the script leaves a REAPER project ready
  for the first step by hand. An ok for a step in a host is taken only
  where the Convolver log shows that the host ran the release under
  test; otherwise it is recorded as not observed. The version GarageBand
  loaded and the sample rates are read from that log and no longer
  asked. `CONVOLVER_SMOKE=extended` still asks every question that no
  script or log answers (with `CONVOLVER_SMOKE_SCRIPT_STANDS=no`, those
  the script answers too), and the core and window walks are gone. See
  [choose the run](docs/develop/host-testing.md#choose-the-run).
- Releasing (HOST-31): what takes longer in a host (VoiceOver,
  keyboard-only use, the window dragged and resized, the Speakers panel,
  lists at other rates, the crossover, Reservoir, Manual after
  Estimated, and each feature too new to have passed in a host) is now
  a named deeper check, worked only in a release whose look list names
  it. A change that alters what one covers writes its **Host look**
  entry as `ID: Deeper check NAME: what changed. Question?`. See
  [the deeper checks](docs/develop/host-testing.md#the-deeper-checks).
- Releasing (HOST-31): the release evidence records how each host test
  was made (`method`: `script`, `hand` or `script-and-hand`), and the
  release notes say "by script", "by hand" or "by script and by hand"
  after each test in place of calling every one "Tested by hand". The
  evidence report lists what was read from the Convolver log and every
  ok that was not taken. See
  [drafting the release evidence](docs/develop/releasing.md#drafting-the-release-evidence).
- EDGE-4: `ComparisonEdit::Kind::compare` puts another held filter beside the one
  that plays, and `HostFilter::plays_second()` keeps each filter on its side. In
  a bank two versions of a file have one letter for the window and the host
  (`shown_number()`). The report's encoding is 17. See
  [comparing from the window](docs/develop/plugin-contract.md#comparing-from-the-window).
- Tests (EDGE-4): cases of three to eight filters in `native.comparison_edit`,
  `native.comparison_view` and `native.file_versions`,
  `comparison_among_eight` in both windows' tests, `compared-among` in the Linux
  window's, and every edit in `fuzz_host_transitions`.
- Tests (EDGE-4): `native.comparison_model` does what a user, the host and
  Auto-Reload may do to the filters compared, in random orders that are the same
  every time ([tests](docs/develop/testing.md#native-production-tests)).
- Tests (VST3-13): the Linux window's tests wait until the window manager shows a
  window. On a machine that had just started, `window.face.qt6.100` and `.150`
  could fail with "timed out waiting for "Active" to be drawn", because Openbox
  was still reading its fonts and left the test's window hidden.
- Tests (EDGE-21): each test of `native.stream` has 45 s before it counts as
  stuck. All of them had 45 s together, which a busy Mac sometimes needs: two
  runs on GitHub failed with nothing stuck.
- Tests (TEST-40): checks that could pass whatever the code did now notice
  the fault they are there for: the comparison of two FFT backends under
  Python's `-O`, the Linux plug-in's list of libraries when `nm` or
  `readelf` fails, the frozen identities' own rules, a gain too rough for an
  aligned `.cfg` copy, another processor's replacement, a filter replaced
  while it waits (every plug-in format), a negative zero typed as a trim,
  a wrong refusal of a large filter or pair, samples that are not numbers,
  Status naming Estimated's gain, LV2 saves made during loads and an
  estimate read from the cache.
- Tests (TEST-40): the transition stress test's random samples, taps and
  gains take both signs; they were all negative. The load benchmark writes
  to a folder of its own, where it reused and then deleted one with a fixed
  name.
- CI (TEST-40): the job for the next Clang no longer says that everything
  passed when nothing was built, and the acceptance test cannot be left out
  because the newest pluginval pre-release is a version 1.
- Releases (REL-67): the two Linux window programs in the VST3 bundle are
  treated like every other packaged program. Their debugging symbols go to
  the kept symbols instead of the package, `candidate.py` checks that the two
  match, and `verify_artifact.py` checks the options they were compiled with
  ([debugging symbols](docs/develop/releasing.md#debugging-symbols)).
- Release checks (REL-67): only the source bundle's own
  `source-manifest.json` is left out of the comparison with its list of
  files. A file of that name in any other folder used to pass unlisted.
- Tools (CI-146): `workspace.sh empty-retired` now checks the backup of a
  clone or folder whose name starts with a dot, such as `.work-kept/`. It
  passed over them, so it listed a retired folder that held such a backup
  under those to delete, with nothing counted as kept, and `verify-backup`
  never said when a file in one was missing
  ([maintenance scripts](scripts/maintenance/README.md)).
- Releasing (HOST-31): the upgrade a user of the Linux x86-64 or the
  Windows x64 package makes can now be played in REAPER by script, on a
  run's own packages, when the candidates workflow is started by hand
  with `rehearse_smoke` set to `reaper`.
  `scripts/smoke/package_upgrade.py` installs the newest published
  release as the install guide says (on Linux in a home folder of its
  own, on Windows by its installer), has REAPER save a project with it,
  puts the package's plug-in in its place and has REAPER open the
  project: the version, the sound against the command-line tool's
  render, Gain, the estimated gain, bypass and a preset of two filters
  are checked with the scenarios of the Mac smoke test. On Linux REAPER
  then shows Convolver's window, whose program must run from the
  installed bundle and end with the window, and a picture of the screen
  is kept. No person smoke-tests these packages, and this is a check by
  script, not a test in a named host. See
  [the Linux and Windows packages in REAPER](docs/develop/host-testing.md#the-linux-and-windows-packages-in-reaper).
- Releasing (HOST-31): the nightly rehearsal of the Mac release smoke
  test now runs without REAPER, as jrp decided: the installers and
  Convolver's window by script. The parts a script plays in REAPER are
  rehearsed when the candidates workflow is started by hand with
  `rehearse_smoke` set to `reaper`, so do that for a branch that changes
  them. See
  [rehearsal on a CI Mac](docs/develop/host-testing.md#rehearsal-on-a-ci-mac).
- Tests (HOST-31): the smoke scripts no longer report "REAPER had to be
  stopped" for a REAPER that quit when asked. REAPER answers the quit
  and is gone, and on a busy machine both could happen between the
  script's look for the answer and its look at the program, which it
  then took for a REAPER that left without answering; it now looks for
  the answer once more. This failed
  `Run.test_the_whole_run_with_the_mac_tools` in
  `tests/smoke_trial_tests.py` now and then under load. In the release
  smoke test it could only have changed the wording of one line that is
  recorded as information, not a finding.
- Tests (EDGE-4): `native.bank`, `filter_slot` cases in the three plug-in
  adapters' tests, and banks of any size in `fuzz_host_transitions`.
- Benchmarks (EDGE-4): `convolver_banks_benchmark`, and the **banks** choice
  of the Workload measurements workflow, time opening a bank and switching in
  it ([measurements](docs/archive/reviews/2026-12-28-banks-of-filters.md)).
- Examples (ROBUST-69): `examples/try/generate.py` makes the rooms at any
  `--rate`. At some, such as 11,025 Hz, it stopped with an error. The packaged
  examples are the same.
- Releases (REL-3): 1.6.19 was published on 29 December 2026. The changelog
  has its heading, and the README, the status page, the signing guide, the
  features page and the
  [host compatibility](docs/project/host-compatibility.md) page name it.
  1.5.0's host results stay beside its own, as they cover more by hand;
  1.5.0's runs moved to the
  [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
- Plug-in window on Linux (VST3-56): the published 1.6.19 x86-64 package
  passed in REAPER 7.86 and Ardour 8.4.0 on a machine with no screen, with the
  Qt 6 and the GTK 4 window program. In REAPER, choosing Manual while
  **No filter** played in a comparison left the level where it was
  ([record](docs/archive/reviews/2026-12-29-release-evidence-1.6.19.md#the-linux-package-in-reaper-and-ardour)).
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.6.19, its LV2 and Audio Unit state included. They match 1.5.0's byte for
  byte, but for the examples' README and the first-use preset that now holds
  its whole list, both changed on purpose
  ([files from released builds](tests/upgrade/README.md)).
- Releases (REL-3): 1.6.19's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 52602633449, its full CI and jrp's
  extended run of the guided Mac smoke test, is in
  `packaging/evidence/1.6.19.json` and its
  [record](docs/archive/reviews/2026-12-29-release-evidence-1.6.19.md):
  49 of 49 automatic checks, with the published 1.5.0 upgraded and its
  project reopened, all 89 findings of the window by script, and a short check
  afterwards in REAPER and GarageBand. Most of the run's questions were recorded
  "ok" without being tried; the record counts none of those.
- Tests (HOST-31): the window's text and picture sizes kept for the next
  release's comparison are now those of 1.6.19 on jrp's Mac.

## [1.6.19] - 2026-12-29

### Added

- Presets (PLUG-135): `convolver-preset --whole-list LIST.txt OUT.vstpreset`
  keeps every entry of a [list](docs/use/plugin-filters.md#configuration-lists) in a VST3 or
  Audio Unit preset, as saving a preset in the plug-in does, so the preset
  plays the entry that suits the track: one preset where there was one for
  each sample rate and speaker layout. Without the option a preset still
  holds one filter, the list's first unless you choose another. An LV2
  preset cannot hold a list, and the tool says so. See
  [presets](docs/use/presets.md).
- The plug-in window on macOS and Windows (EDGE-20): Speakers shows the peak of
  the sound coming into Convolver, and warns when it is over full scale before
  the filter, or only reaches it and may already be clipped. When both the
  input and an output are over, the advice is to lower the level coming in, not
  the Gain. **Copy Diagnostics** has the figure too. See
  [the input's peak](docs/use/plugin-window.md#input-peak).
- The plug-in window on macOS and Windows (EDGE-2): **Speakers beside
  Response**, a check box at the end of the **Show** bar in a window wide
  enough for both, keeps the levels and each speaker's settings next to the
  plot. A speaker chosen in one is chosen in the other, and the next window
  remembers the box. See
  [Speakers beside Response](docs/use/plugin-window.md#speakers-beside-response).
- Response in the plug-in window on macOS and Windows (EDGE-2): a plot wider
  than about 700 points marks the other speakers' largest boost and cut too,
  and lists the trim, delay and polarity set for each speaker. See
  [the window](docs/use/plugin-window.md#what-the-window-shows).
- Plug-in window on macOS and Windows (EDGE-4): **Start Blind Test**, while you
  compare two filters, calls them 1 and 2 at random and hides which is which.
  Say which you prefer, or **No Preference**, in as many rounds as you like;
  **Reveal** then names them and counts your answers. See
  [choose without knowing which is which](docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which).
- Plug-ins (EDGE-19): on macOS and Windows, two arrows beside **Choose
  Filter** load the previous and the next filter in the folder of the one
  that plays, skipping those that do not suit the track. See
  [stepping through a folder](docs/use/plugin-filters.md#stepping-through-a-folder).
- Plug-ins (EDGE-19): on macOS and Windows, a left and a right IR file dropped
  or chosen together load as one filter, two stereo files as true stereo, with
  no `.cfg` to write. Convolver asks when the names do not say which is which,
  and when only one side was chosen. See
  [a left and a right file](docs/use/plugin-filters.md#a-left-and-a-right-file).
- Plug-ins (EDGE-19): on macOS and Windows, a folder that holds one filter at
  several sample rates loads as one configuration list, dropped on the window
  or with **Choose Folder of Rates…**. Before, a folder was refused. **Details**
  has a table of a list's files, with a tick at the one that plays. See
  [a folder of sample rates](docs/use/plugin-filters.md#a-folder-of-sample-rates).
- Plug-in window on macOS and Windows (EDGE-4): when **Auto-Reload While Window
  Is Open** reads a filter you saved again, the version before stays beside it.
  Switch between **Before** and **Now**, equally loud, and click **Keep Before**
  or **Keep Now** when you have decided. Each later save replaces Now. See
  [compare a file before and after an edit](docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit).
- Response in the plug-in window on macOS and Windows (EDGE-2): while two
  filters are compared, every view draws both, the one that plays solid and the
  other dashed. Under Frequency a strip shows the difference, which **Show
  Difference** in Plot options turns off, and the finding says how the two
  differ at the selected speaker, such as `Now is 1.8 dB quieter than Before at
  63 Hz`. See
  [two filters in Response](docs/use/plugin-window.md#two-filters-in-response).
- Command line (EDGE-22): `convolver --combine room.cfg crossover.cfg
  --output both.cfg` makes one filter of two or more that the sound goes
  through in turn, such as a room correction and then a crossover. It writes
  a new `.cfg` with one WAV beside it, which plays wherever a `.cfg` does,
  and never replaces a file
  ([combining filters](docs/use/command-line.md#combining-filters)).
- A null test anyone can run (EDGE-5): every package now holds, in
  `examples/null-test/`, a recording, a three-second true-stereo reverb and
  the exact output the one should give through the other. The new guide
  [test that the output is correct](docs/use/null-test.md) renders the
  recording and compares it with `convolver --compare`: the difference is
  about −130 dB. It then shows the comparison find a render 0.01 dB too
  quiet, and has the steps for the plug-ins in a host. The exact output does
  not come from Convolver: a short Python script beside it does the sums in
  whole numbers, and anyone can run it again.
- What one plug-in can handle (EDGE-5): a new guide,
  [what one plug-in can handle](docs/use/supported-workloads.md), gives
  twelve common filters at 48 and 96 kHz, from stereo room correction to a
  60-second true-stereo reverb, with the processor time each takes, its
  slowest buffers, its memory and what it adds to a saved project, on four
  named machines. Only a full 8 × 8 matrix at 96 kHz is over the project's
  limit for a supported filter, on three of them. The guide keeps the slowest
  1 in 100 buffers apart from the single longest one, and says that the
  figures are budgets, not a promise of uninterrupted playback. The
  figures replace those of November in [limits](docs/use/limits.md) and
  [features](docs/use/features.md): on the same Apple M5 Max a
  30-second stereo reverb now takes 0.54% of a core, against 0.89% then.
- Plug-ins on macOS and Windows (EDGE-20): **Save Aligned Copy…** in the
  Choose Filter menu writes the trims, delays and polarities set in Speakers
  into a new `.cfg` beside the original, for a player or another project. It
  never replaces a file. **Use the Copy** goes on with it here at the same
  sound: the settings go back to neutral, and Gain stays as loud, in Manual. See
  [take the alignment to another program](docs/use/line-up-speakers.md#4-take-the-alignment-to-another-program).
- Plug-ins (EDGE-20): a `.cfg` that is such a copy of the filter playing is
  recognised when you choose it later too, so its alignment does not apply
  twice. Where it cannot take over at the same sound, it is refused with what
  to do first.
- `convolver-stream` (EDGE-21, EDGE-4): its control channel and its browser
  page load a second filter beside the one that plays, switch between the two
  in one short crossfade, match their levels and remove one, with the other
  playing on as loud as it was. The status reply also counts blocks with
  input or output that was not finite. The program is experimental and built
  from source only. See
  [live PCM and local control](docs/develop/build.md#live-pcm-and-local-control).
- `convolver-stream` (EDGE-21): builds and runs on Windows, with the same
  control channel and page.
- Plug-in window on Linux (EDGE-4): compare two filters by ear, as on macOS
  and Windows. The new arrow beside **Choose Filter…** adds a second filter, or
  **No filter**; two rows then show both, with a **Play** button, **Match
  levels** and **Match timing**, and the menu renames, marks and removes one.
  The window opens 560 by 540, 40 taller than before. See
  [compare two filters by ear](docs/use/compare-two-filters.md).
- Plug-ins on macOS and Windows (EDGE-4): compare two filters by ear.
  **Compare With Another Filter…** in the Choose Filter menu puts a second
  filter beside the one that plays, and a click switches between them with no
  gap. **Match levels** turns the louder one down so that neither seems better
  only because it is louder, and **Match timing** lines up filters that arrive
  apart. **Compare With No Filter** does the same against the unfiltered
  sound. When you remove one, the other plays on exactly as loud, and **Put
  Back** undoes it. The project saves both. See
  [compare two filters by ear](docs/use/compare-two-filters.md).
- Presets (EDGE-4): `convolver-preset --bank` makes one preset of two filters
  to compare, such as `--slot A=reference.cfg --slot B=corrected.cfg`, for
  every format. LV2 plays it, but has no control to switch. Convolver 1.5.0 and
  earlier refuse such a preset or project as newer. See
  [two filters in one preset](docs/use/presets.md#two-filters-in-one-preset).
- Plug-in window on Linux (EDGE-20): the window says what the project or a
  preset does with each speaker ("Out 5, Left treble: muted; Out 6: −3.0 dB")
  and has **Reset All Alignment…** and **Never play unfiltered sound**. A
  notice says when a preset lifts a mute. See
  [the window on Linux](docs/use/plugin-window.md#on-linux).

### Changed

- Plug-ins (EDGE-19): two or more files dropped together on the window are one
  pair or are refused with the reason. Before, the first was loaded and the
  others ignored.
- VST3 plug-in on Windows (VST3-53): after a menu of Convolver's window
  closes, Narrator is told that the focus is back on the button it came from,
  such as **Plot options**, and reads it, where it used to say nothing (tried
  in a test window, not in a host). It still does not say "Data copied"
  after **Copy Data**: it drops what is announced in the second or so after a
  menu closes. **Copied** beside the button shows that the data is on
  the clipboard ([the window](docs/use/plugin-window.md)).
- The guide says what REAPER does with a small window on Windows (PLUG-133):
  it lets its FX window go below Convolver's least size and scrolls it, so
  Bypass and the settings can be out of sight until you make the window
  larger ([REAPER](docs/use/plugin-hosts.md#reaper)).
- Plug-in window on Linux (VST3-13): the status has a symbol in its colour,
  as on macOS, and is in bold, further from **Bypass**. A green
  tick says Active, a red cross Load failed, and orange a problem. See
  [on Linux](docs/use/plugin-window.md#on-linux).
- LV2 (LV2-12): the `status` output has a sixth value, 5 Mismatch, for a
  filter that Convolver keeps, silent, because it does not fit the session's
  sample rate or channels. It showed Load failed before, although nothing
  had failed to load. The values 0 to 4 keep their meaning, and the sound and
  saved sessions are unchanged; a host reads the new label from the plug-in's
  description. If you automate or script on `status`, look for 5 as
  well as 2. See [LV2 ports](docs/use/plugin-lv2.md#lv2-ports).
- Plug-ins (EDGE-12): a filter too large to save with the project before is
  accepted where its impulse responses hold 16-bit or 24-bit samples and fit
  in 64 MiB at that size. Such a project needs this version or later. See
  [when a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit).

### Fixed

- VST3 on Linux (VST3-56): choosing **Manual** in Convolver's window while two
  filters are compared keeps both as loud as they were, as on macOS and
  Windows. Gain took the gain of the filter that played, which could make both
  suddenly louder, by as much as 39 dB with a reverb compared with **No
  filter** in Clip-safe. No published version did this. See
  [compare two filters](docs/use/compare-two-filters.md).
- Plug-ins (ROBUST-68): a preset that a host saved over the file being compared
  as Before and Now plays, and is saved, as it is when you choose it. Read
  again by Auto-Reload or **Reload**, it could leave no filter playing, make
  the project impossible to save, or play without the level or the delay it was
  saved with. The last could also happen without a comparison.
- Plug-ins (ROBUST-68): a project can be saved while two versions of a
  configuration list are compared with **Match timing** on, whichever of the
  list's filters plays.
- No published version had either fault (ROBUST-68). See
  [compare a file before and after an edit](docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit).
- Plug-ins (PLUG-138): on macOS VoiceOver no longer reads the pictures
  beside the status and in the problem box by their symbols' names
  ("selected", "error"), as the words beside them say what they mean. The
  swatches beside the speakers' names are left out too. The Windows window
  draws its pictures without naming them, so it had nothing to change. See
  [the window](docs/use/plugin-window.md).
- Plug-ins (PLUG-137): the line "Reloads when … changes." keeps its own
  words, and only a long file name is shortened, in its middle, so that its
  ending stays. macOS cut the whole line in its middle and Windows cut its
  end. With no room for a readable part of the name it says "Reloads when
  changed." The tooltip and screen readers have the whole name, and the
  line keeps up to half the width beside a long description, on macOS as on
  Windows. The place in a folder after **Next** and **Previous** shortens
  its folder's name the same way. See
  [the window](docs/use/plugin-window.md).
- Plug-ins (PLUG-136): under a long problem in a low window the Response
  plot is no longer a strip with its words over its labels. Where there is
  no room for the whole of it, the window says "Scroll down for the plot,
  or make the window taller." in its place, on macOS and Windows. Scrolled
  to, the plot stands clear of the fades at both edges, except close to the
  window's least height, where it can be taller than the room. See
  [the window](docs/use/plugin-window.md).
- Packages (PLUG-135): the first-use example's `first-use-formats.vstpreset`
  plays the filter for the track's sample rate and speakers, stereo at
  96 kHz, stereo at 48 kHz or the crossover to six outputs. It held only
  the list's first, for stereo at 96 kHz, though the notes for 1.2.7 said
  that it held the whole list, so at any other rate it was refused. Your
  projects are not changed; load the new preset to have the others.
- Plug-ins (PLUG-134): in a low window the Response plot shows whole. At
  560 by 420 its lower edge was cut and faded, with the frequencies and
  the lowest level under it, on macOS and Windows. The plot now gives up
  height to stay clear of the edge, and where the levels beside it would
  touch, every second or third is written. See
  [the window](docs/use/plugin-window.md).
- Audio Unit window (ROBUST-66): when no other filter in the folder suits the
  track, **Next** and **Previous** say so, with how many files they skipped.
  They only beeped.
- Plug-in windows (ROBUST-66): **Save Aligned Copy…** is offered for a delay
  alone before the host starts the plug-in.
- `convolver-preset` (ROBUST-66): a comparison bank in which **No filter**
  plays beside a filter makes an LV2 preset. It was refused, with a wrong
  reason.
- Documentation (ROBUST-66): the user guides, contracts, build steps and
  release pages describe the Linux VST3 window, host state versions 6 and 7,
  Mismatch in LV2, the Audio Unit's private properties, `convolver-preset`'s
  `--bank` and `--slot`, Convolver Doctor and the recorded Audacity checks as
  they are now.
- Command line (ROBUST-67). [Comparing a render](docs/use/command-line-checks.md)
  now reports a bad argument or a file it cannot open before waiting for
  audio from a pipe. A name starting with two dashes needs a path such as
  `./--take.wav`.
- [Live PCM](docs/develop/build.md#live-pcm-and-local-control) (ROBUST-67).
  When another controller changes playback, the page clears an unsent filter
  choice along with the old settings. The player checks the exact revision
  number, so rounding cannot make a different revision pass.
- Plug-ins on macOS and Windows (PLUG-132): in Response, a long name beside
  the plot, such as "Front left, all frequencies" with **Show Bands**, was
  cut off in the middle of a letter, however wide the window. A wide window
  now shows it whole, and one too small for it ends the name in an ellipsis.
- Plug-ins on macOS and Windows (EDGE-22): **Save Aligned Copy…** refused a
  few delays of seconds, such as one of 3050.01 ms at 44.1 kHz, as ones a
  `.cfg` cannot hold. It now writes every one up to 12 seconds.
- `convolver-stream` (ROBUST-65): its browser page no longer undoes what
  another page or program has just changed. After **Play**, **Remove** or
  **Match levels**, a page that had not yet shown the other's change sent its
  old settings with the next **Apply together**: that could raise the gain and
  turn off **Never play unfiltered sound**. The page now says which settings it
  has shown, and the player refuses a change made on older ones; other clients
  can do the same with `revision`. The program is experimental and built from
  source only. See
  [live PCM and local control](docs/develop/build.md#live-pcm-and-local-control).
- VST3 plug-in on Windows (EDGE-20): a file dialog of Convolver's window, such
  as **Choose File…**'s, now closes with the window. When a host closed the
  window under it, the dialog stayed on the screen.
- Plug-in window on Linux (VST3-13): when a filter is refused, the Orca
  screen reader now says the problem as the window shows it: what was
  refused, what still plays, why, the fix and the cause. It said only
  "Problem: Could not load …", and the rest had to be looked for in
  **Details**. See
  [the window on Linux](docs/use/plugin-window.md#on-linux).
- Plug-in window on Linux (VST3-13): in a host window with less room than
  its controls need, the GTK 4 window program keeps the controls' size and
  shows what fits of them. It laid them out in the room it had, and GTK 4.22
  wrote a warning each time ("Trying to measure GtkGrid … for width of 258,
  but it needs at least 286"), as it did in the first second of REAPER 7.86
  opening the window on a desktop at 125% and at 200%.
- Building from source (VST3-13): the Qt 6 window program compiles with
  GCC 16. `plugins/window/qt6/main.cpp` called `_exit` without including
  `<unistd.h>`, which GCC 15's library happened to bring in and GCC 16's
  does not.

### For contributors

- Releasing (HOST-31): four faults that jrp's audit of 1.6.15 found in the
  Mac release smoke test and its scripts are fixed.
  - `scripts/mac_smoke.sh` run again in the same folder emptied the
    earlier run's results and log, removed its `work` folder, which
    holds the project saved with the previous release, and wrote over
    the tester's own Convolver log as that run had kept it. It now moves
    these, with that run's other results, into a folder named
    `earlier-` and the date and time before it writes anything; when one
    cannot be moved it puts the rest back and stops. See
    [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release).
  - The window by script counted a refused filter as said whenever a new
    line of the window held the word "playing", "not playing" too. It now
    needs a line that names the file as not loaded and a line that says
    "Still playing" with the name of the filter before it. The render
    that shows the echo playing on is as it was.
  - The trial's check of a filter in a host at another sample rate
    passed on any Status that did not begin "Loaded", so on one that
    could not be read as well; on jrp's Mac it had passed on "Waiting
    for host". It now passes only on "Mismatch", is skipped with its
    reason on "Waiting for host", which a host that plays nothing shows,
    and fails otherwise.
  - The trial's warning about a sound output that does not offer 48 kHz
    read a range of rates, such as 44100-96000, as one name, and lost
    the output's row when the same device was also the default input.
    It now reads ranges and keeps both rows; the rate is still put back
    once for a device.
- Tests (TEST-39): The FFT planning and PipeWire configuration tests stop
  if Python would skip their assertions. Both could report success even
  when every command failed.
- Release checks (REL-66): the package checks in `tests/release/` that use
  `assert` now refuse to run under Python's `-O` option or `PYTHONOPTIMIZE`,
  which leave every assertion out: `lv2_bundle.py` then reported a library
  with none of the 15 plug-ins as matching. No workflow or script turns that
  option on, so no release was checked that way. `lv2_bundle.py` also checks
  the version of each LV2 plug-in instead of counting the declarations in the
  whole file, which passed a bundle where one plug-in declared its version
  twice and another not at all; 1.6.15's plug-ins each declare it once
  ([candidate checks](docs/develop/testing.md#plug-in-candidate-checks)).
- Releasing (HOST-31, step 5): the release evidence that
  `scripts/release/evidence.py` drafts now reads what the smoke test's
  scripts wrote. It sets every finding of the script in REAPER beside the
  tester's answer to the same question and names the ones that differ,
  reports Convolver's window by script with the review of its pictures
  left to write, and lists the look list's answers with the entries that
  leave the page once the release is published. A window part that left
  no pictures, and a look list not asked in a run that should have asked
  it, are listed as missing evidence. See
  [drafting the release evidence](docs/develop/releasing.md#drafting-the-release-evidence).
- CI (HOST-31, step 5): the Mac release smoke test is rehearsed on a CI
  Mac. `scripts/smoke/rehearsal.py` runs `scripts/mac_smoke.sh` itself,
  unchanged, on a run's own unsigned Mac packages, with stand-ins for the
  tester and for signing, over the newest published release older than
  the packages, and fails when a check that a runner can
  pass did not. The candidates workflow's new `smoke-rehearsal` job runs it in
  the overnight full CI, with REAPER installed on the runner, and when the
  workflow is started by hand with `rehearse_smoke`. A change to the smoke test or its scripts
  is rehearsed on its branch before it is marked ready, and a
  release-notes pull request names the rehearsal that passed on what the
  tag will hold. See
  [rehearsal on a CI Mac](docs/develop/host-testing.md#rehearsal-on-a-ci-mac)
  and the
  [plan](docs/project/plans/2026-12-28-unattended-smoke-test.md#what-step-5-adds).
- Plug-ins (PLUG-139): on macOS the triangles of Technical details, More
  about this filter and Decay times by band carry their names in the
  window's own accessibility tree, which the release smoke test keeps. A
  program outside was already given them, as another program's accessibility
  query on a CI Mac showed (VoiceOver itself was not run): a control's view
  and its cell each have a label, and only the view's was set. See
  [the adapter contract](docs/develop/plugin-contract.md).
- Host testing (HOST-31, step 4): a change that alters what a plug-in
  host shows now says in its change fragment, under **Host look**, what a
  person should see once in a real host: one journey that starts with its
  TODO ID and ends with the question the tester answers.
  `scripts/fold_changes.py` checks each entry and gathers them on
  [what to look at in a host](docs/project/host-look.md), and the
  release smoke test's new part L fetches that page from the commit under
  test and asks each entry after part N, in the window and extended runs.
  Every other question is asked as before. See
  [the form](changes/README.md#the-form),
  [the look list](docs/develop/releasing.md#the-look-list) and the
  [plan](docs/project/plans/2026-12-28-unattended-smoke-test.md).
- Tests (HOST-31): `tests/smoke_trial_tests.py` no longer fails when its
  temporary folder's name happens to hold 48 or 96 between letters. The
  stand-in hosts read a filter's sample rate out of the whole path, so a
  folder named `tmpx8m48dv6` made the 44.1 kHz echo pass for a 48 kHz
  filter and `test_the_host_part_alone` failed once in Lint on `main`.
  They now read the filter's own name, and every test's folder has such a
  name on purpose.
- Guards (ROBUST-66): checks for cases that no known input reaches, in
  `convolver --combine`, `convolver-stream`, Convolver Doctor and the Windows
  and Linux windows; COM objects and dialogs in the Windows window are
  released when an exception passes.
- Scripts (ROBUST-66): `scripts/stream_player.py` ends a player that ignores
  the request to stop, and refuses an oversized answer; release scripts
  write the source archive whole or not at all and drop a cached download
  with its records after a checksum mismatch; `scripts/nightly.py` accepts
  that a run it cancels has finished; code fences in Markdown are read by one
  helper; `glibc` versions of different lengths compare by number.
- Clean-up (ROBUST-66): shared helpers in `portable/bytes.hpp`,
  `portable/utf8.hpp`, `portable/advice.hpp` and `portable/alignment.hpp`, and
  the LV2 worker's unused outcome removed. The finished Outputs panel plan is
  in `docs/archive/plans/`.
- Host testing (HOST-31, step 3): the release smoke test works Convolver's
  window by script and keeps pictures of it. After the new release is
  installed, `scripts/mac_smoke.sh` runs `scripts/smoke/window_part.py`,
  which loads the installed Audio Unit in a host of the smoke test's own
  (`scripts/smoke/trial_host.m`), in that program's own process, so that
  no macOS permission is needed. The host now plays a clip through the
  unit, so the window shows what it shows in a host that plays, and
  renders the clip for comparison with the command-line tool's. The
  script drops the echo on the window, types a Gain, drops a filter for
  another sample rate and a list of filters, and draws each view in light
  and in dark, Technical details, the refusal and two sizes into
  `window-look.zip` beside the results, with what accessibility says of
  each. The unit there is given a Convolver log of its own, so none of
  the tester's lists, settings or log is read or written. A finding that
  failed is a failed check; no question leaves the smoke test.
  `scripts/smoke/window_compare.py` compares that text with
  what `tests/smoke/window-text.txt` keeps from the last release, and the
  releasing guide says how the pictures and the differences are
  [reviewed](docs/develop/releasing.md#the-window-by-script). See
  [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release)
  and the [plan](docs/project/plans/2026-12-28-unattended-smoke-test.md).
- Host testing (HOST-31, step 2): the release smoke test has a script
  answer in REAPER what a script can. In parts B, E and H of
  `scripts/mac_smoke.sh`, `scripts/smoke/reaper_part.py` starts REAPER with
  settings of its own, saves a project with the previous release, opens
  it in the new one, plays Auto (Estimated), bypasses it, and loads the
  Intel VST3 and Audio Unit under Rosetta. It compares each render with
  the command-line tool's and each bypassed render with the clip itself,
  reads the version, sample rate and processor from the Convolver log,
  and uses no macOS permission to control other programs. For now every
  question is asked as well and the results hold the script's finding
  beside the person's answer: its answers stand for a person's
  (`SCRIPT_STANDS` in `mac_smoke.sh`) only after its first run on jrp's
  Mac has agreed with him, by a change he agrees. A finding that failed
  is a failed check either way. `scripts/release/evidence.py` lists the
  findings beside the answers, and once they stand takes a passed one
  under a question's key as that question's answer and leaves out a
  host test whose finding failed. The window run gains part N, one step by hand for each feature
  merged since the previous release that nobody has tried in a real
  host, and a preset of two filters to compare is checked by the script
  through a save and a reopening. See
  [smoke test for a release](docs/develop/host-testing.md#smoke-test-for-a-release)
  and the [plan](docs/project/plans/2026-12-28-unattended-smoke-test.md).
- Tests (TEST-37): `native.response_worker` counts the analyses of two
  compared filters once both are done. It counted as soon as the playing
  filter's was ready, which is also when the other's starts, so on the macOS
  runner of 29 December 2026 the other, a one-sample filter, was finished
  first and the overnight run failed with "in one go: 2". The test still fails
  if the playing filter's analysis is cancelled for the other's or
  the other's is done first. The plug-ins are unchanged.
- Host testing (HOST-31): a trial of an unattended release smoke test.
  `scripts/smoke_trial.sh` runs once on a Mac, asks nothing and needs no
  macOS permission to control other programs: REAPER does a script's
  commands one at a time (`scripts/reaper/serve.lua`), so renders at 48 and
  96 kHz, a reopened project, six outputs and Undo are measured instead
  of asked about, and its window with Convolver is pictured; and
  `scripts/smoke/trial_host.m`, a host of the trial's own for the installed
  Audio Unit, works Convolver's window from inside its own process (the
  views, a dropped filter, the Gain box's keys, a list at three sample
  rates). jrp's run on macOS 27.3.1 passed 66 checks and failed none
  with no permission given; three pictures were skipped. The smoke test itself is unchanged. See
  the [plan](docs/project/plans/2026-12-28-unattended-smoke-test.md) and
  [trial of an unattended run](docs/develop/host-testing.md#trial-of-an-unattended-run).
- EDGE-20: `HostMeters::inputs` holds each input's peak and its samples at full
  scale, and the encoding of the meters is 5.
- Tests (EDGE-2): `au.editor` takes the window through sizes of the host's own,
  across the width where Speakers fits beside Response, and checks that the
  view never answers with a size of its own.
- EDGE-4: a blind comparison is kept with the filters held and in no saved state,
  and `host_report()` itself hides what would tell the two apart. The encoding of
  a comparison's edits is 3, the report's is 14 and the levels' is 4. See
  [comparing from the window](docs/develop/plugin-contract.md#comparing-from-the-window).
- Tests (EDGE-4): `native.blind_comparison`, and `blind_comparison` in both
  windows' tests.
- VST3-53: `ScreenReaders::menu_closed()` raises the focus event, which
  `vst3.editor` listens for. What Narrator says after a menu, with and without
  a delay, was measured
  ([record](docs/archive/reviews/2026-12-28-reaper-size-and-narrator-after-menus.md)).
- PLUG-132: `end_label_room()` gives both windows the names' room, and
  `curve_names()` in `vst3.editor` reads the drawn plot on macOS and Windows.
- EDGE-4: `HostRequest::followed` marks a file that Auto-Reload read, and
  `HostBankHead::before` a comparison of two versions, which no state holds: a
  project saves the version that plays, as loud as it is heard. The Audio Unit
  has `follow_property` for it, and the report's encoding is 12. See
  [comparing from the window](docs/develop/plugin-contract.md#comparing-from-the-window).
- Tests (EDGE-4): `native.file_versions`, and `file_versions` in the VST3 and
  Audio Unit adapter tests and both windows' tests.
- EDGE-2: `portable/response_comparison.*` holds the figures and words of a
  difference. `ResponseAnalysis` keeps the results of the filter that plays and
  of the one compared with it, so a switch analyses nothing. The Audio Unit's
  window reads the second with `other_response_property`, and the encoding of
  an analysis is 3.
- CI (CI-145): when a package download runs out of time on Ubuntu 22.04, which
  builds the Linux packages, `apt_install.sh` stops it before trying another
  mirror. That system's `sudo` ignores a signal from its own process group, so
  the time limit around it left `apt-get` running with apt's lock, and both
  later tries failed at once (28 December 2026). A stalled package index was
  not stopped at all. The limit now runs under `sudo`
  ([dependency caches](docs/develop/ci.md#action-versions-and-dependency-caches)).
- `native.null_test` checks the null test's reference script and its files
  (EDGE-5). A documented command marked as run by the release checks may now
  set `--block-size` or `--gain-db`, and a comparison may be marked as one
  that must find a difference.
- Workload measurements (EDGE-5): `convolver_callback_benchmark --scenario
  state` gives the size of the plug-in state that saves a filter, and
  `workloads.py` records it for each workload instead of working it out from
  the number of samples. The figures of 28 December 2026 are in
  [their record](docs/archive/reviews/2026-12-28-edge-5-workloads.md).
- Records (EDGE-12): the item closes on the compact packing already built.
  A filter above 64 MiB is still refused with the reason, and no storage
  above the limit is planned
  ([when a filter does not fit](docs/use/plugin-filters.md#when-a-filter-does-not-fit)).
- Records (DOC-114): jrp's eleven answers of 28 December 2026 on the items
  that waited for a decision, and what the weekend's release leaves out,
  are in the decisions log. The Linux window's
  Response, Speakers and Details are parked as EDGE-28
  ([deferred items](docs/project/deferred.md#parked-platform-and-format-work)).
- VST3 plug-in (VST3-54): the guide now says that a host built on JUCE can go
  on showing an earlier **Gain**, and rarely play it, when Status changes just
  as automation ends ([hosts built on
  JUCE](docs/use/plugin-hosts.md#hosts-built-on-juce)). JUCE reads the
  plug-in's values again without first delivering those it still holds; one
  added line in JUCE cures it. Convolver is unchanged
  ([what was measured](docs/develop/plugin-testing.md#pluginval-in-a-random-order)).
- Tests (TEST-32): pluginval, an independent plug-in host, now opens the
  Linux plug-in window in CI, once with the Qt 6 and once with the GTK 4
  window program, and changes parameters while it is open
  (`vst3.pluginval.qt6`, `vst3.pluginval.gtk4`). The tests also check that
  the window was on the screen, which pluginval does not look at
  ([pluginval](docs/develop/plugin-testing.md#pluginval)).
- To do (VST3-54): a new item for a Gain change that pluginval, in a random
  test order, shows being lost when Convolver's Status changes; it does not
  need the window ([TODO](TODO.md)).
- Workflow (DOC-113): a pull request no longer edits `TODO.md`. Its fragment's
  **Done** line finishes an item that is still open there, and
  `scripts/fold_changes.py` takes the open item out when it folds, then lists
  what is left to edit by hand: the lines that still name a finished item, and
  the items a fragment only advanced. Merges go in rounds, with a fold a day,
  and the macOS and Windows windows take one pull request a day, built group
  on group. See [recording progress](docs/develop/workflow.md#recording-progress-in-todo),
  [change fragments](docs/develop/workflow.md#change-fragments),
  [full CI runs](docs/develop/workflow.md#full-ci-runs) and
  [merging](docs/develop/workflow.md#merging-and-afterwards).
- Tests (TEST-36): `fuzz_host_transitions` restores the state Convolver saved,
  as a host does, with the loudness and delay it worked out for a pair of
  filters. It restored the state as first given, so every restore measured
  both filters again, and an overnight input with dozens of restores passed
  the 2-second limit. That input is now a regression input; under the
  sanitizers it takes 0.2 s instead of 6.6
  ([overnight fuzzing](docs/develop/testing.md#overnight-fuzzing)).
- Tests (TEST-35): `native.engine_stress` judges an error against the peak of
  the largest part one route gave the output, where that is higher than the
  output's own peak. The overnight soak of 28 December 2026 failed on a random
  filter whose path reached one output at 0.176 and again at -0.175: the
  error, one 32-bit rounding step of what was added up, was 1.4e-5 of the
  little that was left. The limit is still 1e-5, and three fixed cases of
  routes that nearly cancel run every time. The engine is unchanged
  ([native production tests](docs/develop/testing.md#native-production-tests)).
- CI (CI-144): the overnight soaks build with PFFFT, the backend the Linux and
  Windows plug-ins ship with, as their documentation said. They had used FFTW,
  which `AUTO` selects in a build without a plug-in
  ([overnight soaks](docs/develop/testing.md#overnight-soaks)).
- EDGE-20: `native.aligned_copy` checks the copy's text, that it sounds as the
  settings did, and every refusal; `aligned_copy()` in both windows' tests
  saves and uses one.
- Plug-in window on Linux (VST3-55): with GTK 4.6, **Rename** chosen a second
  time could show the filter's name without selecting it, so that what was
  typed was added to the old name ("xyhalf.cfg" for "xy"). Not in a release:
  the box came with EDGE-4. As it opened, the box gave the X server its old
  selection back and took it again for the new one. Where both had the same
  millisecond, GDK took the first for the loss of the second and selected
  nothing. The GTK 4 window now lets go of the selection as the box closes.
- VST3-55: shown with Ubuntu 22.04's GTK 4.6.9. A program of a few lines lost
  the selection in 506 of 1,500 openings, and in none once it let go first.
  In the plug-in's window the two were more than a millisecond apart here:
  with the X server's time read in steps of 20 ms, 9 of 12 openings went
  wrong before the change and none of 12 after it, also where the box had been
  closed by a question of the plug-in's (**Reset All Alignment…**). GTK 4.14 did not give the
  selection back in the same program and never lost it.
- VST3-55: found through `window.face.gtk4.100`, `.150` and `.after-qt6`, which
  failed together on GitHub's Ubuntu 22.04 (`c1e1b6e`, 28 December 2026) at
  "timed out waiting for the name typed". That run did not say what the box
  held, so that this was its cause fits and is not shown. The step now says
  what the box holds and which control has the keyboard.
- The report behind the plug-in windows and Copy Diagnostics is in three
  parts (PLUG-104): `host_report.cpp` assembles it, `host_report_codec.cpp`
  turns it and the output meters into bytes for the Audio Unit's window and
  back, and `host_report_text.cpp` writes both as text. Each has its own
  header. The code moved without edits, so audio, saved state, the bytes and
  every message are as they were. The preset reader needs only the text
  part, so the fuzz targets no longer contain the assembly or the gain
  rules, and a pull request that changes only those no longer runs them.
  See the [implementation map](docs/develop/architecture.md).
- EDGE-4: the messages between the Linux plug-in and its window programs are
  version 7. The summary carries the two filters' rows and the filter menu.
  Each control has an act, an encoded `ComparisonEdit` that the program sends
  back unread (`Kind::act`), and `Kind::load_beside` loads a file to compare
  with. `window::Asking` keeps Clear Matching's question too
  ([the plan](docs/project/plans/2026-12-22-linux-plugin-window.md#the-two-filters-in-the-small-window)).
- EDGE-4: `window.face.*` compares two filters in each window program with the
  mouse and the keyboard, and `vst3.editor` on Linux works the same against the
  real plug-in, with late and malformed acts.
- Tests (TEST-34): on Windows `vst3.editor` and `vst3.pluginval` no longer run
  at the same time. pluginval's window could take the keyboard focus from the
  window test's, which failed once in CI with "a smoothing chosen with the
  keys". Repeated on a Windows runner, the Plot options step failed in 1 of 60
  rounds beside pluginval, with pluginval's window active, and in none of 120
  without it. The step now says what has the focus. The plug-in and what the
  test requires are unchanged
  ([causes of intermittent failures](docs/develop/ci.md#intermittent-failures)).
- Tests (TEST-33): `tests/au/remote_view.swift` prints each stage as it starts
  (making the unit, its view, the window, the controls, the picture, the
  resizes) with the time, names the stage it waits in when it ends without a
  result, and says when its own main thread is what stopped. The 90-second
  limit is unchanged
  ([the Audio Unit's window](docs/develop/plugin-testing.md#plug-in-format-tests)).
- Tests (EDGE-20): `vst3.upgrade` also opens a REAPER project that the
  published 1.5.0 saved with speaker settings (state version 7): names, trims,
  delays, polarity, a mute and **Never play unfiltered sound**. The current
  build differs from 1.5.0's own render by 5.2e-08 at most, where 1e-05 is
  allowed
  ([files from released builds](tests/upgrade/README.md)).
- CI (CI-85): three weeks of the reduced scope for pull requests with
  portable code only, measured. Each used 5.8 macOS runner-minutes on average
  where one used 41.6 before, and none of the 47 merged brought a macOS or
  Windows fault to `main`
  ([the count](docs/archive/reviews/2026-12-28-ci-85-portable-scope.md)).
- Tests (CI-82): `vst3.lifecycle` and `au.lifecycle` run with the Convolver
  log's file off, except on Windows. Writing it was most of their time on
  macOS: the same sequences take 1.3 s instead of 6.8 s, and 2.0 s instead
  of 6.5 s, on one Apple silicon runner. The largest cost left, in the
  command-line tests of the sanitizer builds, is AddressSanitizer's own start:
  0.1 s for each program they run
  ([where the time goes](docs/archive/reviews/2026-12-28-ci-82-macos-test-time.md)).
- Release scripts (CI-114): the oldest macOS version the packages support is
  written once, in `CMakeLists.txt`. `scripts/release/contract.py`'s
  `macos_target()` reads it there for the dependency builds, the candidates
  and the check of a finished package, and a test compares the installer's
  minimum with it.
- `scripts/helpers.py`'s `image_files()` finds the images of a Markdown page
  for both `ci_scope.py` and `package_docs.py` (CI-114). An address with a
  title, a space before it, angle brackets or the other kind of quote inside
  it is now read the same way by both. The packaged guides refuse an image
  whose address they cannot read, where they left it out before; no guide
  has one.
- Backlog (DOC-112): [TODO](TODO.md#execution-priorities) groups its open
  items into changes that can be taken together, and says which groups can be
  built unattended and in what order, which wait for a decision from jrp and
  which for a check by a person. CI-114, EDGE-21 and EDGE-22 now say what is
  really left, and TEST-33 records an Audio Unit test that once gave no result
  in time.
- VST3-13: the three faults are from jrp's trial of 1.5.0's source on his
  Ubuntu 26.04 desktop on 27 December 2026 (GNOME on Wayland, Orca 50,
  GTK 4.22, GCC 16.2, Ardour 9.0 and REAPER 7.86). `window::Said` adds the
  lines under a problem's headline, each as a sentence, as far as they fit
  the 1024 bytes the summary gives what is said. What a load did to the
  speakers closes the text as before, keeps its room there and is said
  once, also where the window shows it under the problem's own note.
  `says` in `vst3.editor` has the whole refusal, a text of several lines,
  a cause that fits to the byte and one a byte too long, and a problem
  with a note of its own; the Orca journeys require the whole refusal in
  one go.
- VST3-13: the GTK warning came here, with GTK 4.22, whenever the window
  was given less width than its controls need (560 by 420 pixels at a scale
  of 2, 300 by 420 at a scale of 1), and with the change at none of the
  sizes tried. That REAPER gives such a window until it has granted the
  size the view asks for is suspected from the widths in jrp's log (258 and
  256 are 560 pixels at a scale of 2, less the margins) and was not shown
  in REAPER. The window journey gives the GTK 4 program a third of its
  least width and reads what GTK wrote of sizes from the errors of the host
  and its window programs (`Host.complaints()`). GTK 4.14 writes nothing in
  that case, so the step tells with GTK 4.22 (the `Linux window prototype` job,
  whose machine has it today). The check
  it replaces, for a box given a negative size, read the host's lines,
  where the programs' errors have not gone since they were given a file of
  their own: it could not fail.
- VST3-13: the overnight newest-GCC job builds the native targets and not
  the Linux window programs, which is why GCC 16 was first met on a
  desktop. Here both programs, the plug-in and their tests were built with
  GCC 16 in an Ubuntu 26.04 copy, with warnings as errors.
- VST3-13: the Qt journeys of one run with Qt 6.2.4 (`candidates
  (ubuntu-22.04, linux-x86_64)`, on `main` at v1.5.5 and on this change,
  28 December 2026) each stopped at "the host got the file dialog's keys",
  with one Tab at the host; the same job passed ten minutes earlier. The
  window takes the keyboard back a tenth of a second after its file dialog
  closes, as designed, and a key before that is the host's. The step for
  the speakers' notice pressed Tab once the toolkit said a control had the
  keyboard, which Qt 6.2 says while the host still has it. It now waits for
  the X server to say so, as the step for the keyboard after a dialog does,
  and requires at once that the host got no key. With the wait taken out
  and Qt 6.4, a Tab pressed at once went to the host in one run of two.
  Not shown with Qt 6.2 itself, which no machine here has. The guide and
  TODO's limitations table now state that a key pressed in that moment
  goes to the host.
- Plug-in window on Linux (VST3-13): the published 1.5.0 x86-64 package
  passed in REAPER 7.86 and Ardour 8.4.0 on a machine with no screen, with
  the Qt 6 and the GTK 4 window program: the keyboard, files, settings and
  saved projects. With no display both scanned it, and REAPER rendered. With
  jrp's trial of its source, built for 64-bit Arm, on an Ubuntu desktop, that
  is what the item waited for
  ([record](docs/archive/reviews/2026-12-27-release-evidence-1.5.0.md#the-linux-window-by-architecture)).
- Tests (TEST-32): a new item for pluginval's editor tests on Linux, which
  still pass `--skip-gui-tests` although the plug-in now has a window there.
- Releases (REL-3): 1.5.0 was published on 27 December 2026. The changelog
  has its heading, and the README, the status page, TODO, the signing guide,
  the features page and the
  [host compatibility](docs/project/host-compatibility.md) page name it.
  The status page keeps 1.5.0's results; 1.4.99's, and its candidate runs,
  moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.5.0, its LV2 and Audio Unit state included, which match 1.4.99's byte
  for byte, their records apart
  ([files from released builds](tests/upgrade/README.md)).
- Static analysis covers the VST3 adapter and the Linux window (CI-143):
  the VST3 workflow's address-sanitizer jobs run the checks in `.clang-tidy` on the
  sources in `plugins/vst3/` and `plugins/window/` that a Linux build
  compiles, after their tests, as the LV2 workflow does for its adapter.
  Headers in `plugins/` are analysed through the sources that include them,
  and each source is analysed once, though the build compiles the adapter a
  second time for its tests.
  The sources gave eight reports and none was a defect: one line of the
  GTK program reads its environment variable once instead of twice, the
  type thrown inside `write_state()` has `std::exception` as its base, and
  five lines state why the report does not apply. The Windows and macOS
  windows and the Audio Unit are still not analysed, as only their own
  platforms compile them. See
  [formatting and analysis](CONTRIBUTING.md#formatting-and-analysis).
- `HostFilter` (EDGE-4): holds a second filter, restores and saves both, and
  gives `HostProcessor` the pair in one step
  ([restoring a pair](docs/develop/plugin-contract.md#restoring-and-saving-a-pair)).
- The window's comparison (EDGE-4): shared in `comparison_view` and
  `comparison_edit`, drawn by each window
  ([comparing from the window](docs/develop/plugin-contract.md#comparing-from-the-window)).
- Releases (REL-3): 1.5.0's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 52166865513, its full CI and jrp's
  extended run of the guided Mac smoke test, is in
  `packaging/evidence/1.5.0.json` and its
  [record](docs/archive/reviews/2026-12-27-release-evidence-1.5.0.md):
  31 of 31 automatic checks, 57 guided answers ok, twelve skipped and none
  failed, the published 1.4.99 upgraded and its project reopened. The record
  also holds jrp's Windows checks in REAPER and Audacity, passed but for one
  announcement Narrator did not say (VST3-53), and jrp's trial of the tagged source's Linux window on Ubuntu
  (64-bit Arm), apart from the x86-64 package (VST3-13).
- EDGE-20: the messages between the Linux plug-in and its window programs are
  version 6. The summary carries the speakers' words, the box and the buttons
  beside the message, and `Kind::press` says which was pressed, under the
  number of the question it answers. `window::Asking` keeps the question in
  the plug-in, so a late or second answer changes nothing, and a question whose
  answer would now do something else is asked again.
- EDGE-20: `window.face.*` works the box, both questions and a load's notice in
  each window program, and `vst3.editor` on Linux the same against the real
  plug-in, with late answers, a load, a restored project and a host that
  removes the view as the project changes
  ([the plan](docs/project/plans/2026-12-22-linux-plugin-window.md#the-speakers-in-the-small-window)).
- EDGE-20: the Linux window programs look five times, 60 to 180 ms after a
  click, for a host that took the keyboard back, where they looked once at
  60 ms. `window.face.qt6.orca` failed once on GitHub at that step
  (`5f74658`), and a test host that is 50 ms slower failed in both programs
  every time; the journey now has that step (`keys later`).
- EDGE-20: with Qt 6.2 the window journey took the entry of a closed menu for
  the control with the keyboard, because Qt 6.2 says so of it. It now prefers
  any other control that says so.

## [1.5.0] - 2026-12-27

### Added

- VST3-13: the VST3 plug-in on Linux has a window: **Choose Filter…**,
  the filter's name and description, the status, any problem with what
  still plays and the fix, **Bypass**, and Gain, Gain mode, Mix and
  Latency. It is smaller than the window on macOS and Windows (no
  Response, Speakers or Details). A small program in the plug-in's bundle
  draws it with the Qt 6 (6.2 or later) or GTK 4 (4.6 or later) already
  on the computer; the package holds neither, and without them the
  plug-in works as before through the host's own controls
  ([the window on Linux](docs/use/plugin-window.md#on-linux)).
- Plug-in windows (EDGE-20): line up speakers while you listen. On macOS and
  Windows, **Show: Speakers** (or **Outputs**) has **Mute** and **Solo** for each
  output, a level bar, and one box to set the selected output's trim (−24 to
  0 dB), delay (up to 50 ms), polarity and name. You hear a change at once,
  with no gap or click. It applies under Bypass too, never makes a speaker
  louder than the filter does, stays when you load another filter and is saved
  with the project. A project saved with any of these cannot be opened in
  Convolver 1.4.99 or earlier. See
  [line up speakers while listening](docs/use/line-up-speakers.md).
- Plug-in windows (EDGE-20): **Never play unfiltered sound**, a tick box in the
  same view, protects a driver connected directly whatever the filter: Bypass
  is then silent and Mix adds nothing unfiltered. See
  [crossovers, Bypass and Mix](docs/use/crossovers-and-bypass.md#never-play-unfiltered-sound).
- Plug-in windows (PLUG-119): with no filter loaded, the window says "Choose
  a filter to start." and has **Choose File…** and **Try an Example** side by
  side. Before, the examples were reached only through the Choose Filter
  menu. See [with no filter loaded](docs/use/plugin-window.md#with-no-filter-loaded).
- Plug-in windows (PLUG-119): when Convolver has run late several times, so
  that the sound may have clicked, a notice says so and suggests a larger
  Latency. See
  [when Convolver runs late](docs/use/plugin-window.md#when-convolver-runs-late).
- Plug-in windows (PLUG-119): Response, Speakers and Details fade out at the
  edge that has more beyond it, so it is plain that they scroll.
- Plug-in windows (PLUG-119): a filter file that would play more than 12 dB
  too loud at the default Gain now starts in Gain mode Auto (Estimated), and
  the window says so. It happens only when you choose the file in
  Convolver's window with Gain at 0 dB and Gain mode Manual. Reopened
  projects, presets that hold settings, Reload and the host's own controls
  keep the level they had. See [Gain mode](docs/use/plugin-settings.md#gain-mode).
- Guides (DOC-109): [Crossovers, Bypass and Mix](docs/use/crossovers-and-bypass.md)
  explains why sound that has not been through the filter can damage a
  tweeter, when Bypass and Mix play silence instead, which crossovers
  Convolver cannot recognise, how to check your own filter and how to stay
  safe.

### Changed

- Plug-in windows (EDGE-20): Response draws each speaker with its trim, delay
  and polarity, and a muted one faintly.
- Plug-in windows (EDGE-20): Speakers has a row for every output, where it
  listed 16 and counted the rest. The rows' text can no longer be selected;
  **Copy Diagnostics** has the settings.
- VST3 plug-in (VST3-39): encode UTF-8 text directly to UTF-16 `String128` in `plugins/vst3/text.hpp` without using the VST3 SDK's shared stateful `StringConvert`.
- Plug-in windows (PLUG-119): the notice that Convolver has run late shows
  when three blocks run late within ten seconds, and goes after ten seconds
  without one, so a stray late block brings no lasting warning. **Processing
  time** in Details still counts them all. See
  [when Convolver runs late](docs/use/plugin-window.md#when-convolver-runs-late).
- Plug-in windows (PLUG-119): a reverb whose fade is cut short now says only
  "Estimated decay time 1.9 s." **More about this filter** says which part of
  the fade the estimate comes from.
- Plug-in windows (PLUG-119): Response gives the plot much more room.
  **Plot shows** is now in **Plot options**; the words under the plot appear
  only while what you hear differs from it; and the selected speaker's level
  is in Speakers only. See
  [the window](docs/use/plugin-window.md#what-the-window-shows).
- Plug-in windows (PLUG-119): for a reverb, Response now says in one sentence
  how long it takes to fade, such as "Fades by 60 dB in 1.9 s." It gives an
  estimate where the fade is cut short, and the reason where there is no
  reliable one. The figures are in More about this filter.
- Plug-in windows (PLUG-119): Latency is one small grey line at the foot of
  the window.
- Windows (PLUG-119): where the examples are missing, **Try an Example** is
  dimmed and names the folder that was checked. Before, it was left out.
- `convolver --inspect`, `--validate`, `--pipewire-config` and `--compare`
  report a mistake on the command line as rendering does (DIAG-56): the
  problem, its cause where that helps and a fix, with exit status 2 as
  before. They printed one line and then the whole list of options, and
  `--compare` said only that it takes two files, whatever was wrong. Now a
  value an option does not take is quoted with the range it must be in, two
  options that cannot be used together are both named, an option one of
  these modes does not have is named, `--compare` says how many files it was
  given or which option it does not take, and `--compare` after another
  option says that it must come first. `--help` after the mode still
  prints its options. An option given twice still keeps its last value, and
  a second `--inspect`, `--validate` or `--pipewire-config` is still
  refused. See
  [exit status](docs/use/command-line.md#exit-status).
- macOS plug-in window (PLUG-99): **Copy Diagnostics** and **Show Log in
  Finder** in the **Details** tab now use macOS's small control size and small
  font so **Choose Filter** stands out as the primary action, leaving the
  **Technical details** disclosure and its label unchanged. See
  [the plug-in window](docs/use/plugin-window.md).
- Plug-in window (PLUG-118): **Copy Diagnostics**, the problem box's copy
  button and **Plot options** now keep their titles and accessible names after
  a copy instead of turning into "Copied" for two seconds. The confirmation
  appears in a quiet status label beside (or beneath, in the problem box) the
  button without moving any control, and VoiceOver and Narrator announce the
  result. See [the plug-in window](docs/use/plugin-window.md).
- Changing filters while audio plays (EDGE-4): the sound no longer drops out.
  The old filter plays on until the new one has heard the music it depends
  on, for as long as the new filter lasts and at most 3 seconds, and then
  they crossfade. Before, the new filter faded in at once with nothing to
  play from: a linear-phase filter of 65,536 taps was silent for about 740 ms
  and a room correction dropped by 46 dB. This holds for Choose Filter,
  Reload, Auto-Reload and presets, in every format. The Convolver log says
  when the new filter plays. See
  [replacing a filter](docs/use/plugin-filters.md#replacing-a-filter).
- Plug-in windows (PLUG-119): choosing Manual in Convolver's window now keeps
  the level you were hearing: Gain takes the gain that Auto (Estimated) or
  Clip-safe (Static) worked out, and a note gives your earlier Manual gain.
  Before, the level jumped to the Gain set earlier. Where Manual cannot go as
  low as the gain that was playing, Gain mode stays as it was and the window
  says why. The host's own controls still change only what you set. See
  [Gain mode](docs/use/plugin-settings.md#gain-mode).

### Fixed

- PLUG-131: a Gain of 0 dB reads 0 in the VST3 plug-in's windows in a
  host that keeps settings in single precision. Ardour gave 0 dB back as
  7.15e-07 dB and the windows' Gain box showed "0.000001", while Status,
  the log and the sound already took it as 0 dB. The windows now read
  Gain as the processor does, so a Gain within 0.00001 dB of 0 is 0 dB
  in all of them.
- Plug-in window on Windows: **Copy Diagnostics** and **Copy Data** wait up to
  a quarter of a second for another program that holds the clipboard, instead
  of saying at once that the copy failed.
- Plug-ins (ROBUST-64): a line written to the Convolver log while the host was
  shutting down could read memory already freed. The log now works until the
  process has ended.
- Audio Unit (ROBUST-64): Status is updated at once when Mix reaches or leaves
  0%, as it already was at 100%.
- LV2 plug-in (ROBUST-64): restoring a project whose saved filter path has the
  wrong type now tells the host so, instead of reporting an unknown error.
- Command line (ROBUST-64): a sound file that cannot be opened is explained in
  the same words as in the plug-ins, and a folder given in its place is named
  as one.
- Packaged guides (ROBUST-64): the PowerShell example that writes a RAW filter
  ([configuration examples](docs/use/configuration-examples.md)) no longer
  has part of its command turned into a link.
- User guides (ROBUST-64): correct the short names VST3 hosts show for Gain
  mode and Latency, the command line's default latency and its number of modes.
- Windows VST3 window (PLUG-124): opening on a monitor scaled differently from
  the primary display now sizes the initial window in the target monitor's
  pixels instead of converting at the primary display's system DPI before
  attachment. See [the plug-in window](docs/use/plugin-window.md).
- Diagnostics (DIAG-54): a kept configuration list that does not suit the
  host's sample rate or channels now reports every kept entry's sample rates,
  channel layouts and longest filter in the **Filter** facts, matching an
  unchosen list instead of describing only the first entry. See
  [troubleshooting](docs/use/troubleshooting.md).
- The Response view's Decay plot draws each point of a decay curve at the
  frame the analysis took it at (ROBUST-63). A point was up to one frame
  early, about 21 microseconds at 48 kHz; the levels and the decay times
  were already right.
- `convolver --fft-wisdom FILE` says what is wrong with a wisdom file it
  cannot use, and what to do (DIAG-55): an empty file, a file that is not
  FFTW wisdom or that another version or build of FFTW saved, one over
  1 MiB and one the system cannot read each name the file, the cause and a
  fix. They said only "invalid FFTW wisdom" or "FFTW wisdom file exceeds
  1 MiB". See [FFT tuning](docs/use/command-line-fft-tuning.md).
- VST3 (VST3-41): a host that releases the plug-in only while the host itself
  is quitting no longer makes it read memory already freed, which could crash
  the host as it closed.
- Plug-ins and the library (VST3-41): a filter prepared while the process is
  quitting no longer uses FFT tables already freed. This affects the builds
  that keep such tables: those with PFFFT, Ooura or Accelerate.
- Plug-ins and `convolver-stream` (PLUG-130): Bypass and a Mix below 100% no
  longer send full-range sound to a tweeter when a crossover has as many
  inputs as outputs, such as a stereo two-way laid out as 4 in, 4 out. They
  now pass the input only through a filter that feeds every output from the
  input of the same number, less than 40 dB weaker than all that output plays;
  with any other filter Bypass is silent and Mix stays at 100%. Projects saved with one follow this when they reopen, and so
  do filters that protect nothing but swap channels, copy one input to several
  outputs or leave an output unfed. **Convolver still cannot recognise** a
  crossover that sums several inputs into every output, one driver's filter
  by itself, or a filter that feeds each driver from its own input: leave
  Bypass off and Mix at 100% with those. See [bypass](docs/use/plugin-settings.md#bypass).
- User documentation (DOC-107): the Windows section of
  [Convolver's window](docs/use/plugin-window.md#on-windows) now says the
  **Show** bar has three buttons (**Response**, **Speakers** / **Outputs** and
  **Details**) rather than two.
- `convolver --help` (ROBUST-50) no longer shows `--block-size` as if
  `--tune-fft` needed it, and names `--fft-time-limit` beside `--fft-plan`
  there. See [the command line](docs/use/command-line.md).
- **Status after a refused file** (ROBUST-49): when a kept filter did not suit
  the host, another file was then refused and the host's audio settings were no
  longer known, the Status line at a Mix below 100% said "Load failed, no
  filter plays" where every other view says the plug-in is silent. It now says
  "Silent" too.
- The Windows installer (REL-65) stops before it changes anything when
  Windows will not list the folder that holds the installed version. It took
  the folder for an empty one, installed over it without running the old
  uninstaller, and left behind any file that only the old version had. No
  report of this is known.
- On Windows, Recent Filters and the Response view's choices (PLUG-129) are
  saved when another program, such as a second host or a virus scan, has
  their file open for a moment. That one change was lost. The save is now
  tried for about a tenth of a second.

### For contributors

- VST3-13: `falls-shown-can-run` in `vst3.editor` failed once in CI's
  Ubuntu 22.04 job (`dbc7036`): it wrote the next program's script as
  soon as the first program had recorded its start, and that program,
  which opens its script after recording, took the new script for its
  own and ended with 127. The case now waits until the first program
  is reading its script. With the test's program held for 50 ms
  between the two the case failed in the same way every time, and
  passes with the wait.
- VST3-13: two faults found on 27 December 2026 by driving the build at
  `e1c2cf1` in REAPER 7.86 (x86-64) under Openbox on a cloud machine,
  with both window programs
  ([the record](docs/archive/test-results/2026-12-27-linux-window-keys/README.md#after-the-file-dialog-and-with-no-display)).
  After **Choose Filter…** closed, Space did nothing (0 of 5): the
  keyboard was with REAPER's main window when the dialog had gone, and
  when the plug-in's window took it back REAPER moved it to its own
  window for the plug-in and then to that window's keyboard window, as
  it does after a click. Both programs now look once more 60 ms after
  that take, as they do after a click. The test host answers the
  keyboard coming into its window from a window outside it
  (`keys late`) and can be a window the window manager passes over
  (`tool on`), and the journey's new step fails without the change. And
  REAPER ended with a segmentation fault when it rendered, with no
  display, a project saved with Convolver's window open: it makes an
  X11 window of its own for the view it is offered. With no display
  named (`DISPLAY` not set) the plug-in now offers no view, and the
  Convolver log says why the first time a host asks. Left as it is: a
  `DISPLAY` that names a display that is not there, which the plug-in
  would have to connect to in order to find out
  ([REAPER](docs/use/plugin-hosts.md#reaper)).
- VST3-13: both Linux windows recover the keyboard when REAPER takes
  it back after a click. The [Ubuntu checks](docs/archive/test-results/2026-12-27-linux-window-keys/README.md)
  cover both windows in REAPER, Ardour and Carla. The test host now
  moves the keyboard after the click as well as at the click's time. Each
  program looks once more 60 ms after a click, with a menu's list open
  too, which the Qt program needed after a menu was opened with the
  pointer, and the journey's step that
  measures Gain's box waits for the picture to change before it reads it
  (three GTK journeys on CI had read the value before's).
- Linux window (VST3-13): the
  [plan](docs/project/plans/2026-12-22-linux-plugin-window.md#steps)
  now has the choice of face made and the web page dropped, and its
  step 3, the small VST3 window in the released Linux package, is the
  work in hand. VST3-13 in the open-work list says what it is done when.
- Linux window (VST3-13, TEST-28): jrp ran the fixed prototype's
  automated tests on his Ubuntu desktop on 27 December 2026: twelve of
  twelve on the second run, the two GTK tests that had failed among
  them. In the first run `vst3.editor` was stopped at its time limit
  after its main cases, with nothing reported; the cause was not found
  and it was not reproduced elsewhere
  ([the record](docs/archive/test-results/2026-12-26-linux-window-ubuntu-vm/README.md#the-stopped-test-what-is-known)).
  TEST-28 watches for it, and `vst3.editor` on Linux now ends itself
  ten seconds before CTest's limit, saying which case it was waiting for
  and what each of its processes was waiting in
  ([the Linux window prototype](docs/develop/build.md#the-linux-window-prototype)).
- Linux window (VST3-13): the window programs now show the playback
  settings under the top line, Gain, Gain mode, Mix and Latency, as the
  [plan](docs/project/plans/2026-12-22-linux-plugin-window.md#the-small-windows-settings)
  sets out. The plug-in works out every value and text and the programs
  say only what the user did; a drag is one change to the host, and an
  edit left open ends with the program, the view, a hidden window or a
  restored project. The window opens 560 by 420. Still built only with
  `CONVOLVER_BUILD_LINUX_WINDOW`, so nothing released changes yet.
- Linux window tests (VST3-13): the journey
  (`tests/window/faces_test.py`) uses the settings in both programs, and
  found two faults that are fixed here: a box kept text that was not a
  number, and in the Qt 6 program a double click in the window left the
  keyboard with the host, so that what was typed next went to the host.
  Its list of the windows shown no longer takes a listing that failed
  for an empty one: `xdotool` prints no window at all when one goes
  while it lists them, which let a wait for the file dialog to close
  pass at once. That fits the one failure of
  `window.face.qt6.gtk-dialog` on 27 December 2026 ("the old dialog
  returned with the editor"), whose cause is not otherwise shown.
- VST3-13: the Linux window has the desktop's screen reader say the
  result of a load asked for in it ("Loaded room.wav.", or "Problem:"
  and the headline), and a problem that comes while it is open. The
  plug-in chooses the words; both programs send the accessibility bus's
  announcement (GTK 4 from 4.14, looked up as the program runs; Qt 6 by
  sending the signal on Qt's own connection to that bus, as Qt has a
  call for it only from 6.8). CTest gains `window.face.qt6.orca` and
  `window.face.gtk4.orca` where Orca is installed, and CI's window job
  installs it: the journey with Orca at work, which must say both. With
  Orca 46 it said all twelve loads and problems of the journey in each
  program, and so did Orca 50 with Qt 6.10 and GTK 4.22.
- VST3-13: the Linux window starts the window program that can run. The
  plug-in tries the Qt 6 program and, when it shows before any window
  that it cannot run here (it ends as a program does whose library is
  missing, says that Qt could not start, or is of another version),
  starts the GTK 4 program in its place, in that opening and every later
  one in the host's run; each program is tried once. When neither can
  run, the log names both with what each did, the window says so in the
  host's, and Status stops naming the chooser. A crash, a hang or a host
  window that has gone passes nothing over. `CONVOLVER_WINDOW_FACE` may
  name several programs in order (`gtk4,qt6`). New cases in
  `vst3.editor` (`falls-*`) and the journey `window.face.gtk4.after-qt6`.
- VST3-13: the Linux package is built with the window. Its policy
  (`window_programs` in `packaging/release-policy.json`) names the two
  programs the package must hold beside the VST3 library and the desktop
  libraries each may need; `verify_artifact.py` refuses a package without
  them, with another, or with a toolkit's library needed by the plug-in
  or a tool. The Linux candidate job installs Qt 6 and GTK 4 and runs the
  window's tests with Ubuntu 22.04's. A change to the window's files
  builds the candidates in a pull request, the Linux one alone for a
  change to those files only.
- VST3-13: with Ubuntu 22.04's toolkits (Qt 6.2.4 and GTK 4.6.9), which
  the Linux candidate job builds and tests the window with: one line of
  the Qt 6 program did not compile (Qt 6.2 has no `|` for two of its
  flag types). The GTK 4 journeys failed where the journey misread GTK
  4.6's accessibility list, which says "showing" of a window and of
  nothing in it, calls a menu's button a push button and names a
  dialog's buttons "_Open Open"; the window itself was right. The GTK 4
  program no longer hands GTK 4.6 a debug word that it only complains
  of on the host's standard error (`gl-disable`, taken in ordinary
  builds from GTK 4.8), so with GTK 4.6 GDK readies OpenGL.
- VST3-13: the small window in Ardour 8.4, Carla 2.5.8 and Qtractor
  1.7.1 with both programs, on a cloud machine
  ([the record](docs/archive/test-results/2026-12-27-linux-window-hosts/README.md)).
  In Carla a click in the window left the keyboard with Carla, so Space
  on **Bypass** went to Carla: a window manager that offers the host's
  window the keyboard at every click (Openbox) was answered by Carla,
  which gave it to a window of its own after the window program took
  it (the JUCE library Carla hosts VST3 plug-ins with answers so, as
  its source reads; that was not shown in Carla itself). Both programs now take it again, once for
  each click and at the click's own time; the journey has a step with a
  test host that answers as JUCE does. A new instance's Gain read
  "0.000001" in Ardour: PLUG-131.
- VST3-13: jrp's trial on his Ubuntu desktop (GNOME on Wayland, Ardour
  9.0.0, Carla 2.5.10, Orca 50.3) of the source build at `4ecf7c5`
  ([the record](docs/archive/test-results/2026-12-27-linux-window-ubuntu-desktop/README.md)).
  Sound, Bypass, the keyboard, scaling and Orca's spoken load results
  passed with both programs. Two things came of it. The value boxes of
  both programs have room for the longest value text: the GTK box cut
  the last digit of "0.000001", and the journey's new step, which has
  the host set values just inside an end of Gain's range and measures
  what is drawn, showed the Qt box cutting a text one character longer. And the
  trial's step 11 asked Ardour's Undo to take back a Gain change, which
  Ardour does not do for any plug-in's settings: the step now asks that
  of REAPER, and the [guide](docs/use/plugin-hosts.md#ardour) says
  what Ardour's Undo covers.
- VST3-13: the checks that the plug-in needs nothing of a desktop to
  scan, restore a project and play now run on the package as built, not
  only in the build tree
  ([the plan's table](docs/project/plans/2026-12-22-linux-plugin-window.md#without-a-display)
  says what each runs on). `window.headless` gained a second pass with a
  display named and requires that one process does it all, and
  `package_smoke.py` runs it on the packaged plug-in. The package probe
  loads the packaged plug-in as a host does (Linux), plays each example
  preset with its filter files deleted, restores the state that instance
  saved into a second instance and plays that (every platform), and on
  Linux fails if its process holds a desktop library or has started a
  program. Each new rule was seen to fail: with libxcb put into the
  process, and with a library that starts a program. Not done: playing
  through the packaged plug-in on the stock images that have no desktop
  libraries, which load it and list its classes; that needs a host
  program sent to those machines.
- VST3-13: from the independent review of `7e5a50c`. The view no longer
  touches an opening that the host removed while being told an edit had
  ended (five places after such a call; `edit-end-removes-view-restore`
  in `vst3.editor` fails without them). The source rebuild
  (`tests/release/source_build.py`) builds the window programs where
  the system's packages hold them, as the candidate build does. The
  note shown when no window program can run names Qt 6 and GTK 4, and
  the guides say that this note is what the first window then shows,
  before the host's own controls. The architecture page's change and
  test map names the Linux window.
- VST3-13: the journey's Tab check no longer takes a closed menu's entry
  for the control with the keyboard. Qt 6.10 says of the chosen entry of
  each closed menu that it has the keyboard, which failed the Qt 6
  journey five times in CI's window job (Ubuntu 26.04) and not with Qt
  6.4; it now leaves out what is inside a part that is not showing.
- VST3-13: three causes of a window journey that failed now and then,
  all in the test and all shown with GTK 4.6.9. It read a tooltip's
  place from a list of the screen's windows and asked afterwards whether
  the window was shown, and GTK 4.6 makes its tooltip's window at the
  screen's corner and moves it just before showing it: the Linux
  candidate job failed two GTK journeys on `ae82a53` with "the tooltip
  is at 0, 0". Both now come from one answer (with GTK 4.6.9, 4 of 28 repeats
  stopped there before and 0 of 64 after). The host's lines and what
  the window programs write as errors went to one file, where a
  toolkit's warning cut a line in two and the journey did not find it:
  the errors now have a file of their own, shown when a journey fails.
  And the journey's own window for a stand-in plug-in was closed with
  its connection just before the host started, so the X server gave the
  host's window the same number: a window manager still letting the
  first one go made the host's window that one's size, 700 by 300, with
  half the controls outside it (seen once in 90 runs, and every time
  with the window manager held for that moment). The connection now
  stays open until the journey ends.
- VST3-13: the second look of the independent review. The note the
  plug-in draws when no window program can run had a second line longer
  than the window is wide in the X server's 9x15 font: its three lines
  are now at most 60 characters, which the build checks. Two more uses
  of an opening after a call to the host are guarded (a chosen preset's
  settings told to the host, and the end of an edit as the view is
  removed), with a case where the host removes the view as a chosen
  preset loads (`edit-end-removes-view-load`).
- VST3-13: the Linux window follows the Gain rules of PLUG-119, as the
  other windows do. A chosen file that would play far too loud at 0 dB
  plays in Auto (Estimated), with the note beside Gain mode. Manual
  chosen in the window's menu takes over the gain that plays, or is
  refused with a note (and the desktop's bell) where Manual cannot go as
  low. `manual-from-window` in `vst3.editor` covers the view, and the
  window journey chooses the file and Manual in both window programs
  (run here with Qt 6.4 and 6.10, GTK 4.6, 4.14 and 4.22). The adapter
  contract no longer says that the Linux window lacks the note.
- VST3-13: two faults with a slider held at an awkward moment, from the
  automatic review of the ready pull request. A drag that a restored
  project overtook went on changing the restored project: the window
  program sent what was left of the drag under the newest request
  number, which the plug-in takes. It now sends it under the number the
  drag began with, which the plug-in drops as it drops every change
  made before the restore, and the slider shows the restored project's
  value under the user's hand (the Qt 6 program had left it where the
  hand was). The plug-in tells the window from which request number it
  takes changes (the window protocol is version 5), so a new number
  for another reason, such as a file choice dealt with, leaves a drag
  alone on both sides; a press after a release that never came begins a
  change under the newest number. And a
  Mix drag that was open when Mix stopped taking changes (no dry signal
  any more) stayed open for the host until the next edit: it now ends
  then, as Gain's does when a Gain mode takes over. `window.program` and
  `mix-held-without-dry` in `vst3.editor` fail without the two changes,
  and the window journey drags Mix while the host restores the project
  (run here with Qt 6.4 and 6.10, GTK 4.6, 4.14 and 4.22; it stopped in
  both programs before).
- Linux window (PLUG-112): the prototype is finished and merged. What it
  left unchecked (REAPER, a Plasma session, a hand on a real pointer and
  keyboard) is checked with the window that ships (VST3-13), and its web
  face was dropped before it was built.
- `scripts/mac_smoke.sh` (HOST-1, PLUG-119, EDGE-20): the window pass follows
  Undo back after Manual is chosen in the window (E3), tries each output's
  controls in both hosts and reopens them with a REAPER project (Q9), and
  takes a picture of Response for the guides. See
  [the smoke test](docs/develop/host-testing.md#smoke-test-for-a-release).
- What the windows show of each output's settings, and what an action there
  does, are in `portable/outputs_view.*`; the controls are in
  `plugins/editor/mac/outputs_workspace.*` and
  `plugins/vst3/editor_win_outputs.*`. The VST3 plug-in and the Audio Unit
  take a window's edits (EDGE-20,
  [rules](docs/develop/plugin-contract.md#output-settings)).
- The [build guide](docs/develop/build.md#dependencies) explains how to
  speed up FFTW planning on Ubuntu on 64-bit Arm (DOC-111).
- `native.stream` (TEST-12, TEST-30): `stream_player.py` looks up every half
  second while it waits for `convolver-stream`, so a Ctrl-C sent to the
  script alone ends it even when another thread takes the signal or it
  comes just before the wait begins. Python notes such a SIGINT, but the
  wait went on. The test timed out on macOS on 26 December 2026 for the
  first reason. It did so again on the 27th with Ctrl-C blocked in the
  other threads, most likely for the second: a SIGINT sent at that moment
  hung the script every time on Linux, but the log of the macOS run does
  not show where it waited. The script no longer blocks the signal, and
  the test prints every thread's stack if it times out again. From a
  terminal, Ctrl-C also reaches `convolver-stream`, which ends, so this was
  seen only in the test.
- The `versioning` test (TEST-29) may take 300 seconds, not 120, and prints
  a line for each test it finishes, which CTest shows if it stops it. It
  starts Git over 400 times and usually takes 34 to 55 seconds on Windows
  runners. On 27 December 2026 one runner slowed down for about 100 seconds
  and the test met its limit on `main`, with nothing to say where. See
  [intermittent failures](docs/develop/ci.md#intermittent-failures).
- The Ardour checks (TEST-13) avoid a crash of Ardour 9.11's own that ended
  `ardour9-new_session` in CI five times from 22 to 27 December 2026. CI's
  first backtrace of it shows the main thread writing a record of port
  connections; Ardour's source and a reproduction show its audio backend's
  thread changing that record with no lock. The test now removes the file
  the record is read from before each Ardour process, until CI builds a
  release with Ardour's fix (after 9.11) for every writer. Two crashes of
  `ardour9-lua` are not explained by this. See
  [Ardour, headless](docs/develop/plugin-testing.md#ardour-headless).
- `HostProcessor` (EDGE-4): holds a second filter beside the one that plays,
  for comparing the two. Both hear everything, so `select()` switches between
  them with a 5.33 ms crossfade and no gap; `set_match_levels()` turns the
  louder one down, from each filter's loudness (`pink_level_db()`, now found
  about four times faster), and `lag_frames()` finds how much later one
  arrives than the other. The private comparison prototype is gone. No
  plug-in uses any of it yet
  ([two filters](docs/develop/plugin-contract.md#two-filters-in-one-processor)).
- Core and windows (ROBUST-64): guards against states no user is known to have
  met: Response analysis at sample rates of 20 Hz or below and for a filter
  whose identity is 0, a failed `decode_response()` changing its caller's
  identity, host sample rates outside an integer's range, an export for
  Equalizer APO with no filters, a control destroyed as it takes the focus in
  the Windows editor, and memory running out while the Linux window program
  starts.
- Tooling and workflows (ROBUST-64): validate macOS `Developer ID Application`
  certificates with the `codesigning` policy, end `caffeinate` and REAPER when
  `scripts/reaper_check.py` is interrupted, keep `tests/plugins/ardour_build.py`
  working on Python 3.8, read nested fences, comments and quoted text correctly
  in the repository checks, build everything the `check` target's tests need,
  and stop heavy workflow steps when a run is cancelled.
- Documentation (ROBUST-64): bring the
  [implementation map](docs/develop/architecture.md),
  [adapter contract](docs/develop/plugin-contract.md),
  [diagnostics](docs/develop/plugin-diagnostics.md),
  [plug-in testing](docs/develop/plugin-testing.md) and
  [history](docs/project/history.md) up to date with the code.
- Tests (PLUG-119): `first_view()` in both windows' tests. See
  [plug-in format tests](docs/develop/plugin-testing.md#plug-in-format-tests).
- Documentation (DOC-110): two long pages keep what is current and index
  the rest. The dated sections of
  [FFT and engine measurements](docs/develop/fft-measurements.md) are
  an archived record,
  [FFT and engine measurements, 24 October to 21 December 2026](docs/archive/reviews/2026-10-24-fft-and-engine-measurements.md),
  moved unchanged apart from relative links; the page (4,191 lines, now
  721) keeps the headlines, the everyday budget, an index of the records
  that also keeps every link to its former sections working, and the
  commands to measure again, with the Zita comparison's and the callback
  peaks' commands now under [reproduce](docs/develop/fft-measurements.md#reproduce).
  A new measurement gets a dated record of its own in `docs/archive/reviews/`.
  The changelog's sections for the developer previews, 0.1.0 to 0.23.2, are
  the [changelog before 1.0.0](docs/archive/releases/2026-12-06-changelog-before-1.0.md);
  the [changelog](CHANGELOG.md) (10,891 lines, now 3,737) starts at 1.0.0.
- Documentation (DOC-110): the
  [rule for source comments](docs/develop/documentation.md#current-claims-and-dated-evidence)
  says what the code already does: a comment may name the TODO ID, a
  decision of jrp's with its date or a measurement with its date, so that a
  reader can look it up, and leaves how the code came to be to the pull
  request, TODO and the changelog. It had asked for no dates and no task
  history, which about 2,300 comments that cite an ID and about 130 that
  give a date did not follow.
- `detail::bad_option()` in `portable/advice.hpp` throws a `UsageError`
  with its cause and fix for every mode of `convolver` (DIAG-56); rendering
  had its own copy, and inspection its own exception type.
- `HostProcessor` (EDGE-4): a replacement waits for the new filter's tail;
  `waiting_frames()` and `HostMeters::waiting` say how long is left, and
  `HostPlayback` carries the settings that came with a filter
  ([replacement and threads](docs/develop/plugin-contract.md#replacement-and-threads)).
- `convolver-stream` (EDGE-20, EDGE-21): its control channel and its browser
  page set each output's trim, delay, polarity, mute and solo and **Never
  play unfiltered sound**, together at one block and with a new filter when
  one is loaded
  ([protocol](docs/develop/build.md#live-pcm-and-local-control)).
- Output settings (EDGE-20): each plug-in instance now holds its outputs'
  trim, delay, polarity, mute and name and **Never play unfiltered sound**,
  plays them, saves them with the project in state version 7, and shows them
  in the Convolver log and the diagnostics
  ([rules](docs/develop/plugin-contract.md#output-settings)). No window
  sets them yet, so nothing changes for a project saved today, which
  keeps its state version and its bytes. A project that holds them cannot be
  opened as saved in 1.4.99 or earlier, which plays silence and, if the
  project is saved there, loses the filter
  ([what was observed](docs/archive/test-results/2026-12-27-state-7-in-1.4.99/README.md)).
- Static analysis runs about a hundred more clang-tidy checks on the
  portable sources and the LV2 adapter (ROBUST-63): every bugprone check of
  clang-tidy 23 that finds defects rather than style, among them an
  exception leaving a `noexcept` function, dangling handles and unused
  results, and a few others. `.clang-tidy` names each check, and the eight
  bugprone checks it leaves out with the reason. The whole portable set
  took 76 s on a 4-core cloud session, against 71 s for the earlier three
  checks. See
  [formatting and analysis](CONTRIBUTING.md#formatting-and-analysis).
- The engine soak and long-reverb benchmark reject durations too short to
  measure or too large to count, and a soak that ends before any output is
  compared with the reference fails. The long-reverb and overlap checks reject
  non-finite samples. The many-instance benchmark times at least one callback even
  for a very short run (ROBUST-58).
- The command-line tests compare repeated renders byte for byte, check
  the rendered samples in each no-clip format, and require the group
  delays, octave bands and historical samples they mean to test
  (ROBUST-61).
- The historical host tests now distinguish delayed samples from current
  samples across a buffer wrap. The pipe tests check which convolution
  method handles each stream, including the difference between zero and
  one partition (ROBUST-59).
- CI tests now exercise the Ubuntu mirror fallback, check which fetches
  run under a time limit, require each project failure to report its
  own verdict and check where packaging looks for the release policy
  (ROBUST-62).
- The Carla host checks require all seven documented cases (ROBUST-60).
  When Carla runs the VST3 crossover in stereo, the silence check now
  rejects missing outputs, short recordings and non-finite samples.
- The release tests (ROBUST-53) now use the same helper to render and
  compare first-use examples with the relocated and installed tools. The
  Windows side-by-side test uses one helper to record file paths and
  SHA-256 hashes for each installation and the folders they share.
- Overnight CI and the workflow scope checks now read GitHub's commit
  comparisons in one place (ROBUST-55). The release evidence script uses
  the same paging loop for the latest jobs and for every attempt of the
  responsiveness job. The rules for running CI and recording evidence stay
  the same.
- The native host lifecycle tests start processors through the same call as
  the adapters. The host tests share message checks, and the Response tests
  reuse the mono filter and invalid-input checks. The exit test uses a
  single smart pointer to release the analysis instance after the library
  closes (ROBUST-56).
- Reader tests share binary fixture writers and refusal checks. The
  nesting test uses a valid filter at the end of the list and checks the
  diagnostic, so a missing file cannot stand in for the limit (ROBUST-57).
- The Try an Example generator keeps each menu entry with the function
  that makes its filter. The native test still checks the menu against
  the window's own table (ROBUST-54).
- Plug-in windows (PLUG-106): Auto-Reload checks the files of each filter you
  choose with the background thread it already has, instead of starting one
  for every filter. A thread still waiting for the system, as on a network
  drive that has stopped answering, is left to end and a new one takes over,
  as before. What reloads, and when, does not change.
- Saved state (EDGE-4, EDGE-20, EDGE-12): the codec for
  [version 7](docs/develop/plugin-state-format.md#version-7), which holds
  a bank of filters, output settings, **Never play unfiltered sound** and
  samples packed as 16-bit or 24-bit integers. The plug-ins read and write
  its output settings and that box; a state that holds a
  bank is still refused as newer, and one with neither keeps its older
  version.
- Output settings (EDGE-20): the shared plug-in processor can mute, trim,
  invert and delay each output after the filter, and keep the unfiltered
  signal out of Bypass and Mix whatever the filter
  ([how](docs/develop/architecture.md)). With nothing set, the output
  is bit for bit as before.
- The [Linux plug-in window plan](docs/project/plans/2026-12-22-linux-plugin-window.md)
  compares the toolkits a Linux window could use and proposes a window
  program that the plug-in starts and the host shows inside its plug-in
  window; the [trial](docs/archive/test-results/2026-12-22-linux-window-trial/README.md)
  behind it is archived, and so is the
  [VSTGUI view tried beside the prototype](docs/archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md)
  on 24 December 2026. PLUG-112 is its step 1, the prototype. The plan
  absorbs the filter chooser proposal of 21 December 2026 (pull request
  770): what hosts offer today, four convolution plug-ins' choosers, the
  file dialog and sandboxes, use without a display, the host journeys that
  count as working and the LV2 checks.
- The prototype itself (opt-in, `CONVOLVER_BUILD_LINUX_WINDOW`; nothing
  released is built with it): a Qt 6 window program that the VST3 plug-in
  starts and the host shows in its plug-in window, the VST3 view that owns
  it, and tests of both, in CI as the "Linux window prototype" job.
  [The Linux window prototype](docs/develop/build.md#the-linux-window-prototype)
  says how to build and try it, and the plan's
  [who owns what](docs/project/plans/2026-12-22-linux-plugin-window.md#who-owns-what)
  is its design: the host's X11 window alone decides the window's size and
  life, one opening has four states and is never restarted in place (after its
  program ends, the user reopening the window brings it back, also in a
  host that only hides its window and one that destroys its own window
  with the program's, as Ardour does both; until then the window says
  that it has stopped), a
  failure stays with its own opening unless it is evidence about the whole
  host, the window is sent a bounded summary instead of the whole report,
  and a file choice made before a project was restored is discarded.
  Hiding the editor also closes its file dialog and invalidates any
  pending choice, even if the host has already shown the editor again.
  The plug-in itself keeps one plain X11 window in the host's for as long
  as the view is attached
  ([the holder](docs/project/plans/2026-12-22-linux-plugin-window.md#the-holder)),
  through libxcb, which it loads only when a host opens the window: the
  plug-in's library still names no desktop library, and scans, loads and
  plays without a display.
- The prototype's journey also passes under GNOME's and KDE's window
  managers, and with GTK's file dialog, which Qt shows on a GNOME desktop
  ([the record](docs/archive/test-results/2026-12-24-linux-window-managers/README.md)).
  With that dialog the keyboard went to the host when it closed; the
  window now waits for the dialog to go, and `window.face.qt6.gtk-dialog`
  runs the journey with it where Qt's GTK platform theme is installed.
- The prototype has a second window program, drawn with GTK 4
  (`convolver-window-gtk4`, built where GTK 4 is installed and started
  when `CONVOLVER_WINDOW_FACE=gtk4` names it), to the same messages and
  behaviour as the Qt 6 one, and the same journey runs against both in
  CI. The journey gained for both: Tab going round the window's
  controls, the host's window at an odd size at 200%, what is drawn
  following a control on a screen that says what GNOME's says (where the
  GTK 4 window had stopped at its first picture), and a stand-in for the
  plug-in that tells each face a file name that is not UTF-8. Where a
  Mutter before version 50 is installed, each face also runs once under
  it. [The record](docs/archive/test-results/2026-12-25-linux-window-gtk4-face/README.md)
  has the two side by side.
- The prototype was tried on 26 December 2026 as far as a cloud machine
  allows: both window programs in GNOME's and KDE's Wayland sessions, in
  Ardour 8.4, Carla 2.5.8 and Qtractor 1.7.1, with the desktop portal's
  file dialog and with the Orca screen reader
  ([the record](docs/archive/test-results/2026-12-26-linux-window-desktops/README.md),
  which also lists what still needs a real desktop). The journey can now
  run in a Wayland session (`--window-manager mutter-wayland` or
  `kwin-wayland`), and CTest runs each program once in GNOME's where
  `mutter` and `Xwayland` are installed. One fault was fixed: in the Qt 6
  program a click on **Choose Filter…** in the instant after its dialog
  closed did nothing. Left open: Qt cannot close the portal's dialog when
  the host hides its window, and three notes on what Orca reads.
  `tests/window/desktop_try.sh` prepares an Ubuntu desktop for what is
  left (sound, a real pointer and keyboard, the desktop's own scaling,
  Orca speaking), prints the steps and gathers a report.
- That script was run on 26 December 2026 on an Ubuntu 26.04 desktop
  (GNOME on Wayland, 64-bit Arm, in a virtual machine) with Ardour 9
  ([the record](docs/archive/test-results/2026-12-26-linux-window-ubuntu-vm/README.md)).
  Both window programs played the filter, took **Bypass** by a click and
  by Space, and got the keyboard back after the file dialog five times in
  five; a session saved with the Qt 6 program reopened as it was. Two
  automated tests of the GTK 4 program failed there. The cause: with the
  font that "sans" means on an Ubuntu desktop (Noto Sans, at 10 points)
  GTK 4.22's Cairo renderer leaves a pixel or two of a line's earlier
  words beside the new ones. The GTK 4 program now draws its windows
  whole each time, the journey checks for such leftovers and asks for
  Noto Sans, and CI's window job installs it. The journey also ends the
  helper programs that a desktop's file services start through its
  session bus, which had kept two tests waiting.
- A pull request that changes only the Linux window's folders
  (`plugins/window/`, `tests/window/`) runs the VST3 workflow alone, and a
  ready one stays on the Linux jobs
  ([one format's pull requests](docs/develop/ci.md#pull-requests-for-one-plug-in-format)).
- Plans (PLUG-119): a plan for a simpler first use of the plug-in window,
  with measurements of how loud a reverb plays at the default settings and
  of the plot's height at 560 × 640. See
  [simpler first use](docs/project/plans/2026-12-26-simpler-first-use.md).
- Plans (EDGE-20): the Outputs panel has
  [a plan of its own](docs/archive/plans/2026-12-26-outputs-panel.md):
  speaker safety for each control, the signal path, what a change of filter
  does, saving, Linux, tests and steps.
- Plans (EDGE-4, VST3-2, EDGE-12): the
  [filter banks plan](docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery)
  covers what remains: two filters running together, so that a switch
  leaves no hole in the sound, then blind comparison, then up to eight
  filters and the host's controls, with
  [version 7 of the saved state](docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#version-7-byte-by-byte)
  set out byte by byte.
- The other 13 releases kept for the upgrade tests (`0.22.10` to `0.22.41`,
  `0.23.2` and `1.2.7` to `1.4.99`) are in the object store too: the 4,780
  files (381 MB) of all 24 releases are now 249 (30 MB), with every JSON
  record and hash unchanged. A folder with only some of its files unpacked
  is now completed from the store (TEST-27).
- Repository (DOC-108): 130 fewer files. The Option E mock-up pictures are
  now links to the v1.4.99 tag from
  [their record](docs/archive/test-results/2026-12-19-option-e-design/README.md);
  the text copies of the October 2026 guides are links to
  [the same bytes in the history](docs/archive/documentation-2026-10-20/README.md);
  and `make_seeds.py` keeps one [fuzz seed](tests/fuzz/README.md#seeds) for
  each distinct input. The [workflow](docs/develop/workflow.md#clearing-processed-records)
  says how to keep evidence in few files.
- The Linux release candidate builds again (CI-141): since ROBUST-46, a line
  in the tests' temporary folder helper set off GCC 12.3's false
  `-Wrestrict` warning, an error in that build.
- Added a content-addressed object store (`tests/upgrade/objects/<aa>/<sha256>`, managed by `tests/upgrade/store.py`) for retained release fixtures and migrated the first 11 releases (`0.13.2` to `0.19.21`, `0.22.68` to `0.22.87` and `1.0.0`) into it while leaving every release JSON record, byte and SHA-256 unchanged; the remaining 12 releases follow in a second pull request so each stays under GitHub's 3,000-file pull-request API limit (TEST-27).
- Releases (REL-3): 1.4.99 was published on 26 December 2026, the first
  full release after 1.4.71. The changelog has its heading, and the README,
  the status page, TODO, the signing guide, the features page and the
  [host compatibility](docs/project/host-compatibility.md) page name it.
  The status page keeps 1.4.99's results, among them jrp's Windows checks
  by hand; 1.4.71's results, and the candidate runs of 1.4.71 and of the
  1.4.82 preview, moved to the
  [earlier host results](docs/archive/releases/2026-12-08-earlier-host-results.md)
  and [candidate runs](docs/archive/releases/2026-11-30-candidate-runs.md).
  The next release's notes no longer list the Windows setup limitation that
  REL-65 fixed.
- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.4.99, its LV2 and Audio Unit state included, which match 1.4.71's byte
  for byte, their records apart, and a REAPER project that jrp's 1.4.99
  smoke test saved with the published 1.4.71
  ([files from released builds](tests/upgrade/README.md)).
- The command-line tools and their Python tests share CMake settings.
  The VST3 installer tools share compiler and linker settings, and
  editor tests reuse their platform settings (ROBUST-48).
- The Windows VST3 editor uses one Gain mode reading for the controls and
  their note. The editor and plot share UTF-8 conversion, and sliders and
  menu buttons share screen reader setup. The window tests reuse the steps
  for choosing views and waiting for Response (ROBUST-44).
- The VST3 adapter tests share the steps for sending parameter edits,
  reading Status and Latency, and moving a controller between processors.
  The restore tests check the saved filter in every sequence (ROBUST-45).
- The engine and stress tests share the loop that plays the input and
  drains the tail. Each still computes its own reference output. The
  comparison test now checks the switch between identical filters under
  the allocation guard. The journey tests reuse the same two input
  impulses and report setup (ROBUST-46).
- The file tests read the inspected WAV header and the bytes of a saved
  VST3 preset directly. RAW input and output share one table of sample
  names, and preset writers share the filter name checks (ROBUST-47).
- Backlog rationalisation (DOC-107): moved 48 parked, dormant, specialist and
  conditional items out of [TODO](TODO.md) into
  [deferred items](docs/project/deferred.md) (recognised by
  `scripts/check_repository.py`), and consolidated 15 host-verification
  remnants of already-shipped work (AU-4, AU-6, VST3-11, VST3-12, VST3-33,
  VST3-46 to VST3-48, PLUG-76, PLUG-102, PLUG-110, PERF-2, HOST-4, HOST-17
  and EDGE-8) into HOST-1, REL-3 and
  [Status](docs/project/status.md#checks-left-before-publication). The
  items' earlier text is
  [archived](docs/archive/todo/2026-12-26-open-item-history.md).
- The Audio Unit and the macOS window lose repeated steps, checks for things
  that cannot happen and code nothing used (ROBUST-52): the Audio Unit lists
  once which properties it tells the host about from the main thread, and the
  window's two source files share their helpers for styled text, VoiceOver
  announcements, straight lines and disclosure triangles
  (`plugins/editor/mac/view_layout.h`). Nothing the window shows or a host
  sees changes.
- The VST3 and LV2 adapters lose repeated steps, wrappers and a refusal that
  could not happen (ROBUST-51): LV2's worker handles its three requests that
  need no answer (a fault report, Gain mode, Latency) in one function, and the
  VST3 processor no longer asks whether it has a sound-file reader, which every
  build has. Comments that had gone out of date are corrected. Nothing a host
  sees changes.
- The command-line tools lose repeated steps and checks for cases that cannot
  happen (ROBUST-50): `convolver-preset` reports every usage mistake through
  one function, the inspection's JSON writes a measurement and a file's path
  in one call each, `--compare` uses the shared usage error and pipe check,
  and `convolver-equalizer-apo` no longer guards against filters its
  inspection has already refused. Their output stays the same.
- The portable library loses code that could never run and logic written more
  than once (ROBUST-49). The plug-in core no longer handles a filter that
  failed to load and then "plays the dry signal", which cannot happen; the
  refusals about a fractional sample rate, the settings a message names and
  the lines about a loaded filter are each written in one place. The four FFT
  backends share the rule for their scratch buffers, and joining sentences,
  lists, channel counts and minus signs is done by one function each. No other
  message, and no sound or saved file, changes.
- Releases (REL-3): 1.4.99's release evidence, drafted by `evidence.py`
  (REL-47) from the tag's candidate run 51964578528, its full CI and jrp's
  extended run of the guided Mac smoke test, is in
  `packaging/evidence/1.4.99.json` and its
  [record](docs/archive/reviews/2026-12-26-release-evidence-1.4.99.md):
  31 of 31 automatic checks, 52 guided answers ok, nine skipped and none
  failed, the published 1.4.71 upgraded and its project reopened, and jrp's
  six Windows checks at 200%, all passed.
- The Audio Unit tests share the steps they repeated (TEST-26): reading and
  setting a parameter, reading the window's report and the Status value in
  `tests/au/au_host.hpp`; opening the window's view, putting it in an
  off-screen host window and checking its opening size in `au.editor`.
  `au.adapter`'s `render_requires_initialization` is gone, since
  `refused_renders_logged` makes the same check first, and so are a few checks
  that could not fail.
- `plugins.presets` (TEST-12) prints each section as it passes and, if it
  runs 100 seconds, every thread's stack: one run on macOS stopped at
  CTest's limit with nothing to say where.
- The Ardour checks (TEST-13) keep the core dump of a process that
  crashes and print every thread's stack from it with gdb, so the
  next crash of Ardour 9.11's tools as they start comes with a backtrace.
  See [Ardour headless](docs/develop/plugin-testing.md#ardour-headless).
- The Windows candidate's installer sources (TEST-12): the copy of the
  programs the installer carries is retried for up to 7.5 seconds, as
  Windows once refused to create `install-probe.exe` (Errno 22).
- The LV2 tests keep one runner of lifecycle sequences instead of two
  (TEST-25). `lv2.lifecycle` now also runs its sequences with 1 in, 1 out and
  2 in, 6 out, and checks that the log explains a saved failure when a
  session is reopened, and only then. `lv2.adapter`'s own runner, whose cases
  were named `lifecycle/mono`, `lifecycle/stereo` and `lifecycle/crossover`,
  is gone. The steps the LV2 tests repeated, such as opening an instance with
  a filter file and holding a load part-way, are shared helpers.
- Five faults in scripts (CI-140), from an outside audit of v1.4.98:
  - an answer from GitHub that stops part way ended a release build's
    dependency step instead of using its fallback;
  - `ci_flakes.py` could list a commit of `main` as never passed when the
    pass was in a run whose re-run was cancelled or still going;
  - a pull request that changes only `tests/native/editor_log.hpp` now runs
    Windows and macOS, whose window tests include it;
  - the upgrade captures run on Python 3.8 and 3.9 again;
  - `workspace.sh tidy` previewed the removal of a branch that `--apply`
    then kept, when its locked worktree's folder was absent.
- The Python tests share one copy of helpers they wrote several times
  (TEST-24): `tests/plugins/fixtures.py` walks a WAV file's chunks for every
  test that reads one, the compatibility corpus uses its WAV reader and
  writer, and the command-line, branch-tidying and release tests each have
  one helper for what they repeated. Two checks are stricter: the auto gain
  mode's and the delayed 2-to-3 crossover's rendered samples are now
  compared, and a T20 refusal must give the reason `end`.
- Test and benchmark code that nothing used is gone (TEST-23):
  - the benchmark programs `fft_breakdown.cpp` and `spectrum_layout.cpp`,
    whose October results are in the archived measurements; the last copies
    are at [v1.4.98](https://github.com/jrp2014/convolver/tree/v1.4.98/tests/native/benchmarks);
  - the options of the `tests/regression/` scripts that served only the
    October 2026 review (`--revision` stays on `core_regressions.py`);
  - `compiler_flags.py`'s `--msvc` and `--no-avx2-kernels`;
  - the copies of the regression scripts' compile step, and of the noise
    filters and input that the comparison and Zita benchmarks share. A few
    of the Zita benchmark's filter taps change in their last bit.
- The native host tests (ROBUST-38) share the code that runs callbacks,
  checks rejected inputs and compares saved state. The tests still supply
  their own input channels, expected results and failure conditions.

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

## Earlier releases

The developer previews, 0.1.0 to 0.23.2 (18 October to 6 December 2026), are
in the [changelog before 1.0.0](docs/archive/releases/2026-12-06-changelog-before-1.0.md).

[Unreleased]: https://github.com/jrp2014/convolver/compare/v1.6.19...HEAD
[1.6.19]: https://github.com/jrp2014/convolver/compare/v1.5.0...v1.6.19
[1.5.0]: https://github.com/jrp2014/convolver/compare/v1.4.99...v1.5.0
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
