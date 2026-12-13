<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-3

## For contributors

- Releases (REL-3): 1.3.22's release evidence, from jrp's run of the guided
  Mac smoke test on the signed candidates (run 49138559141), is in
  `packaging/evidence/1.3.22.json` and its
  [record](../docs/archive/reviews/2026-12-13-release-evidence-1.3.22.md).
  It includes the owed Reservoir save and reopen (PLUG-45): REAPER saved
  in 0.07 s and reopened from a cold start in about 1.6 s, GarageBand in
  about 0.8 s and 2.5 s. The smoke test's F6 now mutes F5's six-channel
  track first, and a skipped screenshot no longer leaves an earlier run's
  file behind. PERF-75 now covers all three of the release qualification's
  retried cases, warm ones and a replacement included.
