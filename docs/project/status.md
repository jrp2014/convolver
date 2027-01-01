<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Status

[Documentation index](../README.md) · [TODO](../../TODO.md) · [Decisions](decisions.md) ·
[Releasing](../develop/releasing.md)

For jrp and anyone asking what is ready, what is not, and where the project is
going. [TODO](../../TODO.md) is the backlog and owns the order of work; the
linked guides own the behaviour.

**In short:** [1.6.19](https://github.com/jrp2014/convolver/releases/tag/v1.6.19)
is the latest release, published on 29 December 2026, after
[1.5.0](https://github.com/jrp2014/convolver/releases/tag/v1.5.0) (27 December),
[1.4.99](https://github.com/jrp2014/convolver/releases/tag/v1.4.99) (26 December),
[1.4.71](https://github.com/jrp2014/convolver/releases/tag/v1.4.71) (24 December),
[1.4.53](https://github.com/jrp2014/convolver/releases/tag/v1.4.53) (21 December),
[1.4.31](https://github.com/jrp2014/convolver/releases/tag/v1.4.31) (20 December),
[1.4.14](https://github.com/jrp2014/convolver/releases/tag/v1.4.14) (19 December),
[1.3.22](https://github.com/jrp2014/convolver/releases/tag/v1.3.22) (13 December),
[1.2.19](https://github.com/jrp2014/convolver/releases/tag/v1.2.19) (12 December) and
[1.2.7](https://github.com/jrp2014/convolver/releases/tag/v1.2.7) (10 December), the first
full release after 1.0.0. Like them it is treated as a beta, gated by CI,
signing, clean installations and a Mac smoke test on its files (jrp,
5 December 2026). Two previews came between them without that smoke test:
[1.3.32](https://github.com/jrp2014/convolver/releases/tag/v1.3.32)
(17 December 2026), before 1.4.14, and
[1.4.82](https://github.com/jrp2014/convolver/releases/tag/v1.4.82)
(26 December 2026), before 1.4.99. Some candidates stayed unpublished:
v1.4.12; v1.4.30, whose VST3 tag run failed (VST3-42); v1.4.68 to v1.4.70,
as jrp's walkthrough of the 1.4.68 candidate found
the Audio Unit window collapsed in GarageBand (AU-26), the Windows status
word cut off (VST3-52) and a Windows upgrade that could stop half-way
(REL-54), each fixed before v1.4.71; v1.4.80,
so that Escape in the Mac's Gain and Mix boxes could be fixed first
(PLUG-115, [record](../archive/reviews/2026-12-24-release-evidence-1.4.80.md));
and v1.6.15, so that two faults in the sound of the new comparison could be
fixed first (VST3-56, ROBUST-68).
1.6.19's Mac packages are
signed and notarized; its Windows packages, a 32-bit one for 32-bit hosts
among them, are unsigned and checked automatically. Installed on Apple
silicon ([record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test)),
a script worked it in REAPER 7.86. Natively, the echo, Gain, Auto (Estimated)
and a project saved in 1.5.0 matched the command-line tool, Bypass gave the
clip itself, and two filters played the same after saving and reopening; the
Intel VST3 and Audio Unit played the echo under Rosetta. A short check in the window then played a list, compared two filters
and ran a blind test in REAPER, and played the echo with and without bypass
in GarageBand 10.4.15. Its x86-64 Linux package passed scripted steps in
REAPER and Ardour with both window programs
([record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#the-linux-package-in-reaper-and-ardour)).
Stepping through a folder, a left and a right file, a folder of sample rates,
Before and Now, **Save Aligned Copy…** and Speakers beside Response have been
tried only by automated tests.

1.5.0 was tried more fully by hand, and much of that was not repeated on
1.6.19. Its Windows x64 installer
passed jrp's checks by hand in REAPER with Narrator, in Audacity and with
Convolver Doctor, but for one announcement Narrator drops after a menu (VST3-53)
and scroll bars REAPER puts around a small window
([guide](../use/plugin-hosts.md#reaper))
([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#windows-by-hand)).
1.5.0's x86-64 Linux package passed scripted steps in REAPER and Ardour with both
window programs on a virtual display; with no display both scanned it, and
REAPER rendered. Its source, built for 64-bit Arm, passed on jrp's Ubuntu
desktop ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#the-linux-window-by-architecture)).
Installed from the
signed 1.5.0 installers on Apple silicon
([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)),
the VST3 in REAPER 7.86 rendered, saved and reopened the stereo example as
its `expected.wav` has it three times, and once with the Intel package under
Rosetta; the installer upgraded the published 1.4.99, whose project reopened
with its echo and Gain; choosing Manual kept Auto's level and Undo went back
to the earlier Gain (PLUG-119); in REAPER and GarageBand Solo and a trim did
what they say, and in REAPER a delay, the trim and **Never play unfiltered
sound** came back with the project (EDGE-20); a configuration list played the
entry for each rate with the window closed, also after reopening without its
files, and the shipped `formats.txt` its entries at both rates and its
crossover on a six-channel track (EDGE-1); and a project holding the
30-second Reservoir example saved in 0.08 s and reopened in about 2 s from a
cold start. The Audio Unit, installed
for the user
only, played the echo's three repeats, and none when bypassed, in
GarageBand 10.4.15 at 44.1 kHz, refused a copy chosen in Downloads with its
cause and the advice to copy it into Music while the echo played on
(AU-22), and saved and reopened Reservoir in about 1 and 2.4 s, the second
from a cold start; from the
Intel package in REAPER under Rosetta its meter showed the repeats, and
none with the host's bypass. These
were measured mostly from meters, renders and the Mac's output, not judged
by ear. A packaged LV2
run on a desktop, NVDA on Windows and VoiceOver on macOS, and the
[independent walkthrough](#next-milestone-an-independent-user-runs-a-preview)
are still open. The [checks table](#checks-left-before-publication) gives
the build and result of each host check and the retests due on the next
release. This page's release, feature table and checks were brought up to
date with 1.6.19 (`1b5309a3`) on 29 December 2026; the rest of it was last
brought up to date with `main` at `2f71e366` (1.2.8) on 10 December 2026.

The **oracle** named below is a direct double-precision convolution computed
independently of the engine, the project's reference for correct output
([testing](../develop/testing.md)). This page gives each feature's level and
each check's status in a sentence and links the TODO item that holds the
open work ([recording progress](../develop/workflow.md#recording-progress-in-todo)).
Update it when a level, a check or the scope changes, and keep the date and
commit above current.

Contents: [evidence levels](#evidence-levels) ·
[what users can run now](#what-users-can-run-now) ·
[after 1.0](#next-milestone-an-independent-user-runs-a-preview) ·
[checks left](#checks-left-before-publication) ·
[performance](#performance-what-is-measured) ·
[compatibility guarantees](#compatibility-guarantees) ·
[what the tests do not establish](#what-the-tests-do-not-establish) ·
[direction](#direction)

## Evidence levels

Each feature is judged on four separate levels. A higher level does not follow
from a lower one.

| Level | Means | Evidence to cite |
| --- | --- | --- |
| **Implemented** | The code is on `main` | The guide that describes it |
| **Automatically tested** | A CTest test or CI workflow checks it, against an independent reference where one exists | The test name and workflow; a particular run for a particular commit |
| **Tested in a named host** | A person ran it in a named program (host name and version, OS, package SHA-256) and recorded the result | The record under HOST-1 or the format's host-matrix item |
| **Published** | It is in an asset of a GitHub pre-release or release that jrp published | The release page and its SHA-256 sums |

A user journey adds a fifth: **demonstrated**, when someone unfamiliar with
the repository completed it from the exact package files using the
documentation alone. None is demonstrated yet.

## What users can run now

For results by host version, format and platform, see
[host compatibility](host-compatibility.md), including failures, workarounds
and the limits of automated tests.

The last column gives availability in published releases. Each host result
names the build used where it matters, and the newest is given; earlier
packages' results are
[archived](../archive/releases/2026-12-08-earlier-host-results.md).

| Feature | Implemented | Automatically tested | Named host | Published |
| --- | --- | --- | --- | --- |
| Command-line renderer `convolver` ([reference](../use/command-line.md)) | Yes | Yes: "Native and historical tests" on Linux (Clang, GCC), macOS (FFTW, Accelerate) and Windows (MSVC), against the oracle | Not applicable | Yes |
| Configuration inspection and validation ([compatibility](../use/other-programs.md)) | Yes | Yes: parser tests, a corpus of configurations and replay of fuzzing inputs | Other `.cfg` readers not checked (CFG-1) | Yes |
| Preset tool `convolver-preset` ([guide](../use/presets.md)) | Yes | Yes: `native.presets`, `plugins.presets`, `vst3.preset_format` | Not applicable | Yes |
| Equalizer APO export ([guide](../use/equalizer-apo.md)) | Yes | Yes: against a model of Equalizer APO 1.4.2, and in its own `Benchmark.exe` on Windows CI | Not yet on a real Windows device (HOST-4) | Yes |
| Non-uniform engine, Latency 0 by default (PERF-2, [measurements](../develop/fft-measurements.md#the-non-uniform-engine)) | Yes | Yes: the engine oracle tests (worst error 3.1e-7 to 4.1e-7 of the peak with each FFT library the plug-ins use, on Linux and Apple silicon: [Linux](../develop/fft-measurements.md#pffft-ooura-and-fftw-on-linux), [Mac](../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)) and `native.engine_stress` | REAPER played a 30-second filter at Latency 0 on the 0.18.10 source build. Listening and the remaining steps are open ([check 9](#checks-left-before-publication)). | Since 0.13.2 |
| Idle once silent input has outlasted the tail (EDGE-11, [measurements](../develop/fft-measurements.md#idle-after-the-tail)) | Yes | Yes: `native.engine` (`idle_after_tail`) checks the output is bit-identical to processing the silence; its saving measured on Linux and on jrp's Apple M5 Max, not yet on Windows | Not yet | Since 0.14.0 |
| VST3 plug-in ([guide](../use/plugins.md)) | Yes: 1–16 in, 1–16 out; Gain, Mix, Latency, Gain mode; a window on macOS (VST3-11) and Windows (VST3-12), and on Linux a smaller one with the filter, any problem, up to eight filters to compare (EDGE-4), the settings and, in words, what is set for each speaker (EDGE-20), from the computer's own Qt 6 or GTK 4 (VST3-13), with Processing time figures (EDGE-23), arranged as a status line and Speakers and Details views since 1.4.31 (PLUG-102) | Yes: SDK validator, pluginval at strictness 10, `vst3.harness` (against the oracle and the CLI) and `vst3.adapter` on all three systems, under sanitizers on Linux, and a 32-bit Windows build with the SDK validator but not pluginval (CI-71); `vst3.editor` on macOS, Windows and Linux, and `window.*` on Linux; a headless Ardour 9 session plays the stereo example at Latency 0 and 1024, and the mono example on Strict-I/O and Flexible-I/O tracks (1 in, 1 out on both since Ardour 9.11), reopened and exported against the oracle, on Linux (HOST-9, HOST-10); headless Carla 2.5.10 loads, saves and reopens the stereo and mono examples against the oracle overnight (HOST-23); Pedalboard plays growing calls and a rate change against the oracle on Linux (`vst3.pedalboard`, HOST-24) | In jrp's host tests of 1.4.14 on 19 December 2026, in Parallels virtual machines on Apple silicon (Windows 11 on Arm running the x64 plug-in under emulation, and a source build on Ubuntu 26.04 ARM64), Pedalboard 0.9.26 on both passed 35 of 36 checks, foobar2000 2.26.4 played the 44.1 kHz filter at 48 and 96 kHz, and Qtractor 1.5.11 crashed on inserting the VST3 plug-in; with HOST-24's branch build the same day, Pedalboard passed 36 of 36 on both, foobar2000 played the echo at 44.1, 48 and 96 kHz, and Qtractor inserted it, reopened both sessions and played the filter ([host notes](../use/plugin-hosts.md#foobar2000); the retries are listed in [PR #724](https://github.com/jrp2014/convolver/pull/724)). In REAPER 7.86 on Apple silicon, a script worked the signed 1.6.19: natively, the echo, Gain, Auto (Estimated) and a project saved in the published 1.5.0 matched the command-line tool, Bypass gave the clip itself, and two filters played the same after saving and reopening; under Rosetta it played the echo, and rendered, saved and reopened the first-use example; in its window a list played at 48 kHz, two filters switched with no gap and a blind test kept the names hidden until Reveal ([record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test)). On Linux, the published 1.6.19 x86-64 package passed scripted steps in REAPER 7.86 and Ardour 8.4.0 with both window programs, choosing Manual during a comparison (VST3-56) among them in REAPER ([record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#the-linux-package-in-reaper-and-ardour)). Before it, in REAPER 7.86 on Apple silicon, the signed 1.5.0, installed from its installers, rendered, saved and reopened the stereo example as its `expected.wav` has it, three times natively and once under Rosetta; after upgrading the published 1.4.99 it reopened a project saved with it with its echo and Gain, kept the level when Manual took over from Auto and took it back with Undo (PLUG-119), played a configuration list's entry for each rate with the window closed, also after reopening without its files, and `formats.txt`'s entries at both rates and its crossover on a six-channel track, and brought back a trim, a delay and **Never play unfiltered sound** with the project (EDGE-20) ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)). In REAPER 7.86 x64 on Windows 11 on Arm at 200% scaling, setup upgraded 1.4.99, and the window's keys, Undo, a refused file, Solo, a trim, a delay and silent Bypass passed; Narrator read the settings, the plot and each refusal but not "Data copied" after Copy Data (VST3-53), and Audacity 3.7.9 x64 showed the whole window and played the echo ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#windows-by-hand)). On Linux, the published x86-64 package passed scripted steps in REAPER 7.86 and Ardour 8.4.0 with the Qt 6 and GTK 4 window programs on a virtual display; with no display both hosts scanned it, and REAPER rendered; 1.5.0's source passed on an Ubuntu 26.04 Arm64 desktop in REAPER 7.86 and Ardour 9.0.0 with Orca ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#the-linux-window-by-architecture)). Earlier packages' results are [archived](../archive/releases/2026-12-08-earlier-host-results.md#vst3-in-a-named-host). In Audacity 4.0.2, on the 0.18.10 source build, a single filter chosen before playback worked, but a list chosen then produced silent exports. See [checks 2 and 10](#checks-left-before-publication) for the refusal, fixes and retests. | macOS since 0.12.12; Windows and Linux since 0.13.2; the Windows window since 0.13.12; a 32-bit Windows package since 0.22.41 (REL-28); the Linux window since 1.5.0 (VST3-13) |
| LV2 plug-in ([guide](../use/plugins.md)) | Yes: layouts (LV2-1), filter files through the worker (LV2-2), settings as control ports (LV2-7), port groups and 15 layouts up to 16→16, Ambisonic orders 1 to 3 among them (LV2-16) | Yes: `lv2.harness`, `lv2.adapter`, `lv2lint` and pluginval on Linux; a headless Ardour 9 session against the oracle, sessions saved at Latency 256 and 1024 included (HOST-5, HOST-9); every layout in headless Jalv, its newest release and Ubuntu's, and the first-use examples in headless Carla 2.5.10, loaded, saved and reopened, in the overnight and release runs (HOST-23) | In Qtractor 1.5.11 on Ubuntu 26.04 (ARM64), a source build of 1.4.14 played the stereo first-use filter chosen in its properties as `expected.wav` has it, and again after reopening the session without its files (jrp, 19 December 2026). The published 1.2.19 package played the stereo and crossover examples as their `expected.wav` has them in Jalv 1.6.8 on JACK's dummy driver, its status port showing each state; source builds did the same in Jalv's window, with its meters, Carla 2.5.8 without its window and PipeWire 1.6.8 and 1.6.11, on virtual devices in a cloud session. Not yet on a Linux desktop with a sound card ([Linux hosts](host-compatibility.md#linux-hosts)) | Linux since 0.13.12 |
| Audio Unit ([guide](../use/plugins.md)) | Yes: 1–16 in, 1–16 out, state and `.aupreset` loading (AU-1, AU-2), settings (AU-7), the window (AU-6), with Processing time figures (EDGE-23), arranged as in VST3 since 1.4.31 (PLUG-102) | Yes: `au.harness`, `au.adapter` (also under ThreadSanitizer), `au.lifecycle`, `au.editor`, `au.bundle`, `auval -strict`, pluginval and an AVAudioEngine render against the oracle (AU-15), also in GarageBand's order at 44.1 kHz, with Latency chosen while running and after a `ClassInfo` round trip (AU-18), on macOS | In GarageBand 10.4.15, the signed 1.6.19 played the 44.1 kHz echo, and none when bypassed, in captured output, the window showing Loaded; its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta, worked by a script, and passed `auval` there ([record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test)). Before it, the signed 1.5.0, installed for the user only, opened its window whole at 560 × 640 although REAPER had left it full-screen, played the 44.1 kHz echo from the installed examples, and none when bypassed, in the Mac's output, the window showing Loaded, left only the second channel with Solo and lowered the first by 12 dB with a trim (EDGE-20), refused a copy chosen in Downloads with its cause and the advice to copy it into Music while the installed example played on (AU-22), took Return and Escape in the Gain box, and saved and reopened a project holding the Reservoir example; its Intel package played the echo at 48 kHz in REAPER 7.86 under Rosetta and passed `auval` there ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)); the window last stayed responsive with Gain, Mix and Latency matching GarageBand's own controls both ways on the signed 0.22.87 ([record](../archive/reviews/2026-12-05-smoke-0.22.87.md)), and `auval` last passed an unsigned 0.23.0 build on both architectures ([record](../archive/reviews/2026-12-06-smoke-0.23.md)). Earlier packages' results are [archived](../archive/releases/2026-12-08-earlier-host-results.md#the-audio-unit-in-a-named-host). | macOS since 0.12.12 |
| C++ libraries ([CMake package](../develop/library.md)) | Yes | Yes: installed and source-tree consumer tests | Not applicable | Source only |
| FFmpeg pipe ([example](../use/command-line.md#with-ffmpeg)) | Documented | Yes: `native.ffmpeg_pipe` with Ubuntu's FFmpeg (FFMPEG-1) | Not applicable | Not applicable |

## After 1.0: an independent user runs a published package

<a id="next-milestone-an-independent-user-runs-a-preview"></a>

From jrp's [guidance of 22 October 2026](../review-2026-10/release-readiness-guidance-2026-10-22.md):
an independent user installs and uses an exact package, following
only the documentation (REL-3). At the start, open [GitHub Releases](https://github.com/jrp2014/convolver/releases)
and download your platform's package from the most recently published release
with downloads, including pre-releases. Check the file against the SHA-256
in the release notes and record the release tag, filename and SHA-256. Use that package and
its guides for the whole walkthrough.

The walkthrough covers installing, loading the tester's own filter, saving
and reopening, then the REL-2 journeys from the package: the
[stereo example](../use/check-a-stereo-filter.md) and the
[2→6 crossover](../use/check-a-crossover-in-a-host.md) in a host, and
[file rendering](../use/check-files-with-the-command-line.md) with the
command line. The release tests run every packaged command of those guides.
How the first preview was qualified (its gates, journeys and the defects
jrp's reviews found) is [archived](../archive/releases/2026-11-08-first-preview-gates.md).

Other work outside this milestone includes
other `.cfg` readers (CFG-1) and Equalizer APO on a real device (HOST-4).

<a id="what-still-blocks-the-first-preview"></a><a id="user-journeys-for-the-first-preview"></a>

## Checks left before publication

Check 6 runs on the exact candidate before each release is published. The
independent walkthrough (check 7) starts with the newest published package.
Apart from check 6, none of them, the walkthrough included, held back
1.0, which is treated as a beta: they follow after it, and its notes list
them as not verified (jrp, 5 December 2026,
[production gates](../develop/releasing.md#production-gates)).
The follow-up host checks use the published 1.6.19's files; the results on
earlier packages stay below as evidence. When a later fix changes the
behaviour under test, repeat that check on the next published release. Record the build used and the
SHA-256 for a package run.
[Release decisions](decisions.md#releases) ·
[Host test steps](../develop/host-testing.md#smoke-test-in-each-first-host)

| # | Check | Steps | Time | Latest result |
| --- | --- | --- | --- | --- |
| 1 | REAPER, by ear: scan, the identity, echo and repeat presets, a click on bypass, Gain and Mix; where REAPER shows the Status parameter (HOST-1, VST3-11) | [REAPER](../develop/host-testing.md#reaper-vst3) steps 1 to 5 and the listening in 9 | 10 min | On 1.2.19, 13 December 2026 ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-2-reaper-vst3-48-khz-128-frames)), by meters and captures: identity, echo and repeat through REAPER's preset menu and REAPER's bypass behaved as expected, and the window's Choose Filter, Gain, Mix, Latency (REAPER's compensation followed 1024 at once) and Copy Diagnostics worked; ⌘Z in the FX window did not undo a Gain drag, and *Edit › Undo* was not tried. Listening by a person still open. v0.12.8: Status display passed. Listening open |
| 2 | REAPER: a render, save, quit and reopen with the echo playing, a refused preset, the wrong host rate | REAPER steps 6, 7, 12 and 13 | 10 min | With the signed 1.6.19 installers, 29 December 2026 ([record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test)): `reaper_check.py` passed at 48 kHz natively three times and with the Intel VST3 under Rosetta, and a project saved with the published 1.5.0 reopened at −3 dB with its echo; the wrong host rate and a refused file were checked in the project's own host, not in REAPER. With the signed 1.5.0 installers, 27 December 2026 ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)): `reaper_check.py` passed at 48 kHz natively three times and with the Intel VST3 under Rosetta, every render within −135.52 dB of `expected.wav`; after the upgrade, a project saved with the published 1.4.99 reopened at −3 dB with its echo; with the audible list, the wrong host rate (44.1 kHz) showed Mismatch and silence, naming the usable rates first, and recovered at 48 kHz without choosing the list again, and a refused 44.1 kHz file left the list playing; a project holding Reservoir saved and reopened. Also 13 December 2026 on 1.2.19: steps 12 and 13 in that order passed, and a save and reopen within one REAPER process kept Gain, Mix and Latency 1024 ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-2-reaper-vst3-48-khz-128-frames)). The refused preset (step 13) last passed on the signed 0.22.87, 5 December 2026 ([record](../archive/reviews/2026-12-05-smoke-0.22.87.md)); the steps' order, the wrong host rate (step 12) before the refused preset, has not yet been run whole. [Earlier results](../archive/releases/2026-12-08-earlier-host-results.md#check-2-reaper-render-save-and-reopen) |
| 3 | REAPER: the stereo journey and the 2→6 crossover, each following its guide, with **Choose File…** on a six-channel track | REAPER steps 10 and 11 | 25 min | 13 December 2026 on 1.2.19, step 11 in part: the 2→6 crossover read two inputs and drove six outputs, and both bypasses did what the window said; the guides' renders not run ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-2-reaper-vst3-48-khz-128-frames)). Not run since the guides were rewritten (DOC-10) |
| 4 | Audacity, through its preset menu only ([decision](decisions.md#plug-in-behaviour)): packaged presets and one of your own, listening, an export compared with the CLI, save and reopen, a preset at another rate, a mono track, a Latency change, the window's layout (HOST-1, VST3-11) | [Prepare the Mac](../develop/host-testing.md#prepare-the-mac) step 3; [Audacity](../develop/host-testing.md#audacity-vst3) steps 1 to 6, 8, 10 and 11; step 7 only for the window's layout, Gain, Mix and Latency | 30 min | **Passed except listening** on 1.2.19, 13 December 2026 ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-4-audacity-vst3-48-khz)): packaged presets during playback, an own preset, save and reopen, an applied echo with no shift, five exports within −137.11 dB of the CLI, a preset at another rate, a mono track and a Latency change; the Mix note contradicted *Waiting for host* once (DIAG-38; 1.2.19 predates the DIAG-34 fix, which a test of Audacity's order now covers). v0.12.8: failed through **Choose…** (VST3-17), which passed on 0.16.14 in check 10; the rest open |
| 5 | GarageBand: a packaged preset and save and reopen, listening, a click on bypass, the track in time after a Latency change, the recent files and **Reload** in the Choose Filter menu, VoiceOver (AU-4, AU-6) | [GarageBand](../develop/host-testing.md#garageband-audio-unit) steps 4 to 6, 8 and 9 | 20 min | On the signed 1.6.19 installer, 29 December 2026 ([record](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test)): Details showed 1.6.19; the 44.1 kHz echo gave three repeats in captured output, and none when bypassed, the badge reading Loaded; nothing else tried. On the signed 1.5.0 installer, installed for the user only, 27 December 2026 ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)): a fresh window read "No filter loaded", with **Choose File…** and **Try an Example** side by side, and its Details 1.5.0; it opened whole at 560 × 640 although REAPER had left it full-screen, also after GarageBand restarted; with the 44.1 kHz echo from the installed examples, the Mac's output held three fading repeats, and none with the header's bypass, the window's badge reading Loaded; Solo and a −12 dB trim showed in the Mac's output (EDGE-20); a copy chosen in Downloads was refused, with the cause and the advice to copy it into Music, and the echo played on (AU-22); Return and Escape worked in the Gain box, and a value typed there was applied when the window closed; a project holding Reservoir saved in about 1 s and reopened from a cold start in about 2.4 s; listening, Latency, the recent files and VoiceOver not checked. Also 13 December 2026 on 1.2.19 ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-3-garageband-audio-unit-441-khz-stereo)): presets, the plug-in's power button, save and reopen with Gain, Mix and Latency, the recent files and **Reload** worked, by captures; a Latency change while playing put the track 512 frames out of time until playback restarted (GarageBand applies the new latency only then); VoiceOver not done (its speech followed another window). On the signed 0.22.87, 5 December 2026, the window last responded after 33 s idle with Gain, Mix and Latency agreeing both ways with GarageBand's controls ([record](../archive/reviews/2026-12-05-smoke-0.22.87.md)). [Earlier results](../archive/releases/2026-12-08-earlier-host-results.md#check-5-garageband). v0.12.8: the preset, save and reopen, **Recent** and **Reload** passed; the rest open |
| 6 | The exact candidate: the candidates workflow on the release's tag, and the draft release's clean-machine checks | [Releasing](../develop/releasing.md#candidates) | CI | **Passed** for 1.6.19: [signed candidates](https://github.com/jrp2014/convolver/actions/runs/52602633449), with the Windows packages on two Windows images and nine clean-machine checks, the 32-bit Windows and Intel Mac packages' among them, which [the draft](https://github.com/jrp2014/convolver/actions/runs/52626095070) reused (REL-50), and [everyday workload budget](https://github.com/jrp2014/convolver/actions/runs/52602677390). Earlier releases and previews, 0.14.0 to 1.5.0: [candidate runs](../archive/releases/2026-11-30-candidate-runs.md) |
| 7 | The independent walkthrough of the newest published package (REL-3) | [Above](#next-milestone-an-independent-user-runs-a-preview) | The tester | Not started |
| 8 | GarageBand with the window open: Latency changed stopped and while playing, then save and reopen (AU-17 changed how the unit reports latency) | GarageBand steps 4 to 6, 8 and 9 | 5 min | 13 December 2026 on 1.2.19 ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-3-garageband-audio-unit-441-khz-stereo)): Latency chosen while stopped showed it pending and played in time; changed while playing, the track stayed 512 frames out of time until playback restarted, both ways; saved at 1024 and reopened in time. Exports in time at Latency 0 and 1024 on a build of the v0.18.10 tag, 22 November 2026, the pending latency clearing while playing ([record](../archive/reviews/2026-11-22-live-session-0.18.10.md)); the window, a change while playing and save and reopen not reported |
| 9 | PERF-2's session: a long filter at Latency 0 by ear in REAPER and GarageBand, Latency changes and replacement while playing, projects from 0.12.12 reopening at the Latency the [plug-in guide](../use/plugin-settings.md#settings) gives, and a saved Latency of 1024 reopening in time | PERF-2 in [TODO](../../TODO.md) | 30 min | 13 December 2026 on 1.2.19 ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-6-a-30-s-reverb-at-latency-0-check-9-perf-2)): the 30 s reverb at Latency 0 played over 60 s in REAPER (128 frames) and GarageBand with no gap in the steady part, by captures; Latency changes and a replacement while playing recovered; a saved 1024 reopened in time in REAPER. Listening by a person and 0.12.12 projects not run. A 30-second filter at Latency 0 played a full loop in REAPER without underruns on a build of the v0.18.10 tag, 22 November 2026 ([record](../archive/reviews/2026-11-22-live-session-0.18.10.md)); listening and the rest not run |
| 10 | Audacity, VST3-17's fix: choose `filter.cfg` with **Choose File…**, export without playing, compare with the CLI; save, reopen and export again; a list chosen again after one playback | [Audacity](../develop/host-testing.md#audacity-vst3) step 9 | 10 min | **Passed** on 1.2.19, 13 December 2026: the `.cfg` chosen before playback, exported, then again after save and reopen, and a list chosen before playback, all within −137.11 dB of the CLI ([record](../archive/reviews/2026-12-13-mac-todo-session.md#part-4-audacity-vst3-48-khz)). A single filter chosen before playback worked on the 0.18.10 source build. A list chosen then produced silent exports until chosen again after playback ([record](../archive/reviews/2026-11-22-live-session-0.18.10.md)). PLUG-49 shipped in 0.18.12. Retest on the newest release. On the [0.16.14 candidate](../archive/reviews/2026-11-21-vst3-17-audacity-pass.md), all four exports matched within 7.45e-8 of the reference, including save and reopen with one filter and choosing a list after playback. The [0.14.0 run](../archive/reviews/2026-11-20-vst3-17-audacity.md) failed. |
| 11 | A 7.1.4 and a 9.1.6 track (EDGE-8): the host gives the plug-in all 12 or 16 channels on one bus, each output plays in the host's order, save and reopen, and a stereo and an eight-channel project from 1.3.22 play unchanged | The [plan's host checks](plans/2026-11-06-edges-over-other-convolvers.md#13-layouts-beyond-8-channels); no host steps yet | 30 min | Not started; VST3 and the Audio Unit take 16 channels since the release after 1.3.22, checked by automated tests |
| 12 | Plug-in window pass (PLUG-110, PLUG-76, PLUG-102, VST3-47, VST3-48, VST3-33, VST3-12): stable frame, refusal/recovery from keyboard, REAPER Space/Return/Escape with keyboard routing off, Narrator/NVDA slider values and refusal announcements, VoiceOver announcements, Dark pictures | [The window in a host](../develop/host-testing.md#the-window-in-a-host), [Windows window steps](../develop/host-testing.md#the-windows-window-in-a-host) | 30 min | Automated tests pass on macOS and Windows. On 1.5.0, 27 December 2026: on Windows in REAPER at 200% scaling by hand ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#windows-by-hand)), the refusal and recovery by the keyboard, Return, both Escapes, Undo, Tab both ways, Space, and Narrator's values and refusals passed; Narrator did not say "Data copied" (VST3-53), and REAPER put [scroll bars](../use/plugin-hosts.md#reaper) around a small window. In the Mac smoke test ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test)) a refused file chosen from the menu, and Return and Escape, passed in REAPER and GarageBand, and Dark read well in REAPER; choosing a filter and working **Plot options** by the keyboard alone, and the focus stops, were skipped. Open: those three and VoiceOver on macOS, and NVDA and a second display on Windows (consolidated into HOST-1) |
| 13 | Host exported tail (HOST-17): verify a host exports the full reverb tail | [Host testing](../develop/host-testing.md) | 10 min | Automated `native.journeys` and small-block deadlines passed on jrp's Mac; host export check open (consolidated into HOST-1) |
| 14 | Studio One gain reduction meter (VST3-46): Clip-safe and Manual cuts appear on PreSonus `IGainReductionInfo`, none for boosts or bypass | [Adapter contract](../develop/plugin-contract.md#settings) | 5 min | Checked by `vst3.adapter`; Studio One check waits on Studio One access (consolidated into HOST-1) |
| 15 | Equalizer APO on a real Windows audio device (HOST-4) | [Equalizer APO tests](../develop/testing.md#equalizer-apo-export-tests) | 15 min | Automated model and `Benchmark.exe` pass on Windows CI; real device check open (consolidated into HOST-1) |

Accepted on earlier builds and not repeated
([decisions](decisions.md#plug-in-behaviour)): VST3-16's latency
compensation in REAPER; REAPER's window controls and saved settings on
0.12.5, and its packaged presets with save and reopen after PLUG-31
(`f11a3dd`); GarageBand's controls, saved settings, refusal and exports on
0.12.5, as well as its sandbox letting a `.cfg` read the WAV files beside it
(jrp, October 2026); and REL-6's loading qualification of the 0.12.5 source. Candidates
for narrowing, for jrp to decide, required until he does: VoiceOver once,
in GarageBand, since VST3 and the Audio Unit share the window; and a tail
longer than an Audacity clip's silent ending, recorded as unverified.

**Checked only by automated tests so far:** keeping
the playing filter and its tail when restored state or a preset holds it
(PLUG-38, 0.13.20); **Choose…** accepting a filter with fewer inputs than the
host's bus (PLUG-33, 0.13.20); a preset saved at the defaults resetting the
settings when chosen in the window (PLUG-35, 0.13.20); the quicker restore
of the playing filter (PLUG-39 step 1a) and the idle after the tail
(EDGE-11), both 0.14.0; the rest of PLUG-39's consolidation of the load
and restore path (0.15.0 to 0.17.x), whose REAPER and GarageBand check is
checks 2, 5 and 8 on the newest release; in 0.18.x, a
chosen file waiting for audio in the current start (PLUG-41), a filter
that does not suit the host kept until it does (PLUG-42), Status
naming a setting not in use (DIAG-10), the window's plainer wording
(PLUG-44), the stopped tail at the filter's own rate (PLUG-46), a
Latency chosen while stopped (AU-19); and, since EDGE-1, a configuration
list kept whole that plays the entry for each host start's rate and
channels. **Unverified, not defects:** listening in every
host, VoiceOver, playback while REAPER refuses a preset, and the Audacity
steps not yet run; the required ones among them need running or a scope
decision from jrp. The Audio Unit in REAPER, other hosts and two instances
side by side are follow-up work under HOST-1 and AU-4.

## Performance: what is measured

The figures and their sources are in
[FFT measurements](../develop/fft-measurements.md),
[load timing](../develop/load-timing.md) and TODO's
[loading responsiveness](../../TODO.md#loading-responsiveness);
none qualifies a workload by itself ([responsiveness qualification](../develop/releasing.md#responsiveness-qualification)).

- **Loading** (PERF-9 to PERF-11, 5 November 2026, before PERF-2): how
  long a load holds the host's thread. With a 30 s filter, CI held it 28 to
  154 ms and the Linux cloud VM 227 to 254 ms, against jrp's 250 ms limit.
  A run whose callbacks cannot be judged counts as not qualified.
- **Release qualification** (REL-6, 8 November 2026): on jrp's MacBook Pro,
  all 24 workload and entry-point combinations passed for the 0.12.5 source;
  longest hold 43.2 ms, longest judged callback 2.95 ms
  ([record](../archive/reviews/2026-11-08-rel6-qualification.md)). It
  predates the non-uniform engine. On 2 December 2026 all 24 passed on
  the 0.22.68 source on jrp's Apple M5 Max on mains power, with other
  applications open but idle, every one at its first attempt: longest
  host-thread hold 43.1 ms (27.2 ms for 30 s filters), and no callback late
  or over half its period. jrp reused that result for 0.22.79 (4 December),
  0.22.87 (5 December) and 0.23.2 (6 December): the audio engine and
  processing are unchanged since 0.22.68; the changes are to messages, the
  window, how a refused load is logged, reading and saving files, the
  installers and the Linux LV2 plug-in, and an Estimated gain search that is
  already asked to stop now skips its first wait (PERF-66). The runs on
  the 0.22.27 and 0.22.33 sources are
  [archived](../archive/releases/2026-12-08-earlier-host-results.md#responsiveness-qualification).
- **The non-uniform engine** (PERF-2): 10 to 17 times less CPU than
  `v0.12.12` at the same latency for 10 and 30 s filters on an Apple M5 Max;
  Latency 0 costs 16 to 96% more than 256, most for short filters. jrp's
  sweeps of block sizes on Apple silicon (29 November 2026) and on the
  x86-64 runners (1 December 2026) raised the largest block from 8,192 to
  16,384 frames: 16 to 47% less CPU on reverbs of 10 to 60 s, every
  reverb's p99 callback well under the ceiling at 96 kHz in 64-frame
  callbacks
  ([sweep](../develop/fft-measurements.md#largest-block-and-latency-on-apple-silicon),
  [runners](../develop/fft-measurements.md#largest-block-on-the-x86-64-runners)).
- **Idle after the tail** (EDGE-11): silence after the tail costs 93 to 99%
  less on the Linux cloud VM, music unchanged within the spread, and 96 to
  98% less on jrp's M5 Max; Windows not yet measured.
- **Supported workloads** (PERF-3, 21 November 2026): on the Linux cloud
  VM and GitHub's Linux, macOS arm64 and Windows runners, every filter that
  fits the saved state, except a full 7.1 matrix at 96 kHz, used at most 20%
  of one core with its 99th-percentile callback under half its period;
  shared machines, so indicative only. Measured again at 0.22.17 (29
  November 2026), with PFFFT on Linux and Windows, the 7.1 matrix at 96 kHz
  also fitted there, but not on the virtual Mac
  ([again at 0.22.17](../develop/fft-measurements.md#again-at-02217-with-pffft)),
  and jrp's M5 Max measured the main workloads with Accelerate and PFFFT
  (FFT-6). Measured again at 1.5.12 (28 December 2026), on the three runners
  and the M5 Max, with the size of each saved state (EDGE-5):
  [the record](../archive/reviews/2026-12-28-edge-5-workloads.md). The user
  guide [what one plug-in can handle](../use/supported-workloads.md) states
  the figures. Stereo room correction and the 2-to-6
  crossover have an everyday budget of 3% of one core at 48 kHz, Latency 0
  and 64-frame callbacks (0.6 to 2.1% then), checked on the runners before
  each release (PERF-21,
  [the everyday budget](../develop/fft-measurements.md#the-everyday-budget)).

## Compatibility guarantees

Four promises, kept separate because each breaks in a different way. Changing
any of them is an owner's decision.

| Guarantee | What is promised | Owning guide | Checked by |
| --- | --- | --- | --- |
| `.cfg` and list syntax | Existing files keep loading with the same routes, gains, delays, paths and list selection; syntax changes need a recorded decision | [Configuration](../use/configuration.md), [compatibility](../use/other-programs.md) | Compatibility corpus, parser and fuzz replay |
| Serialized plug-in state and presets | No promise yet (jrp, 5 December 2026). In practice, every saved state from version 1 to version 7 whose rate and counts fit keeps loading, as the upgrade tests check for the versions 1 to 5 their kept files hold and `native.state` for versions 6 and 7, except one whose filter is within 4096 bytes of 64 MiB (PLUG-13, PLUG-70: earlier versions (up to 0.19) accepted filters up to 256 bytes from it; such a state is refused with the size explanation, never shortened); version 2 only marks a failed first load | [Presets](../use/presets.md#old-and-new-versions), [presets without a layout](../develop/plugin-identities.md#presets-without-a-layout) | `native.state`, `vst3.adapter`, `plugins.presets`; presets and audio kept from 0.13.2, 0.13.12, 0.13.20, 0.13.24, 0.14.0, 0.18.29, 0.19.21, 0.22.10, 0.22.27, 0.22.33, 0.22.41, 0.22.68, 0.22.79, 0.22.87, 0.23.2, 1.0.0, 1.2.7, 1.2.19, 1.3.22, 1.4.14, 1.4.31, 1.4.53, 1.4.71, 1.4.99 and 1.5.0, and the LV2 and Audio Unit state of 0.14.0, 0.18.29, 0.19.21, 0.22.10, 0.22.27, 0.22.33, 0.22.41, 0.22.68, 0.22.79, 0.22.87, 0.23.2, 1.0.0, 1.2.7, 1.2.19, 1.3.22, 1.4.14, 1.4.31, 1.4.53, 1.4.71, 1.4.99 and 1.5.0, and REAPER projects saved with 0.22.87, 1.2.7, 1.2.19, 1.4.14, 1.4.31 and 1.4.71 (`upgrade.cli`, `vst3.upgrade`, `lv2.upgrade`, the Audio Unit workflow's state check, COMPAT-1) |
| Plug-in identity | VST3 class IDs, AU codes, LV2 URIs and bundle IDs never change after release | [Identities](../develop/plugin-identities.md) | `identities` (frozen values), `vst3.identities` |
| C++ API and CMake package | The installed core and I/O libraries (`Convolver::core`, `Convolver::io`); before 1.0, incompatible changes only in a new minor version, and a consumer asking for a version needs the same minor; from 1.0, only in a new major version | [Versioning](../develop/versioning.md#minor-and-major-versions), [package guide](../develop/library.md) | Installed consumers built from the installed headers alone, and source-tree consumers (`packaging.consumer.*`) |

## What the tests do not establish

[Testing](../develop/testing.md) maps each test to the behaviour it checks.
Neither a workflow file nor a source tag proves a pass: check
[Actions](https://github.com/jrp2014/convolver/actions) for a revision's
results. Automated tests do not establish compatibility in a named
commercial DAW, hard real-time deadlines, or native builds of the
historical Windows applications. For signing and notarization, consult the
verification results for the specific download. Performance
measurements apply to their stated source, hardware and builds; no FFT
backend is established as fastest for every workload. Adoption of the `.cfg`
format by another program does not establish identical selection, path or
routing behaviour ([other programs](../use/other-programs.md)).

**Not yet tried by a person in a host**, although the plug-in guides
describe it:

- A configuration list kept whole, playing the entry for each sample rate
  the host switches to (EDGE-1), beyond the recorded checks in REAPER
  (VST3 on 1.2.7, 1.2.19, 1.3.22, 1.4.14, 1.4.31, 1.4.53, 1.4.71, 1.4.99
  and 1.5.0, and one rate of it on 1.6.19),
  [foobar2000](host-compatibility.md#windows-hosts) and
  [PipeWire](host-compatibility.md#jalv-and-pipewire).
  Automated tests check it in every format,
  including Audacity 4.0.2's way of starting playback. The shared layer's
  tests and the VST3 tests also check the window's List entry after a rate
  change and after reopening, in REAPER's order for VST3, and the shared
  layer's Auto-Reload of the whole list. The first-use list
  (`examples/first-use/formats/`) is the one to try.
- What 1.6.19 added, but for comparing two filters and the blind test, which
  jrp reported on from REAPER on macOS: stepping through a folder, a left and a right
  file, a folder of sample rates, Before and Now, **Save Aligned Copy…**, and
  Speakers beside Response. Automated tests of the window on macOS and
  Windows cover them.
- In Ardour: a mono filter on a Flexible-I/O track's VST3 plug-in (checked
  with Ardour 9.11 by automated tests, not in Ardour's window); Convolver's
  window in Ardour on macOS or Windows; the Audio Unit in Ardour on macOS.
- The [1.4.53 window checks](../archive/reviews/2026-12-21-window-check-1.4.53.md)
  used scripted input. On macOS, 1.5.0's smoke test saw Return and Escape
  work in the Gain box in REAPER and GarageBand, but not every focus stop
  or Space key, and not VoiceOver: recheck Space in REAPER and VoiceOver's
  refusal and copy announcements. A person still needs to check a Gain
  or Mix drag for automation in GarageBand, and for undo and automation in
  Logic.
- On Windows, jrp's checks of 1.5.0 covered the keyboard, Undo and Narrator
  in REAPER ([record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#windows-by-hand)). Still
  to try: NVDA, a second display with another scale, and the 32-bit plug-in
  in a host.

## Direction

1. Finish a dependable product: someone unfamiliar with the repository can
   download, install and use an exact package by following the
   documentation, in named hosts, with reproducible packages.
2. Preserve configuration and stream behaviour, tested against independent
   references and against files kept from released builds.
3. Improve speed only for measured workloads, keeping latency, memory and
   callback behaviour visible beside throughput; resource budgets first.
4. Keep maintenance cost down: move code into shared layers only when two
   formats need the same behaviour, and do not generalise host lifecycle or
   release machinery beyond the requirements in hand.
5. Be better than the most popular reverb plug-ins where it can be measured
   and checked, in the ranked order of the
   [edges plan](plans/2026-11-06-edges-over-other-convolvers.md): the
   limitations users cite first, after the walkthroughs. Precision beyond
   what can be heard is not a goal.

The plug-in direction is in the [decisions log](decisions.md#direction):
VST3, LV2 and AU in parallel, CLAP on request. The dependency choices behind
the build are in the
[implementation map](../develop/architecture.md#dependency-choices), and
where the code came from is in [history](history.md).
