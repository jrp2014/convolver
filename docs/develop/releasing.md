<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Releasing

[Documentation index](../README.md) · [Build from source](build.md#preview-recipe) ·
[Host testing](host-testing.md) · [Status](../project/status.md)

For jrp and anyone preparing a release: how candidate packages are made, how a
preview is published, and what a production release still needs.

**In short:** the "Plug-in distribution candidates" workflow builds and tests
packages for six platforms with their corresponding source, and
cannot publish anything. Publishing a preview is a manual step owned by jrp:
run that workflow on a tag, then the "Draft preview release" workflow, which
checks the files against their checksums and attaches them unchanged to a
draft GitHub pre-release that jrp reads and publishes. The same workflow
drafts a [production release](#production-gates), which refuses unless
production is enabled (`production_enabled`, true since jrp authorized 1.0
on 6 December 2026) and the release's evidence meets every gate. The first preview, [0.12.12](https://github.com/jrp2014/convolver/releases/tag/v0.12.12),
was published on 8 November 2026. After
publishing, jrp tells the people who already use the `.cfg` format where to
find it.

Contents: [candidates](#candidates) ·
[what a package holds](#what-a-package-holds) ·
[responsiveness qualification](#responsiveness-qualification) ·
[what blocks a preview](#what-blocks-a-preview) ·
[publishing a preview](#publishing-a-preview) ·
[after publishing](#after-publishing-make-it-findable) ·
[production gates](#production-gates) ·
[licences and corresponding source](#licences-and-corresponding-source)

## Candidates

The [release workflow](../../.github/workflows/release.yml) ("Plug-in
distribution candidates") downloads the newest release of each dependency into
one source bundle, recording each version, commit and checksum, then builds and
tests each platform from that bundle with the [preview recipe](build.md#preview-recipe),
and uploads packages with corresponding source. It has read-only
repository permissions. Version numbers come from the root `VERSION` file.

| Candidate | FFT backend | Minimum system |
| --- | --- | --- |
| Windows x86-64 | PFFFT (built in) | Windows 11 |
| Windows x86 (32-bit hosts, REL-28) | PFFFT (built in), baseline kernels | Windows 11 |
| macOS arm64 | Accelerate | macOS 15 |
| macOS x86-64 | Accelerate | macOS 15 |
| Linux x86-64 | PFFFT (built in) | Ubuntu 22.04 (glibc 2.35) |
| Linux Arm64 (`linux-aarch64`, REL-68) | PFFFT (built in) | Ubuntu 22.04 (glibc 2.35) |

The macOS clean-machine jobs run each package on macOS 15. The Windows 11
claim uses the Windows Server 2025 job for both Windows packages and the
Windows 11 on Arm job for the x64 package under emulation. There is no
native x64 Windows 11 job. See the [clean-machine checks](#publishing-an-unsigned-preview).

The two Linux packages hold the same files, each built and tested on
GitHub's Ubuntu 22.04 for its own processor. The Arm64 one's plug-in is in
`Contents/aarch64-linux`, the name VST3 gives that machine.

The two macOS archives are separate, and no universal package is planned.
The two Windows packages are separate too: the x86 one is built on the same
image with the Visual Studio generator's `Win32` platform, holds its plug-in in `Contents/x86-win`, and its installer uses
the 32-bit folders and registry view, so it installs beside the x64 one
([32-bit Windows](build.md#32-bit-windows)).

Each candidate job runs [`candidate.py`](../../scripts/release/candidate.py)
in two steps. `--phase build` builds the dependencies and Convolver from the
source bundle, runs CTest, installs the package's files and checks their
[debugging symbols](#debugging-symbols); `--phase package` then seals the
staged files, makes the ZIP and checks it where it was unpacked, and makes
the installers. The package phase takes only a work directory that its own
build phase finished, for the same platform and source bundle, and only
once. It runs its scripts and installer sources from a fresh copy of the
bundle, checked against its manifest, not from the copy the build and its
tests used; the installers' generated sources come from that copy's
`installers.py`, identities and scripts, never the checkout's (REL-51). Ordinary runs stop there.

### Sign a macOS candidate

In Actions, choose **Plug-in distribution candidates → Run workflow** on
`main` for a trial, or on the exact `vX.Y.Z` tag for a release. Tick **Sign
and notarize both Mac packages**. The [publication checklist](#publishing-a-preview)
gives the equivalent shell command for a tag.

Before approving the `macos-signing` environment, check the run's commit,
including its workflow and packaging scripts. For a tag, confirm that it
points to the reviewed release commit on `main`. Signing is optional on a
manual run and unavailable on pull requests, scheduled runs and pushes.

A fresh runner checks each tested Mac package against its receipt, source
commit and file hashes. It signs the tools and plug-ins for the Apple team
in `packaging/release-policy.json`, submits them for notarization, and
staples the tickets to the bundles. It then makes, signs and notarizes the
installer from those files. Each final ZIP and installer has its own SHA-256
and submission ID. A second runner on each architecture checks the extracted
ZIP, matching debugging symbols, installer, installed files and tickets without
access to credentials.
Collection requires both checks to succeed. If signing or stapling fails,
read the tool diagnostics in the signing job. For a rejected submission,
the same job prints Apple’s issue paths and messages when the log is available.
Use the recorded submission ID to retrieve it later if needed.

Use the eight environment secrets in the
[macOS signing guide](macos-signing.md#environment-secrets).
When setting up or renewing credentials, verify that the environment requires
jrp’s approval, allows only the branch `main` and tags matching `v*`, and holds
all eight secrets. Remove any repository-level duplicates after confirming the
environment secrets are in place. Keep encrypted backups of the identities and notary key.
When a certificate is renewed, replace the matching certificate and password
in GitHub together. An expired or mismatched credential fails the signed run.
[`signing_secrets.py`](../../scripts/maintenance/README.md#the-macos-signing-secrets)
checks the files and the environment (`check`) and replaces the secrets
from the files (`set`), from the Mac that holds them (REL-25).

Each run records the compiler, runtime choice, architecture, backend, system
build, runtime dependency inventory, source commit, source-archive checksum and
file hashes. The CI logs and artifact manifests are the authoritative record.
The source bundle holds the SDK, PFFFT, FFTW and libsndfile sources it was built from
(its `source-manifest.json` records each release, commit and checksum), the
build materials and notices, and rebuilds without fetching anything; it holds
every SDK in the policy, AudioUnitSDK included, whichever packages use it. The
candidate record names the NSIS release that made the Windows installer, and
the plug-in formats its package holds (the policy's `formats`).

### What a package holds

Every package holds the VST® 3 plug-in (`VST3/Convolver.vst3`), the tools in
`bin/` (`convolver`, `convolver-preset`, `convolver-equalizer-apo`, plus
`convolver-doctor.exe` in Windows packages), the
example filters and their presets in `examples/`, with the first-use examples in `examples/first-use/`
and the smoke test's listening clip at 48 and 44.1 kHz in `examples/host-audio/`,
the [null test](../use/null-test.md)'s files, which the build makes, in
`examples/null-test/`,
every user guide in `docs/use/` with its images in `docs/use/images/`, licence
notices in `licenses/` and `VERSION.txt`. That file's first line is
`Convolver X.Y.Z`, and its second says whether the package is a preview, from
the release policy's channel: "Developer preview; production qualification
incomplete." for `developer-preview`, "Release." for any other (REL-26:
`candidate.py` passes the channel to CMake, and `verify_artifact.py` checks
the staged file against it, and a sealed package's channel against the
policy's). The two macOS packages also hold the
Audio Unit, `Components/Convolver.component` (AU-5), with its own notices
inside it and in `licenses/` (`Convolver-AU.txt` and `audiounitsdk.txt`;
every package holds `GPL-3.0.txt`). The Linux packages also hold the LV2 bundle,
`LV2/convolver.lv2` (LV2-5: the library and its two Turtle files), built
against the lv2 headers in the corresponding source, with their notice
`licenses/lv2.txt`; there is no Linux installer. The LV2 tests run in the
Linux candidate with the build machine's lilv, which is not shipped.
The Linux packages' VST3 bundle also holds the plug-in window's two
programs beside the plug-in's library, `convolver-window-qt6` and
`convolver-window-gtk4` (VST3-13). They are built against the build
machine's Qt 6 and GTK 4 and use the desktop's own: neither toolkit is in
the package, and `verify_artifact.py` allows each program its toolkit's
libraries (the policy's `window_programs`) and the plug-in and the tools
none of them. The window's tests run in the Linux candidate too, with
Ubuntu 22.04's toolkits.

The macOS installer (`.pkg`) has four payloads, each with a
permanent receipt identity in
[`identities.json`](../../plugins/identities.json): the VST3 plug-in in
`Audio/Plug-Ins/VST3`, the Audio Unit in `Audio/Plug-Ins/Components`,
the tools with `uninstall.sh` and the shared Try an Example filters with
`uninstall-examples.sh` in `Application Support/Convolver`. Choosing
either plug-in or the tools selects the filters once. Installer places
the selected files under either `~/Library` or `/Library`.
A fifth package holds only a script. After an installation
for all users it moves the installing account's own copies that are no
newer to its Trash and removes that account's tools (REL-30;
`write_tidy_script` in `scripts/release/installers.py`, the behaviour in
[older copies on macOS](../use/install.md#older-copies-on-macos)). Only that script decides what
moves, and it logs each copy it moved or kept; the distribution's notice
lists the copies and states the rule, without predicting the outcome. The signed package is
assembled with the same distribution, scripts and payload layout as the
unsigned candidate, so signed previews and releases behave the same. The
Windows installer (`…-unsigned-setup.exe`) puts the plug-in in the
all-users VST3 folder, replacing a copied bundle there whole, moves an older
copy in the account's own VST3 folder, whole, to `%LOCALAPPDATA%\Convolver\Older copies`, and puts the rest
in the folder chosen. It decides from that copy's `moduleinfo.json`, which
it reads, before installing anything, with `convolver-moduleinfo-reader.exe`:
the VST3 SDK's own parser, built for the installer's architecture with the
plug-in and carried inside the installer (REL-31;
[`moduleinfo_reader.cpp`](../../plugins/vst3/moduleinfo_reader.cpp)).
Before an upgrade changes anything, it runs `install-probe.exe`, also built
with the plug-in, on the bundle and the previous version's files, and stops
with nothing changed if another program holds one, or if a drive lacks room
for the new files (REL-55;
[`install_probe.cpp`](../../plugins/vst3/install_probe.cpp)).

The VST trademark wording jrp approved, and Steinberg's VST Compatible logo,
are in the README, every packaged guide that mentions VST, the VST3 bundle's
`Contents/Resources/NOTICE.txt` and the macOS installer's text; their one
source and the rules are in [trademarks](../../packaging/trademarks/README.md).

What the candidates check automatically, on the runner that built each one unless the row says otherwise:

| Check | What it shows |
| --- | --- |
| `release.stage` and `package_smoke.py` (staged, then after the ZIP is unpacked into a folder with spaces and `ü`) | Every file above is present; the tools run from the moved folder and reproduce the shipped presets and first-use renders; the VST3 validator and probe load each example preset, and the probe plays it against its own oracle with the filter's files deleted, then plays the state that instance saved in a second instance; on Linux the probe does so through the packaged plug-in itself, loaded as a host loads it, with a display named, and fails if its process then holds a desktop library or has started another program, and the validator scans and plays the packaged plug-in with no display and with one named while the dynamic linker loads no desktop library and one process does it all ([`headless_module.py`](../../tests/window/headless_module.py), VST3-13); on macOS both bundles' signatures hold and the component passes `au.bundle`'s checks (identities, version, one exported symbol, macOS libraries only, notices); the logo is Steinberg's file and each guide that mentions VST shows it from inside the package; the plug-in's credits carry the wording |
| `verify_artifact.py` | The file inventory and checksums, the architecture, macOS 15, or on Linux glibc 2.35 and GCC 12's libstdc++, as the floor, no libraries beyond the system's in any binary (the component's included), the corresponding-source archive, and the required notices for the platform's formats; a Release build whose global flags, and the compile commands of everything the packaged binaries are built from (CMake's file API report for Release, which `candidate.py` asks for: each binary's own sources, its Release link line and the OBJECT libraries it takes; `compile_options_tests.py` tests the report and the check together), ask for no particular processor: no `-march`, `-mcpu`, AVX, FMA, other extension beyond the x86-64 baseline that the check lists, or `/arch:AVX*`, except AVX2 and FMA on the AVX2 kernels' one file, chosen at run time (REL-29) |
| `without_avx2.py` (Linux x86-64 only, in its own job on Ubuntu 24.04 after the candidate is built: Ubuntu 22.04's QEMU 6.2 does not stop at AVX2 instructions, and Ubuntu 26.04's amd64v3 libraries need AVX2 themselves) | The packaged `convolver` on an emulated x86-64 processor without AVX, AVX2 or FMA (QEMU user mode, which stops at any such instruction) chooses the baseline kernels and renders the first-use examples to their expected output (REL-29) |
| `symbols.py` | Each packaged binary's [debugging symbols](#debugging-symbols) match it |
| `macos_installer.py` (macOS only) | The `.pkg` installs exactly the ZIP's files in the places above, byte for byte, with four receipts in the chosen domain; both plug-ins and tools are selected in both domains; a per-user update replaces mixed older plug-ins while a system installation is present; the installed bundles' signatures hold; the installed Audio Unit passes `au.bundle`'s checks and `auval -strict`, which also lists its window; the installed CLI runs; with a per-user installation in place, an installation for all users moves the per-user plug-ins to the runner account's Trash and removes its tools, leaving its own file and no receipt, and the installation log reports each move and the removal (REL-30); `uninstall.sh` removes every installed file and itself, leaving no `/Library/Application Support/Convolver` (REL-22) |
| `windows_installer.py` (Windows only, after the build, whose `moduleinfo.json` reader the installer carries) | Upgrade and locked-file recovery of the NSIS installer; a copied bundle replaced whole; an older per-user copy (its `moduleinfo.json` on one line, classes first, or in commented JSON5) moved whole out of the hosts' way, and a newer one, another product's, one that also serves the other architecture, one that serves only the other architecture (REL-56), or one whose version or file the SDK's parser cannot read left in place (REL-30, REL-31) |
| `windows_side_by_side.py` (Windows only, in its own job once every platform is built, once with each package installed first) | Both Windows packages on one runner: the previous published release of each, then an upgrade of each to the candidate (with the second's previous release uninstalled by its own uninstaller, and installed again, once the first is the candidate), both installed plug-ins started in their matching VSTHost, then the first removed and the survivor started again before reinstalling the first. The host's own session must name the candidate version, architecture and installed file, and start in stereo. An unavailable verified host is recorded as a skip. After every step the other package's files and registry values are unchanged, so are the folders both share in the user's account (a per-user `Convolver.vst3` with both binaries, the log, Older copies), each bundle holds only its own architecture's binary, and the candidate's files match its ZIP (REL-56) |
| `clean_machine.py --install --validator --summary` (Windows only, in its own job once every platform is built, on the newest Windows image and on Windows Server 2022) | Each Windows package installs silently with exactly the ZIP's files; its installed CLI renders a first-use example; the installed plug-in loads, and the VST3 SDK validator built for the package's architecture processes audio through it, as a host of that architecture does; the uninstaller removes it all. Each case's job summary records the image, the Microsoft C++ runtime installed, the files' SHA-256 and the result (CI-88) |

The native upgrade checks cover installations with and without Try an
Example filters (REL-46). On macOS, each plug-in upgrades separately
without the tools, and an all-users upgrade restores missing filters.
On Windows, NSIS upgrades from both earlier file lists and removes the
old tools copy. On Linux, the test unpacks a fresh ZIP, replaces the
VST3 and LV2 bundles and loads the new lists. The checks preserve a
user preset in each case.

These are package checks on CI runners. They do not replace a clean
installation from a download on a Mac or PC that never had Convolver (with
the quarantine and SmartScreen warnings a user meets), the named-host smoke
tests (HOST-1, AU-4) or the independent walkthrough (REL-3).

### Debugging symbols

Each candidate also uploads `symbols-<platform>`: the debugging symbols of the
packaged binaries (the VST3 plug-in, the Audio Unit on macOS, the LV2
plug-in and the VST3 plug-in's two window programs on Linux, the `convolver` CLI, `convolver-preset`,
`convolver-equalizer-apo` and, on Windows, `convolver-doctor`), kept outside the
package and its inventory
(DIAG-1, jrp's review of 24 October 2026). The candidate build sets
`CONVOLVER_DEBUG_SYMBOLS` ([build options](build.md#build-options)): Release
code is compiled with debug information, which does not change the generated
code, and the symbols are moved out of the binaries. After installing the
package, `candidate.py` checks each packaged binary against its symbols
([`symbols.py`](../../scripts/release/symbols.py), tested by `release.symbols`):
the symbols must exist, hold debugging information and carry the binary's
identity in the table below. It fails, naming each problem, if any binary's
symbols are missing, empty, without debugging information or from another
build. The artifact's `README.txt` lists the identity of each file. Both
plug-ins' executables are called `Convolver`, so the Audio Unit's symbols are
`Convolver-au.dSYM` (its DWARF file inside is still `Convolver`) and the
VST3 plug-in's `Convolver.dSYM`; the CLI's are `convolver-cli.*`. The LV2
library is `convolver.so`, which differs from the VST3 plug-in's
`Convolver.so` only in case, so its symbols are `convolver-lv2.debug`.

| Platform | Symbols | Matched by | Debugging information checked |
| --- | --- | --- | --- |
| Linux | `<file>.debug` (`objcopy --only-keep-debug`); the binary is stripped and names it (`.gnu_debuglink`) | GNU build ID (`readelf -n`), and the `.gnu_debuglink` name and CRC-32 | `.debug_info` not empty |
| macOS | `<file>.dSYM` (`dsymutil`); the binary is stripped of its debug map and signed again ad hoc | Mach-O UUID and architecture (`dwarfdump --uuid`) | `__DWARF,__debug_info` in `Contents/Resources/DWARF/<file>` not empty |
| Windows | `<file>.pdb`, written there by the linker (`/DEBUG /OPT:REF /OPT:ICF`) | PDB name, GUID and age in the binary's CodeView record (`dumpbin /headers`) and in the PDB | DBI stream lists compiled modules |

The symbols match only binaries from the same run, so keep them with every
preview you publish (download them from the run that produced the candidate).
To symbolicate a crash report: on macOS, put the `.dSYM` beside the report and
use `atos -o Convolver.dSYM/Contents/Resources/DWARF/Convolver -l <load
address> <addresses>`, or let the crash reporter find it by UUID; on Linux, use
`gdb -s <file>.debug -e <binary>` or `eu-addr2line -e <file>.debug`; on
Windows, add the folder to the debugger's symbol path.

Which formats a package contains is the `formats` of each platform in the
release policy (above); where each dependency comes from is in
[`release-policy.json`](../../packaging/release-policy.json), and how builds
choose and record releases in [build from source](build.md#supporting-libraries).

## Responsiveness qualification

Release responsiveness is qualified by the dedicated macOS CI job on the
candidate source, including cold and full-history tests. If CI cannot
establish qualification, a named reference machine may provide the missing
evidence. All timing limits and individual results remain recorded (jrp,
12 December 2026, REL-44; [decision](../project/decisions.md#releases)).

Pull requests, `main` and the overnight runs keep the cold timing tests,
which only report "not qualified" where they cannot judge: CTest shows the
test as skipped, the job stays green and the run's page shows a warning
(PERF-69). A green workflow is therefore never the qualification; the
verdicts are.

### The CI job

On a manual run of "Plug-in distribution candidates" on a `vX.Y.Z` tag
(step 1 of [publishing](#publishing-an-unsigned-preview)), the
`responsiveness` job, on a GitHub-hosted Apple silicon Mac,
runs [`responsiveness.py`](../../scripts/release/responsiveness.py):

1. **The source.** The run's `Convolver-source.tar.gz`, with the exact SDK
   and library releases its `source-manifest.json` records, configured as
   the Apple silicon candidate is (`candidate.py`): optimised, without
   sanitizers, so the limits are enforced. It builds the VST3 and Audio Unit
   lifecycle tools, which build each adapter from that source rather than
   loading the packaged files; the
   [smoke test](host-testing.md#smoke-test-for-a-release) covers those
   files.
2. **The runs.** One after another, alone on the runner: each format from
   an empty instance, then from a full history (`--warm`). Each judges six
   entries, two entry points with the 1, 10 and 30 s filters: 24 cases.
3. **The verdict.** The limits are those in [load timing](load-timing.md)
   and are not relaxed here. The candidate qualifies only if all 24 cases
   passed and every run exited as its records say. An entry that failed,
   was not qualified or was reported only, a run that wrote no records,
   took over 30 minutes or crashed or exited with an error after writing
   its records, or a build that did not enforce the limits means it did
   not, and the job fails with an error naming them. Each entry gets up to
   three runs, and every run is kept.
   An entry passes when one complete run met both limits; a functional
   error fails it at once, with no retry. An entry that passed only after a
   run that did not counts (jrp, 12 December 2026): the notes name it, and
   the job's summary and a warning on the run's page give its earlier runs'
   verdicts. One that needs a retry for the same workload again, in a later
   release or run, is investigated as a possible regression. An entry with
   no qualifying run in three leaves the candidate to the
   [reference machine](#a-reference-machine). The "warm first" and "warm second" phases are
   shown, not judged; the notes say when callbacks were late in them or
   in the baselines.
4. **The evidence.** The run's `responsiveness` artifact keeps each
   `*-load-timing.json` (version, build, compiler, FFT backend, machine and
   every run, including the [load stages](load-timing.md#macos-host-thread-holds)
   read from each process's own log when available), `qualification.json`
   (the verdict, the machine and the notes' sentence) and `qualification.md`,
   which is also the job's summary.

The job does not fail the run, so a candidate CI could not qualify can
still be published with a reference machine's result. "Draft preview
release" reads the job's result and every attempt of it: a re-run does not
override an attempt that did not qualify, and a genuine failure is
investigated, not replaced by a pass elsewhere. To try the job on a branch,
start the candidates workflow by hand with **responsiveness** ticked
(`gh workflow run release.yml --ref BRANCH -f responsiveness=true`).

### A reference machine

jrp's MacBook Pro is the named reference machine: the fallback when the CI
job did not qualify a candidate, the machine that settles a regression or
an inconclusive result, and the one for occasional reference measurements
after substantial engine, FFT, scheduling or loading changes. jrp (or
whoever he names) runs it from the command line:

1. **The machine.** Record its model, processor, memory and OS version.
   Run on mains power with Low Power Mode off and nothing else open.
2. **The source.** Check out the candidate's tag. Fetch the SDKs the
   candidate used from its `source-manifest.json` (in the candidate's
   source bundle; [repeating a recorded build](build.md#supporting-libraries)).
   If the manifest has no `audiounitsdk` entry (candidates without the Audio
   Unit), fetch that one with `--latest` and record its version.
3. **The build.** Optimised, without sanitizers: in any other build the
   tests only report. On macOS:

   ```sh
   python3 scripts/release/sources.py --lock source-manifest.json --fetch \
     --cache build/downloads --destination build/sources \
     vst3sdk vst3-base vst3-cmake vst3-pluginterfaces vst3-public-sdk audiounitsdk
   cmake -S . -B build-qualify -DCMAKE_BUILD_TYPE=Release \
     -DCONVOLVER_BUILD_VST3=ON -DCONVOLVER_VST3_SDK="$PWD/build/sources/vst3sdk" \
     -DCONVOLVER_BUILD_AU=ON -DCONVOLVER_AU_SDK="$PWD/build/sources/AudioUnitSDK"
   cmake --build build-qualify --parallel "$(getconf _NPROCESSORS_ONLN)"
   ```

4. **The runs.** First from an empty instance, then from a full history
   (`--warm`, which takes some minutes with the 30 s filter):

   ```sh
   ctest --test-dir build-qualify -L timing --output-on-failure
   build-qualify/plugins/vst3/convolver_vst3_lifecycle --load-timing qualify-vst3-warm --warm
   build-qualify/plugins/au/convolver_au_lifecycle --load-timing qualify-au-warm --warm
   ```

5. **The verdict.** As for the CI job: every entry in every run printed
   "passed" or "reported only", or the release is not qualified on that
   machine. That stays true even if a rerun passes.
6. **The evidence.** Keep every `*-load-timing.json` file, the printed
   tables and the machine record, with the candidate's run link, in the
   project's release evidence, and give the result in one sentence, on one
   line, to "Draft preview release", in one of two forms: `Qualified on MACHINE:
   what passed`, or `Not qualified on MACHINE: the entries that did not
   pass`. The workflow refuses any other sentence (REL-48), such as one that
   names no machine or, when not qualified, no entry.

## What blocks a preview

How a preview is qualified, from the bounded plan jrp chose on 8 November
2026 ([decision](../project/decisions.md#releases); the
[original plan](../archive/plans/2026-11-08-preview-acceptance.md) is
archived). The [status page](../project/status.md) owns which gates are open
and their results; this section owns how a finding is judged and when
testing stops. A required gate is waived only by an explicit decision of
jrp's.

**One fixed candidate.** Choose the candidate after the blocking fixes merge,
and record its version, source commit, CI run, package SHA-256, host
versions, system and architecture with the results. A pull request's
artifact is built from its merge commit, which may differ from its head:
record both when using one for a fix-specific retest. Keep the tested
binaries, presets and guide together; do not silently replace a tested
binary with a newer build, or treat an earlier result as evidence for a
later package. A fix-specific retest shows that the defect is fixed on its
candidate; it does not close the other host checks.

**Classify a finding by its consequence** for the promised use, not by how
unusual its trigger is. Every finding needs a reproduction or a concrete
code path, the expected and actual behaviour, and the version affected.

| Class | Examples | Action |
| --- | --- | --- |
| Blocking | Crash or hang; lost saved state; unsafe crossover output; wrong audio or latency compensation; a required journey that cannot be installed or completed; a misleading status that prevents safe recovery; a broken required accessibility or qualification step | Fix narrowly, with a regression test where practical, then retest the affected journey. Record the new candidate and the gates left |
| Deferred limitation | More host and version combinations; cosmetic inconsistencies that neither hide a failure nor prevent use; convenience features; speculative failure-path expansion; broader performance workloads | Record it in TODO with its impact, any workaround and what would make it worth revisiting, and describe a limit users meet in the owning guide. No immediate pull request |
| Evidence missing | A tool could not operate a control; audio was not heard; a timing run was not qualified; an observation has no reproducible explanation yet | Mark it unverified. For a required gate, get the evidence or ask jrp for a scope decision; otherwise defer. Missing evidence is never a pass |

A rare route to a crash, lost state or unsafe output still blocks. The
existing out-of-memory protections and regression tests stay; what waits is
speculative additions, not known consequential defects. Wrong installation,
recovery or routing instructions are behaviour problems, not cosmetic prose.

**Retest in proportion to what changed.**

- Capture each blocking fix's host call order or failing input in the
  smallest existing adapter or lifecycle regression that reproduces it.
  Window focus and accessibility defects need editor or host checks, not an
  artificial lifecycle case.
- During development, run the focused host retest and the applicable
  automated checks. Do not repeat every manual journey for each intermediate
  commit, or for a change confined to project notes that are not shipped.
- On the final candidate, before the independent walkthrough, run the
  required journeys, including steps that passed on earlier binaries. After
  a fix that changes the candidate, record which results no longer apply and
  repeat the required checks; never relabel older evidence.
- A further ordinary-use failure reopens the affected gate; an unrelated
  suggestion does not reopen them all.

**Stop rule.** Once the gates and the required host steps pass, no blocker
is unresolved and the deferred limitations are recorded, the preview is
ready for jrp's publication decision. Optional checks that were not run stay
explicitly unverified. Do not add host permutations, or require another
general review, only because further cases can be imagined.

<a id="publishing-an-unsigned-preview"></a>

## Publishing a preview

Signing is not needed for a preview. Publication is a manual step owned by
jrp; he first did it on 8 November 2026 (0.12.12). The "Draft preview release" workflow
([`publish.yml`](../../.github/workflows/publish.yml), REL-8) does the
mechanical part, but only as a draft: nothing is public until jrp presses
**Publish**.

Before the tag, a pull request updates the release notes. It first runs
`python3 scripts/fold_changes.py`, which folds every
[change fragment](workflow.md#change-fragments) into the changelog, TODO's
done list and the decisions log and deletes them, so that the tag carries
the whole changelog, and makes the edits to `TODO.md` that the fold lists
as left by hand. Just before jrp merges it, it merges `main` and folds
again, so that fragments merged meanwhile are in the tag's changelog too
and `changes/` holds only its README. The fold also gathers what to look
at in a host, which the same pull request puts in order
([the look list](#the-look-list)). Before it is merged, the smoke test
has also been through once on what the tag will hold: the newest
[rehearsal on a CI Mac](host-testing.md#rehearsal-on-a-ci-mac) passed on
a commit of `main` that has every change to the smoke test, its scripts
and the plug-in's window, or the candidates workflow is started by hand
on `main` with `rehearse_smoke` and passes; the pull request names the
run. The night's rehearsal runs without REAPER, so when the parts a
script plays in REAPER, or the scripts in `scripts/reaper/`, changed
since the last release, that run is one started by hand with
`rehearse_smoke` set to `reaper`. Then
[`packaging/release-notes.md`](../../packaging/release-notes.md), which
[`prepare_release.py`](../../scripts/release/prepare_release.py) reads for
the words that change between releases, names the preview published before
and lists, in a user's words, what changed since (the
[changelog](../../CHANGELOG.md) holds every change), and any known
limitation that no longer holds is removed from it. Known limitations
hold only what a new user needs; what was checked on which version, and
what matters only to someone coming from an earlier preview, go under
**Checks and earlier versions**, which the notes fold away, as they do the
table of every file below a picker of one file per system. The page says how the
script reads it, including the limitations marked for previews only or for
full releases only. Its merge makes the tag.

1. Run every workflow by hand on the chosen tag (`vX.Y.Z`; the first preview
   comes from a 0.12.x tag): the "Plug-in distribution candidates" workflow
   and, since every release and preview gets the full CI (jrp, 21 November
   2026), the native, VST3, LV2, Audio Unit, fuzz and Lint workflows. Use
   the same tag for both commands below. The first starts the candidate build
   with signed Mac downloads. Omit `-f sign_macos=true` for an unsigned preview.
   The second starts all six required CI workflows.

   ```sh
   gh workflow run release.yml --ref vX.Y.Z -f sign_macos=true
   for w in regression vst3 lv2 au fuzz lint; do gh workflow run "$w.yml" --ref vX.Y.Z; done
   ```

   Manual tag runs use full platform coverage, whereas pushes can
   carry an earlier result forward
   ([drafts and later pushes](ci.md#drafts-and-later-pushes)). The
   version bot's tag push does not start them, because pushes made with the
   workflow token do not trigger other workflows. Wait for every run to pass
   (the candidates take about 25 minutes, most of it waiting for macOS
   runners); step 4 refuses a tag without them. On a tag, the candidate run
   also runs its own files, signed when it signs them, on the
   [clean machines](#publishing-an-unsigned-preview) of step 4, so that the
   run holds the release's installation, uninstall and download evidence
   (REL-47) and step 4 need not run them again (REL-50); a clean-machine
   job that lost its runner is rerun like any other job of the run, and
   one that failed is investigated.

   The "Workload measurements" workflow runs on the tag with "Only the
   everyday budget's workloads" ticked
   (`gh workflow run workloads.yml --ref vX.Y.Z -f budget=true`), which
   checks [the everyday budget](fft-measurements.md#the-everyday-budget)
   on the Linux, macOS and Windows runners. Step 4 does not require this
   run, but reports it: a failed or missing run is a warning in its log
   (REL-48). A job that failed is investigated before step 5's Publish (the
   log's last lines say whether a workload was over the budget or the
   build or benchmark failed), and a rerun that passes does not settle it
   alone: runners draw different CPUs from run to run. Compare the job's
   machine line and figures with the
   [measured workloads](fft-measurements.md#supported-workloads), and
   compare the engine with the previous preview's tag on one machine, both
   at the budget's setting:

   ```sh
   python3 tests/native/benchmarks/compare_engines.py --baseline vPREVIOUS \
     --candidate vX.Y.Z --baseline-latency 0 --latency 0 --callbacks 64 \
     --taps 65536 --layouts stereo,crossover --work ../engine-compare
   ```

   Its defaults compare the baseline at Latency 256 with the candidate at
   Latency 0, which costs more by itself. Record what was found in
   the release evidence, and tell jrp, who decides whether a real
   regression holds the preview.
2. For the host smoke test, take the files from the candidate run:
   the `candidate-macos-arm64` or `candidate-macos-x86_64` artifact, or
   `complete-preview-candidate` (made by the `collect` job), whose
   `SHA256SUMS` lists every file.
3. Run the [smoke test](host-testing.md#smoke-test-for-a-release) in
   at least one host. Read the candidate run's `responsiveness` job
   ([responsiveness qualification](#responsiveness-qualification)): if it
   did not qualify the candidate, investigate why, and qualify it on the
   [reference machine](#a-reference-machine); the release notes give the
   result either way.
4. Run "Draft preview release" from `main` (Actions, then "Run workflow"),
   giving the candidate run's ID (the number in its address), or
   `gh workflow run publish.yml -f run_id=<ID>`. The notes take the
   responsiveness sentence from the run's `responsiveness` job. When that
   job did not qualify the candidate, give the reference machine's result
   in one sentence too (`-f qualification="<result>"`), in one of the two
   forms its [verdict](#a-reference-machine) takes; the draft is refused
   without it, and the notes say first that CI did not qualify it.
   It refuses a run that was not started by hand on a `vX.Y.Z` tag, did not
   pass, or whose tag holds another commit or `VERSION`. For each of the six
   CI workflows in step 1, it requires the newest manual run on that exact
   tag and commit to have completed successfully on its latest attempt.
   It checks this during preparation and again immediately before creating the
   draft. The selected candidate build must also still be complete and successful.
   An older pass cannot qualify a failed, cancelled or unfinished run.
   It checks every file
   against `SHA256SUMS` and the candidate record, and refuses if a release or
   draft for the tag already exists. Next, its clean-machine jobs (REL-9 and
   REL-11, [`clean_machine.py`](../../tests/release/clean_machine.py)) run
   every platform's exact files on machines that never built Convolver: stock
   Ubuntu 22.04, Ubuntu 24.04, Debian 12 and Fedora images with only Python
   added, on x86-64 for one Linux package and on 64-bit Arm for the other
   (REL-68); a Windows Server 2025 runner (the package is built on 2022) and a
   Windows 11 on Arm runner, and a second Windows Server 2025 runner for the
   32-bit package, with a 32-bit Python so that it can load the 32-bit
   plug-in; and macOS 15 runners, Apple silicon for the
   arm64 package and Intel for the x86-64 one (both are built on macOS 26).
   Each checks the files' sums, unpacks the ZIP into a folder whose name has
   spaces and `ü`, runs `package_smoke.py` there without the build's SDK tools,
   and loads the VST3 library as a host does to list its factory's classes
   against [`identities.json`](../../plugins/identities.json) (no instance,
   no audio); on Linux `package_smoke.py` also loads the LV2 library and
   checks the plug-ins it describes against its `manifest.ttl` and
   `identities.json` ([`lv2_bundle.py`](../../tests/release/lv2_bundle.py)); on Windows the installer is also run silently and must install
   exactly the ZIP's files, byte for byte, plus its uninstaller; installed
   again over itself, as an upgrade does, with the installed uninstaller or
   plug-in open in another program, it must stop and change nothing
   (REL-55), and with the uninstaller held as a running program's file is
   (REL-54) it must finish; the
   installed CLI renders a first-use example and the installed library
   loads, and the uninstaller must remove every file and registry key. On
   macOS the `.pkg` is installed and checked as on the build machine
   ([`macos_installer.py`](../../tests/release/macos_installer.py): exactly
   the ZIP's files in place, the signatures, the installed Audio Unit through
   `auval -strict`), the installed VST3 library loads, the installed CLI
   renders a first-use example, and the shipped `uninstall.sh` must remove
   every installed file. The jobs exercise the [minimum systems](#candidates).
   GitHub has no Windows 11 image for x86-64, so the Windows 11
   job runs the x86-64 package, and an x86-64 Python, under Windows' own x64
   emulation on Arm, as a Windows 11 Arm computer would; an x86-64 Windows 11
   computer is not tried. GitHub's Windows images include the Visual C++
   runtime and its macOS images include Xcode, so a computer without them is
   not tried either, and nothing is downloaded with the quarantine mark that
   Gatekeeper checks. Nothing is drafted unless all pass. The candidate run
   on the tag ran the same jobs on the same files (step 1), with the tag's
   list of machines, so the draft runs only the machines whose job did not
   pass there or whose entry in `main`'s list differs from the tag's; for
   a run since REL-47 and an unchanged list that is none. Its summary names
   the machines it reused (REL-50). To run them all again, for example
   after GitHub has changed a stock image, add
   `-f rerun_clean_machines=true`. The jobs the draft runs come from
   `main` and the scripts from the tag, so a tag made before REL-11 (whose
   `clean_machine.py` has no macOS check) fails the macOS jobs: draft such a
   tag from a commit of `main` before REL-11, or make a new tag. A tag made
   before REL-28 has no 32-bit Windows package: its preview has none, as
   its own release policy lists none, and its 32-bit clean-machine job
   runs nothing; nor has a tag before REL-68 an Arm64 Linux package. These are
   not host tests; the scripts come from the tag, as the files do. It
   then creates a draft pre-release on the tag, with every platform's files: the ZIP
   archive for each, the `.pkg` installers for macOS arm64 and
   x86-64 and the `-unsigned-setup.exe` installers for Windows x86-64 and
   x86, Convolver Doctor (DIAG-51) on its own as
   `Convolver-Doctor-<version>-windows-x86-unsigned.exe`, the 32-bit
   package's `bin\convolver-doctor.exe` byte for byte (the gate checks this
   against that package's sealed manifest; a tag before DIAG-51 has none), with the
   [corresponding source](#licences-and-corresponding-source)
   (`Convolver-source.tar.gz`). The first preview held only the macOS files;
   Windows and Linux joined from the second
   ([decisions](../project/decisions.md#releases)). Its notes give
   what changed since the previous preview, the SHA-256 of each attached
   file and each system's command to check it, a line on who the 32-bit
   Windows files are for when they are attached (REL-28), the run link, the source
   commit, links
   to the [install guide](../use/install.md) at the tag,
   the known limitations (among them that LV2 has no window and the
   Linux VST3 plug-in a smaller one, and what nobody has tried in a host on the preview's own
   files; correct that entry for each preview before its draft), how to
   [report a problem](../use/report-a-problem.md) (Copy Diagnostics on macOS
   and Windows or the Convolver log on Linux, the host and its
   version, how the filter was loaded, and whether playback, export or
   reopening is affected) and the responsiveness result. Finally it downloads
   every attached file again and compares it with its sum. The run's summary
   shows the notes and links to the draft. A pull request that changes the
   workflow or its scripts runs a dry run on the newest candidate run on a
   tag: every check, the clean-machine jobs and the notes, but no draft.
   It runs every clean machine it lists, as it tests its own scripts, and
   its summary names those a release would reuse from the run.
   While the pull request is a draft, the dry run takes only the eight Linux
   clean machines; marking it ready runs all thirteen (CI-97). The summary
   says that the candidate and evidence meet every gate the prepare job
   checks, never that the release passed: the draft also waits for the
   clean machines (REL-48).
5. Read the draft as a user would, and check its notes against the tag and
   the attached files: the version, what changed, the known limitations and
   the download links. The automated tag CI check ends at draft creation.
   If a required workflow has since started or been rerun, repeat the tag CI
   check from step 4 and wait for it to pass before pressing **Publish release**.
   You may edit the draft notes before publishing. Keep the attached files intact. To start
   again, delete the draft and run step 4 again. Never replace or edit an
   asset after publication; a fix gets a new version.
6. Download one asset from the published page and compare it with its line
   in the notes, and download every one of the candidate run's
   `symbols-<platform>` artifacts, one for each platform in the
   [release policy](../../packaging/release-policy.json), and keep them
   ([debugging symbols](#debugging-symbols)): artifacts expire after 90 days.
   One command fetches them all into a folder named after the version:

   ```sh
   gh run download RUN_ID -R jrp2014/convolver -p 'symbols-*' -D release-symbols/X.Y.Z
   ```

   Then record the published version in the
   [changelog](../../CHANGELOG.md): a heading for the tag above the entries it
   contains. If `main` holds fragments that the tag holds too (compare
   `git ls-tree --name-only vX.Y.Z changes/` with `changes/`), merged after
   the release-notes pull request's last fold, fold them in the same pull
   request and move their entries under that heading. In the same pull
   request, take out of [the look list](#the-look-list) every entry the
   tester answered ok. The change touches no source, so it gets no new
   version.
7. Keep the release's files for later builds (COMPAT-1), for a formal
   release such as 1.0.0, and for a preview only when it changes the saved
   state; every folder already kept stays (jrp, 4 December 2026,
   [decision](../project/decisions.md#releases)). On Linux x86-64,
   download every published ZIP, unpack the x86-64 Linux one, build
   `convolver_vst3_render` (a VST3 build without sanitizers), and run
   [`tests/upgrade/capture.py`](../../tests/upgrade/capture.py) with the
   tag's version, commit and candidate run, as its docstring shows. It copies
   the example presets, renders them with the package's own CLI and VST3
   plug-in, writes `tests/upgrade/X.Y.Z/manifest.json` with each file's SHA-256,
   and stores any new unique payloads under `tests/upgrade/objects/` (TEST-27). Then
   build `convolver_lv2_render` (an LV2 build with tests) and run
   [`tests/upgrade/capture_lv2.py`](../../tests/upgrade/capture_lv2.py) on
   the same ZIP: the package's LV2 plug-in saves each case's state through
   lilv and renders it, writing `lv2.json` and any new payloads. On an Apple silicon Mac,
   install the macOS arm64 ZIP's `Convolver.component` for the user and run
   [`tests/upgrade/capture_au.py`](../../tests/upgrade/capture_au.py) with
   that ZIP: the package's Audio Unit saves each case's `ClassInfo`, writing
   `au.json` and any new payloads. Without a Mac, a temporary job in the pull request's
   Audio Unit workflow can run it on a macOS runner, print the files'
   SHA-256 and hand back `au.json` and any new files under `tests/upgrade/objects/`, either pushed to a scratch branch, from
   which a cloud session fetches them, or printed in the log as a base64
   archive, which a cloud session reads through the API (0.18.29's printed
   in the log; 0.19.21's and 0.22.10's: job `capture` in `au.yml`
   at commit 33f9e2b, #404; 0.22.27's to 0.22.41's at commit 24fedf47, #468,
   run 46613911730; 0.22.68's at commit ca977d06, #506, run 47224824832;
   0.22.79's at commit aed67550, #515, run 47429736385; 0.22.87's at commit
   89aa2016, #539, run 47553061810; 0.23.2's at commit 7efc11b4, #564,
   run 47640702187; 1.0.0's at commit 51713259, #571, run 47693191048;
   1.2.7's, printed in the log, at commit b8814a00, #600, run
   48661645320; 1.2.19's likewise at commit d263126e, #623, run
   49007051135; 1.3.22's likewise at commit f5f7a428, #664, run
   49155586999; 1.4.14's likewise at commit 941a105d, #711, run
   50423102626; 1.4.31's likewise at commit a5c28220, #734, run
   50661388049; 1.4.53's likewise at commit 314766b4, #774, run
   50910179652; 1.4.71's likewise at commit dd1e057b, #796, run
   51484547727; 1.4.99's likewise at commit 6ea16a73, #870, run
   52004484690; 1.5.0's likewise at commit 3fffb149, #917, run
   52192062622; 1.6.19's likewise at commit aa79c605, #968, run
   52629736992). On a draft, start the workflow by hand ("Run workflow" on
   the branch), remove the job before the pull request is marked ready, and
   leave any scratch branches for the fortnightly deletion of merged
   branches.
   Open a pull request with that folder. The project the
   [smoke test](host-testing.md#smoke-test-for-a-release) saves in part B
   (`work/saved-with-PREVIOUS.rpp`) was saved with the previous release:
   once jrp sends it, keep it in that release's folder with
   [`tests/upgrade/capture_reaper.py`](../../tests/upgrade/capture_reaper.py),
   as its docstring shows.
   What the folder holds and how later builds are checked against it:
   [files from released builds](../../tests/upgrade/README.md).

If the workflow is unavailable and jrp prepares the draft by hand, apply the
same checks in step 4. From the reviewed publication checkout, run
`GITHUB_REPOSITORY=jrp2014/convolver python3 scripts/release/tag_ci.py "$TAG" "$SHA" "$RUN_ID"`
with the candidate’s version tag, full source commit and run ID, using an authenticated
`gh`. Run it at preparation and again immediately before creating the draft.
A nonzero exit blocks the draft. Verify the candidate hashes and clean-machine
results from step 4, then review and publish as in step 5.

A preview is drafted as a pre-release whatever `production_enabled` says. Release notes identify which
Mac downloads carry Developer ID signatures. Windows previews remain unsigned.

## After publishing: make it findable

For the [independent walkthrough (REL-3)](../project/status.md#next-milestone-an-independent-user-runs-a-preview),
send the tester to the newest published package on GitHub Releases.

People who already use the `.cfg` format find Convolver through search, the
old SourceForge site and the forums where room correction is discussed. Posts
and listings announce Convolver, not a release, and link the
[README](../../README.md), whose Download line names the latest release, so
they stay true after the next one. After each release jrp does steps 1, 2
and 4; the others are done once. Each step needs repository settings or
jrp's own accounts:

1. In the [README](../../README.md), point the Download line, the quick
   start's release page and its links to the installation guide at the
   latest release; the guide links go to that tag's copy
   (`blob/vX.Y.Z/docs/use/install.md`), so they describe the installer
   people download rather than `main`'s, whose next installer may differ.
   Check that each linked heading exists in that copy. With the first
   preview, also add build-status, licence and latest-release badges.
2. Check that the repository description, topics, Website field and
   [social preview](../../.github/social-preview.html) still list the formats
   and platforms the project offers; regenerate and upload the image if not.
3. Add a note linking to the README to the old
   [SourceForge project](https://sourceforge.net/projects/convolver/)'s
   files, keeping the 4.4 Windows download available for Windows Media Player
   users. Uploading the packages there instead is redistribution, so the
   source bundle goes with them ([licences](#licences-and-corresponding-source)).
4. Update the [KVR Audio listing](https://www.kvraudio.com/product/convolver_by_convolver_sf_net)
   (formats, platforms, version; its download link goes to the README). Post
   in KVR's news once, and again only when a release adds a format.
5. Post once in each community where `.cfg` users ask questions: Roon
   Community (DSP), AV Nirvana (REW and Audiolense), JRiver Interact, diyAudio
   (PC Based), Audio Science Review and Hydrogenaudio. Post again only when a
   release adds a format.
6. Propose the LV2 plug-in to
   [awesome-linuxaudio](https://codeberg.org/nodiscc/awesome-linuxaudio),
   which takes additions as pull requests on Codeberg.
7. Once CFG-1 has tested Roon, ask Roon to link the repository from its
   [convolution help page](https://help.roonlabs.com/portal/en/kb/articles/dsp-engine-convolution),
   which links only to the old site's format pages.

## Production gates

A production release is a full GitHub release, not a pre-release. The first
is 1.0: signed with an Apple Developer ID and notarized on macOS, and tested
in CI elsewhere. The Windows packages stay unsigned, so Windows shows a
SmartScreen warning, and the Windows and Linux plug-ins may ship without
named-host tests, which the notes then list as not verified
([decisions](../project/decisions.md#releases)). Since 1.0 the Windows and
Linux files may also ship without an upgrade test and the ZIPs without an
uninstall test, which no check runs on the shipped files; the notes list
those as not verified too (jrp, 6 December 2026).
`production_enabled` in the [release policy](../../packaging/release-policy.json)
stays false until jrp authorizes production releases, as he did for 1.0 on
6 December 2026; only the JSON value `true` turns it on
(REL-15: the policy check refuses anything but `true` or `false`). A
production release needs every one of these, with evidence bound to the
final file hashes:

- Apple Developer ID Application and Installer identities, notarization and
  final assessment, for both macOS packages.
- Clean installation from a download, upgrade and uninstall, on machines at the
  minimum system versions, using the [Windows jobs listed above](#candidates) for Windows 11.
- A host test on macOS of each installer, for each plug-in format and
  architecture, which also counts for its ZIP, whose files the installer
  installs byte for byte (`macos_installer.py` checks that on every
  candidate; jrp, 6 December 2026): for 1.0 and the releases after it,
  until jrp decides otherwise, the short
  [smoke test](host-testing.md#smoke-test-for-a-release) on the files the
  installer installed, in REAPER (VST3) and GarageBand (the Audio Unit) on Apple
  silicon, with the Intel package under Rosetta, including a project saved
  by the previous release reopened (parts B and E of the smoke test, which
  [`scripts/mac_smoke.sh`](../../scripts/mac_smoke.sh) guides; a script
  works those parts in REAPER, and
  [its findings stand for a person's answers](host-testing.md#smoke-test-for-a-release);
  jrp, 29 December 2026). The nightly
  [rehearsal of the smoke test](host-testing.md#rehearsal-on-a-ci-mac)
  on unsigned packages, with every question skipped, is no host test
  and gives no evidence. The fuller
  [production qualification](host-testing.md#production-qualification)
  is not yet required.
- A final dependency and licence review, and jrp's explicit authorization.

The [Mac walkthrough](host-testing.md#choose-the-run) is the same for each
candidate: the **short** walk (jrp, 29 December 2026), which holds the
upgrade from the previous published release, eight steps by hand in the
installer, REAPER and GarageBand, and [the look list](#the-look-list). Run
it once.

- What takes longer in a host (VoiceOver, keyboard-only use, the window
  dragged and resized, the Speakers panel, lists at other rates, the
  crossover, Reservoir, Manual after Estimated) is a
  [deeper check](host-testing.md#the-deeper-checks), worked only in a
  release whose look list names it. Read the list before the tag, as
  [the look list](#the-look-list) says.
- With window changes, also do the
  [Windows host checks](host-testing.md#the-windows-window-in-a-host).
- Use **extended** for every deeper check whether or not the list names
  it, or for a suspect reopened render. It asks what no script or log
  answers; add `CONVOLVER_SMOKE_SCRIPT_STANDS=no` to be asked what the
  script answers as well.
- After significant design changes, also arrange a
  [newcomer's walkthrough](host-testing.md#a-newcomers-walkthrough-of-the-window)
  with someone who has never used Convolver. The next one follows PLUG-119.

1.0 is treated as a beta (jrp, 5 December 2026,
[decision](../project/decisions.md#releases)): the independent walkthrough
(REL-3), the [responsiveness qualification](#responsiveness-qualification)
and the [checks left](../project/status.md#checks-left-before-publication)
do not hold it back. The 1.0 release-notes pull request lists each one not
done on the release's files as a known limitation, marked not verified.
The shorter host test stands for later releases too until jrp decides
otherwise.

Promotion also needs every platform's files, matching sources and notices, and
unchanged final hashes. Signing comes before the final hashes. A passing CI run
is not enough to change the policy. Windows signing, outside 1.0, has a historical
starting point in `git show f4519022c:scripts/release/sign-windows.ps1`.

What production needs of each platform is in its `production` rules in the
policy: `signed` (on macOS, also notarized) and `unverified`, the kinds of
`required_production_evidence` it ships without. An unverified kind is not
required, but a result given for it must still have passed, on the same
bytes. For the Intel Mac, `host_execution` lists the accepted ways to run
the host. [`promotion_gate.py`](../../scripts/release/promotion_gate.py) checks
them with `--production`, and also refuses a production file whose name says
`preview`, or `unsigned` on a platform that is signed. The policy's `channel`
must not be `developer-preview`, and every platform's files must have been
built for the policy's channel, as the candidate record says from the
artifact manifest (REL-23), so files built as a preview are never promoted.

The evidence is reviewed in a pull request to `main` that adds
`packaging/evidence/X.Y.Z.json`:

```json
{
  "schema": 1,
  "version": "1.0.0",
  "evidence": [
    {
      "kind": "license_review",
      "result": "passed",
      "record": "https://github.com/jrp2014/convolver/pull/NNN",
      "files": {"Convolver-1.0.0-macos-arm64.zip": "<SHA-256>"}
    }
  ]
}
```

Each entry is one kind of evidence for every file it lists, by name with the
SHA-256 it was given for: a ZIP or an installer. `record` links to where the
result is written down: an `https://` address with a host and no spaces (a
bare `https://` is refused, REL-23). A `host` entry also gives `formats`, the plug-in
formats it tested (`vst3`, `au`, `lv2`), and `host`, `host_version` and
`os_build`, each as text (`"host_version": "7.29"`, not a list or a number:
the gate refuses anything else as it reads the file, REL-20), `architecture`,
`sample_rates` and `channels`, the rates and channel counts it covered, at
least one of each, every item a whole number (rates in Hz); the notes name
them with the test (REL-1's gate for 1.0, which replaced REL-15's 44.1, 48
and 96 kHz, mono and stereo, until jrp decides otherwise). A host entry
may also say how the test was made, its `method`: `script` where the smoke
test's script worked the host in the person's place, `hand` where a person
did, `script-and-hand` for some of each. `evidence.py` writes it from the
smoke results, the gate refuses any other value, and the notes then say
"by script", "by hand" or "by script and by hand" after each test in
place of calling every test one made by hand; evidence without it, as
releases up to 1.6.19 have, reads as before. Give a host entry written
by hand, as those for Windows and Linux are, `"method": "hand"`. The
release notes name only host tests the gate accepted. Where a platform's host tests are
required, each format its files ship needs its own passing test (REL-17):
a macOS file needs a VST3 test and an Audio Unit test, which are usually
two entries, for example REAPER with `"formats": ["vst3"]` and GarageBand
with `"formats": ["au"]`. A file may have one test per format.

For the Intel Mac, also give `host_execution` as `rosetta` or `native-intel`,
with `architecture` set to `x86_64` in both cases. Omit `host_execution` on
all other platforms. The production gate rejects host evidence that gives it
there. The release notes state which Intel host mode was tested. For example, after completing the [Intel host
steps](host-testing.md#intel-mac-host-under-rosetta), a VST3 entry has this
shape. Replace the placeholders with observations and include only files
actually tested. Make a corresponding entry for the Audio Unit.

```json
{
  "kind": "host",
  "formats": ["vst3"],
  "result": "passed",
  "host": "REAPER",
  "host_version": "<tested version>",
  "os_build": "<macOS build>",
  "architecture": "x86_64",
  "host_execution": "rosetta",
  "sample_rates": [44100, 48000, 96000],
  "channels": [1, 2],
  "record": "https://github.com/jrp2014/convolver/pull/NNN",
  "files": {"Convolver-1.0.0-macos-x86_64.zip": "<tested ZIP SHA-256>"}
}
```

To draft a production release, run "Draft preview release" as in
[publishing](#publishing-an-unsigned-preview), with **release** set to
`production` (`gh workflow run publish.yml -f run_id=<ID> -f release=production`, with
`-f qualification="<result>"` when the run's `responsiveness` job did not qualify it).
Its prepare job checks the candidate's files with the tag's policy, as for
a preview, but takes what production needs (`production_enabled`, the
required evidence and each platform's `production` rules) and the evidence
file from `main`, so a tag made before a decision is judged by it. It
refuses unless every gate passes, then drafts a release that is not a
pre-release, titled "Convolver X.Y.Z", whose notes say which platforms are
signed and that the Windows files raise a SmartScreen warning. What was
tested comes from the evidence attached to the candidate, as the gate
accepts it (REL-12, `verification_facts()` in `prepare_release.py`, whose
facts the tests check). The gate judges each ZIP and installer on its own
evidence, with one exception: a macOS installer's host test also counts
for its ZIP where the ZIP has no test of that format of its own
(`counted_host_tests()`). The notes follow the gate: they name each host
test that holds, with its host, version, system build, record, formats and
the rates and layouts it covered, and which of the platform's files it
holds for when not all of them, saying of an installer's test that counts
for the ZIP that the installer installs the ZIP's files byte for byte; and they list as a
known limitation each kind a platform's `unverified` rules let a file ship
without and its evidence does not cover (for host tests, each format
without one), naming a whole system, one architecture of it, or the files
that lack it. They say those files were checked automatically
only when the evidence shows it for each. A kind the rules require never
reaches the notes untested, since the gate refuses it. The known limitation on what a
preview checked is left out; the release-notes pull request for the release
writes what was checked on it. A pull request's dry run also runs the
production checks on the same candidate and lists in its summary every gate
not yet met, with the production notes.

### Drafting the release evidence

[`evidence.py`](../../scripts/release/evidence.py) writes the evidence
file and a skeleton of its record (REL-47) from the tag's candidate run,
which prints its candidate record and `SHA256SUMS` in its `collect` job's
log, the tag's full CI and the smoke test's results, so nobody copies a hash by hand:

```sh
python3 scripts/release/evidence.py RUN_ID --smoke smoke-results.tsv
```

It writes `packaging/evidence/X.Y.Z.json` and
`docs/archive/reviews/DATE-release-evidence-X.Y.Z.md`, each entry bound to
the candidate's hashes and linked to a section of that page:

- **passed**, only where CI shows it: `automated` and `sanitizers` when
  the candidate run and the six required workflows passed on the tag;
  `source_rebuild` when the candidate run passed; `clean_install`,
  `download` and, for the installers, `uninstall` when every clean machine
  of the candidate run passed; `upgrade` on macOS when its `check-signed`
  jobs, which install the signed packages over older installations, passed.
- **pending** for each documented host test and the licence review.
  The gate refuses pending entries. A person reviews the observations,
  failures and skips, checks dependencies against the last licence review,
  fills in **To write** and marks only the verified entries `passed`.

Use the finished `smoke-results.tsv` from the [Mac walkthrough](host-testing.md#choose-the-run).
It supplies the machine, host versions, installer hashes, automatic results,
omitted steps, the answers and what the smoke test's script found in
REAPER. The version, commit and both installer SHA-256s must match the
candidate. The installed binary must match the expected version and the
version the host loaded must be confirmed: by the script in REAPER, which
reads it from the Convolver log and whose answers stand for a person's
where the tester was not asked (the results' `script_answers` says
`stand`); by the smoke test's own reading of the log once the tester has
answered the step ok (G1.version, and the sample rates F1.rate and
G2.rate); or, where the script left a version question to the tester
(E1.version, H1.version, H2.version), by the tester's ok. An ok that the
smoke test did not take, because the log showed no such host at work, is
a skip in the results and confirms nothing. Each row records how it was
made, its `method`. Each row also needs a verified package receipt and
a binary with the right architecture and a valid signature. A missing,
failed or skipped requirement leaves out the affected rows; while the
script only runs beside the tester (`beside`), the tester's answer
decides a row and a finding of the script that failed is listed.
**Missing evidence** lists every failed check and answer, even one that
no row requires.

Beside the rows, the report has these sections for what the smoke test's
scripts did:

- **Answered by the script, read from the log, not taken.** Three lists
  before the rest: the questions the script answered in REAPER and the
  tester was not asked, what the smoke test read from the Convolver log
  for a step answered ok, and every ok it did not take, with what the log
  lacked.
- **The script beside the tester.** Only for a run made with
  [`CONVOLVER_SMOKE_SCRIPT_STANDS=no`](host-testing.md#smoke-test-for-a-release).
  Every question that has both a finding of the script in REAPER and the
  tester's answer is listed with both, whichever row it belongs to,
  followed by how many agree and, for each that differs, the question
  with what each said. A skip on either side compares nothing and is
  counted apart.
- **The window by script.** What part W recorded (`window.look`, and each
  finding that failed or could not be tried), with a **To write** for
  [the review of its pictures](#the-window-by-script). A part W that was
  skipped, or recorded nothing, is listed under **Missing evidence**:
  there is then no complete set of pictures to review.
- **The look list.** Each entry part L asked, with its answer, then which
  entries were answered ok and [leave the page](#the-look-list) once the
  release is published, and which stay. An entry that names a
  [deeper check](host-testing.md#the-deeper-checks) has the answers of
  that check's questions as its note. A list that could not be read, an
  entry without an answer, and a finished run whose results say nothing
  of the list, as a smoke test older than part L writes them, are listed
  under **Missing evidence**.

| Installed format | Automatic checks | Required host observations |
| --- | --- | --- |
| Apple silicon VST3 in REAPER | Previous and candidate VST3 versions, each requested REAPER render | B1 save with echo and −3 dB, E1 version and restored sound and gain, F1 echo at 48 kHz with its channels and list entry. Only F2 confirmed whole (double hit, rate, badge and list entry) adds 96 kHz; a walk that did not ask it, as the short walk does not unless the look list names `list-rates`, lacks nothing. |
| Apple silicon Audio Unit in GarageBand | Candidate Audio Unit version | G1 version, G2 echo at 44.1 kHz and bypass |
| Intel VST3 in REAPER | Intel VST3 version and Rosetta render | Intel process, H2 version and echo at 48 kHz |
| Intel Audio Unit in REAPER | Intel Audio Unit version and Rosetta `auval` | Intel process, H1 version, echo at 48 kHz and bypass |

The report lists the questions and answers in that file. It also shows
Q4 by host and action, with second Escape
and Undo for REAPER only. Record Undo against a fresh parameter edit
with the chain open. A skipped Undo leaves the close and reopen result
intact. An earlier combined Q4 stays combined. A failed window check
needs review even when the playback evidence above is complete.
Keep `smoke-log.txt` for diagnosis. Older transcripts with `EVIDENCE` lines
can still populate the report, but cannot establish separate version
confirmations. Neither screenshots nor CI results supply a missing answer.

A check that did not run or did not pass is left out, so the gate refuses
it too, and the page's **Missing evidence** section and the script's
warnings name it, with every failed check in the smoke log and what the
gate would still refuse once the pending entries are marked. The page also
lists the workloads run and every attempt of the responsiveness job; add
its row to the [reviews index](../archive/reviews/README.md). The script
needs an authenticated `gh`. A candidate run made before REL-47 printed no
record and ran no clean machine, so its evidence is still written by hand.

### The window by script

The smoke test's part W leaves `window-look.zip`: the pictures its own
host drew of Convolver's window in each state, what accessibility says of
each, and its findings
([what it does](host-testing.md#smoke-test-for-a-release)). Whoever
drafts the evidence reviews it before any entry is marked `passed`:

1. **Compare what the window says with the last release.** From the
   repository's top folder, with the ZIP copied into it:

   ```sh
   python3 scripts/smoke/window_compare.py tests/smoke/window-text.txt window-look.zip --keep
   ```

   It prints, for each state, the lines of accessibility text that are
   new, gone or changed since the text kept in
   [`tests/smoke/window-text.txt`](../../tests/smoke/window-text.txt), and each
   picture that is new, gone or of another size. What changes at every
   run is left out first: levels, times, Processing time's figures,
   version numbers, the folders in front of a file's name, scroll bars,
   and the notice that Convolver has run late, which a busy Mac brings
   and which the script names where it showed. The processor the plug-in
   was built for, its FFT backend and its CPU kernels are compared.
   `--keep` then replaces the kept text with this release's, so the
   evidence pull request shows the differences as its own diff. It keeps
   nothing from a run that lacks a state or a picture kept before, as a
   run that ended early does. Each
   difference is either what an entry in the changelog since the last
   release says would change, or a finding: a control or a label that
   went, moved or lost its name is one. The script judges nothing and
   ends with status 1 when anything differs.
2. **Read every picture.** Light and Dark of each view, the refusal, the
   small and the large window, and the list at each rate. Look for text
   that is cut off or overlaps, a control that is missing or out of
   place, anything unreadable in Dark, a plot without its axes or
   legend, and a state that does not say what plays. Where the last
   release's ZIP is at hand, look at the two side by side.
3. **Report.** Say in the evidence pull request what differed and why,
   and what the pictures showed, under the **To write** of the record's
   **The window by script** section. A finding is a new open item in
   `TODO.md`, and jrp decides whether it holds the release.

The text was first kept from a rehearsal on a macOS 26 runner (29
December 2026), so the first comparison with a smoke test on jrp's Mac
also shows what differs between the two Macs: the pictures' sizes in
pixels, which a Retina display makes larger, and the large window,
which is as tall as the screen allows. The window opens there as a new
installation's does, whatever the tester's own choices in the Response
view are. The review reads the window in the smoke test's own host
only. The window in REAPER and GarageBand, a click, Choose File… and
VoiceOver stay with the tester's answers.

### The look list

[What to look at in a host](../project/host-look.md) holds one entry for
each change merged since the last release that alters what a plug-in host
shows and that no script or test shows in a real host. Entries arrive
from the **Host look** sections of
[change fragments](workflow.md#change-fragments) when they are folded,
and the smoke test's part L asks each one of the tester
([what it does](host-testing.md#smoke-test-for-a-release)).

1. **Before the tag,** the release-notes pull request reads the list
   after its fold. It puts the common journeys first, puts entries on one
   journey into one entry, and takes out an entry that a script, a test
   or a later change has made unnecessary, saying which in the pull
   request. Ten entries at most go to the tester: the fold says when
   there are more. Each entry still starts with its TODO IDs and ends
   with its question, in plain text. An entry that names a
   [deeper check](host-testing.md#the-deeper-checks)
   (`ID: Deeper check NAME: what changed. Question?`) has the smoke test
   work that check's own steps: keep its first words as they are, and
   count the time its questions take when choosing the ten.
2. **After the smoke test,** each answer is in `smoke-results.tsv` under
   L1, L2 and so on with the entry's words, and the record
   `evidence.py` drafts lists them under **The look list**, with the
   entries answered ok named as those to take out. An entry answered fail
   is named under the record's **Missing evidence**, like any failed
   answer.
3. **After publishing,** the pull request that records the published
   version takes out of the page every entry the tester answered ok (the
   tag's list is `git show vX.Y.Z:docs/project/host-look.md`, and its
   entries are L1 onwards in that order), so that the next release asks
   only what is left and what merged since. It also writes the release
   into the last column of
   [the deeper checks](host-testing.md#the-deeper-checks) for each check
   whose questions were all answered ok. An entry that was not asked,
   because part L was skipped, stays. So does one
   answered skip or fail, unless it goes to `TODO.md` as an open item
   because it should not wait for the next release.

## Licences and corresponding source

Convolver's source, and FFTW when a build selects it, are GPL-2.0-or-later.
The programs built with Apache-2.0 code are distributed under
GPL-3.0-or-later: the Audio Unit because of AudioUnitSDK, and the tools, the
LV2 plug-in and the VST3 plug-in outside macOS because libsndfile includes
Apple's ALAC code ([licences](../use/install.md#licences) lists them and says
why). Every package therefore holds `licenses/GPL-3.0.txt`,
`licenses/Apache-2.0.txt` and `licenses/Convolver-libsndfile.txt` (Apple's
attribution) beside `licenses/libsndfile.txt`, from `packaging/licenses/` and
`plugins/au/`. `verify_artifact.py` refuses a new package without them, or
whose VST3 credits or LV2 description give the wrong licence, and the
installer checks hold the installed copies to the same rule
(`libsndfile_licence_problems()` in `contract.py`). A candidate built before
them, such as a publishing dry run's, passes those checks without them.
libsndfile is LGPL-2.1-or-later; the VST3 SDK is MIT; AudioUnitSDK is
Apache-2.0 (`licenses/audiounitsdk.txt` in macOS packages); the built-in
PFFFT, in the Linux and Windows packages, carries FFTPACK's NCAR licence and
its authors' BSD-style notices, shipped as `licenses/PFFFT.txt`, and the
built-in Ooura FFT, which PFFFT builds use for transforms under 32 points
and every package's plug-ins and command line use for Response analysis
(`--inspect --response` and the Response tab), has a
permissive notice, shipped as `licenses/Ooura.txt` in every package
(`verify_artifact.py` refuses a package without it or without the notices
of its backend). Packages include
the upstream author and licence files, and FFTW's notice only in builds that use
it. The VST Compatible logo is Steinberg's, from the VST 3 SDK's documentation
(MIT), used under Steinberg's
[usage guidelines](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST%2B3%2BLicensing/Usage%2Bguidelines.html)
([trademarks](../../packaging/trademarks/README.md)).

Preview libraries are static and libsndfile's optional codecs are disabled. The
complete source and build scripts allow rebuilding and relinking with modified
libraries. When redistributing, do not add proprietary components or leave out
the corresponding materials. A production review must examine the exact
shipped combination, including installer and runtime notices.

Upstream terms: [FFTW](https://www.fftw.org/faq/section1.html#isfftwfree),
[libsndfile](https://libsndfile.github.io/libsndfile/),
[Apple notarization](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution)
and [Microsoft SignTool](https://learn.microsoft.com/en-us/windows/win32/seccrypto/signtool).

The 18 October 2026 [developer-preview record](../archive/releases/2026-10-18-developer-preview.md)
keeps the original evidence, including the local signing limitations found
then.
