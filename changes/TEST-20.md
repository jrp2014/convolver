<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-20

## For contributors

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

## Done

- [x] **TEST-20 — Make the tests that could not fail able to.** 26 December
  2026, from the codebase audit of v1.4.82
  ([plug-in comparisons](../docs/develop/plugin-testing.md#plug-in-comparisons)).
