<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The Linux plug-in window

For jrp, who chooses the toolkit after step 1, and for whoever builds the
Linux window (VST3-13, LV2-6). Written on 22 December 2026 from a trial in a
cloud container and from the toolkits' own sources; it revisits the Linux
part of the [plan of 10 November 2026](2026-11-10-windows-linux-plugin-windows.md).
jrp chose on 22 December 2026 to prototype the window as a separate window
program with Qt 6, GTK 4 and web faces
([decision](../decisions.md#direction)): that is step 1 below, PLUG-112.

**In short:** Build the Linux window from the desktop's own controls, Qt 6 or GTK 4, in a small program of its own, which the plug-in starts and the host shows inside its plug-in window. Prove that in real hosts with a three-control prototype before writing the full window. VSTGUI stays the fallback, not the first choice.

## Toolkit

Use the desktop's own controls, from Qt 6 or GTK 4, in a separate small program that is never loaded into the host. Qt 6 is slightly ahead in the trial, and step 1 settles it. The plug-in starts the program when the host opens the plug-in window and passes it the host's window. The program shows ordinary desktop buttons, fields, sliders and lists there.

The reasons, in the project's priority order:

- **Robustness.** No toolkit runs inside the host, so nothing can clash with the host's own GTK or Qt, and a fault in the window cannot stop the audio. The plug-in links no desktop libraries, so it still loads on a machine with no desktop. If the program is missing or fails, the host's own controls remain and Status says why.
- **Intuitiveness and accessibility.** The controls are the desktop's own: its theme, dark mode, text size, keyboard habits, input methods and file dialog. The Orca screen reader reads them as it reads any desktop program. A drawn window gives none of this on Linux.
- **One window for every format.** The same program serves VST3, LV2 and later CLAP. Each format needs only a few hundred lines of glue.
- **It matches decisions already made.** jrp chose native controls with the layout policy in shared C++ on 21 December 2026. Qt or GTK is the third native toolkit under that policy.

### Qt 6, GTK 4 or GTK 3

Qt 6 and GTK 4 both do the job, and the trial puts Qt 6 slightly ahead. GTK 3 comes third because its maintenance ends first.

| Measure | Qt 6 Widgets | GTK 4 | GTK 3 |
| --- | --- | --- | --- |
| Licence | LGPL 3, GPL 2 or GPL 3, at our choice | LGPL 2.1 or later | LGPL 2.1 or later |
| Written in | C++ | C | C |
| Maintained | The current major version, no end announced | Until GTK 6 is released | Until GTK 5 is released, which has no date |
| X11 | Supported, not deprecated | Deprecated since 4.18, kept for all of GTK 4's life, removed in GTK 5 | Supported |
| Wayland | Native | Native | Native |
| Sitting in a host's X11 window, in the trial | Worked by moving an ordinary window in. Its documented way, a foreign parent, hid the controls from screen readers | Worked by moving an ordinary window in. It has no widget for this | Worked by moving an ordinary window in. Its widget for this, GtkPlug, hid the controls from screen readers |
| Time to show and memory, in the trial | 31 to 38 ms, 24 MB | 100 ms, 71 MB with its plain renderer | 84 ms, 55 MB |
| When the host's window went first, in the trial | Exited with a message | Stopped on an internal check | Warned |
| In Ubuntu 22.04, 24.04, 26.04 | 6.2.4, 6.4.2, 6.10.2, in the optional `universe` section | 4.6.2, 4.14.2, 4.22.2, in `main` | 3.24.33, 3.24.41, 3.24.52, in `main` |
| Already installed on | KDE Plasma 6 desktops | GNOME desktops, Ubuntu's default included | Nearly every desktop, because Firefox uses it |
| Looks at home on | KDE. Plainer on GNOME | GNOME. Plainer on KDE | GNOME and most others |

For Qt 6: it is C++ like the rest of Convolver, its X11 support is not being withdrawn, it was the quickest and lightest in the trial, and it ended cleanly when the host's window went first. For GTK 4: it is already on Ubuntu's default desktop, where Qt 6 is one package away, and it looks at home on GNOME.

Qt 6 needs no licence change. Its base libraries are offered under GPL 2 as one of three choices, as the SPDX line in their headers states, so a GPL-2.0-or-later program can use them.

Which desktops Convolver's Linux users run is not known, and it decides between the two. Step 1 builds both faces and keeps pictures of each on GNOME and on KDE.

### Other frameworks

Only Qt and GTK give the desktop's own accessible controls on Linux. The rest fall into four groups. This table is from general knowledge, except JUCE and iPlug2, which the windows plan of 10 November 2026 checked.

| Frameworks | What they are on Linux | Why not here |
| --- | --- | --- |
| wxWidgets | A wrapper over GTK 3 | A layer over GTK with nothing gained |
| FLTK, Dear ImGui, Slint, egui | Toolkits that draw their own controls | No desktop theme, and screen-reader support absent or partial. jrp set drawn interfaces aside on 21 December 2026 |
| JUCE, iPlug2, DPF, VSTGUI | Plug-in frameworks that draw their own controls | No screen readers on Linux. JUCE's licence is AGPL 3 or paid, and iPlug2 has no supported Linux plug-ins |
| Electron, Tauri, Flutter | Web or drawn application stacks | Tauri uses WebKitGTK on Linux, which is route 2 below. Electron ships a whole browser |

## VSTGUI on Linux

VSTGUI is good enough to put a drawn window in an X11 host today. It is unlikely to reach what this project asks of a window, and its Linux side shows no sign of being finished. Checked in `steinbergmedia/vstgui` at commit `1dceb34` (8 November 2026), newest release 4.15.1 (15 July 2026):

| Point | What the source shows |
| --- | --- |
| Status | The README lists Windows, macOS and iOS as supported and Linux as "Linux (Preview)". The Linux code dates from 2017. |
| Activity | Commits touching the Linux code: 55 in 2018, then 3 in 2023, 5 in 2024, 17 in 2025 and 10 in 2026. The whole library had 24 commits in 2026. |
| Screen readers | None on any system. No accessibility code exists in the library. |
| Controls | All drawn. Text fields and menus on Linux are VSTGUI's generic ones, not the desktop's. |
| File dialog | Runs `/usr/bin/zenity` or `/usr/bin/kdialog` and waits for it. With neither at that path there is no dialog. |
| Wayland | Added in 4.15.0 behind a build switch, with the VST 3.8 Wayland interfaces. Tooltips, drag and drop, key text and mouse position are still marked to do. |
| Libraries | Twelve, linked into the plug-in: X11, xcb and four xcb helpers, xkbcommon and xkbcommon-x11, GLib, cairo, Pango, fontconfig and FreeType. |

Steinberg will keep it building, because the VST3 SDK's examples use it. But nine years after the Linux code began the README still calls it a preview, and the library has no accessibility even on the systems it supports. It will stay a toolkit for drawn windows on X11.

The window has also outgrown the stop-gap that VSTGUI was chosen for in October. It was estimated at 800 to 1,200 lines then. The macOS window is now about 4,900 lines and the Windows one about 4,700, with a plot, tables and a scrolling workspace. A third copy drawn by hand in VSTGUI would be the least capable of the three and the most work to keep in step.

## Other convolvers on Linux

Neither BruteFIR nor Hang Loose Convolver uses a native Linux toolkit. Both are run as engines more than as plug-ins, and that shapes how they are controlled.

| Program | How it is controlled on Linux | Source |
| --- | --- | --- |
| BruteFIR 1.0o (9 August 2016, its newest) | No window at all. A text configuration file starts it. Its `cli` module then takes typed commands to change filters, attenuation and delay, over a TCP port by telnet, a serial line, a pipe or a local socket. Other people's programs drive that interface. | Its own source and `brutefir.html`, from Ubuntu's source package |
| Hang Loose Convolver | A JUCE program, so its window is drawn by JUCE on X11. The maker's pages say it runs with its own window, or headless with a browser page, or embedded, and has a REST interface. They list Ubuntu 20.04.5 and Raspberry Pi OS. | The maker's product pages, read through a search on 22 December 2026 |

I could not open the Hang Loose pages directly from here, and could not confirm that its VST3 plug-in ships for Linux.

The lesson is about the engine, not the plug-in. People who run a convolver all day on a Linux box reach it through a browser page or a text interface. Convolver already has that start: the experimental `convolver-stream` takes commands over a socket and has a browser page (EDGE-21). A plug-in inside a host is a different case, because the host owns the window.

## How the window fits together

```mermaid
flowchart LR
    subgraph host["Host process, such as REAPER, Ardour, Qtractor or Carla"]
        window["The host's plug-in window<br>An X11 window that the host owns, sizes and closes"]
        plugin["Convolver plug-in<br>VST3, LV2 or CLAP glue<br>No toolkit and no desktop libraries"]
    end
    subgraph program["Window program, a process of its own beside the plug-in"]
        controls["Native controls, Qt 6 or GTK 4<br>read by the Orca screen reader"]
        model["Shared window model<br>the C++ that decides what the macOS<br>and Windows windows show"]
    end
    plugin -- "starts the program, then a socket pair:<br>status, meters, plot, chosen file, settings" --- controls
    controls -- "draws its controls inside<br>the host's window (X11)" --> window
    controls --- model
```

The toolkit runs in its own process, never inside the host: two processes
and one socket pair.

The plug-in starts the window program when the host opens the plug-in window, and the program places its controls in that window. If the program exits or fails, the plug-in keeps playing and the host's own controls remain.

The messages already exist. The Audio Unit's window talks to its unit through nine encoded properties, because a Mac host may run the two in different processes: the report, the diagnostics text, a file to load, the meters, the response and four small signals. Their encoders and decoders are portable C++ with tests. The Linux window program uses the same messages over the socket, plus the four settings.

`convolver-stream` already works this way. It takes its commands over an inherited socket pair, and its browser page is a separate front end.

## Trial of 22 December 2026

The riskiest part works in a small trial: controls from a second process appear inside a plain X11 window, take clicks and typing, and show a screen reader their full list. The trial ran both faces the window program could have, native GTK 3 controls and a web page in a WebKitGTK view.

The stand-in host is a bare Xlib window with no embedding support, the worst case. It starts the window program with its window's id and a socket. A script clicks **Choose Filter…** and **Bypass**, types `-3.5` in the Gain field, then reads the accessibility interface that Orca reads.

| Measure | GTK 3 controls | Web page in WebKitGTK |
| --- | --- | --- |
| Appears inside the host's window | Yes | Yes |
| Clicks and typing arrive | Yes | Yes |
| Typing once the pointer has left it | Only after the window takes the keyboard focus on a click | The same |
| What a screen reader is offered | Label, push button, check box, text field, slider | The same, and the fields carry their names |
| Time from start to shown | 84 ms | 757 and 1,014 ms in two runs |
| Memory while open | 55 MB, one process | 286 and 296 MB, three processes |
| In the default install of Ubuntu 22.04 | Yes, GTK 3.24.33 | No: WebKitGTK 4.1 is in the optional `universe` section there. Ubuntu 24.04 and 26.04 carry it in `main` |

Conditions: an Ubuntu 24.04 container, a virtual X display with the Openbox window manager, GTK 3.24.41, WebKitGTK 2.52.6 drawing in software with its sandbox off. Memory is each process's proportional share.

GTK 4 (4.14.5) passed the same checks by the same method. It showed in 100 ms using 71 MB with its plain renderer, and in 805 ms using 225 MB with its default OpenGL renderer, which drew in software here. Its list for a screen reader was complete, though the check box's name kept its underscore. When the stand-in host closed first, GTK 4 stopped on an internal check, so the program must leave the host's window before the host destroys it.

Qt 6 (6.4.2, Widgets) passed them as well, showing in 31 to 38 ms and using 24 MB. Its documented way into another program's window, a foreign parent, left the screen reader's list empty. Moving the window in, as for GTK, gave the full list with the fields named. It drew in Qt's built-in style, because the container has no desktop theme.

Two findings shaped the design. GTK's own embedding widget, GtkPlug, stays hidden in a host without embedding support and keeps its controls out of the screen reader's list. An ordinary GTK window moved into the host's window does neither. And the keyboard focus needs care in either face.

Not tried: a real host, Orca itself, drag and drop, resizing, a scaled display, the file dialog, two instances, or a Wayland session. Step 1 below covers them. The trial's programs, scripts and pictures are [archived](../../archive/test-results/2026-12-22-linux-window-trial/README.md).

## Routes compared

Six routes, the recommended one first. Line counts are estimates from the macOS and Windows windows, not measurements.

| Route | Where the controls run | Controls | Screen reader | Formats served | Main cost or risk |
| --- | --- | --- | --- | --- | --- |
| **1. Native window program, Qt 6 or GTK 4** | Own process, shown in the host's window | The desktop's own | Yes, in the trial | VST3, LV2, CLAP | A third native window to keep in step, about 3,500 to 4,500 lines. Keyboard focus needs testing host by host. |
| 2. Web page in the window program | Own process, shown in the host's window through WebKitGTK | HTML | Yes, in the trial | VST3, LV2, CLAP, and the page could serve `convolver-stream` | About a second to open and 290 MB. WebKitGTK is not on every desktop, and brings three processes, its own sandbox and its own graphics path. |
| 3. Web page in the user's browser | The browser, from a page served on 127.0.0.1 | HTML | The best supported on Linux | Anything, including boxes with no screen | Not in the host's window, so a VST3 host has nothing to open. A listening port for each instance. A browser cannot hand over a file's path, so the page needs its own file list. |
| 4. VSTGUI view | Inside the host | Drawn | None | VST3 only | Twelve desktop libraries in the plug-in, a file dialog that needs Zenity or KDialog, Linux still a preview. |
| 5. GTK or Qt loaded into the host | Inside the host | The desktop's own | Yes | VST3, LV2 | Clashes with the host's own toolkit copy, a known crash cause. Set aside in October and November. |
| 6. Keep the host's controls | The host | The host's | The host's | LV2 where the host shows a file chooser | No new code. VST3 on Linux still needs a prepared preset to load a filter. |

### Native controls or a web interface

Routes 1 and 2 share everything except the face: the same process, the same messages, the same way into the host's window. The trial ran both. Judged in the project's priority order:

- **Robustness** favours native controls. They are one process using the desktop's own toolkit. WebKitGTK adds two more processes, a sandbox of its own and a graphics path of its own. In the trial it needed its sandbox off and drew in software.
- **Intuitiveness** favours native controls. They follow the desktop's theme, text size and keyboard habits. A page looks like a page.
- **Performance** favours native controls: 31 to 100 ms and 24 to 71 MB across the three toolkits, against about a second and 290 MB.
- **Maintainability** favours the page. It would be smaller, perhaps 1,500 to 2,500 lines. One page could serve Linux plug-ins and the stream tool, so the project would keep three front ends, not four. And jrp could open the same page in Safari on his Mac. A native Linux window can be seen only in pictures from CI or in a Linux virtual machine.

The priorities put robustness first and maintainability last, so the recommendation is native controls for the plug-in window. That is a judgement jrp may weigh differently: if reviewing the Linux window from the Mac, or one page shared with the stream tool, matters more than native feel and speed, route 2 is sound and the trial supports it.

Route 3 is the right interface where there is no host window at all: `convolver-stream`, a PipeWire filter, a box with no screen. That is what Hang Loose Convolver does when headless. It is EDGE-21's work and already has a first page. It does not give someone in REAPER or Ardour a plug-in window, so it complements routes 1 and 2 and does not replace them.

Step 1 keeps both faces, so the choice between routes 1 and 2 can be made on evidence from real hosts.

## Steps

Each step is its own pull request. Step 1 touches no macOS or Windows code and ships nothing, so it need not wait for the window work in progress there.

| Step | Delivers | Checked by | When |
| --- | --- | --- | --- |
| 1. Prototype | The window program with the top line only: what plays, **Choose Filter…**, **Bypass** and the refusal text. VST3 glue that starts it, places it in the host's window and answers its messages. Three faces: Qt 6, GTK 4 and the web page. An opt-in build. | CI under a virtual X display: open, click, type, close, reopen, two instances, the host closing first, the program killed. The accessibility list as Orca reads it. Pictures kept. Then REAPER, Ardour, Qtractor and Carla on a Linux desktop: keyboard focus, resizing, a scaled display, the file dialog, XWayland. | Started 22 December 2026 (PLUG-112) |
| 2. Choose | jrp picks the face from step 1's record, or falls back to VSTGUI if neither sits reliably in REAPER and Ardour. | The record of step 1 | After step 1 |
| 3. The small VST3 window | The stable frame without its middle: the top line, and the playback bar with Gain, Gain mode, Mix and Latency. The program in the Linux package, the install and window guides, the Status advice. | The VST3 adapter and audio comparisons with and without the window. A clean desktop, and a container with no display. The first-use examples in a real host, a refusal, and a project reopened without its files. | After step 2 |
| 4. LV2 | The same program from an LV2 window, for hosts that embed one. | Jalv, Carla, Qtractor and Ardour. The plug-in with no window, PipeWire included, unchanged. | After step 3 |
| 5. The workspace | Response, Speakers and Details between the two bars, from the shared window model. | The window model's tests, pictures and the accessibility list in CI, the same host journeys as macOS and Windows. | Once the stable frame, filter banks and the Outputs panel have settled on macOS and Windows |
| 6. CLAP | The same program from the CLAP adapter. | With that adapter's checks. | When CLAP resumes |

Step 3 alone closes the gap that matters most: on Linux, VST3 has no way to choose a filter file from disk today. Steps 3 and 4 are VST3-13 and LV2-6 in the open-work list.

## Risks and the fallback

The fallback is route 4, a small VSTGUI view, if step 1 cannot make either face behave in REAPER and Ardour. Step 1's VST3 glue carries over to it.

- **Keyboard focus.** In the trial, typing followed the pointer until the window took the focus itself. Hosts differ, and REAPER is already known to take Space, Return and Escape from the macOS and Windows windows (VST3-47). This is the first thing step 1 tests.
- **Hosts with no X11 window to give.** A host that runs natively on Wayland offers VST3's Wayland route, which only code inside the host can use. The window does not appear there and the host's controls remain. Studio One is the one such host known to this plan. REAPER, Ardour, Qtractor, Carla and Bitwig are expected to give an X11 window, and step 1 records what each offers.
- **Starting a program from inside a host.** The plug-in starts it directly, never through a shell, from its own package folder, and must collect it when it ends whatever the host does with child processes. A host in a sandbox runs the program in the same sandbox, which then needs the toolkit inside it. Both are step 1 tests.
- **Drag and drop.** A file dropped on a window inside another program's window may not arrive in every host. **Choose Filter…** and Recent do not depend on it.
- **The toolkit's remaining life.** Qt 6 has no announced end. GTK 4 is maintained until GTK 6 and keeps X11 until then. If the chosen one goes, the window program's face changes and the plug-ins do not.
- **Nobody on the project runs a Linux desktop.** CI can keep pictures and read the accessibility list on every change. The real-host checks need a Linux virtual machine on jrp's Mac or a tester, as the open LV2 host checks already do.
- **A third window to keep in step.** Each change to the macOS and Windows windows then has a Linux part. Step 5 waits for the layout to settle for that reason.

### X11's future

X11 is leaving as a desktop session, not as the way plug-in windows are hosted. GNOME 50 removed its X11 session and runs X11 programs through XWayland, the X server that Wayland desktops keep for them. The plug-in formats still hand over an X11 window: it is VST3's and LV2's embedded window type on Linux, and hosts on a Wayland desktop provide it through XWayland. VST 3.8 added a Wayland route in 2025, which one host is known to use.

So any embedded Linux plug-in window built now is an X11 window, VSTGUI's and JUCE's included. This design keeps that dependence small: one place in the window program puts its window into the host's. Qt 6 and GTK 4 also run natively on Wayland, so if hosts move, the program can open as a window of its own there and the controls stay as they are.

## Decisions

jrp chose on 22 December 2026 to start step 1 as described: the prototype
of the window as a separate window program, with Qt 6, GTK 4 and web faces
(PLUG-112). It ships nothing. Still open, for step 2, with step 1's record
in hand:

1. **The route and the face.** Route 1 with Qt 6 or GTK 4, or route 2, the
   web page in the same program; or the fallback, route 4. Whichever is
   chosen replaces the choice of 25 October 2026, VSTGUI as a stop-gap,
   which the plan of 10 November kept.
2. **The toolkit as a requirement of the Linux window.** It is the
   desktop's copy, not shipped. Without it the plug-in still loads and
   plays, and the host's controls remain. The Linux package gains a second
   program beside each plug-in.
3. **One plan for the two items.** The
   [Linux filter chooser plan](https://github.com/jrp2014/convolver/pull/770)
   of 21 December 2026, in pull request 770, plans VST3-13 and LV2-6 and
   recommends a small VSTGUI view with a desktop-portal file dialog.

### How this sits with pull request 770

The two plans agree on what to build first and how to test it: a small window with **Choose Filter**, what plays and a refusal that says what still plays, proven in REAPER and Ardour. They differ on where the controls run.

- Pull request 770 sets aside a separate program because it would have to find the right instance and carry choices back across a process boundary. Here the plug-in starts the program itself and hands it a socket, so there is nothing to find, and the messages are the Audio Unit window's.
- Its preferred file dialog, the desktop portal, would have to be written by hand against D-Bus inside the plug-in. A toolkit's own file dialog can use the portal with no D-Bus code of ours.
- Its VSTGUI view serves VST3 only and has no screen-reader support. The window program serves every format.

Pull request 770 holds the claim on VST3-13 and LV2-6, so the prototype has an item of its own, PLUG-112, and leaves those two items' text alone.

### How this sits with earlier decisions

- **21 December 2026, native controls with the layout policy in shared C++.** Consistent: Qt or GTK is a third native toolkit, and the window model is linked into the window program.
- **21 December 2026, a custom vector interface is too much accessibility work.** This is the case against VSTGUI on Linux, where it has no accessibility at all.
- **21 December 2026, a WebView is worth a prototype only if demand justifies it.** Route 2 is that prototype. Step 1 includes it at small cost because the two faces share everything else.
- **24 October and 10 November 2026, no GTK or Qt inside a host.** Kept: the toolkit never enters the host's process.
- **10 November 2026, the Linux window waits until Linux VST3 users ask.** Step 1 runs ahead of that, as it ships nothing and settles the route; steps 3 onwards still wait for jrp's word.

## Sources

Read on 22 December 2026.

- [steinbergmedia/vstgui](https://github.com/steinbergmedia/vstgui) at commit `1dceb34`, cloned: `README.md`, `vstgui/CMakeLists.txt`, `vstgui/lib/platform/linux/`, the tags and the commit history.
- [steinbergmedia/vst3_pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces) at commit `4f547e8` (VST 3.8.1), cloned: `gui/iplugview.h` and `gui/iwaylandframe.h`.
- [BruteFIR 1.0o source](http://archive.ubuntu.com/ubuntu/pool/universe/b/brutefir/brutefir_1.0o.orig.tar.gz) from Ubuntu's archive: `CHANGES`, `brutefir.html` and `bflogic_cli.c`. Its own site could not be reached from here.
- Hang Loose Convolver: the maker's pages [HLC Application](https://accuratesound.ca/hlc-application/) and [HLC Embedded](https://accuratesound.ca/hlc-embedded/), and its [JUCE Marketplace entry](https://marketplace.juce.com/products/hang_loose_dsp_software_suite), read through a web search only. The sites could not be opened from here.
- [VST 3.8.0 release notes](https://steinbergmedia.github.io/vst3_dev_portal/pages/Versions/Version+3.8.0.html), through a web search: Wayland support contributed with Studio One.
- GTK's plans, through a web search: [the X11 backend's deprecation in GTK 4.18](https://www.phoronix.com/news/GTK-X11-Now-Deprecated), and [GTK 4 keeping X11 until its end of life](https://discourse.gnome.org/t/deprecated-x11-backend/30510). GNOME's [X11 session removal](https://blogs.gnome.org/alatiera/2025/06/08/the-x11-session-removal/).
- Qt 6.4.2 as Ubuntu 24.04 packages it: the SPDX line in `QtWidgets/qwidget.h`, `QtGui/qwindow.h` and `QtCore/qobject.h`, and the package's copyright file.
- Ubuntu's package lists for 22.04, 24.04 and 26.04 at `archive.ubuntu.com`: the GTK 3 and WebKitGTK versions and sections.
- Convolver at `a8846de`: [`plugins/au/view_properties.hpp`](../../../plugins/au/view_properties.hpp), the [windows plan of 10 November](2026-11-10-windows-linux-plugin-windows.md), [live PCM and local control](../../develop/build.md#live-pcm-and-local-control) and [pull request 770](https://github.com/jrp2014/convolver/pull/770).
