<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-121

## Decisions: Direction

- **24 December 2026.** After a review of the work since 1.4.53, jrp agreed
  two things for the editor stabilisation phase: the Windows window's layout
  function is split, with no change in behaviour and in a pull request of
  its own, before the simpler first use changes Response; and the
  installers, the smoke test, the Windows window and the macOS window each
  have one open pull request at a time. See
  [editor stabilisation](../TODO.md#editor-stabilisation-of-23-december-2026).

## Decisions: Releases

- **24 December 2026.** The Mac smoke test's walkthrough stays in the shell
  script rather than moving into Python (jrp: "I think that this would be
  easier"). Version, sample rate and playback get separate answers, as the
  release evidence needs them; the window checks share one answer for each
  step. See
  [smoke test for a release](../docs/develop/host-testing.md#smoke-test-for-a-release).
- **24 December 2026.** When rollback for failed Windows upgrades (REL-59)
  is taken up, the new installer also removes the previous version's files
  itself instead of running the previous uninstaller. It stays deferred. See
  [REL-59](../TODO.md#user-experience-and-distribution).
