<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-2

## Decisions: Direction

- **21 December 2026.** After reading the CLAP plan, jrp deferred CLAP:
  it is built and merged only after EDGE-2 and EDGE-4, so a fourth format
  does not multiply the window and saved-state work in between, and only
  when it is to be carried through the windows, the packages and the
  REAPER checks, with no unshipped fourth adapter left on `main`. It stays
  out of the packages until REAPER passes on macOS and Windows; Bitwig
  waits for a tester and does not gate it. See
  [jrp's decisions](../docs/project/plans/2026-12-21-clap-adapter.md#jrps-decisions).

## Decisions: Identities and file formats

- **21 December 2026.** CLAP identities: plug-in ID
  `io.github.jrp2014.convolver`, name "Convolver" and the registry's vendor,
  features `audio-effect`, `reverb`, `stereo`, `surround` and `ambisonic`,
  macOS bundle identifier `io.github.jrp2014.convolver.clap`, installer
  package identifier `io.github.jrp2014.convolver.pkg.clap`, and VST3's
  parameter IDs. The CLAP state is a little-endian 32-bit CNVS length, the
  CNVS state with settings and bypass, then CVCS v1 with the filter's name
  and identity. See
  [parameters and state](../docs/project/plans/2026-12-21-clap-adapter.md#parameters-and-state).

## Decisions: Licences and dependencies

- **21 December 2026.** The MIT-licensed CLAP 1.2.11 headers are compiled
  into the CLAP plug-in, with their licence in the packages. Windows CLAP
  builds are x64 and arm64 only. No Linux `.clap` is packaged until Linux
  users have a verified way to load a filter in real CLAP hosts; CI still
  builds and tests it on Linux. See
  [build and packages](../docs/project/plans/2026-12-21-clap-adapter.md#build-and-packages).

## Decisions: Plug-in behaviour

- **21 December 2026.** A new CLAP Latency waits until the host restarts
  the plug-in, the old Latency playing meanwhile and Status saying so.
  Ambisonics are ACN order with SN3D or N3D; FuMa is refused. Bitwig's
  remote-control page (Gain, Mix, Gain mode, Bypass) and offline renders
  skipping the real-time timing are kept. See
  [latency and restarts](../docs/project/plans/2026-12-21-clap-adapter.md#latency-and-restarts).
