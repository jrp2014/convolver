<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-21

## For contributors

- Test helpers and benchmarks (TEST-21): the Jalv check passes once Jalv no
  longer crashes, where it failed; a JACK server that does not start shows
  its log, where reading it failed; `run_long_reverb.sh` names the processor
  on a Mac; `compare_engines.py` works with generators that build several
  configurations; and the VST3 plug-in configures with MinGW without
  Microsoft's linker options.

## Done

- [x] **TEST-21 — Correct five faults in test helpers and benchmarks.**
  26 December 2026, from the codebase audit of v1.4.82
  ([testing](../docs/develop/testing.md)).
