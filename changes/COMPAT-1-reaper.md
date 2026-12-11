<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# COMPAT-1

## For contributors

- Tests (COMPAT-1): the upgrade tests keep a REAPER project jrp saved with
  the published 0.22.87 (the 48 kHz echo at Gain −3.03 dB). `vst3.upgrade`
  takes the Convolver state out of it as REAPER stores it, restores it
  through this build's VST3 plug-in and compares the render with 0.22.87's
  own render of that state; `tests/upgrade/capture_reaper.py` keeps such a
  project, and the release steps now keep the one each smoke test saves with
  the previous release
  ([files from released builds](../tests/upgrade/README.md)).

## Done

- [x] **COMPAT-1 — Files from released builds.** 11 December 2026: fifteen
  previews', 1.0.0's and 1.2.7's files kept and checked, with the LV2 and
  Audio Unit state of thirteen of them and a REAPER project saved with
  0.22.87; later releases keep theirs by the
  [publishing steps](../docs/develop/releasing.md#publishing-a-preview)
  ([files from released builds](../tests/upgrade/README.md)).
