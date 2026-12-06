<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.0.0, 6 December 2026

What [`packaging/evidence/1.0.0.json`](../../../packaging/evidence/1.0.0.json)
links to: jrp's host smoke test, the dependency recheck and the automated
checks on the tag.

## Host smoke test

> **Dated record.** jrp's short smoke test of the signed 1.0.0 Mac
> candidates from the tag's release run
> ([run 47655565537](https://github.com/jrp2014/convolver/actions/runs/47655565537),
> commit `50126b93`), on an Apple M5 Max running macOS 27.2.1 (26B131),
> reported at 17:07 UTC. It is the [production
> gate](../../develop/releasing.md#production-gates)'s host test for 1.0
> (jrp, 5 and 6 December 2026): each format on each architecture, on the
> files an installer installed, which count for the ZIP whose files the
> installer installs byte for byte. The logs, host reports, saved project
> and renders stay with his release evidence. Audio results come from
> renders, exports and meters; nobody listened.

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.0.0-macos-arm64.pkg` | `4444738d3aa503dd2ef74e09fba37aa5d64ae310ec991e724aee50ef6a1557fa` |
| `Convolver-1.0.0-macos-x86_64.pkg` | `600b68266cf00793540ba1652b2ed6a5c1531e6e8496cc03eb6b5750d884cbe3` |
| `Convolver-1.0.0-macos-arm64.zip` | `edfaaeb32fb89017dec629810bd21ec761197268eb206ec6eb685a2f60e5ee6b` |
| `Convolver-1.0.0-macos-x86_64.zip` | `b511f337d3ccd301a54633689ab8a2884be7241eadf327aa6f3898c71639a5cf` |

Every file matched its candidate receipt, both installers' signatures and
stapled notarization tickets held, and Gatekeeper accepted both installers
marked as Safari downloads. `VERSION.txt` reads "Release.". The command-line
tool rendered the first-use example as its `expected.wav` has it, natively
and the Intel tool under Rosetta.

### Installation and upgrade

The published 0.23.2 Apple silicon installer (SHA-256
`4cdb40b2…`, matching the release asset) upgraded the installed 0.22.87. A
REAPER project saved with 0.23.2 (the stereo echo at −3 dB) was kept. The
1.0.0 Apple silicon installer then upgraded VST3, Audio Unit and tools with
no security warning, and `auval -strict` passed.

### Host results

- **REAPER 7.86, VST3, Apple silicon, 48 kHz stereo.** `reaper_check.py`'s
  first run passed 7 of 8: the first render matched `expected.wav`, but the
  render after reopening was silent, every sample exactly zero, although
  Status read "Filter loaded: 48000 Hz, 2 in, 2 out." on reopening and while
  playing, and Convolver's log and the saved plug-in state matched those of
  the passing runs. That run overlapped `auval` running in another
  process. Three later runs, one after another, passed 8 of 8, both renders
  within −135.52 dB of `expected.wav`. The cause of the silent render is
  not known ([ROBUST-16](../../../TODO.md#compatibility-and-robustness)). The project saved with
  0.23.2 reopened at −3 dB, and its 21-second render matched 0.23.2's with
  a largest difference of 0, also after the window's Bypass was switched off
  and on again during playback.
- **GarageBand 10.4.15, Audio Unit, Apple silicon, 44.1 kHz stereo.** A
  fresh window read 1.0.0 and "No filter loaded". With the 44.1 kHz stereo
  echo chosen in the window, both exported channels held repeats at 0.3,
  0.6 and 0.9 s, each half the one before, and none with the header's
  bypass. GarageBand showed one System Overload alert while another host was
  starting; 14 seconds of bypassed playback alone showed none.
- **REAPER 7.86 under Rosetta, VST3, Intel package, 48 kHz stereo.** After
  the Intel installer, both bundles were x86_64 only and matched the Intel
  ZIP; `reaper_check.py` passed 8 of 8 on its first run, both renders within
  −135.52 dB of `expected.wav`.
- **REAPER 7.86 under Rosetta, Audio Unit, Intel package, 48 kHz stereo.**
  macOS reported REAPER's process as "X86-64 (translated)". The window read
  1.0.0 and, with the 48 kHz stereo echo chosen, Active, with a filter for
  48000 Hz, 2 in, 2 out; exports held the three repeats on each channel, gone with
  bypass and back after. `auval -strict` passed the Intel Audio Unit under
  Rosetta once the Audio Unit registrar had restarted.

The Apple silicon 1.0.0 was reinstalled afterwards with its installer; both
bundles were arm64 only, matched the ZIP and passed `auval -strict`.

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md)
(5 December 2026). The tag's release run resolved the same versions the
review covered, each its newest formal release: VST 3 SDK 3.8.1
(`v3.8.1_build_84`, commit `3cdf9ca5`), libsndfile 1.2.2, PFFFT 1.3.2, lv2
1.18.10, AudioUnitSDK 1.4.0 and NSIS 3.13; FFTW 3.3.11 is in the
corresponding source only, as before. No dependency was added, and the
licence files the review asked for (the GPLv3 and Apache-2.0 texts and
Apple's ALAC attribution) are checked in every package by
`verify_artifact.py` on every candidate.

## Installation, upgrade, uninstall and download

The publish workflow's dry run on the evidence pull request
([run 47678886997](https://github.com/jrp2014/convolver/actions/runs/47678886997)),
on the candidate of run 47655565537, ran every platform's files on machines
that never built Convolver: macOS 15 (Apple silicon and Intel), Windows
Server 2025 (x86-64 and the 32-bit package), Windows 11 on Arm (the x86-64
files under emulation), Ubuntu 22.04 and 24.04, Debian 12 and Fedora. Each
downloaded the files and checked them against `SHA256SUMS`.

- **Clean installation.** Each ZIP unpacked into a folder whose name has a
  space and a non-ASCII letter, where the tools rendered the first-use
  examples to their expected output and the VST3 library was loaded as a
  host loads it; each installer installed exactly the ZIP's files.
- **Uninstall.** The Windows uninstallers removed every file and registry
  key they installed, and on macOS the shipped `uninstall.sh` ran after the
  installer. Files copied by hand from a ZIP, the only way on Linux, are
  removed by hand; no check covers that, so the ZIPs have no uninstall
  evidence, and the notes say so (jrp, 6 December 2026).
- **Upgrade.** The signed Mac installers upgraded seeded older
  installations in the tag's `check-signed` jobs, and jrp's Apple silicon
  installer upgraded the published 0.23.2 above; each Mac ZIP holds its
  installer's files byte for byte, so the installer's upgrade counts for
  it. The Windows installers' upgrade logic is tested in the candidates
  jobs on installers built from the same `installer.nsi` with placeholder
  files, not on the shipped installers, and no check copied a ZIP over an
  older copy, so the Windows and Linux files have no upgrade evidence, and
  the notes say so (jrp, 6 December 2026).
- **Download.** Besides the checksums, jrp's smoke test had Gatekeeper
  accept both Mac installers marked as Safari downloads.

## Automated checks on the tag

All passed on `v1.0.0` (commit `50126b93`), 6 December 2026:

- [Plug-in distribution candidates, run 47655565537](https://github.com/jrp2014/convolver/actions/runs/47655565537):
  the corresponding source, every platform's packages built from it,
  Developer ID signing and notarization of both Macs, and the signed
  packages checked again, including the installer's upgrade over an older
  installation.
- [Native and historical tests, run 47655567526](https://github.com/jrp2014/convolver/actions/runs/47655567526),
  [VST3, run 47655569603](https://github.com/jrp2014/convolver/actions/runs/47655569603)
  and [LV2, run 47655571663](https://github.com/jrp2014/convolver/actions/runs/47655571663),
  with their AddressSanitizer, UndefinedBehaviorSanitizer and
  ThreadSanitizer jobs;
  [Audio Unit, run 47655574481](https://github.com/jrp2014/convolver/actions/runs/47655574481),
  [fuzz, run 47655576580](https://github.com/jrp2014/convolver/actions/runs/47655576580),
  [lint, run 47655578721](https://github.com/jrp2014/convolver/actions/runs/47655578721)
  and [workloads, run 47655580985](https://github.com/jrp2014/convolver/actions/runs/47655580985).
