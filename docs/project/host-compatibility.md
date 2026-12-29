<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Host compatibility

[Documentation index](../README.md) · [Host setup and workarounds](../use/plugin-hosts.md) · [Release status](status.md)

**Check both versions and the plug-in format.** For example, Qtractor 1.5.11
played Convolver 1.4.14 through LV2 but crashed on inserting its VST3.
The tables link each result to the test or report behind it. A pass covers
only the operation shown. No DAW has completed
[production qualification](../develop/host-testing.md#production-qualification).

[Mac hosts](#mac-hosts) · [Windows hosts](#windows-hosts) ·
[Ardour and Qtractor](#ardour-and-qtractor) · [Carla](#carla) ·
[Jalv and PipeWire](#jalv-and-pipewire) · [Pedalboard](#pedalboard) ·
[Harnesses and validators](#harnesses-and-validators) · [Gaps](#gaps)

Results through **27 December 2026**. A source build or pull request (PR)
identifies a tested fix separately from a published installer. Headless
tests run without using the host's window. A recording or a render shows
what played. Listening is recorded separately. For earlier releases see the
[host history](../archive/releases/2026-12-08-earlier-host-results.md),
[session reports](../archive/reviews/README.md) and
[measurements](../archive/test-results/README.md).

[Convolver 1.4.31](../../CHANGELOG.md#1431---2026-12-20) shipped the
foobar2000, Qtractor and Pedalboard fixes from PR #724 and the Carla
Status fix from PR #729. The [retests of the first three](https://github.com/jrp2014/convolver/pull/724)
used source builds. The published packages since then still need those checks.

## Mac hosts

All runs below used macOS on Apple silicon. Rosetta ran the Intel versions
of both host and plug-in. AU means Audio Unit.

| Host and format | Convolver and check | Observed result | Workaround or retest |
| --- | --- | --- | --- |
| REAPER 7.86 · VST3 | [1.4.53, macOS 27.3](../archive/reviews/2026-12-21-window-check-1.4.53.md#mac), scripted input | **Partial.** One undo restored Gain and the peak. Space started playback on two focused controls. Technical details had no clear scroll cue. | [Click the controls](../use/plugin-hosts.md#reaper). VoiceOver announcements remain open. |
| GarageBand 10.4.15 · AU | [1.4.53, macOS 27.3](../archive/reviews/2026-12-21-window-check-1.4.53.md#mac), scripted input | **Passed for these steps.** Echo moved both meters. Tab cycled within the editor. VoiceOver reached the labelled controls. | Listening and a manual Mix drag remain open. |
| Audacity 4.0.2 · VST3 | [0.12.8 candidate](../archive/reviews/2026-11-08-v0128-host-checks.md), export after choosing an echo | **Failed.** The editor showed Active but the export was dry. | [0.16.14 candidate](../archive/reviews/2026-11-21-vst3-17-audacity-pass.md) exported the filter correctly, also after reopening. |
| Audacity 4.0.2 · VST3 | [0.14.0](../archive/reviews/2026-11-20-vst3-17-audacity.md), choose before playback | **Failed.** The initial 44.1 kHz setup caused refusal of a 48 kHz filter. | [0.16.14 candidate](../archive/reviews/2026-11-21-vst3-17-audacity-pass.md) passed this step with a single filter. |
| Audacity 4.0.2 · VST3 | [0.18.10 source](../archive/reviews/2026-11-22-live-session-0.18.10.md), export before playback | **Partial.** One filter worked. A configuration list gave silent exports. | Choose the list again after playback. [Fixed in 0.18.12](../archive/releases/2026-12-06-changelog-before-1.0.md#01812---2026-11-23). The [1.2.19 installer](../archive/reviews/2026-12-13-mac-todo-session.md#part-4-audacity-vst3-48-khz) passed before playback too. [Playback and export rates](../use/plugin-hosts.md#audacity) can differ. |
| GarageBand 10.4.14 · AU | [0.12.5 candidate](../archive/reviews/2026-11-08-au4-garageband.md), controls, reopen and export | **Passed.** Gain, Mix and Latency survived reopening. Two echo exports matched the command line. | Use 44.1 kHz and match the track's mono or stereo layout. |
| GarageBand 10.4.15 · AU | [1.2.19 installer](../archive/reviews/2026-12-13-mac-todo-session.md#part-3-garageband-audio-unit-441-khz-stereo), live Latency change | **Partial.** The track was 512 frames out of time until playback restarted. | Change Latency while stopped or restart playback. Reopening at 1024 worked. |
| GarageBand 10.4.15 · AU | [1.6.19 installer](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test), macOS 27.3.1, captured output | **Passed for these steps.** The echo at 44.1 kHz gave three repeats, and none when bypassed. | Reopening, the window's size and a refused file were last checked on 1.5.0, next row. |
| GarageBand 10.4.15 · AU | [1.5.0 installer](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test), macOS 27.3.1, output capture and reopen | **Passed.** Echo, bypass audio, Solo and a trim, project recall, and Return and Escape in the Gain box worked. The window opened whole at 560 × 640 although REAPER had left it full-screen. GarageBand refused a copy in Downloads. | [Up to 1.4.71](../use/plugin-hosts.md#garageband) the window opened at that other size and could run off the screen. [Keep filters in Music](../use/plugin-hosts.md#garageband). Live Latency was not retested. |
| REAPER 7.85 · VST3 | [Source builds, crossover](../archive/reviews/2026-11-07-reaper-crossover-retest.md) | **Failed** at `5d188a7`. Reopening or taking the effect offline and back lost the crossover. | **Passed** at `c3dbf0d`. [0.12.5](../archive/reviews/2026-11-08-host1-reaper-window.md) also retained the window settings. |
| REAPER 7.85 · VST3 | [`d7d16d2`, Latency trace](../archive/reviews/2026-11-07-vst3-16-reaper-trace.md) | **Partial.** Renders aligned, but Latency stayed pending across stop and play. | [0.12.1 candidate](../archive/reviews/2026-11-08-vst3-16-reaper-acceptance.md) applied all three changes immediately and kept renders aligned. |
| REAPER 7.86 · VST3 | [0.18.10 source](../archive/reviews/2026-11-22-live-session-0.18.10.md), refused preset | **Display failure.** Latency showed 0 while the processor kept playing at 1024. | [Fixed in 0.18.12](../archive/releases/2026-12-06-changelog-before-1.0.md#01812---2026-11-23). |
| REAPER 7.86 · VST3 | [1.6.19 installer](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test), macOS 27.3.1, scripted renders and a short check in the window | **Passed.** Stereo rendered, saved and reopened natively and under Rosetta. The upgrade retained the 1.5.0 project's echo and Gain. Two filters switched with no gap or extra click detected, a blind test kept its names hidden until Reveal, and two filters saved in a project reopened as they were. | Undo, a crossover and settings for the speakers were last checked on 1.5.0, next row. |
| REAPER 7.86 · VST3 | [1.5.0 installer](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test), macOS 27.3.1, scripted renders | **Passed.** Stereo rendered, saved and reopened natively and under Rosetta. The upgrade retained the 1.4.99 project's echo and Gain. A six-channel crossover named its outputs Out 1 to Out 6. Undo took back Manual, and a trim, a delay and **Never play unfiltered sound** came back with the project. | [Tracks have at least two channels](../develop/host-testing.md#first-hosts). The stereo run says nothing about a single-channel bus. |
| REAPER 7.86 · AU | [1.6.19 Intel installer](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test), Rosetta, scripted renders | **Passed.** The 48 kHz echo matched the command-line tool, and with REAPER's bypass the clip came back unchanged. | Native AU playback in REAPER was outside this check. |
| REAPER 7.86 · AU | [1.5.0 Intel installer](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test), Rosetta, meters | **Passed.** The 48 kHz echo repeated and host bypass removed the repeats. | Native AU playback in REAPER was outside this check. |

## Windows hosts

The foobar2000 and VSTHost comparisons ran in Windows 11 on Arm under
Parallels, using x64 and x86 emulation respectively.

| Host and format | Convolver and check | Observed result | Workaround or retest |
| --- | --- | --- | --- |
| REAPER 7.86 x64 · VST3 | [1.4.53, Windows 11 on Arm](../archive/reviews/2026-12-21-window-check-1.4.53.md#windows), scripted input | **Partial.** Trackbar reset and undo worked. Escape applied an edit. Narrator gave a percentage for Gain and Speech Recap missed two refusals. | [Send all keyboard input to plug-in](../use/plugin-hosts.md#reaper) restored Return and Escape. Tab to the Gain box for dB. |
| REAPER 7.86 x64 · VST3 | [1.5.0 x64 installer](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#windows-by-hand), Windows 11 on Arm at 200% scaling, by hand | **Passed but for two things.** The upgrade from 1.4.99, the keyboard, Undo, a refused file, Solo, a trim, a delay, silent Bypass, project recall and most of Narrator's reading worked. Narrator said nothing after **Copy Data**, and REAPER put scroll bars around a window near 560 × 640. | The data is copied and "Copied" shows; Narrator drops what is said just after a menu ([record](../archive/reviews/2026-12-28-reaper-size-and-narrator-after-menus.md)). Make the FX window larger: REAPER lets it go below Convolver's least size ([guide](../use/plugin-hosts.md#reaper)). NVDA was not tried. |
| Audacity 3.7.9 x64 · VST3 | [Same record](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#windows-by-hand) | **Passed for these steps.** The whole window opened, and Echo played with moving meters. | No export check. |
| REAPER 7.86 x64 · VST3 | [1.4.99 x64 installer](../archive/reviews/2026-12-26-release-evidence-1.4.99.md#windows-by-hand), Windows 11 on Arm at 200% scaling, by hand | **Passed for these steps.** Setup stopped while REAPER held 1.4.80 and changed nothing, then upgraded it once REAPER was gone. Tab and Space chose speakers in Response, a click on Response's text applied a typed Gain, and high contrast changed the colours at once. | REAPER had to be ended by hand before the upgrade; why was not looked into. Narrator was not tried. |
| REAPER x64 · VST3 | [1.4.71 x64 installer](../archive/reviews/2026-12-24-release-evidence-1.4.71.md#host-smoke-test), Windows at 250% scaling, by hand | **Passed for these steps.** Setup upgraded the published 1.4.53 with no error and Details showed 1.4.71. With Echo loaded, the status word stayed whole over eight Bypass toggles. | No audio or listening check. |
| Audacity 3.7.9 x64 · VST3 | [1.4.53, Windows 11 on Arm](../archive/reviews/2026-12-21-window-check-1.4.53.md#windows), realtime effect | **Passed for these steps.** The whole window opened and Echo moved both output meters at 44.1 kHz. | No listening or export check. |
| foobar2000 2.26.4 x64, VST adapter 0.15 · VST3 | [1.4.14](../use/plugin-hosts.md#foobar2000), Converter exports | **Failed.** The 44.1 kHz filter stayed active. A 300 ms echo arrived at 276 ms at 48 kHz and 138 ms at 96 kHz. | [PR #724](https://github.com/jrp2014/convolver/pull/724) restored 300 ms at all three rates with a list covering them. |
| VSTHost 1.57 x86 · VST3 | [0.22.87 and local 1.4.10](../archive/test-results/2026-12-18-vsthost-parameters/README.md), Wave Recorder | **Failed.** The reverb remained audible with editor Bypass or Mix at 0%. | Use the host's **PlugIn › Bypass** or switch to 1.58. |
| VSTHost 1.58 x86 · VST3 | [0.22.87](../archive/test-results/2026-12-18-vsthost-parameters/README.md), same playback test | **Passed.** Both bypass controls and Mix at 0% gave dry audio. | [Separate stopped-engine test](../develop/host-testing.md#vsthost-158-on-windows-32-bit) found a 1,000-edit queue limit. Restart the engine and retry refused edits. |
| Equalizer APO 1.4.2 · exported configuration | [Windows automated tests](../develop/testing.md#equalizer-apo-export-tests), model and `Benchmark.exe` (Convolver build unspecified) | **Passed** the 480-frame export cases on 22 October 2026. On x86 and x64, blocks not divisible by four can lose up to three high-frequency bins. | This checks files. [Playback on a real device](../develop/host-testing.md#equalizer-apo-on-a-real-device) remains open. |

## Linux hosts

### Ardour and Qtractor

| Host and format | Convolver and check | Observed result | Workaround or retest |
| --- | --- | --- | --- |
| Ardour 8.4 · LV2 and VST3 | [Headless Linux exports](../develop/plugin-testing.md#ardour-headless), November 2026 (build unspecified) | **Partial.** Mono and stereo worked with Strict I/O. Exports sometimes aborted or hung, also with Ardour's own effect. A VST3 crossover got only two outputs. | Use LV2 on a Flexible I/O track for the crossover. The harness retries a signal or timeout, never a wrong render. |
| Ardour 9.0 · LV2 and VST3 | [Ubuntu 26.04, headless](../develop/plugin-testing.md#ardour-headless), including `9fe6333` | **Passed** record, reopen and export for mono and stereo, LV2 crossover and saved Latency cases (256 and 1024 for LV2, 1024 for VST3). | [Pin mode matters](../use/plugin-hosts.md#ardour). The harness skips MIDI patch loading during session creation to avoid an abort before Convolver loads. |
| Ardour 9.11 · LV2 and VST3 | [Built from source, headless](../archive/test-results/2026-12-22-ardour-9.11/README.md), `980aae6` with HOST-25 | **Passed** every case of both tests. The VST3 got 1 in, 1 out on a mono Flexible-I/O track. A VST3 crossover still got 2 outputs, even with 6 set by hand. 100 exports, none failed. | Use LV2 for the crossover. Session creation and reopening still need MIDI patch loading skipped (24 to 27 of 30 creations and 4 to 12 of 20 reopenings failed without). |
| Qtractor 1.5.11 · LV2 | [1.4.14 source](../use/plugin-hosts.md#qtractor), Ubuntu 26.04 ARM64 virtual machine | **Passed.** Stereo played from the properties chooser and after reopening without the original files. | This is the working format for that pair of versions. |
| Qtractor 1.5.11 · VST3 | [1.4.14 source](../archive/reviews/2026-12-19-qtractor-vst3-crash.md), same machine, manual insertion | **Failed.** Qtractor crashed during setup even without a filter. | [PR #724](https://github.com/jrp2014/convolver/pull/724) passed insertion, reopening both sessions and the audio comparison. |
| Qtractor 1.5.11 and 1.7.1 · VST3 | [Ubuntu 24.04 x86-64, headless](../archive/reviews/2026-12-19-qtractor-vst3-crash.md#qtractor-171-20-december-2026), session startup | **1.4.14** crashed in 1.5.11 and loaded in 1.7.1. **`ed86b83` and `f1cfa89`** loaded in both. | The test builds bypassed the ALSA sequencer requirement. This checked startup and the log only, without manual insertion or audio measurement. |

The Linux window (VST3, from the Qt 6 or the GTK 4 window program) in
hosts on a virtual display, with nothing listened to, and on an Ubuntu
desktop. The released 1.6.19 and 1.5.0 packages are the last two rows:

| Host and format | Convolver and check | Observed result | Workaround or retest |
| --- | --- | --- | --- |
| Ardour 8.4.0 · VST3 window | [Source build of 27 December 2026, Ubuntu 24.04 x86-64](../archive/test-results/2026-12-27-linux-window-hosts/README.md), scripted input, both window programs | **Passed for these steps.** The file dialog, Bypass by a click and by Space, the four settings, two instances, a saved session reopened with both windows, and no window program left when Ardour was killed. A new instance's Gain read 0.000001 dB. | The Gain text was changed for it (PLUG-131), and Gain read 0 after a reset with the 1.5.0 package, last row. Sound and Ardour 9 are in the Ardour 9.0.0 row. |
| Qtractor 1.7.1 · VST3 window | [Same record](../archive/test-results/2026-12-27-linux-window-hosts/README.md), built from its tag, JACK's dummy driver | **Passed for these steps.** The file dialog, Bypass by a click and by Space, and the four settings, with both window programs. | None. |
| Ardour 9.0.0 · VST3 window | [Source build of 27 December 2026 at `4ecf7c5`, Ubuntu 26.04 64-bit Arm, GNOME on Wayland](../archive/test-results/2026-12-27-linux-window-ubuntu-desktop/README.md), jrp's desktop, input driven by a program, the output recorded and Orca listened to, both window programs | **Passed but for the Gain box.** The file dialog, the filter measured in the recorded output, Bypass by a click and by Space, a refused file, the keyboard after the dialog (5 of 5), Orca naming the controls and saying each load's result, 100%, 125% and 200%, two instances and a saved session reopened. Gain read 0.000001 after a reset, and the GTK program's box cut its last digit off. Ardour's Undo does not take back a plug-in's settings. | Both Gain faults were changed for (PLUG-131 and the boxes' width). Gain read 0 after a reset there with 1.5.0's source, in the row for it below; the cut-off digit was not looked at by name. REAPER, which takes back a change to Gain with its Undo, has its own row. |
| Carla 2.5.10 · VST3 window | [Same record](../archive/test-results/2026-12-27-linux-window-ubuntu-desktop/README.md), JACK's dummy driver, under GNOME on Wayland | **Passed for these steps.** The keyboard stayed with the window after each of 20 clicks on Bypass with each program, and Space then changed Bypass. | None. |
| Carla 2.5.8 · VST3 window | [Same record](../archive/test-results/2026-12-27-linux-window-hosts/README.md#the-keyboard-after-a-click-in-carla), `carla-single` on its dummy driver | **Failed before the fix.** After a click in Convolver's window Carla took the keyboard back, so Space on Bypass went to Carla. **Passed after it** for the same steps as Qtractor: the keyboard stayed with the window after each of 20 clicks with each program. | Tried under Openbox only. |
| REAPER 7.86 · VST3 window | [27 December source build on Ubuntu 26.04 ARM64](../archive/test-results/2026-12-27-linux-window-keys/README.md), both window programs under GNOME on Wayland | **Passed.** With keyboard forwarding off, Space toggled Bypass and reopened the chooser, Escape cancelled typed Gain and Return applied it. Undo, resize, two instances, playback and reopening also worked. | Keyboard checks also passed in Ardour 9.0.0 and Carla 2.5.10. The Qt program was changed afterwards for a menu opened with the pointer, and that was tried there at `d540a26` (Latency by the pointer, then Down), where Gain's box also read 0 after a reset. The release package has its own row below. |
| REAPER 7.86 · VST3 window | [27 December source build on Ubuntu 24.04 x86-64](../archive/test-results/2026-12-27-linux-window-keys/README.md#after-the-file-dialog-and-with-no-display), both window programs under Openbox on a cloud machine, input sent by a program | **Passed after two changes.** At `e1c2cf1` Space did nothing after **Choose Filter…** closed, and a render with no display ended with a segmentation fault when the project was saved with the window open. With both changed for, 19 of 19 steps passed with each program and six renders with `DISPLAY` unset matched `convolver`'s to 6.9e-8. | With `DISPLAY` naming a display that is not running REAPER still ends so ([leave it unset](../use/plugin-hosts.md#reaper)). A build made there, not the release package. |
| REAPER 7.86 and Ardour 9.0.0 · VST3 window | [1.5.0's source, Ubuntu 26.04 64-bit Arm](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#ubuntu-desktop-64-bit-arm-27-december-2026), jrp's GNOME desktop, both window programs | **Passed.** The keyboard, typed Gain, REAPER's Undo, 125% and 200% scaling, two instances and reopening. Orca named the controls in both and, in Ardour, a refused file. | Orca did not go on to the refusal's cause. GCC 16.2 did not build the Qt 6 program from 1.5.0's source. |
| REAPER 7.86 and Ardour 8.4.0 · VST3 window | [1.6.19 release package, Ubuntu 24.04 x86-64](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#the-linux-package-in-reaper-and-ardour), both window programs under Openbox on a cloud machine, input sent by a program | **Passed.** Every step in both hosts. In REAPER, choosing Manual while **No filter** played in a comparison left the level where it was (VST3-56), and a project saved with the window open rendered with no display. | As in the next row. Orca and a desktop were not tried. |
| REAPER 7.86 and Ardour 8.4.0 · VST3 window | [1.5.0 release package, Ubuntu 24.04 x86-64](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#release-package-x86-64-27-december-2026), both window programs under Openbox on a cloud machine, input sent by a program | **Passed.** Every step in both hosts, and both scanned the plug-in with no display, where REAPER also rendered a project saved with the window open. | With `DISPLAY` naming a display that is not running REAPER can crash ([leave it unset](../use/plugin-hosts.md#reaper)). |

### Carla

The [headless Linux runs](../develop/host-testing.md#jalv-and-carla) used
Carla's Python backend and JACK's dummy driver. The separate VST3 save
test used Carla's window on a virtual display with the same dummy driver.
[PR #677](https://github.com/jrp2014/convolver/pull/677) used Ubuntu 24.04
locally and Ubuntu 26.04 in continuous integration (CI).

| Host and format | Convolver and check | Observed result | Workaround or retest |
| --- | --- | --- | --- |
| Carla 2.5.8 · LV2 | [Ubuntu 24.04, PR #641](https://github.com/jrp2014/convolver/pull/641), project load | **Failed before the fix.** Carla linked the configuration into its project directory. Convolver could no longer find the impulse responses named by relative paths. | Resolving paths beside the original file fixed stereo and crossover playback. Status and Output peak updated. |
| Carla 2.5.10 · LV2 | [PR #677](https://github.com/jrp2014/convolver/pull/677), headless load, save and reopen | **Passed.** Mono, stereo and crossover matched the reference. Stereo also passed at Latency 256. | [Carla reports no latency to JACK](../use/plugin-hosts.md#carla). Keep Latency at 0 when mixing with other JACK paths. |
| Carla 2.5.10 · VST3 | [PR #677](https://github.com/jrp2014/convolver/pull/677), same method | **Partial.** Stereo and mono played before and after reopening. The crossover was silent. Carla used only two outputs despite showing 16. | Use LV2 for six outputs. [Bypass availability](../use/plugin-hosts.md#carla) depends on Carla's VST3 host. |
| Carla 2.5.10 · VST3 via JUCE 7.0.1 | [1.4.13 source build, rack controls and project playback](../archive/test-results/2026-12-19-carla-vst3-save/README.md) | **Failed with the slot off.** The project reopened with the previous Latency and Gain mode. | [Switch the slot back on](../use/plugin-hosts.md#carla) and let audio run before saving. Both changes survived. Saving with Bypass on also worked. |
| Carla 2.5.10 · VST3 | [1.4.30 tag, unreleased](https://github.com/jrp2014/convolver/pull/729), automated Status check | **Failed.** Carla kept showing “Waiting for host”, hiding the reason for the silent crossover. | [PR #729](https://github.com/jrp2014/convolver/pull/729) passed all six loads and showed the channel mismatch. The two-output limit remains. |

### Jalv and PipeWire

All rows use LV2. The [12 December session](../develop/host-testing.md#jalv-and-carla)
used Ubuntu 24.04 x86-64 with a dummy audio driver and a virtual display.
The [15 December tests](https://github.com/jrp2014/convolver/pull/677)
compared the output against direct convolution, with errors below 1.3e-7
of the reference peak. They used a preset for the layout that crashes
when given a path.

| Host | Convolver and check | Observed result | Workaround or retest |
| --- | --- | --- | --- |
| Jalv 1.6.8 | [1.2.19 package](../develop/host-testing.md#jalv-and-carla) in the console, source build in the GTK window | **Partial.** Stereo and crossover played correctly. Status, meters and Filter worked. JACK received latency on the wrong ports. | Keep Latency at 0. Stereo also played in time through PipeWire 1.6.11's JACK layer. |
| Jalv 1.8.0 | [PR #677](../develop/plugin-testing.md#jalv-headless), headless, Ubuntu 26.04 package | **Partial.** All tested layouts played. A file path for 1 in → 2 out crashed Jalv. Status and Reported latency showed `?`. JACK got latency on the wrong ports. | Start that layout with a preset. Keep Latency at 0. |
| Jalv 1.8.2 | [12 December, `e4be6ce`](../develop/host-testing.md#jalv-and-carla), startup | **Failed.** Jalv crashed in its audio callback as the plug-in started. | 1.6.8 and 1.10.0 started. The separate file-path crash still affects 1.10.0. |
| Jalv 1.10.0 | [`e4be6ce`](../develop/host-testing.md#jalv-and-carla) and [PR #677 headless tests](../develop/plugin-testing.md#jalv-headless) | **Partial.** Audio passed, but no usable status, meters or latency report reached the host. A path for 1 in → 2 out crashed Jalv. | Use a preset for that layout and keep Latency at 0. |
| PipeWire 1.0.5 | [Ubuntu 24.04, filter-chain](../develop/host-testing.md#pipewire-filter-chain), `ef7803f` | **Failed.** The distribution build lacked LV2. Adding the module still left the plug-in without a filter because this version ignored LV2 configuration. | Use an LV2-enabled version tested below. The project skipped 1.6.0 and 1.6.1. [1.6.2 corrected control defaults and ranges](../use/pipewire.md). |
| PipeWire 1.6.8 | [`ef7803f`, virtual devices](../develop/host-testing.md#pipewire-filter-chain), Ubuntu 24.04 | **Partial.** Stereo, crossover and switching rates worked. Stopping a stream early lost one processing block of the tail. | Supply trailing silence. The test could not isolate PipeWire from `pw-cat`. |
| PipeWire 1.6.11 | [PR #641 source builds](../develop/host-testing.md#jalv-and-carla), generated configurations, virtual devices | **Passed.** Stereo and crossover matched the supplied reference recordings. | A desktop sound card remains untested. |

## Pedalboard

| Host and format | Convolver and check | Observed result | Workaround or retest |
| --- | --- | --- | --- |
| Pedalboard 0.9.26 · VST3 | [1.4.14, Python audio comparisons](../use/plugin-hosts.md#pedalboard), Windows 11 on Arm (x64 emulation) and Ubuntu 26.04 ARM64 virtual machines | **35/36 passed** on each. When a later block was longer, the extra frames played dry and the tail was lost. | Send the longest block first on 1.4.14. [PR #724](https://github.com/jrp2014/convolver/pull/724) passed **36/36** on each. [Linux regression test](../develop/plugin-testing.md#pedalboard) covers growing blocks and a rate change. |

## Harnesses and validators

For automated coverage by format, see [Status](status.md#what-users-can-run-now).
The VST3, AU and LV2 workflows passed on the
[1.6.19 tag](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#automated-checks-on-the-tag).
For tools that follow upstream releases, see the
[version records](../develop/build.md#supporting-libraries) for each run. A successful workflow can include a
skipped check or an advisory warning.

| Tool and platform | What it checks | Limits and alternatives |
| --- | --- | --- |
| [Shared audio harness](../develop/plugin-testing.md#plug-in-comparisons) · VST3 on macOS, Windows and Linux, AU on macOS, LV2 with lilv on Linux | `vst3.harness`, `au.harness` and `lv2.harness` compare filters, latency, tails and block patterns with direct convolution and the command line. | These drive the plug-in APIs. A real host can negotiate different channels or restore a project in another order. |
| [Adapter and lifecycle tests](../develop/plugin-testing.md#lifecycle-sequences-plug-7) · same formats and systems | Exercise host calls in sequence, including rate changes, bypass, replacement, save and restore. [Upgrade tests](status.md#compatibility-guarantees) reuse saved files from older releases. | Only the recorded cases and modelled sequences are covered. |
| [Load timing](../develop/plugin-testing.md#load-timing-perf-9) · all three formats | Measures how long loading holds the caller and whether audio callbacks finish in time. | Busy machines and unoptimised builds can leave the run unqualified. |
| [Steinberg validator](../develop/plugin-testing.md#vst3-tests) · VST3 SDK 3.8.1 on the 1.6.19 tag | Default and extensive checks, including 32-bit Windows. | The separate Windows x86 VSTHost 1.58 startup test can skip if a verified copy is unavailable. On the 1.4.71 tag it failed once, with no Convolver log, and passed when started again (TEST-9). |
| [Steinberg sample hosts](../develop/host-testing.md#steinbergs-sdk-hosts) · VST3, Linux, SDK 3.8.1 evaluation | `audiohost` loaded the plug-in but never activated the buses and could report success after a load failure. `editorhost` only opens the editor and waits for it to close. | Neither establishes an audio pass. Use the validator and pluginval for unattended checks. |
| [pluginval](../develop/plugin-testing.md#pluginval) · VST3, AU, LV2 | Strictness 10 on the stable release (1.0.4 in October 2026). The 2.0.0-beta3 run added VST3 acceptance with a loaded filter. | Beta validation is advisory. VST3 acceptance is required on pluginval 2 and skipped on 1. AU and LV2 validation runs without a filter. No 32-bit Windows pluginval. |
| [Editor tests](../develop/plugin-testing.md#vst3-tests) · VST3 on Windows, macOS and Linux, [AU on macOS](../develop/plugin-testing.md#audio-unit-tests) | `vst3.editor`, `window.*` (Linux) and `au.editor` exercise the plug-in windows. | The [Windows host checks](../develop/host-testing.md#the-windows-window-in-a-host) also need a person to try keyboard focus and a screen reader; 1.5.0 had both with Narrator. |
| [auval and AU tests](../develop/plugin-testing.md#audio-unit-tests) · macOS | Strict validation, bundle, lifecycle and editor checks. [1.6.19 passed](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test) on its Intel Audio Unit despite “Audio fault” messages from auval during validation. | [AVAudioEngine](../develop/plugin-testing.md#avaudioengine-render) checks actual offline renders, including GarageBand's order of calls. Live timing still needs a host. |
| [lv2lint, lilv and lv2apply](../develop/plugin-testing.md#lv2-tests) · Linux | lv2lint checks each LV2 plug-in. The lilv harness supplies the features needed for audio and state. | **lv2apply 0.24.22 crashes.** It lacks the required `urid:map` feature. Use the harness or [Jalv](#jalv-and-pipewire). |
| [REAPER script](../develop/host-testing.md#reaper-from-one-command) and [Mac smoke test](../develop/host-testing.md#smoke-test-for-a-release) · macOS | REAPER 7.86 passed eight scripted checks per run. The [1.5.0 smoke test](../archive/reviews/2026-12-27-release-evidence-1.5.0.md#host-smoke-test), an extended run with the window walkthrough, passed 31 automatic checks and 57 guided observations, with twelve skipped. The [1.6.19 run](../archive/reviews/2026-12-29-release-evidence-1.6.19.md#host-smoke-test) passed 49 automatic checks and the window by script; its answers by hand were not observations. | [A soak on 0.18.23](../archive/reviews/2026-11-25-host12-reaper-soak.md) saw no new underruns, but the device may never report them. Listening remains open. |

## Gaps

- The [setup steps for Ableton Live, Cubase, FL Studio, Logic Pro and
  Nuendo](../use/add-to-a-track.md#in-some-common-hosts) come from their
  manuals. There is no recorded pass for them here. The [ZestBay 1.5.2 notes](../use/plugin-hosts.md#zestbay)
  come from inspection only. It offers no way to supply a filter.
- [Linux desktop checks](../../TODO.md) remain for a release package on a real desktop, the Jalv and
  Carla windows and real sound hardware. Qtractor's virtual machine run
  used no physical sound card.
- [Outstanding checks](status.md#what-the-tests-do-not-establish) include
  VoiceOver, NVDA
  and the remaining listening checks. [Other configuration readers](../use/other-programs.md)
  are a separate compatibility question.
