<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.3.22, 13 December 2026

What [`packaging/evidence/1.3.22.json`](../../../packaging/evidence/1.3.22.json)
links to: jrp's host smoke test, the dependency recheck and the automated
checks on the tag.

## Host smoke test

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) at
> commit `4d87d91c` on this evidence pull request (#659's script with
> F6's mute and a fix for a skipped screenshot), on the signed 1.3.22
> Mac candidates from the tag's release run
> ([run 49138559141](https://github.com/jrp2014/convolver/actions/runs/49138559141),
> commit `4ee19df0`), on an Apple M5 Max running macOS 27.2.1 (26B131),
> with REAPER 7.86 and GarageBand 10.4.15, on 13 December 2026. It is the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test: each format on each architecture, on the files an installer
> installed, which count for the ZIP whose files the installer installs
> byte for byte. The logs stay with his release evidence. jrp's session
> drove the hosts partly by script (REAPER's ReaScript) and by computer
> use; audio results come from renders, meters and recordings of the Mac's
> output, reviewed but not listened to, so listening stays unverified. The
> run was resumed once at B1 in a new shell, keeping part A's results and
> the installation of 1.2.19.

All 40 automatic checks passed, and no host reported Audio fault.

- **REAPER, VST3, Apple silicon.** Three runs of REAPER from one command
  rendered, saved and reopened the first-use example in agreement with the
  command-line tool; the project saved with 1.2.19 reopened with its echo
  at −3 dB; Auto (Estimated) set +0.8 dB and the peak rose with it
  (a first read of the window through accessibility, while the menu was
  changing, still gave −3), and bypass removed the echo and brought it back
  (E); a
  configuration list played the echo at 48 kHz and the repeat at 96 kHz
  with the window closed, again after its files were moved away, the
  shipped `formats.txt` at both rates and as a 2 in, 6 out crossover with
  the tweeters about 19 dB down (F1 to F5); at 44.1 kHz the list showed
  Mismatch and silence, and recovered at 48 kHz without reloading; a
  44.1 kHz file was refused with its reason while the list played on (I).
- **Reservoir** (the owed PLUG-45 check, about 63 MiB of saved state). In
  REAPER, a project holding it (95,490,607 bytes) saved in 0.07 s and
  reopened from a cold start in about 1.6 s; in GarageBand, it saved in
  about 0.8 s and reopened from a cold start in about 2.5 s. Both restored
  `reservoir.txt`, Active, the window showing its 30-second filter and
  the 10-second recordings a long, dark decay (F6, G4).
- **GarageBand, Audio Unit, Apple silicon.** The installed echo example at
  44.1 kHz played three fading repeats, none when bypassed (G2), the first
  smoke run with HOST-19's per-user install opening examples from
  `~/Library/Application Support`; a copy in Downloads was refused while
  the echo played on, the red box giving the cause ("The host runs plug-ins
  in Apple's Audio Unit hosting process, which macOS never lets read the
  Downloads folder, even for a file chosen in the window (Operation not
  permitted).") and the Music/Convolver advice (G3).
- **Intel, under Rosetta.** REAPER ran as x86-64 (translated); REAPER from
  one command passed with the Intel VST3, `auval` passed the Intel Audio
  Unit, and the Audio Unit in REAPER played the echo at 48 kHz, with none
  when its effect was switched off (H).
- **Screenshots.** The script's captures failed ("could not create image
  from window"), so the three were taken by computer use at the same
  steps; they show its pointer and overlay, so they need cropping or a
  retake before they replace the guides' images.

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.3.22-macos-arm64.pkg` | `199d3a8074ae471a6e6eb931f1ca35028111059559f61555795ba5564b931dd1` |
| `Convolver-1.3.22-macos-x86_64.pkg` | `1860b8dec1a1d2592cf670bfcef7936b4954daaf41c6000f58a488add5fc20e4` |
| `Convolver-1.3.22-macos-arm64.zip` | `c31443ba8cb1cc9aa855a3fd95ad1f3ceac2c176f1f0748ac629dde41b2d696d` |
| `Convolver-1.3.22-macos-x86_64.zip` | `1a49c9f6b6c9e9babb9c730f397f134426eadb2cc9133292a09097fcb0952b1e` |

Every file matched its candidate receipt, both installers' signatures and
stapled notarization tickets held, and Gatekeeper accepted both installers
marked as Safari downloads. `VERSION.txt` reads "Release.". The
command-line tool rendered the first-use example and `formats.txt`'s
96 kHz entry as their `expected.wav` files have them, and the Intel tool
under Rosetta rendered the first-use example the same.

The other platforms' files, as the candidate's `SHA256SUMS` lists them
(printed by the publish dry run on this pull request, run 49143753276):

| File | SHA-256 |
| --- | --- |
| `Convolver-1.3.22-windows-x86_64.zip` | `28b13d4b6c8c04e30aa5fe2023a56686df5db174b483736e0c0362aa0fce0d0d` |
| `Convolver-1.3.22-windows-x86_64-unsigned-setup.exe` | `f0ff2ed64bf30f90bc1a255fa70318cd9ed167eb2b095004ff47ec295be8f2eb` |
| `Convolver-1.3.22-windows-x86.zip` | `172a72bb3d99910946a437182a55d16500c53aaead82a1ef9b1e627aae78290b` |
| `Convolver-1.3.22-windows-x86-unsigned-setup.exe` | `505539ab991f2c8873eda78e12579ef8010c734f1452ff4109da7778ab0b3308` |
| `Convolver-1.3.22-linux-x86_64.zip` | `739772be91ff741d79e584b2abfccf5c66804ab0d240a240cd766cf4636cd1ee` |
| `Convolver-source.tar.gz` | `0973583603f5d55480d6300b23ffe50378c7ffcfbe3a8c07602383fc637eadb6` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for 1.2.7 and 1.2.19. The tag's release run resolved the same versions
as 1.2.19's, each its newest formal release: VST 3 SDK 3.8.1
(`v3.8.1_build_84`, commit `3cdf9ca5`), libsndfile 1.2.2, PFFFT 1.3.2,
lv2 1.18.10, AudioUnitSDK 1.4.0 and NSIS 3.13; FFTW 3.3.11 is in the
corresponding source only. No dependency was added: the Try an Example
filters new in this release are generated by the project's own
`examples/try/generate.py`. The licence files the review asked for are
checked in every package by `verify_artifact.py` on every candidate.

## Installation, upgrade, uninstall and download

The publish workflow's dry run on the evidence pull request, on the
candidate of run 49138559141, runs every platform's files on machines that
never built Convolver, as for
[1.0.0](2026-12-06-release-evidence-1.0.0.md#installation-upgrade-uninstall-and-download),
and the tag's release run checked the Windows installers on the newest
Windows image and Windows Server 2022.

- **Clean installation.** Each ZIP unpacked into a folder whose name has a
  space and a non-ASCII letter, where the tools rendered the first-use
  examples and the VST3 library was loaded as a host loads it; each
  installer installed exactly the ZIP's files.
- **Uninstall.** The Windows uninstallers removed every file and registry
  key they installed, and on macOS the shipped `uninstall.sh` ran after the
  installer. The ZIPs have no uninstall evidence, as for 1.0.0 (jrp,
  6 December 2026).
- **Upgrade.** The signed Mac installers upgraded seeded older
  installations in the tag's `check-signed` jobs, and jrp's Apple silicon
  installer upgraded the published 1.2.19 (installed for him only by its own
  installer) above, with no unexpected warning.
  Each Mac ZIP holds its installer's files byte for byte. The Windows and
  Linux files have no upgrade evidence, as for 1.0.0 (jrp, 6 December 2026).
- **Download.** Besides the checksums, jrp's smoke test had Gatekeeper
  accept both Mac installers marked as Safari downloads.

## Automated checks on the tag

Every run passed at its first attempt on `v1.3.22` (commit `4ee19df0`),
13 December 2026:

- [Plug-in distribution candidates, run 49138559141](https://github.com/jrp2014/convolver/actions/runs/49138559141):
  the corresponding source, every platform's packages built from it,
  Developer ID signing and notarization of both Macs, the signed packages
  checked again, including the installer's upgrade over an older
  installation, the Windows packages on two Windows images, and the
  loading-responsiveness qualification (REL-44, REL-45): all 24 cold and
  warm VST3 and Audio Unit cases qualified, 3 only after a first attempt
  that held the host's thread over 100 ms (Audio Unit "load property" with
  the 1 s filter, cold 328.0 ms and warm 397.4 ms; VST3 "window file" with
  the 10 s filter, warm, a replacement of 519.2 ms), which
  [PERF-75](../../../TODO.md) follows.
- [Native and historical tests, run 49138562297](https://github.com/jrp2014/convolver/actions/runs/49138562297),
  [VST3, run 49138565232](https://github.com/jrp2014/convolver/actions/runs/49138565232)
  and [LV2, run 49138567632](https://github.com/jrp2014/convolver/actions/runs/49138567632),
  with their sanitizer jobs;
  [Audio Unit, run 49138570329](https://github.com/jrp2014/convolver/actions/runs/49138570329),
  [fuzz, run 49138572993](https://github.com/jrp2014/convolver/actions/runs/49138572993),
  [lint, run 49138575888](https://github.com/jrp2014/convolver/actions/runs/49138575888)
  and [workloads, run 49138578960](https://github.com/jrp2014/convolver/actions/runs/49138578960).
