<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Archived test results

Look here for the measurements from a particular host session or benchmark.
Each folder names the date and the test. The linked reports give the setup
and limits of each observation.

| Run | Files and scope |
| --- | --- |
| [6 November · HOST-1 CLI baseline](2026-11-06-host-1-baseline/) | Stereo and six-channel reference renders used in the [first REAPER session](../reviews/2026-11-06-host1-reaper.md). |
| [7 November · HOST-1 REAPER crossover](2026-11-07-host-1-crossover/) | Measurements for the failed restore on `5d188a7` and the successful retest on `c3dbf0d`. Filenames identify the PR heads. See the [crossover retest](../reviews/2026-11-07-reaper-crossover-retest.md). |
| [7 November · HOST-1 Audacity exports](2026-11-07-host-1-audacity/) | Seven comparisons, unmatched tail lengths and input provenance from the [Audacity 4.0.2 session](../reviews/2026-11-07-host1-audacity.md). |
| [7 November · VST3-16 latency trace](2026-11-07-vst3-16-trace/) and [8 November · acceptance](2026-11-08-vst3-16-acceptance/) | Impulse positions and per-channel offsets on the trace and fixed builds. Renders aligned even when REAPER had stale latency during playback. See the [trace](../reviews/2026-11-07-vst3-16-reaper-trace.md) and [immediate-change retest](../reviews/2026-11-08-vst3-16-reaper-acceptance.md). |
| [8 November · PERF-2 engine comparison](2026-11-08-perf-2-engine/) | Five rounds on the Apple M5 Max, 450 rows comparing v0.12.12 and the 0.13.0 candidate. The stress output includes the two offline soaks. See [machine, timing method and sample-count limitation](../../develop/fft-measurements.md#on-apple-silicon). |
| [8 November · REL-6 load timing](2026-11-08-rel-6-load-timing/) | Source verification, summary and individual callbacks for all 24 cold/warm AU and VST3 cases on 0.12.5. The [qualification record](../reviews/2026-11-08-rel6-qualification.md) gives the limits and machine conditions. |
| [8 November · REAPER and GarageBand 0.12.5](2026-11-08-hosts-0.12.5/) | Stereo impulse alignment in the [REAPER window check](../reviews/2026-11-08-host1-reaper-window.md) and three [GarageBand export comparisons](../reviews/2026-11-08-au4-garageband.md), including the normalized export that differed. |
| [8 November · PLUG-31 preset names](2026-11-08-plug-31-preset-names/) | Filter names in all 21 packaged VST3 presets checked alongside the [REAPER save and reopen session](../reviews/2026-11-08-plug31-reaper.md). |
| [8 November · preview 0.12.8](2026-11-08-hosts-0.12.8/) | REAPER, GarageBand and Audacity render comparisons. Audacity exported identity after the echo was chosen. See the [partial qualification](../reviews/2026-11-08-v0128-host-checks.md). |
| [22 November · HOST-11 REAPER](2026-11-22-host-11-reaper/) | Transport and plug-in state before saving and after reopening 0.18.10 in a new process. See the [eight-check result](../reviews/2026-11-22-host11-reaper-run2.md). |
| [22 November · live session 0.18.10](2026-11-22-hosts-0.18.10/) | Render comparisons, finite-sample and peak checks, and saved versus restored settings. The [session report](../reviews/2026-11-22-live-session-0.18.10.md) explains the silent Audacity exports, the GarageBand metronome and the compatibility renders. |
| [25 November · HOST-12 REAPER soak](2026-11-25-host-12-reaper-soak/) | Host readings from separate 120 s and 1,800 s runs with 0.18.23. The device reported zero as its last audio underrun time throughout. See the [30-minute run and reporting limitation](../reviews/2026-11-25-host12-reaper-soak.md). |
| [18 December · VSTHost 1.57 and 1.58](2026-12-18-vsthost-parameters/README.md) | Windows x86 VST3 playback, reverb tails and the parameter IDs delivered after editor and host changes. |
| [19 December · Carla 2.5.10 VST3 project saves](2026-12-19-carla-vst3-save/README.md) | Rack power, Bypass, reopened audio and the same edits in JUCE 7 and 9. |
| [19 December · Option E window design](2026-12-19-option-e-design/README.md) | The agreed window measured with each system's own controls on macOS and Windows: sizes, accessible names, contrast, the walkthrough's 63 checks and pictures, for checking the production window against. |
| [20 December · EDGE-21 paced playback](2026-12-20-edge-21-paced-playback/README.md) | Music streamed in real time through `convolver-stream` while a browser applied seven changes: timings, bit-identical Identity sections and the steps near each change. |
| [20 December · EDGE-2 response analysis cost](2026-12-20-edge-2-response-cost/README.md) | `--inspect` and `--inspect --response` on PERF-3's workloads at 48 and 96 kHz: plain inspection no slower, the analysis's time and memory. |
| [20 December · EDGE-27 decay times](2026-12-20-edge-27-decay-times/README.md) | How the rule for giving EDT, T20 and T30 was chosen on synthetic and measured responses, frozen, and checked once on 644 held-out responses from four published datasets. |
| [21 December · 1.4.53 window checks](2026-12-21-window-check-1.4.53/) | Logs, keyboard and parameter readings, and selected pictures from the [Mac and Windows sessions](../reviews/2026-12-21-window-check-1.4.53.md). |
| [22 December · Linux window trial](2026-12-22-linux-window-trial/README.md) | The throwaway programs, scripts and pictures behind the [Linux window plan](../../project/plans/2026-12-22-linux-plugin-window.md#trial-of-22-december-2026): GTK 3, GTK 4, Qt 6 and web-page controls from a second process in a plain X11 window. |
| [22 December · Linux window prototype in Ardour](2026-12-22-linux-window-ardour/README.md) | The [Linux window](../../project/plans/2026-12-22-linux-plugin-window.md#one-opening) prototype used by hand in Ardour 8.4 and an unreleased snapshot of its source under a virtual display, and in the tests' host under XWayland: what worked, the three findings that changed its design, and what still needs a person at a desktop. |
| [24 December · Linux window, Qt program beside VSTGUI](2026-12-24-linux-window-vstgui-trial/README.md) | The [Linux window](../../project/plans/2026-12-22-linux-plugin-window.md#decisions) prototype's Qt window program and a throwaway VSTGUI view with the same controls, in a plain X11 host, Ardour 8.4 and an unreleased snapshot: opening, the file dialog, keyboard, screen reader, a crash in the window, a full X server, the libraries each needs. The patch and pictures. |
| [24 December · Linux window under Mutter and KWin](2026-12-24-linux-window-managers/README.md) | The [Linux window](../../project/plans/2026-12-22-linux-plugin-window.md#the-windows-place-and-the-keyboard) prototype's automated journey under GNOME's and KDE's window managers and with GTK's file dialog: what passed, the keyboard fault found with GTK's dialog, and what still needs a real desktop session. |
| [25 December · Linux window, GTK 4 face beside Qt 6](2026-12-25-linux-window-gtk4-face/README.md) | The [Linux window](../../project/plans/2026-12-22-linux-plugin-window.md#the-two-faces-side-by-side) prototype's GTK 4 face through the same automated journey as the Qt 6 face, under Openbox, Mutter and KWin: what each needed, measured side by side, with pictures |
| [26 December · Linux window in Wayland sessions and three hosts](2026-12-26-linux-window-desktops/README.md) | The [Linux window](../../project/plans/2026-12-22-linux-plugin-window.md#what-step-1-checks-in-real-hosts) prototype's two faces in GNOME's and KDE's Wayland sessions, in Ardour, Carla and Qtractor, with the desktop portal's file dialog and with Orca, all on a cloud machine: what passed, one fault fixed in the Qt 6 face, what stays open, and what needs a real desktop |
| [22 December · Ardour 9.11](2026-12-22-ardour-9.11/README.md) | The headless Ardour test on Ardour 9.11 and on the withdrawn 9.12 tag, built from source, the old releases' workarounds checked one by one (export retry, hand-set pins, MIDI patch files), and the test's description for Ardour 8.4 and 9.0. |

In the host files, `~` stands for the tester's home directory and
`<scratch>` for the temporary build directory. Where several render
comparisons share one file, each section starts with the original filename.

The original PERF-2 CSV had CRLF line endings and SHA-256
`838dc4b69a7cf7b857a15795eeb2cc9bbf6f4546335f1e1291be5e541af802a1`.
The archived CSV uses LF and preserves every field and row in order.
