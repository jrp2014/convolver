<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Mac session on the open TODO items, 11 December 2026

> **Dated record.** Part 1 of jrp's guided session for the TODO items that
> need his Mac, run on an Apple M5 Max under macOS 27.2.1 (26B131) with
> REAPER 7.86, GarageBand 10.4.15 and Audacity 4.0.2, reported at 21:36 UTC.
> It used the published 1.2.7 Apple silicon installer and ZIP (SHA-256
> `759a6211…` and `2e037b1f…`, as the
> [release evidence](2026-12-10-release-evidence-1.2.7.md#files) records
> them), and for AU-22 the Audio Unit from the newest candidate built on
> `main` (run 48835762324, commit `a13384a6`, 1.2.12, unsigned, installed
> for the user over the signed 1.2.7 and taken out afterwards). Audio results
> come from renders, captures and meters; nobody listened. The session log,
> the Convolver and system logs and the four REAPER reports stay with jrp's
> evidence.

## REL-43: the installer's notice

The 1.2.7 installer, opened again in a new Installer process and quit
without installing, listed the VST3, the Audio Unit and the tools as
1.2.7. That matches both bundles and the tools' receipt
(`pkgutil --pkg-info io.github.jrp2014.convolver.pkg.tools`: 1.2.7).
The 0.23.2 shown on 10 December
([record](2026-12-10-release-evidence-1.2.7.md#installation-and-upgrade))
did not happen again, so it was a one-off stale read, not the notice's
script. jrp closed REL-43 on this run.

## ROBUST-16: REAPER from one command under load

`reaper_check.py` ran four times with the installed 1.2.7 VST3, each time
while `auval` validated the Audio Unit over and over in other processes
(16 to 38 `auval` processes appear in each run's log lines). This is the
load under which 1.0.0's first run rendered a reopened project silent.
Every run passed 8 of 8. Both renders of each run were within −135.52 dB of
`expected.wav`. Status read Filter loaded on reopening. The master's peak
meter read 0.527 to 0.534 while playing, before and after reopening, with
the device at 48 kHz and 512 frames. With the 1.2.7 smoke test's three
runs, the first of them under that load, seven runs have passed since
1.2.7, five of them under that load, and none has been silent. jrp closed
ROBUST-16 on this run.

The `auval` processes logged Audio fault for its deliberate bad-frame-count
render ("Bad Max Frames - Render should fail"), as in earlier sessions. The
smoke test's check leaves `auval`'s lines out.

## AU-22: a filter chosen in Downloads, in GarageBand

`auval` passed the candidate Audio Unit, 1.2.12, and GarageBand's window
named it. Choosing `~/Downloads/convolver-au22/echo-44100-stereo/filter.cfg`
with the window's dialog still failed: "filter.cfg: cannot read this file.
Convolver plays silence." The log named the `.cfg` itself as refused
(request 1, in `AUHostingServiceXPC_arrow`, the process GarageBand runs the
Audio Unit in). No macOS access prompt appeared, and playback was silent.
So the security scope the window now uses does not let that process read
Downloads. The installed `repeat-44100-stereo/filter.cfg` then loaded and
played its double hits. Two drags of the Downloads file from Finder onto
the window produced no load request, so whether a drop reaches the Audio
Unit in GarageBand is not known.

jrp then found the cause the same evening with a temporary instrumented
build of the 1.2.12 candidate. Apple's sandbox profile for the hosting
process, `/System/Library/Sandbox/Profiles/com.apple.audio.AUHostingService.sb`,
holds `(deny file-read* file-write* (subpath (home "/Desktop")) (subpath
(home "/Downloads")))`, and the kernel logged `deny(1) file-read-data`
against the process. In GarageBand, choosing `filter.cfg`, its
`impulse.wav` or a self-contained `.vstpreset` in Downloads failed with
`EPERM`, as did granting the whole folder, though the security-scope call
returned `YES` each time. The same `filter.cfg` in Music loaded. With the
signed 1.2.7 Audio Unit put back, Downloads failed again and the copy in
Music loaded and played all three echoes, 300 ms apart, on both channels.
The process has no App Sandbox entitlement (its entitlements are
`com.apple.security.temporary-exception.audio-unit-host` and private ones),
so the refusal comes from that profile, not from the plug-in's code.
