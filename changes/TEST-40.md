<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-40

## For contributors

- Tests (TEST-40): checks that could pass whatever the code did now notice
  the fault they are there for: the comparison of two FFT backends under
  Python's `-O`, the Linux plug-in's list of libraries when `nm` or
  `readelf` fails, the frozen identities' own rules, a gain too rough for an
  aligned `.cfg` copy, another processor's replacement, a filter replaced
  while it waits (every plug-in format), a negative zero typed as a trim,
  a wrong refusal of a large filter or pair, samples that are not numbers,
  Status naming Estimated's gain, LV2 saves made during loads and an
  estimate read from the cache.
- Tests (TEST-40): the transition stress test's random samples, taps and
  gains take both signs; they were all negative. The load benchmark writes
  to a folder of its own, where it reused and then deleted one with a fixed
  name.
- CI (TEST-40): the job for the next Clang no longer says that everything
  passed when nothing was built, and the acceptance test cannot be left out
  because the newest pluginval pre-release is a version 1.

## Done

- [x] **TEST-40 — Tests that can fail.** 29 December 2026
  ([testing](../docs/develop/testing.md)).
