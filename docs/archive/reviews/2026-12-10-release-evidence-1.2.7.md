<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Release evidence for 1.2.7, 10 December 2026

What [`packaging/evidence/1.2.7.json`](../../../packaging/evidence/1.2.7.json)
links to: jrp's host smoke test, the dependency recheck and the automated
checks on the tag.

## Host smoke test

> **Dated record.** jrp's run of the guided smoke test,
> [`scripts/mac_smoke.sh`](../../../scripts/mac_smoke.sh) (HOST-15), on the
> signed 1.2.7 Mac candidates from the tag's release run
> ([run 48311344344](https://github.com/jrp2014/convolver/actions/runs/48311344344),
> commit `92ec0e69`), on an Apple M5 Max running macOS 27.2.1 (26B131),
> reported at 20:38 UTC. It is the [production
> gate](../../develop/releasing.md#production-gates)'s host test: each
> format on each architecture, on the files an installer installed, which
> count for the ZIP whose files the installer installs byte for byte. The
> logs stay with his release evidence. Audio results come from renders,
> exports and meters through the Mac's built-in microphone and speakers;
> nobody listened.

### Files

| File | SHA-256 |
| --- | --- |
| `Convolver-1.2.7-macos-arm64.pkg` | `759a62114eb91a185fae33fb062f2862bfab57f80be1b21a89a05b348a77df14` |
| `Convolver-1.2.7-macos-x86_64.pkg` | `02ed1841319254ac776b8f5b05016b6ce308f3ec980b64e8df2471ec608cf2a9` |
| `Convolver-1.2.7-macos-arm64.zip` | `2e037b1ffe8b43ed1fc0ecb61d9e2d82177b03270541a62a56db0c0a20584888` |
| `Convolver-1.2.7-macos-x86_64.zip` | `1d6f49af217f11650483312587246ca056b77c58fae52f09636b67512191e1a3` |

Every file matched its candidate receipt, both installers' signatures and
stapled notarization tickets held, and Gatekeeper accepted both installers
marked as Safari downloads. `VERSION.txt` reads "Release.". The command-line
tool rendered the first-use example and `formats.txt`'s 96 kHz entry as
their `expected.wav` files have them, and the Intel tool under Rosetta
rendered the first-use example the same. Of 39 automatic checks, 38 passed;
the one that failed is the script's own fault, below.

### Installation and upgrade

The published 1.0.0 Apple silicon installer, run by the script, installed
1.0.0, and a REAPER project saved with it (the stereo echo at −3 dB) was
kept. The 1.2.7 Apple silicon installer then upgraded VST3, Audio Unit and
tools with no security warning, and `auval` passed. Its Existing Convolver
installations notice named all three installed items as 0.23.2, though
both bundles read 1.0.0 just before, and the published 1.0.0 installer's
title, choices and packages all say 1.0.0 (read from the release asset); the
cause is not known
([REL-43](../../../TODO.md#user-experience-and-distribution)).

### Host results

- **REAPER 7.86, VST3, Apple silicon, 48 kHz stereo.** `reaper_check.py`
  passed 8 of 8 three times, the first while `auval` ran in another
  process, the load under which 1.0.0's first run rendered a reopened
  project silent ([ROBUST-16](../../../TODO.md#compatibility-and-robustness));
  every render within −135.52 dB of `expected.wav`. The project saved with
  1.0.0 reopened at −3 dB with its echo; Auto (Estimated) set +0.8 dB, and
  Bypass in the window left the dry click alone.
- **REAPER 7.86, VST3, a list that follows the format (EDGE-1).** A list of
  the echo at 48 kHz and the repeat at 96 kHz played each at its rate,
  switching with the window closed, also after reopening the project with
  the list's folder moved away. The installed `formats.txt` played its
  stereo entries at 48 and 96 kHz, and its crossover entry on a six-channel
  track carried all six outputs, the tweeters (outputs 3 and 6) 19.1 dB
  below outputs 2 and 5. With no entry for 44.1 kHz the window showed
  Mismatch and the track was silent; back at 48 kHz the list played again
  without being chosen again. A 44.1 kHz file chosen while the list played
  was refused and the list kept playing. The window named each entry
  `filter.cfg`, without its folder
  ([PLUG-91](../../../TODO.md#plug-ins-vst3-lv2-and-au)).
- **GarageBand 10.4.15, Audio Unit, Apple silicon, 44.1 kHz stereo.** A
  fresh window read 1.2.7 and "No filter loaded". The 44.1 kHz stereo echo
  chosen in the window from the script's folder in Downloads was refused
  ("filter.cfg: cannot read this file"); a byte-identical copy of its
  folder in `/private/tmp` loaded, and both exported channels held repeats
  at 0.3, 0.6 and 0.9 s, each half the one before, and none with the
  header's bypass. The cause of the refusal is not known
  ([AU-22](../../../TODO.md#plug-ins-vst3-lv2-and-au)); the release notes
  and guides now say so.
- **REAPER 7.86 under Rosetta, VST3, Intel package, 48 kHz stereo.** After
  the Intel installer, both bundles were x86_64 only and their signatures
  held; `reaper_check.py` passed 8 of 8.
- **REAPER 7.86 under Rosetta, Audio Unit, Intel package, 48 kHz stereo.**
  macOS reported REAPER's process as "X86-64 (translated)". The window read
  1.2.7 and, with the 48 kHz stereo echo chosen, Active, 48000 Hz, 2 in,
  2 out; the meter held the three repeats 0.3 s apart, gone with the
  effect switched off. `auval` passed the Intel Audio Unit under Rosetta.

The Apple silicon 1.2.7 was reinstalled afterwards with its installer; both
bundles were arm64 again. Nobody saw Audio fault in a window. The check
that the session's Convolver log holds no Audio fault failed on 39 lines,
every one from `auval`, which makes calls on purpose that the Audio Unit
refuses and logs; none came from REAPER. The script now leaves `auval`'s
lines out.

## Dependency recheck

Against jrp's signed-off [licence review of 0.22.87](2026-12-05-licence-review.md),
as for 1.0.0. The tag's release run resolved the same versions, each its
newest formal release: VST 3 SDK 3.8.1 (`v3.8.1_build_84`, commit
`3cdf9ca5`), libsndfile 1.2.2, PFFFT 1.3.2, lv2 1.18.10, AudioUnitSDK 1.4.0
and NSIS 3.13; FFTW 3.3.11 is in the corresponding source only. No
dependency was added, and the licence files the review asked for are
checked in every package by `verify_artifact.py` on every candidate.

## Installation, upgrade, uninstall and download

The publish workflow's dry run on the evidence pull request, on the
candidate of run 48311344344, runs every platform's files on machines that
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
  installer upgraded the published 1.0.0 above; each Mac ZIP holds its
  installer's files byte for byte. The Windows and Linux files have no
  upgrade evidence, as for 1.0.0 (jrp, 6 December 2026).
- **Download.** Besides the checksums, jrp's smoke test had Gatekeeper
  accept both Mac installers marked as Safari downloads.

## Automated checks on the tag

All passed on `v1.2.7` (commit `92ec0e69`), 9 December 2026:

- [Plug-in distribution candidates, run 48311344344](https://github.com/jrp2014/convolver/actions/runs/48311344344):
  the corresponding source, every platform's packages built from it,
  Developer ID signing and notarization of both Macs (the Intel job's
  first upload to Apple's notary service failed without a submission and
  passed on its one re-run), the signed packages checked again, including
  the installer's upgrade over an older installation, and the Windows
  packages on two Windows images.
- [Native and historical tests, run 48311348652](https://github.com/jrp2014/convolver/actions/runs/48311348652),
  [VST3, run 48311353118](https://github.com/jrp2014/convolver/actions/runs/48311353118)
  and [LV2, run 48311357457](https://github.com/jrp2014/convolver/actions/runs/48311357457),
  with their sanitizer jobs;
  [Audio Unit, run 48311362517](https://github.com/jrp2014/convolver/actions/runs/48311362517),
  [fuzz, run 48311367317](https://github.com/jrp2014/convolver/actions/runs/48311367317),
  [lint, run 48311371728](https://github.com/jrp2014/convolver/actions/runs/48311371728)
  and [workloads, run 48311376749](https://github.com/jrp2014/convolver/actions/runs/48311376749).
