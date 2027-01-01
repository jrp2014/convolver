<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Scripts

The scripts that build, test, check, version and release Convolver, for
contributors and the CI workflows. Scripts that look after a copy of the
repository or your own computer are in [`maintenance/`](maintenance/README.md)
instead; where a new script goes is in
[where a script goes](../docs/develop/architecture.md#where-a-script-goes).
Each script listed below explains its options with `--help` or in its
opening comment, and has a test under [`tests/`](../tests/).

## Checks that pre-commit runs

| Script | What it does | Test |
| --- | --- | --- |
| [`check_format.py`](check_format.py) | Checks the portable C++ against the latest stable clang-format, or fixes it with `--fix` | `tests/format_tools_tests.py` |
| [`check_doc_links.py`](check_doc_links.py) | Checks the local links and anchors in the maintained Markdown | `tests/documentation_links_tests.py` |
| [`check_repository.py`](check_repository.py) | Checks the repository-wide rules in [automated checks](../docs/develop/workflow.md#automated-checks) | `tests/repository_checks_tests.py` |
| [`trademarks.py`](trademarks.py) | Checks, or writes with `--fix`, the VST trademark wording | `tests/trademarks_tests.py` |
| [`build_user_site.py`](build_user_site.py) | Builds the [user-guide website](../docs/develop/documentation.md#the-user-guide-website) from `docs/use/` (`--check` keeps nothing); the site workflow publishes what it builds | `tests/user_site_tests.py` |
| [`fold_changes.py`](fold_changes.py) | Checks the change fragments (`--check`), or folds them into the shared records and the list of what to look at in a host ([change fragments](../docs/develop/workflow.md#change-fragments)) | `tests/fold_changes_tests.py` |
| [`run_tests_parallel.py`](run_tests_parallel.py) | Runs one Python test file's tests side by side, one process for each processor; the slowest hooks use it | `tests/run_tests_parallel_tests.py` |

## CI

| Script | What it does | Run by | Test |
| --- | --- | --- | --- |
| [`ci_scope.py`](ci_scope.py) | Decides which jobs a pull request needs from the files it changes ([CI triggers](../docs/develop/ci.md#ci-triggers)) | The `scope` job of each workflow that builds on pull requests | `tests/ci_scope_tests.py` |
| [`ci_evidence.py`](ci_evidence.py) | Collects the logs and reports a failed test run leaves, for upload | The VST3, AU, LV2 and regression workflows | `tests/ci_evidence_tests.py` |
| [`nightly.py`](nightly.py) | Runs every workflow in full on `main` overnight after code changed, reports a failure as an issue for the owner, closes it on the next full pass, and checks from outside that the night ran ([overnight full CI](../docs/develop/ci.md#overnight-full-ci)) | The overnight and watchdog workflows | `tests/nightly_tests.py` |
| [`apt_install.sh`](apt_install.sh) | Installs Ubuntu packages, dropping a mirror that does not deliver the index or the packages within four minutes each and trying again ([dependency caches](../docs/develop/ci.md#action-versions-and-dependency-caches)) | Every workflow that installs Ubuntu packages | `tests/apt_install_tests.py` |
| [`fuzz_campaigns.sh`](fuzz_campaigns.sh) | Runs the fuzz campaigns | The fuzz workflow | `tests/fuzz/scheduler_tests.py` |
| [`fuzz_keep_corpus.sh`](fuzz_keep_corpus.sh) | Merges what the overnight fuzz campaigns found into a bounded corpus for the next night to start from ([overnight fuzzing](../docs/develop/testing.md#overnight-fuzzing)) | The fuzz workflow's overnight job | `tests/fuzz/scheduler_tests.py` |
| [`check_false_warnings.py`](check_false_warnings.py) | Builds with every silenced false compiler warning let through and reports any the compiler no longer gives, so its workaround can go ([compilers and CI machines](../docs/develop/build.md#compilers-and-ci-machines)) | The regression workflow, overnight with the newest GCC | `tests/false_warnings_tests.py` |
| [`version_source.py`](version_source.py) | Commits and tags the next version after a merge to `main` ([versioning](../docs/develop/versioning.md)) | The version workflow | `tests/versioning_tests.py` |

`version_source.py` creates a commit and a tag even without `--push`, so do
not run it to try it out.

## Host checks

| Script | What it does | Test |
| --- | --- | --- |
| [`reaper_check.py`](reaper_check.py) | Runs the REAPER checks on a Mac against an unzipped package ([host testing](../docs/develop/host-testing.md)), with the ReaScripts in [`reaper/`](reaper/), which must stay beside it | `tests/reaper_check_tests.py` |
| [`mac_smoke.sh`](mac_smoke.sh) | Guides the Mac smoke test of a signed release candidate: installers, REAPER, GarageBand and the Intel package under Rosetta; [`smoke/reaper_part.py`](smoke/reaper_part.py) answers in REAPER the questions a script can, [`smoke/window_part.py`](smoke/window_part.py) works and pictures Convolver's window in a host of its own, and [`smoke/window_compare.py`](smoke/window_compare.py) compares what that window says with the last release's; [`smoke/rehearsal.py`](smoke/rehearsal.py) rehearses the whole smoke test on a CI Mac each night, with stand-ins for the tester and for signing ([rehearsal](../docs/develop/host-testing.md#rehearsal-on-a-ci-mac)); part L asks each entry of [what to look at in a host](../docs/project/host-look.md) ([smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release)) | `tests/mac_smoke_tests.py`, `tests/smoke_trial_tests.py` |
| [`smoke_trial.sh`](smoke_trial.sh) | Runs the trial of an unattended smoke test once on a Mac, asking nothing, with [`smoke/`](smoke/) (the trial and its two small tools) and [`reaper/serve.lua`](reaper/serve.lua) ([trial of an unattended run](../docs/develop/host-testing.md#trial-of-an-unattended-run)) | `tests/smoke_trial_tests.py` |

## Tools

| Script | What it does | Test |
| --- | --- | --- |
| [`next_id.py`](next_id.py) | Prints the next free TODO ID in a group, counting `main` and the open pull requests ([recording progress](../docs/develop/workflow.md#recording-progress-in-todo)) | `tests/next_id_tests.py` |
| [`stream_player.py`](stream_player.py) | Starts the experimental `convolver-stream` and serves a private page on 127.0.0.1 that changes its filter and controls while audio passes through ([live PCM and local control](../docs/develop/build.md#live-pcm-and-local-control)) | `tests/native/stream_tests.py` (`native.stream`) |

## Releases

[`release/`](release/) holds the steps that resolve and fetch dependencies,
build candidates, make installers, sign and notarize the macOS candidate
(`sign_candidate.py`, `macos_signing.py`, `macos_signatures.py`), check a
tag's full CI (`tag_ci.py`) and prepare a draft release. They are
described where they are used: [building from source](../docs/develop/build.md)
and [releasing](../docs/develop/releasing.md). Their tests are in
[`tests/release/`](../tests/release/).

## Shared code

| Module | What it holds | Test |
| --- | --- | --- |
| [`helpers.py`](helpers.py) | What scripts here, in `release/` and in `maintenance/` share: running `git`, reading GitHub's REST API, writing a step's outputs, a file's SHA-256 and reading a `MAJOR.MINOR.PATCH` version. Its docstring shows how a script imports it | `tests/helpers_tests.py` |
