#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Decide which CI work a pull request needs from the files it changes.

Each workflow that builds or packages starts with a small `scope` job that
runs this script with its own name (`--workflow`); its other jobs run only
when the answer says so. Lint runs for every change and is not gated. A
changed file is one of these kinds:

- documentation: Markdown anywhere and everything under docs/, unless listed
  below. Lint (pre-commit, including the link and repository checks) covers it.
  So nothing under docs/ may be built: benchmark programs live in
  tests/native/benchmarks/ and only their dated results in docs/benchmarks/.
- packaged documentation: pages copied into the preview packages. These also
  need the candidate workflow, which runs the packaged guide's examples;
  a guide in docs/use/ needs it only if the change alters such an example
  or shows an image file no other guide shows (CI-81, CI-84).
- one plug-in format's own files (CI-13): its adapter and its tests. These
  need that format's workflow. The macOS window that VST3 and the Audio Unit
  share (plugins/editor/mac/) counts as a format of its own here, needing
  both formats' workflows (CI-26). So does the Linux window
  (plugins/window/, tests/window/; VST3-13), which only the VST3 workflow's
  Linux jobs and the Linux candidate build.
- release files (CI-34): scripts/release/, tests/release/ and packaging/,
  apart from the few that other workflows use. Only the candidate workflow
  uses them.
- upgrade files (CI-42): tests/upgrade/, the files kept from published
  releases (Markdown included, as the version folders hash it) and the
  programs that check them. upgrade.cli, vst3.upgrade, lv2.upgrade and the
  Audio Unit workflow's state step read them, so they need the native, VST3,
  LV2 and Audio Unit workflows.
- manual host scripts (HOST-11): scripts that jrp runs by hand on his Mac,
  and their tests. No workflow builds or runs them; lint's pre-commit runs
  their tests, so they need no other workflow.
- record checks (DOC-20): the repository and link checks and the change
  fragment folder, and their tests. Only lint's pre-commit runs them, so they
  need no other workflow.
- versioning (DOC-20): the version helper and its tests, which the native
  workflow's CTest entry `versioning` runs (and pre-commit, and the version
  workflow on main). They need the native workflow only.
- one workflow file: that workflow alone.
- everything else, including documentation that a build test reads or runs.
  Every workflow but the candidates and the fuzz targets runs.

The candidate workflow, the slowest (up to about 25 minutes), runs for a
pull request only when it changes what the packages are built from or hold
(CI-34): release files, packaged documentation, the macOS window, the build
configuration, the shipped dependencies and the other files in CANDIDATES.
For any other change it runs when started by hand on the branch.

The fuzz workflow runs for a pull request only when it changes what the
fuzz targets are built from (CI-34): their harnesses, seeds and regression
inputs, the production sources compiled into them (the parsers, the state
decoder, the audio reader and the code they call), the build configuration
and the files the workflow runs (FUZZED). The workflow checks, on every run,
that FUZZED names every repository file compiled into the targets
(--fuzz-sources), so a new dependency is caught on the pull request that
adds it, which has to change a file already listed.

A later push carries a passed result forward (CI-53): each workflow looks up
its own last full run that passed on the same branch (a run whose scope job
reached the step PROVING_STEP; a failure since means none stands, and so
does a job it reused that has failed on that code since) and compares that
commit with this one. When nothing changed since then that this workflow needs, it skips its jobs and
says which run it relies on. Without such a run, when the commits have
diverged, when the comparison cannot be listed, or when a person re-runs a
run, nothing is carried. A pull request run tests the branch merged into
main as it was then (jrp, 23 November 2026): a full pull request run records
the main commit it was merged into as a notice titled BASE_TITLE on its
scope job, and when main has moved since, a later run counts what changed
on main between that commit and the first parent of its own merge as
changed too (but for the version bot's VERSION commits). Without that
record, nothing is carried. A guide changed since then is compared with
its text at the commits whose results are relied on (the earlier run's
commit, and for a pull request the main commit it was merged into), read
from GitHub, not with the base of this run's merge (CI-69); when those
texts cannot be read, the guide counts as needing the candidates. On a pull request the comparison decides for
each workflow; on main every workflow runs as before when anything but
documentation changed, so a merge that changes code or tests gets the full
run (jrp, 21 November 2026), and one that changes only documentation runs
Lint alone (main_carries()). The candidates are the exception on main
(CI-101, jrp, 19 December 2026): they run after a merge only when a pull
request with the files changed since their last full run would build them;
the overnight full CI builds them each night that code changed.

A draft pull request runs Lint and the Linux jobs only (CI-54): the scope
job answers full=false, the macOS and Windows jobs are gated on full, and
the matrices that mix platforms are listed in the scope job (--matrix) and
filtered here. Marking the pull request ready runs the rest; a person or
agent who wants every platform sooner starts the workflows by hand on the
branch.

A ready pull request that changes only portable code (PORTABLE, less
PLATFORM_FILES and the build configuration), tests and documentation adds
the following to the Linux jobs (CI-84, jrp, 6 December 2026): the matrix
entries marked "ready", today the Apple silicon VST3 job with the AUTO
backend, which builds the core with Accelerate and loads the plug-in in the
validator, plus the AU Release PFFFT suite for DSP changes (CI-115).
The scope job still answers full=false, so the other macOS and
Windows jobs wait for main's post-merge run. A change to a file one
platform alone builds or runs, to the build configuration, the toolchain,
CI or anything that builds the candidates runs every platform as before.

Jobs that passed on identical code in the last day do not run again (CI-147).
Every pull request and main run that builds leaves an artifact named after
its code: a digest of every file it checked out but the version bot's
VERSION and, for every workflow except the candidates, documentation
(tested_code()). A later run with the same digest looks those runs up. When
one passed in full, its result stands for the whole workflow, on a pull
request and after a merge to main alike. Otherwise a pull request leaves
out the jobs in RERUN_SKIPS that passed, as when a draft whose Linux jobs
passed is marked ready. A job's newest verdict on the code counts, in
whichever run or attempt it ended last. On main nothing is reused while the workflow has not passed
there since it last failed, at night included.
Scheduled and manual runs, and so the overnight full CI and a release's tag,
never look.

Other pushes to main that change code (the candidates as above), scheduled
and manual runs get everything, and so does a pull request whose changed
files cannot be listed. See
docs/develop/ci.md#ci-triggers.
"""

import argparse
import base64
import datetime as dt
import hashlib
import json
import os
import re
import sys
import urllib.error
import urllib.parse
from pathlib import Path, PurePosixPath

sys.path.insert(0, str(Path(__file__).resolve().parent))
from helpers import GitError, git, github, image_files, step_outputs

# Pages whose commands the examples.first_use CTest entry runs as written
# (tests/plugins/fixtures.py DOCUMENTED), and the archive and records that the
# documentation CTest entry checks (tests/regression/documentation_regressions.py).
# The files kept from releases, which upgrade.cli hashes, are UPGRADE below.
TESTED = (
    'README.md',
    'examples/first-use/README.md',
    'docs/use/first-filter.md',
    'docs/historical/',
    'docs/review-2026-10/archive-documentation.json',
    'docs/review-2026-10/sourceforge-documentation-check.json',
)
# Pages installed into the preview packages (cmake/ConvolverPluginPackaging.cmake).
PACKAGED = (
    'docs/use/',
    'examples/plugin-presets/README.md',
    'examples/try/README.md',  # PLUG-45.
    'portable/third_party/ooura/README.md',
)
# The guides, docs/use/*.md. The candidates run their marked commands from a
# package (tests/release/documentation_examples.py), so a change to a guide
# builds them only when it alters such a command (CI-34, jrp's choice of
# 8 November 2026, narrowed on 5 December 2026 by CI-81). A change to the
# image files a page shows that no other guide shows builds them too, as only
# the packaging checks where its images come from
# (scripts/release/package_docs.py; CI-84). Other prose changes are
# left to Lint, and main still packages every page.
# The pages of TESTED whose marked commands examples.first_use runs
# (tests/plugins/fixtures.py DOCUMENTED and MARKER). Only a change to those
# commands builds and tests everything; other edits to these pages count as
# what the page otherwise is (CI-35).
COMMANDED = ('README.md', 'examples/first-use/README.md', 'docs/use/first-filter.md')
FIRST_USE = re.compile(r'<!-- first-use-example -->\s*```sh\n(.*?)\n```', re.DOTALL)
GUIDES = 'docs/use/'
EXAMPLE = re.compile(r'<!-- (?:executable|refused)-example -->')
# What the candidates' documentation check runs from a guide: each marked
# example's kind, its command and, for a refused one, the message it quotes
# (tests/release/documentation_examples.py reads them the same way). The
# image files, which the package must hold (CI-81), come from
# helpers.image_files, as package_docs.py's do.
EXAMPLE_BLOCK = re.compile(
    r'<!-- (executable|refused)-example -->\s*```sh\n(.*?)\n[ \t]*```'
    r'(?:(?:(?!<!--|```).)*?```text\n(.*?)\n[ \t]*```)?',
    re.DOTALL,
)

# Portable code (CI-84, jrp, 6 December 2026): sources and tests that every
# platform builds the same way, apart from small platform branches. A ready
# pull request that changes only these, tests and documentation runs the
# Linux jobs and the matrix entries marked "ready" (the Apple silicon VST3
# job), plus AU PFFFT for the files below (CI-115). Main and release tags test the other
# platforms. Build files (CMakeLists.txt, *.cmake), the files in CANDIDATES
# and PLATFORM_FILES are not portable here.
PORTABLE = (
    'portable/',
    'include/',
    'tests/native/',
    'tests/plugins/',
    'plugins/vst3/',
    'tests/vst3/',
    'plugins/lv2/',
    'tests/lv2/',
    'tests/fuzz/',
)
# Files in PORTABLE that one platform alone builds or runs: a change to one
# runs every platform, so the affected platform's jobs check it before merge.
# Files with a suffix in PLATFORM_SUFFIXES count too.
PLATFORM_FILES = (
    'portable/audio_toolbox.cpp',  # macOS: reads sound files with AudioToolbox.
    'portable/fft_accelerate.cpp',  # macOS: the Accelerate backend.
    'portable/file_stamp.cpp',  # Windows and POSIX file identity (PLUG-96).
    'portable/doctor_main.cpp',  # Windows: Convolver Doctor's window (DIAG-51).
    'portable/doctor_windows.cpp',
    'portable/doctor_windows.hpp',
    'portable/stream_channel_windows.cpp',  # Windows: convolver-stream's control socket (EDGE-21).
    'portable/stream_channel_posix.cpp',  # macOS and Linux: the same.
    'plugins/vst3/editor.mm',  # macOS window.
    'plugins/vst3/editor_win.cpp',  # Windows window.
    'plugins/vst3/editor_win.hpp',
    'plugins/vst3/editor_win_access.cpp',
    'plugins/vst3/editor_win_access.hpp',
    'plugins/vst3/editor_win_outputs.cpp',
    'plugins/vst3/editor_win_outputs.hpp',
    'plugins/vst3/editor_win_plot.cpp',
    'plugins/vst3/editor_win_plot.hpp',
    'plugins/vst3/editor_win_shell.cpp',
    'plugins/vst3/editor_win_shell.hpp',
    'plugins/vst3/editor_win_resources.hpp',
    'plugins/vst3/editor_win_target.hpp',
    'tests/vst3/editor_win_tests.cpp',
    'tests/native/audio_toolbox_tests.cpp',  # macOS: tests audio_toolbox.cpp.
    'tests/native/freed_window.h',  # macOS: a case both window tests there share.
    'tests/native/editor_log.hpp',  # Every platform's window tests set their log with it.
    'tests/vst3/view_host.hpp',  # Only the macOS and Windows window tests include it.
)
PLATFORM_SUFFIXES = ('.mm', '.m', '.ps1', '.bat', '.cmd', '.rc', '.manifest', '.plist', '.in', '.map', '.def')
# The kinds that build nothing, or only what the Linux jobs build: they leave
# a portable pull request portable.
LIGHT_KINDS = ('documentation', 'packaged', 'records', 'manual', 'versioning', 'ardour')

# Files that only one plug-in format builds or tests (CI-13). Nothing outside
# these folders and the format's workflow may refer to them; the shared
# harness in tests/plugins/ and plugins/identities.json are everyone's.
FORMATS = {
    'vst3': ('plugins/vst3/', 'tests/vst3/'),
    'au': ('plugins/au/', 'tests/au/'),
    'lv2': ('plugins/lv2/', 'tests/lv2/'),
    # The macOS window: only the VST3 and Audio Unit builds compile it, and
    # their tests (tests/vst3/editor_tests.mm, tests/au/editor_tests.mm) test it.
    'editor': ('plugins/editor/mac/',),
    # The Linux window (VST3-13): the window programs and the plug-in's
    # side of them, which only the VST3 build with
    # CONVOLVER_BUILD_LINUX_WINDOW compiles: the VST3 workflow's Linux
    # window job, with the newest Qt 6 and GTK 4, and the Linux candidate,
    # whose package carries the programs, with Ubuntu 22.04's (candidates()).
    'window': ('plugins/window/', 'tests/window/'),
}
# Files in a format's folders that other builds use too: they count as code.
SHARED = (
    'tests/vst3/fft_symbols.py',  # The LV2 tests run it on the LV2 bundle.
)
# The workflows that build and test each format; whether the candidates
# run is decided by candidates() below.
FORMAT_WORKFLOWS = {
    'vst3': {'vst3'},
    'au': {'au'},
    'lv2': {'lv2'},
    'editor': {'vst3', 'au'},
    'window': {'vst3'},
}
# The files kept from published releases and the programs that check them
# (COMPAT-1, CI-42). Three CTest entries read them: upgrade.cli, which the
# root CMakeLists.txt registers wherever the CLI is built; vst3.upgrade, which
# plugins/vst3/CMakeLists.txt registers with convolver_vst3_render
# (tests/upgrade/vst3_render.cpp); and lv2.upgrade, which
# plugins/lv2/CMakeLists.txt registers with convolver_lv2_render
# (tests/upgrade/lv2_render.cpp). The native workflow runs upgrade.cli in
# every job, the VST3 workflow runs it and vst3.upgrade, and the LV2
# workflow's sanitizer job runs lv2.upgrade. The Audio Unit workflow's
# Release job reads the files only to restore the Audio Unit state
# (run_upgrade.py --au-render) through AVAudioEngine (COMPAT-1); since CI-86
# it runs only the Audio Unit tests, and upgrade.cli runs on macOS in the
# native job and the VST3 macOS job (the newest Xcode on macos-latest), and
# every macOS run checks the same bound.
UPGRADE = ('tests/upgrade/',)
UPGRADE_WORKFLOWS = {'regression', 'vst3', 'lv2', 'au'}
# The headless Ardour test (HOST-9), which only the VST3 and LV2 workflows
# run. It sits in the shared tests/plugins/ because both use it, but it is
# no other build's code; the fixtures it imports count as code as usual.
ARDOUR = (
    '.github/actions/ardour/',  # Builds the newest Ardour for it (HOST-25).
    'tests/plugins/ardour_build.py',
    'tests/plugins/ardour_harness_tests.py',
    'tests/plugins/ardour_reopen.lua',
    'tests/plugins/ardour_session.lua',
    'tests/plugins/ardour_tests.py',
)
ARDOUR_WORKFLOWS = {'vst3', 'lv2'}
# Host scripts jrp runs by hand (HOST-11), the maintenance scripts (CI-56),
# and their tests, which pre-commit runs. No pull request's workflow builds
# or runs them.
MANUAL = (
    'scripts/reaper_check.py',
    'scripts/reaper/common.lua',
    'scripts/reaper/first.lua',
    'scripts/reaper/reopen.lua',
    'scripts/reaper/soak.lua',
    'scripts/reaper/reaper.yml',  # Selene's settings for them (CI-93).
    'scripts/reaper/selene.toml',
    'tests/reaper_check_tests.py',
    'scripts/mac_smoke.sh',
    'tests/mac_smoke_tests.py',
    # The trial of an unattended smoke test (HOST-31), run once on jrp's Mac.
    'scripts/reaper/serve.lua',
    'scripts/smoke_trial.sh',
    'scripts/smoke/trial.py',
    'scripts/smoke/reaper_part.py',
    'scripts/smoke/window_part.py',
    'scripts/smoke/window_compare.py',
    'tests/smoke/window-text.txt',  # What the window said in the last release.
    'scripts/smoke/window_tool.swift',
    'scripts/smoke/trial_host.m',
    # The smoke test's rehearsal on a CI Mac, which the candidates workflow
    # runs overnight and when started by hand, never for a pull request.
    'scripts/smoke/rehearsal.py',
    # The Linux and Windows packages' upgrade in REAPER, which the
    # candidates workflow plays only when started by hand with REAPER.
    'scripts/smoke/package_upgrade.py',
    'tests/smoke_trial_tests.py',
    'scripts/maintenance/delete_merged_branches.py',
    'scripts/maintenance/workspace.sh',
    'tests/maintenance_tests.py',
    'scripts/maintenance/host_doctor.py',
    'tests/host_doctor_tests.py',
    'scripts/maintenance/signing_secrets.py',
    'tests/signing_secrets_tests.py',
)
# The headless Jalv and Carla checks (HOST-23): the LV2 and VST3 workflows
# run them only when started by hand (overnight, on release tags) and
# weekly, never for a pull request, so a change to them builds nothing; Lint's
# pre-commit runs their host-free tests, and the workflows started by hand
# on the branch run them.
HOST_CHECKS = (
    'tests/lv2/jalv_tests.py',
    'tests/plugins/carla_tests.py',
    'tests/plugins/jack_host.py',
    'tests/plugins/host_checks_tests.py',
)
# The record checks and the fragment folder (DOC-20), and their tests: only
# lint's pre-commit runs them, so they build nothing. So does the test of
# scripts/helpers.py (CI-93); the module itself counts as code, and builds
# the candidates, as the release scripts and this one import it.
RECORD_CHECKS = (
    'scripts/check_repository.py',
    'scripts/check_doc_links.py',
    'scripts/fold_changes.py',
    'tests/repository_checks_tests.py',
    'tests/documentation_links_tests.py',
    'tests/fold_changes_tests.py',
    'tests/helpers_tests.py',
    # The runner of pre-commit's slowest test files (CI-130), and its test.
    'scripts/run_tests_parallel.py',
    'tests/run_tests_parallel_tests.py',
    # The overnight full CI and its watchdog (CI-98): only their own
    # workflows run the script, and lint's pre-commit its tests.
    'scripts/nightly.py',
    'tests/nightly_tests.py',
    # The test of the workflows' package installer (CI-99); the script
    # itself counts as code, as every workflow that builds runs it.
    'tests/apt_install_tests.py',
    # Selene's settings for the Ardour scripts (CI-93): only Lint reads them.
    'tests/plugins/ardour.yml',
    'tests/plugins/selene.toml',
)
# The version helper and its tests (DOC-20): the CTest entry `versioning`
# (root CMakeLists.txt) runs the tests, which the native workflow covers;
# pre-commit and the version workflow on main run them too. No build reads
# the helper: CMake reads VERSION itself.
VERSIONING = ('scripts/version_source.py', 'tests/versioning_tests.py')
VERSIONING_WORKFLOWS = {'regression'}
# Files only the candidate workflow uses (CI-34), apart from RELEASE_SHARED.
RELEASE = ('scripts/release/', 'tests/release/', 'packaging/')
# PFFFT builds, plug-in workflows and pluginval resolve their sources here.
FFT_SOURCES = (
    'scripts/release/resolve.py',
    'scripts/release/sources.py',
    'scripts/release/upstream.py',  # resolve.py imports it.
    'scripts/release/contract.py',  # resolve.py and sources.py import it.
    'packaging/release-policy.json',  # contract.py reads it.
)
# Release files that other workflows use too: they count as code.
RELEASE_SHARED = (
    *FFT_SOURCES,
    'packaging/trademarks/vst.json',  # plugins/vst3/CMakeLists.txt reads it.
)
# Release files that only publishing reads (CI-62): the evidence a production
# release is held to, and the script that prepares a release and its tests.
# candidate.py reads none of them, so they build no candidates; publish.yml's
# pull request dry run checks them, and lint's pre-commit runs the tests.
# REL-47: the script that drafts the evidence, and its tests, likewise.
PUBLISH_ONLY = (
    'packaging/evidence/',
    'scripts/release/prepare_release.py',
    'tests/release/prepare_release_tests.py',
    'scripts/release/evidence.py',
    'tests/release/evidence_tests.py',
)
# Code for which a pull request still builds the candidates (CI-34): how the
# packages are configured and built, what they hold besides the packaged
# pages, and the shipped dependencies. All the release files (RELEASE),
# packaged pages, the macOS and Linux windows and release.yml count too (candidates()). Other code
# builds the candidates on main, each week and when started by hand.
CANDIDATES = (
    'CMakeLists.txt',
    'cmake/',
    'plugins/vst3/CMakeLists.txt',
    'plugins/au/CMakeLists.txt',
    'plugins/lv2/CMakeLists.txt',  # LV2-5: the Linux package's LV2 bundle.
    'plugins/lv2/generate_ttl.py',  # Writes its Turtle files.
    'VERSION',  # The packages' names.
    'scripts/helpers.py',  # The release scripts import it (CI-93).
    # Packaged or written into the bundles (cmake/ConvolverPluginPackaging.cmake).
    'COPYING',
    'examples/',
    'plugins/identities.json',
    'plugins/editor/',
    'plugins/vst3/Info.plist.in',
    'plugins/vst3/NOTICE.txt.in',
    'plugins/au/Info.plist.in',
    'plugins/au/NOTICE.txt',
    'plugins/au/GPL-3.0.txt',
    'tests/plugins/fixtures.py',  # Writes the packaged examples' WAV files.
    # The candidates' own checks run or compile these.
    'scripts/trademarks.py',  # tests/release/package_smoke.py
    'tests/au/bundle_tests.py',  # package_smoke.py and macos_installer.py
    'tests/vst3/package_probe.cpp',  # Built only with CONVOLVER_PACKAGE_PLUGINS.
    'tests/vst3/validate_bundle.py',  # clean_machine.py on other Windows images (CI-88)
    # REL-56: windows_side_by_side.py opens the installed plug-ins in VSTHost.
    'tests/vst3/vsthost.ps1',
    'tests/vst3/vsthost.sha256',
    'tests/vst3/vsthost-x64.sha256',
    # REL-31: the Windows installers carry the reader; windows_installer.py
    # seeds its per-user copies with the fixture.
    'plugins/vst3/moduleinfo_reader.cpp',
    'tests/vst3/moduleinfo_fixture.py',
    # REL-55: and the check for files in use, which they run first.
    'plugins/vst3/install_probe.cpp',
    '.gitattributes',  # git archive writes the source archive with it.
    'scripts/apt_install.sh',  # Installs the Linux candidate's packages (CI-99).
    '.github/actions/newest-compiler/',  # Chooses the compiler that builds them (CI-43).
    'portable/third_party/',  # Shipped dependencies and their records.
)
# CI-115: the AU's alternative Mac build. Match file families so another
# backend or a split kernel implementation is covered without listing every
# extension. The build and source resolver can change which FFT is used.
# Only tests that suite builds count (CI-122): the PLUG-2 harness and the
# oracle it compares with, not the native tests, which the native jobs run.
AU_PFFFT = (
    'CMakeLists.txt',
    'CMakePresets.json',
    'cmake/ConvolverPluginPackaging.cmake',
    'plugins/au/CMakeLists.txt',
    'cmake/ConvolverPffft.cmake',
    'cmake/FindConvolverFFTW.cmake',
    *FFT_SOURCES,
    'scripts/ci_scope.py',
    '.github/workflows/au.yml',
    'include/convolver/engine.hpp',
    'include/convolver/host.hpp',
    'portable/host.cpp',
    'portable/host_processor.cpp',
    'portable/host_common.hpp',
    'portable/output_settings.cpp',
    'portable/output_stage.hpp',
    'portable/playing_processor.hpp',
    'portable/denormals.hpp',
    'portable/immortal.hpp',
    'portable/third_party/ooura/',
    'portable/third_party/pffft/',
    'plugins/au/effect.cpp',
    'plugins/au/effect.hpp',
    'tests/au/bundle_tests.py',
    'tests/au/harness_tests.cpp',
    'tests/plugins/harness.cpp',
    'tests/plugins/harness.hpp',
    'tests/native/oracle.hpp',
)
AU_PFFFT_PREFIXES = (
    'portable/fft',
    'portable/engine',
    'portable/partition',
    'portable/kernels',
    'portable/routed_kernels',
    'portable/attenuation',
    'portable/figure_cache',
)

# What the fuzz targets are built from (CI-34): for a pull request, the fuzz
# workflow runs only when one of these changes, or the workflow itself. The
# sources are those compiled into the four targets on the Linux runner, as
# `llvm-dwarfdump --show-sources` lists them; the workflow checks that list
# against this one on every run (fuzz_sources()). Markdown here is still
# documentation.
FUZZED = (
    'tests/fuzz/',  # Harnesses, seeds, regression inputs and the scheduler's tests.
    'scripts/fuzz_campaigns.sh',  # Runs the campaigns.
    'scripts/ci_scope.py',  # The workflow checks its sources with it.
    'scripts/apt_install.sh',  # Installs its packages (CI-99).
    '.github/actions/use-every-cpu/',  # The workflow uses it.
    '.github/actions/newest-compiler/',  # Chooses the Clang that builds them (CI-43).
    # Build options, compiler flags and the FFTW and libsndfile lookups.
    'CMakeLists.txt',
    'cmake/',
    # Compiled into the targets. The configuration parsers and the audio
    # reader (config_text, config_list, ir_file):
    'portable/config.cpp',
    'portable/bounded_read.hpp',
    'portable/config_parse.cpp',
    'portable/config_parse.hpp',
    'portable/true_stereo.hpp',
    'portable/list_selection.hpp',  # Which list entry plays (EDGE-1).
    'portable/sound_files.cpp',
    'portable/sound_files.hpp',
    'portable/decimal_text.hpp',  # Numbers in sound_files.cpp's messages (PLUG-55).
    'portable/io.cpp',
    'portable/audio_output.hpp',
    'include/convolver/io.hpp',
    'portable/utf8.hpp',
    # The state decoder (host_state):
    'portable/gain_rules.hpp',
    'portable/state.cpp',
    'portable/bytes.hpp',
    'include/convolver/host.hpp',
    'include/convolver/advice.hpp',
    'portable/advice.hpp',
    # The engine, which holds validate_configuration() that the state decoder
    # calls, and what its object file brings with it:
    'include/convolver/engine.hpp',
    'portable/engine.cpp',
    'portable/engine_access.hpp',
    'portable/partitions.cpp',
    'portable/partitions.hpp',
    'portable/kernels.cpp',
    'portable/kernels.hpp',
    'portable/kernels.inc',
    'portable/kernels_avx2.cpp',
    'portable/fft.hpp',
    'portable/fft_fftw.cpp',  # The runner's FFT backend.
    'portable/denormals.hpp',
    'portable/immortal.hpp',  # Locks never destroyed (ROBUST-21).
    'portable/attenuation.hpp',  # Declares the tail found without reading taps (PERF-61).
    # The preset reader (vst3_preset, ROBUST-18), and the host code its
    # object file brings with it:
    'portable/presets.cpp',
    'portable/presets.hpp',
    'portable/vst3_controller_state.hpp',
    'plugins/identities.json',  # Makes convolver_identities.hpp, with cmake/.
    'portable/attenuation.cpp',
    'portable/routed_kernels.hpp',
    'portable/figure_cache.cpp',
    'portable/figure_cache.hpp',
    'portable/file.hpp',
    'portable/filter_delay.cpp',  # The one delay of a linear-phase filter (EDGE-13).
    'portable/host.cpp',
    'portable/host_common.hpp',
    'portable/host_log.cpp',
    'portable/host_log.hpp',
    'portable/host_processor.cpp',
    'portable/host_report.hpp',
    'portable/host_report_text.cpp',  # The identity's text (PLUG-31).
    'portable/host_report_text.hpp',
    'portable/comparison_edit.cpp',  # The comparison's edits and names (EDGE-4).
    'portable/blind_comparison.cpp',  # Its blind rounds (EDGE-4).
    'portable/comparison_edit.hpp',
    'portable/output_settings.cpp',
    'portable/output_settings.hpp',
    'portable/output_stage.hpp',
    'portable/file_pair.cpp',  # The name of a left and a right file (EDGE-19).
    'portable/file_pair.hpp',
    'portable/alignment.cpp',  # A copy of the filter with those settings in it (EDGE-20).
    'portable/alignment.hpp',
    'portable/comparison.cpp',  # A pair's loudness and time difference (EDGE-4).
    'portable/comparison.hpp',
    'portable/double_transform.hpp',
    'portable/third_party/ooura/fftsg_double.cpp',
    'portable/third_party/ooura/fftsg_double.hpp',
)
# Files the build writes that may be compiled into the fuzz targets, by name,
# once the files each is made from are in FUZZED; the check fails on any
# other written file it finds (CI-34).
FUZZED_GENERATED = ('convolver_identities.hpp',)
# Workflows gated by this script, named by their file in .github/workflows/.
WORKFLOWS = ('regression', 'fuzz', 'vst3', 'au', 'lv2', 'release')
# The scope job's step that runs only when the workflow's jobs ran in full:
# built (or packaged), on every platform and not carried forward. Later
# pushes compare with the commit of the newest passed run that reached it
# (CI-53); the name is how they find it, so the workflows use it exactly.
PROVING_STEP = 'Full run: later pushes compare with this commit'
# Runs inspected for one, newest first, and the most files a comparison lists.
CARRY_RUNS = 10
# A full pull request run records the main commit it tested against as a
# notice with this title on its scope job (CI-53).
BASE_TITLE = 'CI-53 base'
COMPARE_LIMIT = 300
# The notice that says which results a run relies on instead (CI-147).
REUSED_TITLE = 'CI-147 reused'
# Conclusions that hide an older pass.
FAILED = ('failure', 'timed_out', 'startup_failure')
# CI-147: how long a job's pass stands for identical code. CI fetches the
# newest tools and SDKs as it runs, so an older one may have used others.
SAME_CODE_HOURS = 24
# A job stopped at its time limit says so in a notice (also in nightly.py); no
# CI job's limit is shorter than this many minutes.
TIME_LIMIT = 'exceeded the maximum execution time'
SHORTEST_LIMIT = 10
# The most runs of the same code to inspect; with more, nothing is reused.
SAME_CODE_RUNS = 20
# GitHub lets a person run a run again for 30 days: what happened on a branch
# is read that far back and a day more, up to this many pages of 100 runs,
# which is also as many as GitHub lists. With more, nothing is reused.
RERUN_DAYS = 31
RUN_PAGES = 10
# Runs on main whose jobs are read for a pass after the last failure there.
MAIN_LOOKUPS = 50
# CI-147: the jobs a pull request need not repeat, by job, with the names
# GitHub shows. None for a job whose matrix the scope job lists (--matrix
# with the job's name): its entries carry their names and are left out one
# by one. The other jobs are skipped once every name passed. Not here: the
# Audio Unit job, whose steps depend on the pull request's scope, and the
# candidates, whose later jobs need files the earlier ones make in the run.
RERUN_SKIPS = {
    'regression': {'unix': None},
    'vst3': {
        'vst3': None,
        'ardour': ('Ardour (headless)',),
        'sanitizers': (
            'VST3 tests (Debug, ASan and UBSan, FFTW)',
            'VST3 adapter tests (Debug, ThreadSanitizer)',
            'Linux window prototype (Debug, ASan and UBSan, Qt 6 and GTK 4)',
        ),
    },
    'lv2': {
        'tools': ('Newest tools and Release bundle',),
        'ardour': ('Ardour (headless)',),
        'sanitizers': ('LV2 tests (Debug, ASan and UBSan)', 'LV2 adapter tests (Debug, ThreadSanitizer)'),
    },
    'fuzz': {'libfuzzer': ('libfuzzer',)},
}


def matches(path, entries):
    return any(path.startswith(entry) if entry.endswith('/') else path == entry for entry in entries)


def classify(path):
    """Return 'documentation', 'packaged', 'format:NAME', 'release',
    'upgrade', 'ardour', 'manual', 'records', 'versioning', 'workflow:NAME'
    or 'code' for a repository path."""
    if matches(path, UPGRADE):
        return 'upgrade'
    if matches(path, ARDOUR):
        return 'ardour'
    if path in MANUAL or path in HOST_CHECKS:
        return 'manual'
    if path in RECORD_CHECKS:
        return 'records'
    if path in VERSIONING:
        return 'versioning'
    if matches(path, TESTED):
        return 'code'
    if matches(path, PACKAGED):
        return 'packaged'
    if path.startswith('docs/') or PurePosixPath(path).suffix.lower() == '.md':
        return 'documentation'
    if path in SHARED or path in RELEASE_SHARED:
        return 'code'
    for name, folders in FORMATS.items():
        if matches(path, folders):
            return 'format:' + name
    if matches(path, RELEASE):
        return 'release'
    folder, _, file = path.rpartition('/')
    if folder == '.github/workflows' and file.endswith('.yml'):
        return 'workflow:' + file[: -len('.yml')]
    return 'code'


def versions(path):
    """The texts of a changed file before and after the change: the base
    commit's (HEAD^1, the merge commit's first parent) and the checked-out
    one's, each when it exists. None when neither exists, or when one that
    exists cannot be read as UTF-8."""
    texts = []
    try:
        texts.append(Path(path).read_text(encoding='utf-8'))
    except FileNotFoundError:
        pass
    except (OSError, UnicodeDecodeError):
        return None
    try:
        base = git('show', f'HEAD^1:{path}', binary=True)
    except GitError:
        base = None  # Not in the base commit, or there is none.
    except OSError:
        return None
    if base is not None:
        try:
            texts.append(base.decode('utf-8'))
        except UnicodeDecodeError:
            return None
    return texts or None


def commands_changed(path):
    """Whether a page's marked first-use commands differ before and after
    the change. A page that is new, removed or cannot be read counts as
    changed."""
    texts = versions(path)
    if texts is None or len(texts) != 2:
        return True
    return FIRST_USE.findall(texts[0]) != FIRST_USE.findall(texts[1])


def page_kind(path):
    """classify(), except that a page in COMMANDED counts as code only when
    its marked commands change (CI-35)."""
    if path in COMMANDED and not commands_changed(path):
        return 'packaged' if matches(path, PACKAGED) else 'documentation'
    return classify(path)


def guide(path):
    """Whether a path is one of the guides, docs/use/*.md."""
    name = path[len(GUIDES) :]
    return path.startswith(GUIDES) and '/' not in name and name.endswith('.md')


def carried_versions(path, commits):
    """The texts of a changed file now (the checked-out commit's) and at
    each of the earlier commits whose results are carried forward (CI-69),
    each where it exists. The earlier texts are read from GitHub, since CI
    checks out only the last two commits. None when any of them cannot be
    read (no token, a failed request, a file GitHub does not return in
    full, or one that is not UTF-8), or when none exists."""
    texts = []
    try:
        texts.append(Path(path).read_text(encoding='utf-8'))
    except FileNotFoundError:
        pass
    except (OSError, UnicodeDecodeError):
        return None
    repository = os.environ.get('GITHUB_REPOSITORY', '')
    if not commits or not repository or not os.environ.get('GITHUB_TOKEN'):
        return None
    quoted = urllib.parse.quote(path)
    for commit in commits:
        try:
            answer = github(f'/repos/{repository}/contents/{quoted}?ref={commit}')
        except urllib.error.HTTPError as error:
            if error.code == 404:
                continue  # Not in that commit.
            return None
        except (OSError, ValueError):
            return None
        if not isinstance(answer, dict) or answer.get('type') != 'file' or answer.get('encoding') != 'base64':
            return None  # A folder, a link, or a file too large to be sent whole.
        try:
            texts.append(base64.b64decode(answer.get('content') or '').decode('utf-8'))
        except (ValueError, UnicodeDecodeError):
            return None
    return texts or None


def shown(text):
    """What the candidates run from a guide: its marked examples (CI-81).
    Markers count on their own too, so a marker the check cannot read still
    counts as a change."""
    examples = [
        (kind, command, ' '.join((message or '').split())) for kind, command, message in EXAMPLE_BLOCK.findall(text)
    ]
    return len(EXAMPLE.findall(text)), examples


def images(text):
    """The image files a guide shows, as written, and how many of its images
    the packaging check could not read (CI-81)."""
    files, unread = image_files(text)
    return set(files), unread


def other_guides_images(path):
    """The image files other guides show both in the checked-out tree and
    in the base commit (HEAD^1): the packages already hold those, and the
    candidates check them (CI-84). Requiring the base too stops two guides
    that one pull request changes from excusing each other; if the base
    cannot be read, no image counts as shown elsewhere."""
    tree = set()
    for other in sorted(Path(GUIDES).glob('*.md')):
        if other.as_posix() == path:
            continue
        try:
            tree |= images(other.read_text(encoding='utf-8'))[0]
        except (OSError, UnicodeDecodeError):
            continue
    base = set()
    try:
        names = git('-c', 'core.quotePath=false', 'ls-tree', '--name-only', 'HEAD^1', GUIDES).splitlines()
        for name in names:
            if name == path or not name.endswith('.md'):
                continue
            text = git('show', f'HEAD^1:{name}', binary=True)
            base |= images(text.decode('utf-8'))[0]
    except (OSError, GitError, UnicodeDecodeError):
        return set()
    return tree & base


def guide_needs_candidates(path, commits=None):
    """Whether a change to a guide alters what the candidates check in it:
    a command they run (CI-81), or an image file that no other guide shows,
    whose place in the package only they check (CI-84: a new page, or a
    page that shows the logo every VST page shows, builds nothing). The
    other side of the change is the base commit (HEAD^1), or, for a result
    carried forward, each of COMMITS (CI-69). A page that is new, removed,
    missing from one of those commits, or that cannot be read counts as
    changed when any version has an example or such an image; edits
    elsewhere on the page change nothing the candidates check."""
    texts = versions(path) if commits is None else carried_versions(path, commits)
    if texts is None:
        return True
    expected = 2 if commits is None else 1 + len(commits)
    found = [images(text) for text in texts]
    if any(unread for _, unread in found) and len({unread for _, unread in found}) > 1:
        return True  # An image the check cannot read was added or removed.
    every = set().union(*(files for files, _ in found))
    if len(texts) != expected:
        if any(unread for _, unread in found):
            return True  # A new or removed page with an image the check cannot read.
        shown_here = every
        examples = any(EXAMPLE.search(text) for text in texts)
    else:
        shown_here = every - set.intersection(*(files for files, _ in found))
        first = shown(texts[0])
        examples = any(shown(text) != first for text in texts[1:])
    # Only a changed image can need the cross-check against every other
    # guide in the working tree and the base commit.
    if examples or not shown_here:
        return examples
    return bool(shown_here - other_guides_images(path))


def platform(path):
    """Whether one platform alone builds or runs a file in PORTABLE."""
    return path in PLATFORM_FILES or PurePosixPath(path).suffix.lower() in PLATFORM_SUFFIXES


def portable(path, kind):
    """Whether a changed file leaves a ready pull request portable (CI-84):
    it builds nothing, or only portable code that every platform builds."""
    if kind in LIGHT_KINDS:
        return True
    # The Linux window (PLUG-112), its build file included: the Linux jobs
    # alone build any of it.
    if kind == 'format:window':
        return True
    name = PurePosixPath(path).name
    return (
        kind in ('code', 'format:vst3', 'format:lv2')
        and matches(path, PORTABLE)
        and not platform(path)
        and name != 'CMakeLists.txt'
        and not name.endswith('.cmake')
        and not matches(path, CANDIDATES + SHARED)
    )


def light(paths, kind_of=page_kind):
    """Whether a ready pull request changing these paths runs the Linux jobs
    and the matrix entries marked "ready" alone (CI-84): every path is
    portable, and none builds the candidates, but for the Linux window's
    files, which the Linux candidates alone package (VST3-13)."""
    elsewhere = [path for path in paths if kind_of(path) != 'format:window']
    return bool(paths) and all(portable(path, kind_of(path)) for path in paths) and not candidates(elsewhere, kind_of)


def carried_kind(path, commits=()):
    """page_kind() for a file changed since an earlier run (CI-53). A page in
    COMMANDED counts as code unless its marked first-use commands are the
    same now as at each of COMMITS, the commits whose results are carried
    (CI-96); page_kind() compares them with the base commit instead, which
    can miss a change made and tested since. Without COMMITS, or when a text
    cannot be read, the page counts as code."""
    if path not in COMMANDED:
        return page_kind(path)
    texts = carried_versions(path, commits) if commits else None
    if texts is None or len(texts) != 1 + len(commits):
        return classify(path)
    first = FIRST_USE.findall(texts[0])
    if any(FIRST_USE.findall(text) != first for text in texts[1:]):
        return classify(path)
    return 'packaged' if matches(path, PACKAGED) else 'documentation'


def carried_kinds(commits):
    """carried_kind() for files changed since the run whose result COMMITS
    carry, remembering each answer: a page in COMMANDED is read from GitHub
    once per run, however often the rules ask about it."""
    known = {}

    def kind(path):
        if path not in known:
            known[path] = carried_kind(path, commits)
        return known[path]

    return kind


def candidates(paths, kind_of=page_kind, commits=None):
    """Whether a pull request changing these paths builds the candidates.
    COMMITS: for files changed since an earlier run, the commits its result
    came from, which a changed guide is compared with (CI-69)."""
    for path in paths:
        what = kind_of(path)
        if what == 'documentation' or matches(path, PUBLISH_ONLY):
            continue
        if what == 'packaged' and guide(path):
            if guide_needs_candidates(path, commits):
                return True
            continue
        if what in ('packaged', 'format:editor', 'format:window', 'workflow:release') or matches(
            path, RELEASE + CANDIDATES
        ):
            return True
    return False


def au_pffft(paths):
    """CI-115: keep the alternative build when the diff is empty or unavailable."""
    return not paths or any(matches(path, AU_PFFFT) or path.startswith(AU_PFFFT_PREFIXES) for path in paths)


def fuzzed(paths, kind_of=page_kind):
    """Whether a pull request changing these paths runs the fuzz targets."""
    return any(matches(path, FUZZED) and kind_of(path) == 'code' for path in paths)


def needed(paths, kind_of=page_kind, commits=None):
    """The workflows that must run for a pull request's changed paths. An
    empty list (a merge that changes nothing) runs everything."""
    if not paths:
        return set(WORKFLOWS)
    kinds = {kind_of(path) for path in paths}
    if 'code' in kinds:
        workflows = set(WORKFLOWS)
    else:
        workflows = set()
        for kind in kinds:
            if kind.startswith('format:'):
                workflows |= FORMAT_WORKFLOWS[kind.split(':', 1)[1]]
            elif kind == 'upgrade':
                workflows |= UPGRADE_WORKFLOWS
            elif kind == 'ardour':
                workflows |= ARDOUR_WORKFLOWS
            elif kind == 'versioning':
                workflows |= VERSIONING_WORKFLOWS
            elif kind.startswith('workflow:'):
                workflows.add(kind.split(':', 1)[1])
    workflows.discard('release')
    if candidates(paths, kind_of, commits):
        workflows.add('release')
    if 'workflow:fuzz' not in kinds and not fuzzed(paths, kind_of):
        workflows.discard('fuzz')
    # Lint and the version workflow are not gated; changing them builds nothing.
    return workflows & set(WORKFLOWS)


def decide(paths, workflow=None, kind_of=page_kind, commits=None):
    """What one workflow must do: build (and test), and package, which only
    the candidate workflow reads; for the candidates the two are the same.
    Without a workflow name, build says whether any other workflow builds."""
    workflows = needed(paths, kind_of, commits)
    package = 'release' in workflows
    build = bool(workflows - {'release'}) if workflow is None else workflow in workflows
    return {'build': build, 'package': package}


def changed_files():
    """Files a pull request changes, from the merge commit GitHub checks out.

    Its first parent is the base branch, so the diff is exactly what merging
    would change. Returns None when that cannot be worked out.
    """
    try:
        parents = git('rev-list', '--parents', '-n', '1', 'HEAD').split()
        if len(parents) != 3:
            return None
        output = git('-c', 'core.quotePath=false', 'diff', '--name-only', '--no-renames', 'HEAD^1', 'HEAD')
    except (OSError, GitError):
        return None
    return [line for line in output.splitlines() if line]


def fuzz_sources(lines, root):
    """Check the source paths compiled into the fuzz targets (one per line,
    as llvm-dwarfdump --show-sources prints them) against FUZZED. Returns the
    repository files FUZZED does not name, the files inside the repository
    that are not tracked (written by the build, such as a generated header)
    and not in FUZZED_GENERATED, and the harnesses (tests/fuzz/fuzz_*.cpp)
    that are missing from the list. Paths outside the repository, and names
    that are not files (such as <stdin>), are left out."""
    root = Path(root).resolve()
    tracked = set(git('-c', 'core.quotePath=false', 'ls-files', cwd=root).splitlines())
    sources, generated = set(), set()
    for line in lines:
        name = line.strip()
        if not name:
            continue
        path = Path(name)
        path = (path if path.is_absolute() else root / path).resolve()
        try:
            relative = path.relative_to(root).as_posix()
        except ValueError:
            continue  # Outside the repository.
        if relative in tracked:
            sources.add(relative)
        elif path.is_file() and path.name not in FUZZED_GENERATED:
            generated.add(relative)
    harnesses = {path for path in tracked if re.fullmatch(r'tests/fuzz/fuzz_[^/]*\.cpp', path)}
    missing = sorted(path for path in sources if not matches(path, FUZZED))
    return missing, sorted(generated), sorted(harnesses - sources)


def check_fuzz_sources(source):
    """--fuzz-sources: fail when a repository file compiled into the fuzz
    targets is missing from FUZZED, when a file the build wrote is compiled
    in, or when a harness is missing from the list (it did not come from all
    the targets)."""
    lines = sys.stdin.readlines() if source == '-' else Path(source).read_text(encoding='utf-8').splitlines()
    missing, generated, absent = fuzz_sources(lines, Path(__file__).resolve().parents[1])
    failed = False
    if absent:
        print(
            'CI scope: these harnesses are not among the sources; were they read from all the fuzz targets?',
            *(f'  {path}' for path in absent),
            sep='\n',
            file=sys.stderr,
        )
        failed = True
    if missing:
        print(
            'CI scope: these files are compiled into the fuzz targets, but a pull request that changes them\n'
            'would not run the fuzz workflow. Add them to FUZZED in scripts/ci_scope.py (CI-34):',
            *(f'  {path}' for path in missing),
            sep='\n',
            file=sys.stderr,
        )
        failed = True
    if generated:
        print(
            'CI scope: these files, written by the build, are compiled into the fuzz targets. Add the files\n'
            'each is made from to FUZZED, and its name to FUZZED_GENERATED, in scripts/ci_scope.py (CI-34):',
            *(f'  {path}' for path in generated),
            sep='\n',
            file=sys.stderr,
        )
        failed = True
    if failed:
        return 1
    print('CI scope: FUZZED names every repository file compiled into the fuzz targets.')
    return 0


def event_payload():
    """The event that started the run ($GITHUB_EVENT_PATH), or {}."""
    path = os.environ.get('GITHUB_EVENT_PATH')
    if not path:
        return {}
    try:
        return json.loads(Path(path).read_text(encoding='utf-8'))
    except (OSError, ValueError):
        return {}


def full_run(event, payload):
    """Whether every platform runs: all but a draft pull request (CI-54)."""
    return not (event == 'pull_request' and payload.get('pull_request', {}).get('draft'))


def moment(text):
    """A GitHub time stamp as a time."""
    return dt.datetime.fromisoformat(text.replace('Z', '+00:00'))


def every_job(run, repository):
    """The jobs of every attempt of a run. A later attempt lists the jobs it
    did not repeat with their first times. GitHub calls a job stopped at its
    time limit cancelled, as it does one that a newer push stopped: such a
    hang is a failure here, as in nightly.py."""
    answer = github(f'/repos/{repository}/actions/runs/{run["id"]}/jobs?filter=all&per_page=100')
    if answer['total_count'] > len(answer['jobs']):
        raise ValueError(f'run {run["id"]} has more jobs than one page lists')
    for job in answer['jobs']:
        if job.get('conclusion') == 'cancelled':
            lasted = moment(job['completed_at']) - moment(job.get('started_at') or '1970-01-01T00:00:00Z')
            if lasted >= dt.timedelta(minutes=SHORTEST_LIMIT):
                notes = github(f'/repos/{repository}/check-runs/{job["id"]}/annotations?per_page=100')
                if any(TIME_LIMIT in (note.get('message') or '') for note in notes):
                    job['conclusion'] = 'timed_out'
    return answer['jobs']


def verdicts(jobs):
    """Those of these jobs, but scope, that passed or failed."""
    return [job for job in jobs if job['name'] != 'scope' and job.get('conclusion') in ('success', *FAILED)]


def proving_job(jobs):
    """The newest attempt's scope job if it reached PROVING_STEP, else None."""
    scopes = [job for job in jobs if job.get('name') == 'scope']
    if not scopes:
        return None
    job = max(scopes, key=lambda job: job.get('run_attempt', 1))
    steps = job.get('steps') or []
    reached = any(step.get('name') == PROVING_STEP and step.get('conclusion') == 'success' for step in steps)
    return job if reached else None


def notices(job, repository):
    """The notices on a job, {title: message}."""
    notes = github(f'/repos/{repository}/check-runs/{job["id"]}/annotations?per_page=100')
    return {note.get('title'): (note.get('message') or '').strip() for note in notes}


def newest_full_pass(found, repository):
    """The newest of these runs that passed in full, with its jobs, or None.
    Cancelled runs, and runs that passed without running in full (carried,
    or a draft's), are passed over. One that reused results (CI-147) counts:
    unsound_base() looks at those."""
    for run in sorted(found, key=lambda run: run['id'], reverse=True)[:CARRY_RUNS]:
        if run.get('conclusion') == 'success':
            jobs = every_job(run, repository)
            if proving_job(jobs):
                return run, jobs
    return None


def newest_verdicts(jobs):
    """Each of these jobs as its newest attempt that passed or failed left
    it, {name: job}: a retry replaces the verdict before it."""
    newest = {}
    for job in sorted(verdicts(jobs), key=lambda job: (moment(job['completed_at']), job['conclusion'] in FAILED)):
        newest[job['name']] = job
    return newest


def being_rerun(runs, where):
    """Which of these runs a person started again and has not finished, as a
    reason why nothing stands yet; or None."""
    for run in runs:
        if run.get('status') != 'completed' and run.get('run_attempt', 1) > 1:
            return f'run {run["id"]} on {where} is being run again'
    return None


def failed_since(runs, passed, where, repository):
    """Which of these runs failed at PASSED or later, as a reason why
    nothing that passed before stands; or None."""
    for run in runs:
        # A run still going may not have been updated since its jobs ended.
        over = run.get('status') == 'completed' and moment(run['updated_at']) < passed
        if run.get('conclusion') == 'success' or over:
            continue
        # A cancelled run, or one still going, may have a failed job too.
        ended = newest_verdicts(every_job(run, repository)).values()
        failed = [moment(job['completed_at']) for job in ended if job['conclusion'] in FAILED]
        if run.get('conclusion') in FAILED and not failed:
            failed = [moment(run['updated_at'])]
        if failed and max(failed) >= passed:
            return f'run {run["id"]} on {where} failed, and none has passed there since'
    return None


def unsound_base(workflow, repository, base, jobs, expected):
    """Why the full pass of this run (BASE, with its JOBS) cannot be carried
    forward although no file changed, or None; when the first of its jobs
    ended; and the runs of its code, whose failures are judged here. It may
    have left out jobs that had passed on its code, or all of them (CI-147),
    and a job may have failed on that code since: the newest verdict of
    every job must be a pass, of whatever age."""
    origin = base
    if not verdicts(jobs):
        # A run that reused another whole names it, and leaves no artifact.
        named = re.match(r'run (\d+) passed in full', notices(proving_job(jobs), repository).get(REUSED_TITLE, ''))
        if named:
            origin = github(f'/repos/{repository}/actions/runs/{named[1]}')
            jobs = every_job(origin, repository)
    listed = github(f'/repos/{repository}/actions/runs/{origin["id"]}/artifacts?per_page=100')['artifacts']
    codes = [artifact['name'] for artifact in listed if artifact['name'].startswith(f'tested-{workflow}-')]
    histories = same_code_histories(workflow, codes[0], repository) if codes else []
    again = being_rerun([run for run, _ in histories], 'the same code')
    if again:
        return again, None, []
    if all(run['id'] != origin['id'] for run, _ in histories):
        histories.append((origin, jobs))
    standing = standing_jobs(histories)
    needed = {*expected, *(job['name'] for job in verdicts(jobs))}
    if not needed or not needed <= set(standing):
        missing = ', '.join(sorted(needed - set(standing))) or 'any job'
        return f'no standing pass on the code of run {base["id"]} for {missing}', None, []
    return None, min(standing[name][1] for name in needed), [run['id'] for run, _ in histories]


def tested_base(job, repository):
    """The main commit a full pull request run tested against, from the
    BASE_TITLE notice on its scope job, or None."""
    return notices(job, repository).get(BASE_TITLE) or None


def pull_request_base():
    """The main commit this pull request run tests against: the first parent
    of the merge commit GitHub checks out, or None."""
    try:
        parents = git('rev-list', '--parents', '-n', '1', 'HEAD').split()
    except (OSError, GitError):
        return None
    return parents[1] if len(parents) == 3 else None


def carried_from(workflow, event, payload, expected=()):
    """The files changed since this workflow's last full passed run on the
    same branch, and that run: (paths, run), or (None, why not). A run that
    failed since, on the branch or, for main, whatever started it there,
    hides every older pass until the workflow passes again (jrp, 23 November
    2026): CI fetches tools and SDKs as it runs, so a failure can be real
    although no file it needs changed. EXPECTED: as for full_pass()."""
    repository = os.environ.get('GITHUB_REPOSITORY', '')
    if not os.environ.get('GITHUB_TOKEN') or not repository:
        return None, 'no token to look up earlier runs'
    if os.environ.get('GITHUB_RUN_ATTEMPT', '1') != '1':
        return None, 'a person re-ran this run'
    if event == 'pull_request':
        pull = payload.get('pull_request') or {}
        head = pull.get('head') or {}
        if (head.get('repo') or {}).get('full_name') != repository:
            return None, 'the pull request comes from another repository'
        branch, sha = head.get('ref'), head.get('sha')
        merged_into = pull_request_base()
        if not merged_into:
            return None, 'the main commit this run tests against is unknown'
    elif event == 'push' and os.environ.get('GITHUB_REF') == 'refs/heads/main':
        branch, sha = 'main', os.environ.get('GITHUB_SHA')
    else:
        return None, f'"{event}" runs carry nothing'
    if not branch or not sha:
        return None, 'the event names no branch or commit'
    try:
        runs = branch_runs(workflow, repository, branch)
        found = [run for run in runs if run.get('event') == event]
        base, jobs = newest_full_pass(found, repository) or (None, None)
        if base is None:
            return None, f'no full passed run of this workflow on {branch} to compare with'
        why, passed, judged = unsound_base(workflow, repository, base, jobs, expected)
        if not why and event == 'push':
            why = unrecovered(runs, repository)
        elif not why:
            others = [run for run in found if run['id'] not in judged]
            why = being_rerun(others, branch) or failed_since(others, passed, branch, repository)
        if why:
            return None, why
        tested = tested_base(proving_job(jobs), repository) if event == 'pull_request' else None
        if event == 'pull_request' and not tested:
            return None, f'run {base["id"]} recorded no main commit that it tested against'
        paths = changed_between(repository, base['head_sha'], sha)
        if isinstance(paths, str):
            return None, paths
        if tested and tested != merged_into:
            # main moved since: what landed on it counts as changed too,
            # except the version bot's VERSION commits (as in main_carries()).
            on_main = changed_between(repository, tested, merged_into)
            if isinstance(on_main, str):
                return None, f'on main since run {base["id"]}, {on_main}'
            paths |= on_main - {'VERSION'}
    except (OSError, KeyError, ValueError, TypeError, AttributeError) as error:
        return None, f'could not look up earlier runs ({error})'
    # The commits whose results this run relies on: a changed guide is
    # compared with its text there (CI-69).
    base['compared'] = [base['head_sha'], *([tested] if tested else [])]
    return sorted(paths), base


def changed_between(repository, old, new, *, api=None):
    """The files changed from commit old to commit new (both names of a
    rename), or why they cannot be listed."""
    if api is None:
        api = github
    comparison = api(f'/repos/{repository}/compare/{old}...{new}')
    if comparison.get('status') not in ('ahead', 'identical'):
        return f'{old[:12]} is not an ancestor of {new[:12]}'
    files = comparison.get('files') or []
    if len(files) >= COMPARE_LIMIT:
        return f'more than {COMPARE_LIMIT - 1} files changed since {old[:12]}'
    paths = set()
    for entry in files:
        paths.add(entry['filename'])
        if entry.get('previous_filename'):
            paths.add(entry['previous_filename'])
    return paths


def tested_code(workflow, *, pffft=True):
    """The artifact name that stands for the code this run tests (CI-147): a
    digest of every file checked out (its mode, content and path) but
    documentation, which only the candidates package, and VERSION, which
    the version bot changes after each merge. A commit that changes VERSION
    itself counts it, as does one whose parent's cannot be read, and a tree
    without it, which cannot be built, has no name. A page that a build
    test reads is code (classify()). The Audio Unit workflow's name says when
    the run leaves the PFFFT suite out (CI-115), so that such a run never
    stands for one that needs it. None when the files cannot be listed."""
    try:
        listing = git('-c', 'core.quotePath=false', 'ls-tree', '-r', 'HEAD')
    except (OSError, GitError):
        return None
    try:
        # HEAD^1 is main, for a pull request's merge commit and on main.
        bots = not git('diff', '--name-only', 'HEAD^1', 'HEAD', '--', 'VERSION').strip()
    except (OSError, GitError):
        bots = False
    if '\tVERSION\n' not in listing:
        return None
    digest = hashlib.sha256()
    for line in listing.splitlines():
        path = line.partition('\t')[2]
        if (path == 'VERSION' and bots) or (workflow != 'release' and classify(path) in ('documentation', 'packaged')):
            continue
        digest.update(line.encode('utf-8', 'surrogateescape') + b'\n')
    return f'tested-{workflow}{"" if pffft else "-without-pffft"}-{digest.hexdigest()}'


def branch_runs(workflow, repository, branch):
    """Every run of this workflow on this repository's branch, but the current
    one, that can have changed: a person can run one again for 30 days, which
    leaves it where it was in GitHub's list, newest first."""
    since = dt.datetime.now(dt.timezone.utc) - dt.timedelta(days=RERUN_DAYS)
    query = {'branch': branch, 'created': f'>={since:%Y-%m-%d}', 'per_page': 100}
    found, total = {}, None
    for page in range(1, RUN_PAGES + 1):
        text = urllib.parse.urlencode({**query, 'page': page})
        answer = github(f'/repos/{repository}/actions/workflows/{workflow}.yml/runs?{text}')
        total = answer['total_count'] if total is None else total
        found |= {run['id']: run for run in answer['workflow_runs']}
        if len(found) >= total or not answer['workflow_runs']:
            break
    if len(found) < total:
        raise ValueError(f'GitHub listed {len(found)} of the {total} runs on {branch}')
    return [
        run
        for run in found.values()
        if str(run['id']) != os.environ.get('GITHUB_RUN_ID')
        # A fork's branch can have the same name.
        and (run.get('head_repository') or {}).get('full_name') == repository
    ]


def same_code_histories(workflow, code, repository):
    """This workflow's earlier pull request and main runs of the same code,
    each with its jobs. Only this repository's own branches count: a fork's
    run could name its artifact anything. An expired artifact still names
    its run."""
    found = github(f'/repos/{repository}/actions/artifacts?name={code}&per_page=100')['artifacts']
    numbers = {
        run['id']
        for run in (artifact.get('workflow_run') or {} for artifact in found)
        if run.get('id')
        and run.get('repository_id')
        and run.get('head_repository_id') == run['repository_id']
        and str(run['id']) != os.environ.get('GITHUB_RUN_ID')
    }
    if len(numbers) > SAME_CODE_RUNS:
        raise ValueError(f'more than {SAME_CODE_RUNS} runs of it')
    runs = [github(f'/repos/{repository}/actions/runs/{number}') for number in numbers]
    return [
        (run, every_job(run, repository))
        for run in runs
        if run.get('path', '').partition('@')[0] == f'.github/workflows/{workflow}.yml'
        and run.get('event') in ('pull_request', 'push')
    ]


def standing_jobs(histories, oldest=None):
    """The jobs whose newest verdict on this code is a pass that ended after
    OLDEST: {name: (the run that ran it, when it ended)}. The newest is the
    last to end, in whichever run or attempt, so that a failed retry of an
    older run counts, and so does a later pass. A run that failed without a
    failed job counts against every job that ended before it."""
    newest, failed = {}, [oldest] if oldest else []
    for run, jobs in histories:
        ended = verdicts(jobs)
        if run.get('conclusion') in FAILED and not any(job['conclusion'] in FAILED for job in ended):
            failed.append(moment(run['updated_at']))
        for job in ended:
            verdict = (moment(job['completed_at']), job['conclusion'] in FAILED, run['id'])
            if job['name'] not in newest or verdict > newest[job['name']][0]:
                newest[job['name']] = (verdict, run)
    return {
        name: (run, ended)
        for name, ((ended, bad, _), run) in newest.items()
        if not bad and all(ended > since for since in failed)
    }


def full_pass(histories, standing, expected):
    """A run that passed in full on this code and whose every job's pass
    still stands, or None. Such a run may have left out jobs that had passed
    before, so EXPECTED, the names of the jobs that can be left out, must
    stand as well as those it ran."""
    for run, jobs in sorted(histories, key=lambda history: history[0]['id'], reverse=True):
        needed = {*expected, *(job['name'] for job in verdicts(jobs))}
        if run.get('conclusion') == 'success' and proving_job(jobs) and needed <= set(standing):
            return run
    return None


def unrecovered(runs, repository):
    """Why this workflow's state on main, from its RUNS there, lets no other
    result stand, or None. Some run must have passed whose every job ended
    after the last failure, whatever started either (a merge, the night, a
    schedule or a person) and whichever started first. A run that skipped
    its jobs shows nothing, and one that overlapped the failure may have
    passed the failing job before it."""
    again = being_rerun(runs, 'main')
    if again:
        return again
    passed = None
    green = [run for run in runs if run.get('conclusion') == 'success']
    for looked, run in enumerate(sorted(green, key=lambda run: moment(run['updated_at']), reverse=True)):
        # No job ended after its run was last updated, so none of the rest
        # can have passed later.
        if passed and moment(run['updated_at']) <= passed:
            break
        if looked == MAIN_LOOKUPS:
            return f'the newest {MAIN_LOOKUPS} passed runs on main do not settle when it last passed there'
        ended = [moment(job['completed_at']) for job in newest_verdicts(every_job(run, repository)).values()]
        if ended:
            passed = max(min(ended), passed or min(ended))
    if passed is None:
        return 'no run on main shows a pass there'
    return failed_since(runs, passed, 'main', repository)


def already_passed(workflow, event, code, expected):
    """What passed on the same code already (CI-147): (run, {}, why) when a
    run passed in full, so that the whole workflow need not run; else
    (None, {job name: run}, why) with the jobs that did, for a pull request.
    On main only a full run counts: a merge whose pull request ran part of
    the workflow runs it all, which also refreshes the compiler cache that
    pull requests build from. The rules are in standing_jobs(), full_pass()
    and unrecovered(); none depends on the order in which GitHub lists the
    runs, and whatever cannot be established runs everything."""
    repository = os.environ.get('GITHUB_REPOSITORY', '')
    if not os.environ.get('GITHUB_TOKEN') or not repository:
        return None, {}, 'no token to look up earlier runs'
    if os.environ.get('GITHUB_RUN_ATTEMPT', '1') != '1':
        return None, {}, 'a person re-ran this run'
    try:
        histories = same_code_histories(workflow, code, repository)
        again = being_rerun([run for run, _ in histories], 'the same code')
        if again:
            return None, {}, again
        oldest = dt.datetime.now(dt.timezone.utc) - dt.timedelta(hours=SAME_CODE_HOURS)
        standing = standing_jobs(histories, oldest)
        run = full_pass(histories, standing, expected)
        if event == 'push':
            why = 'no full pass of this code in the last day still stands'
            if run:
                why = unrecovered(branch_runs(workflow, repository, 'main'), repository)
            return (None, {}, why) if why else (run, {}, '')
    except (OSError, KeyError, ValueError, TypeError, AttributeError) as error:
        return None, {}, f'could not look up earlier runs of this code ({error})'
    if run:
        return run, {}, ''
    passed = {name: run for name, (run, _) in standing.items()}
    return None, passed, '' if passed else 'no pass of a job on this code in the last day still stands'


def main_carries(since, commits, kind=None, workflow=None):
    """Whether a push to main carries the last full run's result forward:
    only when everything changed since is documentation, packaged pages
    included, that the candidates need not run for (jrp, 21 November 2026:
    keep the full post-merge run whenever code or tests change). The
    candidates (WORKFLOW 'release') are the exception (CI-101, jrp,
    19 December 2026): they carry whenever nothing changed since that a pull
    request would build them for, code included, as the overnight full CI
    builds them on main each night that code changed and a release's tag
    builds them again. The version bot's VERSION commit after each merge
    starts no run, so it is always in the comparison; it is left out, and
    the tag's own runs test it before a release. A guide is compared with
    its text at COMMITS, the commits whose results are carried (CI-69), as
    is a page in COMMANDED (CI-96); KIND, carried_kinds(commits) when not
    given, says what each file is."""
    paths = [path for path in since if path != 'VERSION']
    kind = kind or carried_kinds(commits)
    if workflow == 'release':
        return not candidates(paths, kind, commits)
    return all(kind(path) in ('documentation', 'packaged') for path in paths) and not candidates(paths, kind, commits)


def matrix(text, *, full, ready=False, passed=()):
    """A matrix's entries, listed as JSON (lines starting with # are
    comments), keeping only the Linux ones unless every platform runs, and
    for a ready portable pull request also those marked "ready" (CI-84);
    without those whose name passed on the same code already (CI-147)."""
    entries = json.loads('\n'.join(line for line in text.splitlines() if not line.lstrip().startswith('#')))
    entries = [entry for entry in entries if entry.get('name') not in passed]
    if full:
        return entries
    return [entry for entry in entries if entry['os'].startswith('ubuntu') or (ready and entry.get('ready'))]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n', 1)[0])
    parser.add_argument(
        '--event',
        default=os.environ.get('GITHUB_EVENT_NAME', ''),
        help='GitHub event name (default: $GITHUB_EVENT_NAME)',
    )
    parser.add_argument(
        '--workflow', choices=WORKFLOWS, help='the workflow asking, by file name (default: any workflow)'
    )
    parser.add_argument(
        '--github-output',
        help='append build, package, full, proving and (for au) pffft here, with code and passed when there are any '
        '(CI-147)',
    )
    parser.add_argument(
        '--matrix',
        action='append',
        default=[],
        metavar='NAME=VARIABLE',
        help='also write NAME=, the JSON matrix in environment variable VARIABLE, '
        'keeping only its Linux entries for a draft pull request (CI-54)',
    )
    parser.add_argument(
        '--fuzz-sources',
        metavar='FILE',
        help="check that FUZZED names every repository file in this list of the fuzz targets' sources "
        '(one per line, - for standard input), and do nothing else',
    )
    parser.add_argument('paths', nargs='*', help='changed paths, instead of asking git')
    args = parser.parse_args(argv)
    if args.fuzz_sources:
        return check_fuzz_sources(args.fuzz_sources)

    payload = event_payload()
    full = full_run(args.event, payload)
    if args.paths:
        paths, reason = args.paths, 'paths given on the command line'
    elif args.event != 'pull_request':
        paths, reason = None, f'"{args.event or "local"}" runs always test everything'
    else:
        paths = changed_files()
        reason = 'cannot list the changed files' if paths is None else f'{len(paths)} changed file(s)'
    workflows = needed(paths) if paths is not None else None
    answer = decide(paths, args.workflow) if paths is not None else {'build': True, 'package': True}
    # CI-84: a ready pull request that changes only portable code runs the
    # Linux jobs and the entries marked "ready"; the rest waits for main.
    ready = full and args.event == 'pull_request' and paths is not None and bool(workflows) and light(paths)
    if ready:
        full = False

    lines = [f'CI scope: {reason}.', *(f'  {page_kind(path):13} {path}' for path in paths or [])]
    if paths is not None:
        if not workflows:
            lines.append('Only documentation changed: lint runs; builds and tests are skipped.')
        else:
            lines.append('These workflows build and test: ' + ', '.join(sorted(workflows)) + '.')
        if workflows and 'release' not in workflows:
            lines.append(
                'The candidates are not built: nothing that changed needs them (CI-34). '
                'To build them for this branch, start "Plug-in distribution candidates" by hand on it.'
            )
        if workflows and 'fuzz' not in workflows:
            lines.append(
                'The fuzz targets do not run: nothing they are built from changed (CI-34). '
                'To run them for this branch, start "Fuzz smoke tests" by hand on it.'
            )

    # The names of the jobs that a full run may have left out (CI-147).
    skips = RERUN_SKIPS.get(args.workflow, {})
    texts = {name: os.environ[variable] for name, _, variable in (option.partition('=') for option in args.matrix)}
    left_out = [name for names in skips.values() for name in names or ()]
    for job in skips.keys() & texts.keys():
        left_out += [entry.get('name') for entry in matrix(texts[job], full=True)]
    # CI-53: carry a passed result forward when nothing this workflow needs
    # changed since its last full run.
    if args.workflow and not args.paths and answer['build'] and args.event in ('pull_request', 'push'):
        since, base = carried_from(args.workflow, args.event, payload, left_out)
        if since is None:
            lines.append(f'Nothing carried forward: {base}.')
        else:
            commits = base['compared']
            kind = carried_kinds(commits)
            if args.event == 'push':
                carried = main_carries(since, commits, kind, args.workflow)
            else:
                carried = not since or not decide(since, args.workflow, kind, commits)['build']
            lines.append(
                f'Since run {base["id"]} passed in full on {base["head_sha"][:12]} ({base.get("html_url", "")}), '
                f'{len(since)} file(s) changed, on the branch or on main:'
            )
            lines.extend(f'  {kind(path):13} {path}' for path in since)
            if carried:
                answer = {'build': False, 'package': False}
                lines.append(
                    f'None of them needs this workflow ({args.workflow}): its jobs are skipped and '
                    f'the result of run {base["id"]} stands (CI-53).'
                )
                if (
                    args.event == 'push'
                    and args.workflow == 'release'
                    and any(kind(path) not in ('documentation', 'packaged') for path in since if path != 'VERSION')
                ):
                    lines.append(
                        f'Code changed since run {base["id"]}, but nothing the candidates are built from by '
                        'the pull request rules (CI-101). The overnight full CI builds them on main each night '
                        'that code changed since its last full pass, and a release tag builds them again. '
                        'To build them now, start "Plug-in distribution candidates" by hand on main.'
                    )
            else:
                lines.append(f'This workflow ({args.workflow}) needs them, so it runs.')
    # A portable ready run is still partial. Only the AU workflow needs
    # the extra build and only when it cannot carry an earlier pass.
    pffft = args.event != 'pull_request' or au_pffft(paths)
    # CI-147: leave out what passed on identical code already.
    code, stands, passed = None, None, {}
    if args.workflow and not args.paths and answer['build'] and args.event in ('pull_request', 'push'):
        code = tested_code(args.workflow, pffft=args.workflow != 'au' or pffft)
        if code:
            stands, passed, why = already_passed(args.workflow, args.event, code, left_out)
            if why:
                lines.append(f'Nothing reused (CI-147): {why}.')
        if stands:
            answer = {'build': False, 'package': False}
            code = None
            reused = (
                f'run {stands["id"]} passed in full on the same code ({stands.get("html_url", "")}), '
                f'so the jobs of this workflow ({args.workflow}) are skipped and its result stands'
            )
            lines.append(f'Reused (CI-147): {reused}.')
            print(f'::notice title={REUSED_TITLE}::{reused}')
    if ready:
        lines.append(
            'Only portable code, tests and documentation changed: this ready pull request runs the Linux jobs '
            'and the Apple silicon VST3 job (CI-84).'
        )
        if pffft and args.workflow != 'au':
            lines.append('These files also select the Audio Unit Release PFFFT suite (CI-115).')
        lines.append(
            'The other platforms run on main after the merge; to run them sooner, start the workflows by hand '
            'on the branch.'
        )
    elif not full:
        lines.append(
            'A draft pull request runs Lint and the Linux jobs only (CI-54). Marking it ready runs the selected '
            'platforms; to run them sooner, start the workflows by hand on the branch.'
        )
    build = answer['build']
    # A commit whose code passed in full elsewhere is as good to compare with.
    outputs = dict(answer, full=full, proving=bool(stands) or (build and full))
    if args.workflow == 'au':
        outputs['pffft'] = build and (full or ready) and pffft
        if not build or not (full or ready):
            lines.append('The Audio Unit job is skipped.')
        elif not full:
            lines.append('Audio Unit (CI-115): ' + ('Release PFFFT only.' if pffft else 'no Mac build needed.'))
        else:
            lines.append('Audio Unit Release PFFFT (CI-115): ' + ('selected.' if pffft else 'skipped for these files.'))
        if not full and not outputs['pffft']:
            code = None  # No job runs, so there is nothing to find later.
    skipped = [job for job, names in skips.items() if names and all(name in passed for name in names)]
    reused_names = [name for job in skipped for name in skips[job]]
    for name, text in texts.items():
        every = matrix(text, full=full, ready=ready)
        left = every if name not in skips else matrix(text, full=full, ready=ready, passed=passed)
        outputs[name] = json.dumps(left, separators=(',', ':'))
        reused_names += [entry['name'] for entry in every if entry not in left]
        if not left:
            skipped.append(name)
    if reused_names:
        lines.append('Passed on the same code already, so not run again (CI-147):')
        lines.extend(
            f'  {name} (run {passed[name]["id"]}, {passed[name].get("html_url", "")})' for name in reused_names
        )
        runs = ', '.join(sorted({f'run {passed[name]["id"]}' for name in reused_names}))
        print(f'::notice title={REUSED_TITLE}::passed on the same code in {runs}: {"; ".join(reused_names)}')
    if skipped:
        outputs['passed'] = ' '.join(skipped)
    # RERUN_SKIPS holds every job a pull request runs, but for the native
    # Windows job, which only a full run starts.
    if skips and set(skipped) == set(skips) and not (full and args.workflow == 'regression'):
        outputs['build'] = build = False
        if not full:
            code = None  # A full run is recorded all the same, for main to find.
    if args.workflow and args.workflow != 'au':
        lines.append(f'This workflow ({args.workflow}) ' + ('runs.' if build else 'is skipped.'))
    if code:
        outputs['code'] = code
    print('\n'.join(lines))
    if args.event == 'pull_request' and outputs['proving']:
        merged_into = pull_request_base()
        if merged_into:
            # The record a later run checks before it carries this result.
            print(f'::notice title={BASE_TITLE}::{merged_into}')
    summary = os.environ.get('GITHUB_STEP_SUMMARY')
    if summary and args.workflow:
        with Path(summary).open('a', encoding='utf-8') as stream:
            stream.write('### CI scope\n\n```text\n' + '\n'.join(lines) + '\n```\n')
    if args.github_output:
        step_outputs(
            args.github_output,
            {key: value if isinstance(value, str) else str(value).lower() for key, value in outputs.items()},
        )
    return 0


if __name__ == '__main__':
    sys.exit(main())
