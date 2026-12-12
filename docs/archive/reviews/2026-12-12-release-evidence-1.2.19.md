<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.2.19, 12 December 2026

What [`packaging/evidence/1.2.19.json`](../../../packaging/evidence/1.2.19.json)
links to: jrp's host smoke test, the dependency recheck and the automated
checks on the tag.

## Host smoke test

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15), on the
> signed 1.2.19 Mac candidates from the tag's release run
> ([run 48904819100](https://github.com/jrp2014/convolver/actions/runs/48904819100),
> commit `a7888466`), on an Apple M5 Max running macOS 27.2.1 (26B131), on
> 12 December 2026. It is the [production
> gate](../../develop/releasing.md#production-gates)'s host test: each
> format on each architecture, on the files an installer installed, which
> count for the ZIP whose files the installer installs byte for byte. The
> logs stay with his release evidence. Audio results come from renders,
> meters and captures of the Mac's output; nobody listened.

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.2.19-macos-arm64.pkg` | `aec1068542b2e36944e5502f68064a1d444db8b2ec669f0f018da99a12a94a42` |
| `Convolver-1.2.19-macos-x86_64.pkg` | `0179295e5bedbb30c3c33e9a9ca488d11dc62ae9336263bb7c0d753340b7c1ef` |
| `Convolver-1.2.19-macos-arm64.zip` | `3820fab231d7660c0b403c285f7f20d5dfdd5ea83e189a67fedf956982ed68dc` |
| `Convolver-1.2.19-macos-x86_64.zip` | `a0ae90a6accf201125c97e70cfa0fa8816303befa54ac02dba347140c649615e` |

Every file matched its candidate receipt, both installers' signatures and
stapled notarization tickets held, and Gatekeeper accepted both installers
marked as Safari downloads. `VERSION.txt` reads "Release.". The command-line
tool rendered the first-use example and `formats.txt`'s 96 kHz entry as
their `expected.wav` files have them, and the Intel tool under Rosetta
rendered the first-use example the same. All 39 automatic checks passed.

### Installation and upgrade

The published 1.2.7 Apple silicon installer, run by the script, installed
1.2.7, and a REAPER project saved with it (the stereo echo at −3 dB) was
kept for [COMPAT-1](../../../tests/upgrade/README.md). The 1.2.19 Apple
silicon installer then upgraded VST3, Audio Unit and tools, each marked
Upgrade, with no warning that jrp saw; both installed binaries matched the ZIP byte for
byte, and `auval` passed.

### Host results

- **REAPER 7.86, VST3, Apple silicon, 48 kHz stereo.** `reaper_check.py`
  passed 8 of 8 three times, the first while `auval` ran in another
  process; every render within −135.52 dB of `expected.wav`. The project
  saved with 1.2.7 reopened at −3 dB with its echo, the meter's peaks
  halving 0.3 s apart as before the upgrade. Auto (Estimated) set +0.8 dB
  and the peaks rose with it, bypass left the dry click alone, and
  switching it off again brought the echo back. On a quick second change of the gain mode, the
  first read of the window through accessibility still gave the old value
  before it refreshed.
- **REAPER 7.86, VST3, a list that follows the format (EDGE-1).** A list of
  the echo at 48 kHz and the repeat at 96 kHz played each at its rate,
  switching with the window closed, also after reopening the project with
  the list's folder moved away, with no message about the missing files.
  The installed `formats.txt` played its stereo entries at 48 and 96 kHz,
  and its crossover entry on a six-channel track carried all six outputs,
  the tweeters (outputs 3 and 6) 19.12 dB below outputs 2 and 5. The
  window named the entries by their folders (`echo-48000-stereo/filter.cfg`,
  `crossover/filter.cfg`; [PLUG-91](../../../TODO.md#done)).
- **REAPER 7.86, VST3: a rate the list has no entry for, and a file that
  does not fit.** With no entry for 44.1 kHz the window showed Mismatch,
  named both entries and their rates and suggested 48000 Hz, and the track
  was silent; back at 48 kHz the list played again without being chosen
  again. A 44.1 kHz file chosen while the list played was refused and the
  list kept playing, the window saying "filter.cfg cannot be used with this
  host: its sample rate is 44100 Hz, not 48000 Hz" and to choose a filter
  made for 48000 Hz. A capture of the Mac's output also held a brief extra
  sound as the file was refused, consistent with the window's alert beep. The script's prompt quoted older
  wording; it now quotes this.
- **GarageBand 10.4.15, Audio Unit, Apple silicon, 44.1 kHz stereo.** A
  fresh window read 1.2.19 and "No filter loaded". With the 44.1 kHz stereo
  echo from the installed examples the window read Active, 44100 Hz, and a
  capture of the output held each click's three repeats 0.3 s apart, each
  half the one before, and none with the header's bypass. GarageBand first
  showed an audio-device alert with no text and refused a WAV dragged onto
  the track; after a restart, jrp imported the same PCM with Open Movie.
- **GarageBand: a filter chosen from Downloads
  ([AU-22](../../../TODO.md#plug-ins-vst3-lv2-and-au)).** The same echo,
  copied into a new folder in Downloads and chosen in the window, was
  refused; the badge stayed Active and the echo played on. The red box read
  "filter.cfg: cannot read this file. The filter “filter.cfg” keeps
  playing." and suggested a copy in `Music/Convolver`; Technical details,
  under Failed load details, said: "The host runs plug-ins in Apple's Audio
  Unit hosting process, which macOS never lets read the Downloads folder,
  even for a file chosen in the window (Operation not permitted)." The
  script's prompt now sends the tester to Technical details for that
  sentence.
- **REAPER 7.86 under Rosetta, VST3, Intel package, 48 kHz stereo.** After
  the Intel installer, both bundles were x86_64 only and their signatures
  held; `reaper_check.py` passed 8 of 8, within −135.52 dB.
- **REAPER 7.86 under Rosetta, Audio Unit, Intel package, 48 kHz stereo.**
  macOS reported REAPER's process as "X86-64 (translated)". The window read
  1.2.19 and, with the 48 kHz stereo echo chosen, Active, 48000 Hz, 2 in,
  2 out; the meter held the three repeats 0.3 s apart, gone with the
  effect switched off. `auval` passed the Intel Audio Unit under Rosetta.

The Apple silicon 1.2.19 was reinstalled afterwards with its installer;
the VST3 was arm64 again. Nobody saw Audio fault in a window, and the
session's Convolver log holds none from a host (`auval`'s deliberate
refusals left out).

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for 1.2.7. The tag's release run resolved the same versions as 1.2.7's,
each its newest formal release: VST 3 SDK 3.8.1 (`v3.8.1_build_84`, commit
`3cdf9ca5`), libsndfile 1.2.2, PFFFT 1.3.2, lv2 1.18.10, AudioUnitSDK 1.4.0
and NSIS 3.13; FFTW 3.3.11 is in the corresponding source only. No
dependency was added, and the licence files the review asked for are
checked in every package by `verify_artifact.py` on every candidate.

## Installation, upgrade, uninstall and download

The publish workflow's dry run on the evidence pull request, on the
candidate of run 48904819100, runs every platform's files on machines that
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
  installer upgraded the published 1.2.7 above; each Mac ZIP holds its
  installer's files byte for byte. The Windows and Linux files have no
  upgrade evidence, as for 1.0.0 (jrp, 6 December 2026).
- **Download.** Besides the checksums, jrp's smoke test had Gatekeeper
  accept both Mac installers marked as Safari downloads.

## Automated checks on the tag

All passed at the first attempt on `v1.2.19` (commit `a7888466`),
12 December 2026:

- [Plug-in distribution candidates, run 48904819100](https://github.com/jrp2014/convolver/actions/runs/48904819100):
  the corresponding source, every platform's packages built from it,
  Developer ID signing and notarization of both Macs, the signed packages
  checked again, including the installer's upgrade over an older
  installation, and the Windows packages on two Windows images.
- [Native and historical tests, run 48904821788](https://github.com/jrp2014/convolver/actions/runs/48904821788),
  [VST3, run 48904824190](https://github.com/jrp2014/convolver/actions/runs/48904824190)
  and [LV2, run 48904827274](https://github.com/jrp2014/convolver/actions/runs/48904827274),
  with their sanitizer jobs;
  [Audio Unit, run 48904829717](https://github.com/jrp2014/convolver/actions/runs/48904829717),
  [fuzz, run 48904832556](https://github.com/jrp2014/convolver/actions/runs/48904832556),
  [lint, run 48904835047](https://github.com/jrp2014/convolver/actions/runs/48904835047)
  and [workloads, run 48904837596](https://github.com/jrp2014/convolver/actions/runs/48904837596).
