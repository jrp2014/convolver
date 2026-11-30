<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-52

## For contributors

- Documentation (DOC-52): the implementation map gains a table of build
  targets and what each links, and a section on each plug-in adapter's
  threads, its locks and their order, and its teardown, including the
  estimator's rules; the change and test map names the playing-processor,
  host-settling, settings, estimate and VST3 sync tests, and the release
  scripts that sign the macOS candidate and check a tag's CI are named
  ([threads and locks](../docs/develop/architecture.md#threads-and-locks),
  [build targets](../docs/develop/architecture.md#build-targets)).

## Done

- [x] **DOC-52 — A threading and build-target map for contributors.**
  30 November 2026, PR #448, phase 2 step 4 of the documentation review of 0.22.16
  ([threads and locks](../docs/develop/architecture.md#threads-and-locks)).
