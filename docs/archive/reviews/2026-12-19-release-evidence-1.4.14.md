<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.4.14, 19 December 2026

What [`packaging/evidence/1.4.14.json`](../../../packaging/evidence/1.4.14.json)
links to: jrp's host smoke test, the dependency recheck and the automated
checks on the tag. 1.4.14 is the release after the 1.3.32 preview; the
v1.4.12 tag before it was left unpublished (jrp, 18 December 2026).

## Host smoke test

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15) as
> tagged, unmodified, with arguments `. 50408591307 1.3.32`, on the signed
> 1.4.14 Mac candidates from the tag's release run
> ([run 50408591307](https://github.com/jrp2014/convolver/actions/runs/50408591307),
> commit `d4ea55e8`), on an Apple M5 Max running macOS 27.3 (26C62), with
> REAPER 7.86 and GarageBand 10.4.15, from 18 December 2026 23:46 until about
> 00:16 UTC on 19 December. It is the
> [production gate](../../develop/releasing.md#production-gates)'s host
> test: each format on each architecture, on the files an installer
> installed, which count for the ZIP whose files the installer installs
> byte for byte. The logs stay with his release evidence. The guided
> answers are observations by Codex, jrp's other agent, driving the hosts
> with ReaScript, macOS accessibility and recordings of the Mac's output of
> the script's synthetic audio; audio results come from renders, meters
> and recordings, not listening, so listening stays unverified.

All 40 automatic checks passed, all 19 guided answers were as expected, the script
exited 0, and no host reported Audio fault.

- **Upgrade from 1.3.32.** The published 1.3.32, installed for jrp only by
  its own installer, saved a REAPER project with the echo at −3 dB (B1);
  the 1.4.14 Apple silicon installer, run as a user would, listed the
  existing 1.3.32 VST3, Audio Unit and support folder and upgraded all three for
  him only, with no other warning (C1). 1.3.32's plug-ins each carried
  their own Try an Example filters; 1.4.14 installs one shared copy
  (REL-46), which F6 and G4 played.
- **REAPER, VST3, Apple silicon.** Three runs of REAPER from one command
  rendered, saved and reopened the first-use example in agreement with the
  command-line tool (8 of 8 checks each; the first with `auval` running
  alongside); the 1.3.32 project reopened in 1.4.14 with its echo at
  −3 dB; Auto (Estimated) showed +0.8 dB and the peak rose from −27.1 to
  −23.3 dBFS, and bypass removed the echo and brought it back (E); a
  configuration list played the echo at 48 kHz and the repeat at 96 kHz
  with the window closed, again with its files moved away, the shipped
  `formats.txt` at both rates and as a 2 in, 6 out crossover with the
  tweeters 19.1 and 19.2 dB down, read with REAPER's multichannel peak
  meters (F1 to F5); at 44.1 kHz the list showed Mismatch and silence, and
  recovered at 48 kHz without reloading; a 44.1 kHz file was refused with
  its reason while the list played on (I).
- **Reservoir from Try an Example** (the shared copy). In REAPER, a project
  holding it (95,490,605 bytes) saved in 0.07 s and reopened in about 2 s;
  in GarageBand, it saved in about 1 s and reopened from a cold start in
  about 2.5 s. Both restored `reservoir.txt`, Active, and the 10-second
  recordings held a long, diffuse decay before and after reopening (F6,
  G4).
- **GarageBand, Audio Unit, Apple silicon.** A fresh instance read 1.4.14
  and No filter loaded (G1); the installed echo example at 44.1 kHz
  played three fading repeats, none when bypassed (G2); a copy in
  Downloads was refused while the echo played on, the red box and Failed
  load details agreeing on the cause ("The host runs plug-ins in Apple's
  Audio Unit hosting process, which macOS never lets read the Downloads
  folder, even for a file chosen in the window (Operation not
  permitted).") and the Music/Convolver advice (G3). The project was made
  from a pasted region rather than a Finder drag, its 882,000 stereo frames
  matching the script's audio.
- **Intel, under Rosetta.** macOS's `sample` showed REAPER as X86-64
  (translated), in place of Activity Monitor's Kind; REAPER from one
  command passed with the Intel VST3 (8 of 8), `auval` passed the Intel
  Audio Unit, and the Audio Unit in REAPER played the echo at 48 kHz, with
  none when its effect was switched off (H).
- **Screenshots.** The script's interactive window picker did not respond
  to automated clicks, so its three captures were skipped and window
  captures taken instead, some with the pointer, for the records pull
  request to crop or retake.

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.4.14-macos-arm64.pkg` | `ea9372bd19e4b913e15c7a7e8bf17eda910141ffe867ff7e894d99103395263a` |
| `Convolver-1.4.14-macos-x86_64.pkg` | `69eb6bc7e19961dcd2592bdc0adf2bf4508fc2b973327e4458e62a5de3051723` |
| `Convolver-1.4.14-macos-arm64.zip` | `d565052b31e03030ede78c0672108d8fd1ddd1a5b4932fd06dab1565e48a0e01` |
| `Convolver-1.4.14-macos-x86_64.zip` | `262c3deb5ae8cf836661de6ea55a07704f7c0771b92f6387b24f2f8e0cae53e3` |

Every file matched its candidate receipt, both installers' signatures and
stapled notarization tickets held, and Gatekeeper accepted both installers
marked as Safari downloads. `VERSION.txt` reads "Release". The
command-line tool rendered the first-use example and `formats.txt`'s
96 kHz entry as their `expected.wav` files have them, and the Intel tool
under Rosetta rendered the first-use example the same.

The other platforms' files, as the candidate's `SHA256SUMS` lists them
(printed by the publish dry run on this pull request, run 50417312234):

| File | SHA-256 |
| --- | --- |
| `Convolver-1.4.14-windows-x86_64.zip` | `b43b5a887ea4d1ff8e5022dc318d918514505e045bda56f5cfc1cc765148e373` |
| `Convolver-1.4.14-windows-x86_64-unsigned-setup.exe` | `d69117b69271673c3cb7cb4d247dd6b3adeb50c5f1b9802c71a11949ea06d9df` |
| `Convolver-1.4.14-windows-x86.zip` | `1a7fc7dc9c8f58b0756981c70f1cd9e8fc45e4726a23d7902e49ff07e76e42d7` |
| `Convolver-1.4.14-windows-x86-unsigned-setup.exe` | `64c1c6f3e90293d4bd9ec7dd52a6000eff04801e6ef8926bf0aa1e3428bc1188` |
| `Convolver-1.4.14-linux-x86_64.zip` | `ee69509423e4da1b1c8af4e89f9f55dcc06d4634052e0b1015d26fc022e0d7b4` |
| `Convolver-source.tar.gz` | `8a255ae98715ada690f4c88bb95c929700340078cf8033dd9b6f1c5025252df6` |

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for 1.2.7, 1.2.19 and 1.3.22. The tag's release run resolved the same
versions as 1.3.22's, each its newest formal release: VST 3 SDK 3.8.1
(`v3.8.1_build_84`, commit `3cdf9ca5`), libsndfile 1.2.2, PFFFT 1.3.2,
lv2 1.18.10, AudioUnitSDK 1.4.0 and NSIS 3.13; FFTW 3.3.11 is in the
corresponding source only. No shipped dependency was added: zita-convolver
(GPL-3.0-or-later) links only an optional Linux benchmark that is never
built by CI, installed or packaged (PERF-79). The licence files the review
asked for are checked in every package by `verify_artifact.py` on every
candidate.

## Installation, upgrade, uninstall and download

The publish workflow's dry run on the evidence pull request, on the
candidate of run 50408591307, runs every platform's files on machines that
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
  installations in the tag's `check-signed` jobs, each plug-in alone, with
  and without earlier shared examples (REL-46), and jrp's Apple silicon
  installer upgraded the published 1.3.32 (installed for him only by its
  own installer) above, with no unexpected warning. Each Mac ZIP holds its
  installer's files byte for byte. The tag's Windows candidate jobs ran the
  NSIS upgrade and locked-file recovery checks (REL-31) on installers built
  in the same job; the Windows and Linux files otherwise have no upgrade
  evidence, as for 1.0.0 (jrp, 6 December 2026).
- **Download.** Besides the checksums, jrp's smoke test had Gatekeeper
  accept both Mac installers marked as Safari downloads.

## Automated checks on the tag

Every run passed at its first attempt on `v1.4.14` (commit `d4ea55e8`),
18 December 2026:

- [Plug-in distribution candidates, run 50408591307](https://github.com/jrp2014/convolver/actions/runs/50408591307):
  the corresponding source, every platform's packages built from it,
  Developer ID signing and notarization of both Macs, the signed packages
  checked again, including the installer's upgrade over an older
  installation, the Windows packages on two Windows images, and the
  loading-responsiveness qualification (REL-44, REL-45): all 24 cold and
  warm VST3 and Audio Unit cases qualified, 6 only after a first attempt
  that did not (VST3 "window file" with the 1 s filter, cold 129.8 ms and
  warm 149.2 ms; the Audio Unit's "load property" with the 1 s filter,
  cold 278.1 ms and warm 169.2 ms; the Audio Unit's warm RestoreState with
  the 10 s filter, 115.8 ms, all over the 100 ms hold limit; and its warm
  RestoreState with the 1 s filter, not judged for a late callback when
  the thread woke late), which [PERF-75](../../../TODO.md) follows.
- [Native and historical tests, run 50408594373](https://github.com/jrp2014/convolver/actions/runs/50408594373),
  [VST3, run 50408598020](https://github.com/jrp2014/convolver/actions/runs/50408598020)
  and [LV2, run 50408601432](https://github.com/jrp2014/convolver/actions/runs/50408601432),
  with their sanitizer jobs;
  [Audio Unit, run 50408604157](https://github.com/jrp2014/convolver/actions/runs/50408604157),
  [fuzz, run 50408607414](https://github.com/jrp2014/convolver/actions/runs/50408607414),
  [lint, run 50408610566](https://github.com/jrp2014/convolver/actions/runs/50408610566)
  and [workloads, run 50408613563](https://github.com/jrp2014/convolver/actions/runs/50408613563).
