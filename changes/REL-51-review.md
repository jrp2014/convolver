<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-51

## Decisions: Direction

- **19 December 2026.** jrp kept the outside engineering review of
  Convolver 1.4.10 as an engineering review, not a programme: each
  substantiated finding became its own TODO item, and the review's
  four-phase roadmap was not adopted. His order: release correctness
  (REL-51 to REL-53) before the next publication; then Audio Unit
  concurrency (AU-23); then diagnostic correctness only where a host or
  test reproduces it (DIAG-46, DIAG-47); then measured speed-ups, each on
  its own with before-and-after figures (PERF-84, PERF-85); then
  maintainability (API-4, PLUG-104, TEST-4); and shared editor behaviour
  only after the Option E window (PLUG-105). Each pull request takes
  one format and one concern: he refused one adapter-hardening pull request
  across VST3, LV2 and the Audio Unit. A race needs a reproduction or a
  demonstrated interleaving, and a speed-up a measurement, before code
  changes. See the [review and its
  verdicts](../docs/archive/reviews/2026-12-19-outside-engineering-review.md)
  and [TODO](../TODO.md#outside-engineering-review-of-19-december-2026).
- **19 December 2026.** From the same review jrp refused to detach stalled
  file-watch workers at unload (their code may be unmapped), to add a
  condition variable to the LV2 plug-in's cleanup (discarded work never
  signals it), and to weaken atomics without both a measurement and a
  correctness argument (on ARM64 sequentially consistent loads and stores
  are already `ldar` and `stlr`). The VST3 controller gets no
  synchronisation for parameter text or normalised values without host
  evidence, since Steinberg makes those calls on the UI thread. See the
  [review and its
  verdicts](../docs/archive/reviews/2026-12-19-outside-engineering-review.md).
- **19 December 2026.** This narrows the 11 December 2026 "Simplify only,
  no split" entry for the report: separating report assembly, its byte
  codec and its text (PLUG-104) is accepted, after the Option E window
  (PLUG-102) lands, and still keeps audio, saved state and diagnostic text
  unchanged. A split of `host.hpp` stays acceptable only around a real
  dependency boundary; wholesale reorganisation of CMake, workflows and
  test files is deferred. See
  [TODO](../TODO.md#outside-engineering-review-of-19-december-2026).
