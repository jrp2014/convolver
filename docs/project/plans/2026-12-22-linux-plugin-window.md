<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The Linux plug-in window

For jrp, who chooses the toolkit after step 1, and for whoever builds the
Linux window (VST3-13, LV2-6). Written on 22 December 2026 from a trial in a
cloud container and from the toolkits' own sources; it revisits the Linux
part of the [plan of 10 November 2026](2026-11-10-windows-linux-plugin-windows.md).
jrp chose on 22 December 2026 to prototype the window as a separate window
program with Qt 6, GTK 4 and web faces
([decision](../decisions.md#direction)): that is step 1 below, PLUG-112,
which merged on 27 December 2026 (pull request 777). On 26 December 2026
he chose both native faces for the released window, the Qt 6 one
preferred, and dropped the web page ([decisions](#decisions)): step 3
is in the 1.5.0 release (VST3-13), and step 4, LV2, is LV2-6.

**In short:** Build the Linux window from the desktop's own controls, Qt 6 or GTK 4, in a small program of its own, which the plug-in starts and the host shows inside its plug-in window. Prove that in real hosts with a three-control prototype before writing the full window. VSTGUI stays the fallback, not the first choice.

## Toolkit

Use the desktop's own controls, from Qt 6 or GTK 4, in a separate small program that is never loaded into the host. Qt 6 is slightly ahead in the trial, and step 1 settles it. The plug-in starts the program when the host opens the plug-in window and passes it the host's window. The program shows ordinary desktop buttons, fields, sliders and lists there.

The reasons, in the project's priority order:

- **Robustness.** No toolkit runs inside the host, so nothing can clash with the host's own GTK or Qt, and a fault in the window cannot stop the audio. The plug-in links no desktop libraries, so it still loads on a machine with no desktop: the one it uses, the X11 client library libxcb, it loads only when a host opens the window. If the program is missing or fails, the host's own controls remain. Status stops suggesting the chooser when the plug-in no longer offers the window.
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

### The two faces side by side

Both faces are in the prototype since 25 December 2026, written to the same messages and behaviour, and put through the same automated journey under Openbox and under GNOME's window manager. The [record of that day](../../archive/test-results/2026-12-25-linux-window-gtk4-face/README.md) has the whole comparison and pictures. What it adds to the table above:

| Measure | Qt 6 face | GTK 4 face |
| --- | --- | --- |
| Time to show and memory, as built now | 39 to 51 ms, 31 MB | 56 to 83 ms, 28 to 29 MB |
| Where a control is, for a screen reader or a magnifier | On the screen | Within its window only: GTK 4 offers no more |
| Bypass set through the accessibility interface | Yes | Not in GTK 4.14: the keyboard and the pointer set it |
| A fractional scale (150%) | Everything is half as large again | The text is; boxes and margins stay as at 100% |
| Told where its window is when the host's moves | Has to be: about 110 lines | Not needed: GTK asks the X server when it shows a tooltip |
| Under a window manager that composes the screen | Nothing more to do | Stopped at its first picture until told not to wait for the window manager |
| Its file dialog | Qt's own, or GTK's on a GNOME desktop | GTK's own, through a call deprecated since GTK 4.10 whose replacement cannot belong to another program's window |
| Where Qt is set to ask the desktop portal for its dialog | The dialog is another program's window, which the face cannot close when the host hides its window or restores a project. A file chosen in it afterwards is not loaded, and nothing is logged ([26 December](../../archive/test-results/2026-12-26-linux-window-desktops/README.md#the-portals-file-dialog)) | Does not ask the portal |
| What Orca reaches by Tab | Bypass, Details and **Choose Filter…** | The same, and the filter's name |

Five faults were found in the GTK 4 face on the way and fixed: the stopped picture under Mutter, which the journey now brings about under Openbox too and guards with a comparison of what is drawn; Tab stopping at **Choose Filter…**; the program ending when told a file name that is not UTF-8; a graphics driver loaded for a window that Cairo draws, which was two thirds of its memory; and, with GTK 4.22 and not 4.14, the window opening outside what the host shows, because GDK moves it. Three of the five showed only on a newer GTK or under another window manager than the first machine had: the GTK 4 face needs more of a desktop tried than the Qt 6 face has so far. One is left: GDK can end the program with an X error as the host destroys its window (once in 30 here), which writes into the host's output and harms nothing else. On 26 December both faces ran in Ardour, Qtractor and Carla. [The host checks](#what-step-1-checks-in-real-hosts) cover the Wayland and Orca trials and what still needs a real desktop.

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
| Libraries | Twelve by its build files, linked into the plug-in: X11, xcb and four xcb helpers, xkbcommon and xkbcommon-x11, GLib, cairo, Pango, fontconfig and FreeType. Built on 24 December 2026, the plug-in's library named twenty more than it does today. |

A small VSTGUI view with the prototype's controls was built and run beside the Qt window program on 24 December 2026, at jrp's request, in a plain X11 host, Ardour 8.4 and an unreleased snapshot of Ardour ([the record](../../archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md)). It took 318 lines against about 3,200. Four things it did are properties of VSTGUI on Linux that a view could only work round: opening it with the X server's places for clients all taken ended the host, because VSTGUI does not check that its connection opened; its file dialog held the host's window thread, so Ardour's window stood still until the dialog closed; a screen reader was given nothing; and with one of its libraries absent, Ardour's scanner could not load the plug-in. The Qt window program passed each of those checks.

Steinberg will keep it building, because the VST3 SDK's examples use it. But nine years after the Linux code began the README still calls it a preview, and the library has no accessibility even on the systems it supports. It will stay a toolkit for drawn windows on X11.

The window has also outgrown the stop-gap that VSTGUI was chosen for in October. It was estimated at 800 to 1,200 lines then. The macOS window is now about 4,900 lines and the Windows one about 4,700, with a plot, tables and a scrolling workspace. A third copy drawn by hand in VSTGUI would be the least capable of the three and the most work to keep in step.

## Other convolvers on Linux

BruteFIR, the open-source convolution engine, uses no Linux toolkit at all. It is run as an engine, not as a plug-in, and that shapes how it is controlled.

| Program | How it is controlled on Linux | Source |
| --- | --- | --- |
| BruteFIR 1.0o (9 August 2016, its newest) | No window at all. A text configuration file starts it. Its `cli` module then takes typed commands to change filters, attenuation and delay, over a TCP port by telnet, a serial line, a pipe or a local socket. Other people's programs drive that interface. | Its own source and `brutefir.html`, from Ubuntu's source package |

The lesson is about the engine, not the plug-in. A convolver that runs all day on a Linux box is reached through a text interface, as BruteFIR is, or through a page in a browser. Convolver already has that start: the experimental `convolver-stream` takes commands over a socket and has a browser page (EDGE-21). A plug-in inside a host is a different case, because the host owns the window.

### Convolution plug-ins with a window

From the source of four open-source convolution plug-ins, read on 21 December 2026 for the filter chooser proposal that this plan absorbs. It covers the controls each offers; how they behave in Linux hosts was not tested.

| Plug-in and source | How someone chooses | What to take from it |
| --- | --- | --- |
| x42 ZConvolver, `x42/zconvo.lv2` at `05405cb`, README and `lv2ttl/` | One variant offers presets only. The configurable one exposes the impulse response as a writable LV2 path. | Keep presets for collections and a host file control for personal files. Convolver already has both routes in LV2. |
| KlangFalter, `HiFi-LoFi/KlangFalter` at `a91da61`, `Source/UI/IRComponent.cpp` | Click a button to browse. It then shows the file name, channels and duration beside a waveform and channel selector. | Put the result beside the action. Show the active filter and format even if the graph waits. |
| mcfx_convolver, `kronihias/mcfx` at `d7d7d4c`, `mcfx_convolver/Source/PluginEditor.cpp` | The preset menu has separate configuration and WAV choosers. A drop accepts one `.conf` or `.wav`. | Make a configuration as easy to pick as an impulse response. One picker can pass either, plus lists, to Convolver's existing reader. |
| LSP Impulse Responses, `lsp-plugins/lsp-plugins-impulse-responses` at `048e3eb`, `impulse_responses/stereo.xml` | The sample control has preview and load status. A folder list and previous and next buttons support auditioning. | Useful for comparing many impulse responses. Defer automatic audition: a neighbouring file may describe a different speaker layout. |

## Choosing a filter

The window exists first of all so that someone can choose a filter file. This section is carried over from the filter chooser proposal of 21 December 2026 (pull request 770, closed in favour of this plan on jrp's word of 22 December 2026).

### What the host can do today

- **LV2 has a chooser where the host gives one.** A host can turn Convolver's [Filter path](../../use/plugin-lv2.md#lv2-filter-files) into a file chooser. In the [Linux host results](../host-compatibility.md#linux-hosts), Qtractor 1.5.11 played the stereo example this way and reopened it without its files. A headless render in another host says nothing about that host's chooser.
- **VST3 has none.** On Linux the [editor stub](../../../plugins/vst3/editor_none.cpp) returns no view. A host can offer numeric controls and load a prepared preset. Neither supplies a file browser for an arbitrary impulse response, configuration or list. A filter slot would switch between filters already in a bank, and a configuration list picks its own entry to suit the host's rate and channels. Neither fills this gap.

So the VST3 window comes first (steps 1 to 3), and the LV2 window (step 4) is worth building only for hosts whose own chooser falls short. Step 4 starts by finding out which those are.

### What the first window shows

**Choose Filter**, the name and format of the filter that plays, and a status line with the reason and the remedy for a refusal. After a crossover is chosen on a working stereo track, the window names both files, so that it is plain what was refused and what still plays:

```text
[ Choose Filter ]   Playing room.cfg   48 kHz   2 in → 2 out
crossover.cfg needs 6 outputs. The track has 2. room.cfg is still playing.
```

- The wording comes from the shared [window model](../../../portable/window_model.hpp), as on macOS and Windows.
- The dialog opens one file, with an All files choice so that a list with an unusual name can be reached. It accepts the [same inputs as the other windows](../../use/plugin-filters.md#loading-a-filter), a Convolver `.vstpreset` in VST3 included.
- Everything works from the keyboard: Tab reaches each control, the focus is visible, Escape cancels the dialog, and text stays readable at the desktop's scale.
- A dropped file and Recent Filters are shortcuts for later, once the dialog works.

### Opening the file

The window and the file dialog are separate choices. With the window in a program of its own, the dialog is the toolkit's.

| File dialog | Benefit | What could prevent a load |
| --- | --- | --- |
| **The toolkit's own, from the window program** | The desktop's dialog, with its keyboard and screen-reader support, and no D-Bus code of ours. Qt can use the desktop portal (`org.freedesktop.portal.FileChooser`). The GTK 4 prototype uses its own dialog. | The dialog belongs to another process than the host's window, so its place in front of that window, and the focus when it closes, need checking in each host and under XWayland. |
| The desktop portal, called from inside the plug-in | The same dialog without a second process. | Needs hand-written D-Bus calls, a session bus, a portal backend, a parent window handle and URI handling, all inside the host. |
| VSTGUI's stock X11 selector | Least work for a VSTGUI view. | At `steinbergmedia/vstgui` commit `1dceb34`, `x11fileselector.cpp` looks for Zenity or KDialog under `/usr/bin` and reads the result synchronously. Neither installed means no dialog, and waiting on the UI thread may stall the host. |
| A path field | No dialog service at all, and a small fallback when the others are missing. | Pasting a path is awkward and cannot grant access through a sandbox. |

Whatever the dialog, three rules hold:

- **A sandbox may grant one file, not its neighbours.** The plug-in reads the chosen file inside the host's process, and a configuration names impulse responses beside it, as a list names its other entries. A host in a sandbox may be given the chosen file alone. Test the whole folder of examples in a sandboxed host. For a file the plug-in then cannot read, name the missing file and say that the host needs access to its folder. The existing [list checks](../../use/plugin-filters.md#configuration-lists) apply.
- **A cancelled dialog changes nothing**, and a reply that arrives after the window closed, after another choice or after the project was restored is dropped.
- **Nothing in the audio callback** opens a dialog, reads a file or prepares a filter. The chosen path goes to [`Controller::load_file`](../../../plugins/vst3/controller.cpp) on the host's UI thread, as on the other systems. Measure how long a large list holds that thread.

### Without a display

A saved project must load and render with no display, no window program and no desktop libraries installed: a render farm, a container, a host scanning its plug-ins. The window program makes this structural, since the plug-in's library links none of them, and only when a host opens the window does it start the program and load the one desktop library it uses itself (libxcb, for [the holder](#the-holder)). If the plug-in finds no window program, it quietly offers no editor. If no display is named (`DISPLAY` is not set), it offers none either and logs the reason the first time a host asks for one: a host may make an X11 window of its own for a view before it attaches it, and REAPER 7.86 ended with a segmentation fault there when it rendered such a project with no display. A `DISPLAY` that names a display that is not there is not looked into, since that means connecting to it. If the plug-in tries to open a window and cannot load libxcb, it logs the reason. The checks, and what each runs on:

| What must hold | On the package as built | In the build tree |
| --- | --- | --- |
| The plug-in itself needs no desktop library | The package checker refuses a plug-in or tool that names one ([`verify_artifact.py`](../../../scripts/release/verify_artifact.py)), and stock Linux images with no desktop libraries load the packaged library and list its classes ([clean machines](../../develop/releasing.md#publishing-a-preview)) | `window.headless` reads the library's needs and imports |
| No display connection while scanning or playing | The SDK's validator scans and plays the packaged plug-in, with no display and with one named, and the dynamic linker's own list holds no desktop library ([`headless_module.py`](../../../tests/window/headless_module.py), from `package_smoke.py`) | `window.headless`, the same |
| No window program until the window is opened | In those validator runs one process does it all, and the probe below finds no program started | `vst3.editor` counts the plug-in's child processes before and after each opening |
| A project saved on a desktop plays without its filter files | The probe ([`package_probe.cpp`](../../../tests/vst3/package_probe.cpp)) loads the packaged plug-in as a host does, plays a preset whose files are deleted against its own oracle, restores the state that instance saved into a second instance and plays that, with a display named, and fails if its process holds a desktop library or started a program | `vst3.preset` and the adapter tests |
| Without the desktop libraries the sound goes on | The probe's process plays with none of them in it, on a machine that has them; the machines that have none load the plug-in and play nothing through it | `vst3.editor`: with no window program, none that can run, no display named or a host with no run loop, the view is not offered, is refused or shows its note, the log says why and nothing is started. These cases play no audio: the processor's own tests (`vst3.adapter`, `vst3.sync`) run with no window at all |

The adapter tests and audio comparisons are the same with and without the window, and the Status advice is right when no window is offered (`Processor::chooses_files` asks `has_editor()`).

## How the window fits together

```mermaid
flowchart LR
    subgraph host["Host process, such as REAPER, Ardour, Qtractor or Carla"]
        window["The host's plug-in window<br>An X11 window that the host owns, sizes and closes"]
        plugin["Convolver plug-in<br>VST3, LV2 or CLAP glue<br>No toolkit: one plain X11 window<br>while its window is open"]
        model["Shared window model<br>the C++ that decides what the macOS<br>and Windows windows show"]
    end
    subgraph program["Window program, a process of its own beside the plug-in"]
        controls["Native controls, Qt 6 or GTK 4<br>read by the Orca screen reader"]
    end
    plugin -- "starts the program, then a socket pair:<br>a summary of what plays, and the user's requests" --- controls
    plugin -- "puts a plain window, the holder,<br>in the host's window (X11)" --> window
    controls -- "draws its controls inside<br>the holder (X11)" --> window
    plugin --- model
```

The toolkit runs in its own process, never inside the host: two processes
and one socket pair.

The plug-in starts the window program when the host opens the plug-in window, and the program places its controls in a plain window that the plug-in has put there for it ([the holder](#the-holder)). If the program exits or fails, the plug-in keeps playing, the host's window says that Convolver's has stopped, and the host's own controls remain.

The Audio Unit's window already talks to its unit through encoded properties, because a Mac host may run the two in different processes, and their encoders are portable C++ with tests. The first prototype sent the Audio Unit's whole report over the socket. That was a mistake: a packet has a size limit, the report grows with the filter list, and the window needs a fraction of it ([who owns what](#who-owns-what)).

`convolver-stream` already works this way. It takes its commands over an inherited socket pair, and its browser page is a separate front end.

## Who owns what

The window is three programs' worth of state: the host's, the plug-in's and the window program's. jrp's reviews of 22 December 2026 found each fault of the first prototype where two of them kept their own copy of one thing. The rule since: **each piece of state has one owner and one lifetime, the others ask**.

| State | Owner | Lifetime | The others |
| --- | --- | --- | --- |
| Whether a window program is installed beside the plug-in | The plug-in, per host process | Found once, for the host's run | |
| "No window can be shown here" | The plug-in, per host process | Set only by evidence about the whole process: the plug-in finds no display named (`DISPLAY` is not set) or cannot load libxcb, the program says it cannot run here (no display is named in its environment; a display that is named and does not answer, such as an X server with no place left for one more client, is that opening's fault alone) or ends by itself before it shows a window (a missing toolkit library ends it so) or is of another version than the plug-in, and no other window program is left to start in its place ([which program is started](#which-program-is-started)), or the host gives plug-ins no run loop. Cleared by any window that shows. | Status and the report stop naming the chooser while it is set. A window that has been shown in this run outranks a later failure: that failure stays with its own opening. |
| Which window program a window starts | The plug-in, per host process | The Qt 6 program until it shows that it cannot run in this host's run, then the GTK 4 program, for every later opening too. A program that shows a window can run, whatever was concluded of it. | Each program is tried once in a host's run. When none is left, no window can be shown here. |
| The holder: the plain X11 window in the host's window that the program's window sits in, and the X11 connection it is made on | One opening, in the plug-in | From the host attaching the view to removing it. The X server ends the connection, and the holder with it, when the host's process ends, however it ends. | The window program is given the holder as the window to fill, and follows it as it would the host's. The host sees one window of the plug-in's that stays, whatever the program does. |
| Programs that could not be collected when a window closed | The plug-in, per host process | Until each has ended: a thread collects them and ends when none is left | |
| The filter, the settings, Bypass, the status, the saved state | The plug-in instance | The instance's | The window program holds no copy it acts on. It shows the last summary it was sent, and sends requests. |
| The window's size and place, and whether it exists | The host, through its X11 window | The host's window's | The window program fills the host's window and follows it through X11: its size when it changes, its end when it is destroyed. The plug-in sends no sizes. The one thing asked of the host is room, once per opening, when the controls need more than the host gave (a scaled desktop). |
| The window program, its socket, what its controls need, whether the host was asked for room, the request number | One opening: from the host attaching the view to removing it | Made fresh at each opening, gone at its end. Nothing but the host's own size carries over to the next opening, so a view the host keeps and opens again on a desktop at another scale starts as a new one does. | |
| A file dialog and its answer | The window program | From the dialog opening to its answer | The answer carries the request number it was shown under. The plug-in discards an answer whose number is no longer current. |

### One opening

An opening is in one of four states, and moves only as the table says.

| State | Means | Leaves for |
| --- | --- | --- |
| Detached | No program. The view is not in the host's window. | **Starting**, when the host attaches the view and the program starts. Stays detached, with the reason in the log, when it cannot start. |
| Starting | The program runs and has been sent the summary. No window yet. | **Active** when it says its window is shown. **Stopped** when it ends, breaks the protocol, or has shown nothing after ten seconds. |
| Active | The window is shown. Summaries go out as the plug-in changes, requests come in. | **Stopped** when the program ends or breaks the protocol, or says the host closed its window first. |
| Stopped | No window: the holder says that the window has stopped and that closing and reopening it brings it back. The log says why. | **Starting**, when the X server says that the host has shown its window again. **Detached**, when the host removes the view. |

Every state leaves for Detached when the host removes the view. A program that ends is not started again by itself: the host may be closing its window at that moment, and a program that fails once may fail every time. **The user reopening the window is the retry**, in every host.

### Which program is started

The released package has both window programs beside the plug-in, and neither toolkit: each uses the desktop's own. The plug-in starts the Qt 6 program. When that program shows that it cannot run here, the plug-in starts the GTK 4 program in its place, in the same opening, and for every later opening in that host's run. The log says which program was passed over and what it did.

A program cannot run here on the evidence that used to mean no window could be shown at all, each of it before any window:

- it ends by itself (the system's loader ends a program so, with status 127, when a library it needs is not installed, and the log then names the toolkit);
- it says that it cannot run. The Qt 6 program says so in Qt's words when Qt cannot start (no part of Qt for X11 displays is installed, say), which would otherwise end it as a crash;
- it is of another version than the plug-in.

A crash, a program that hangs, a broken message and a host window that has gone remain one opening's fault: nothing is started in the program's place, and the user reopening the window tries the same program again. So this is not a program started again by itself. Each program is started at most once on such evidence in a host's run, and one that has shown it cannot run is never tried again in that run.

When no program is left, no window can be shown here: the log names every program with what each did, the holder says so in the host's window, and Status stops naming the chooser. A window that has been shown in this run outranks all of it, as before: after one, a program that ends by itself is that opening's fault, and a program that shows a window is the one later openings start, whatever another opening concluded while it was starting.

`CONVOLVER_WINDOW_FACE` in the host's environment names the programs to use and their order (`gtk4`, or `gtk4,qt6`), for trying one.

What is tested: in `vst3.editor`, a first program that ends with status 127 or says it cannot run, with the second one's window then working and started alone afterwards (`falls-to-next`, `falls-to-next-told`); neither able to run (`falls-none-can-run`); a crash and a missed host window passing nothing over (`falls-not-for-a-crash`, `falls-not-for-a-missed-window`); and a slow first program that shows its window after another instance passed it over (`falls-shown-can-run`). `window.face.gtk4.after-qt6` is the whole journey in the GTK 4 window that the plug-in opened after the real Qt 6 program could not start.

Hosts close a plug-in window in two ways, and the plug-in is told of only one. Most remove the view and attach it again on reopening, which is a new opening. Ardour (8.4, tried on 22 December 2026) only hides its window and shows the same one again: the view stays attached and is told nothing either time, so with nothing more a window whose program had ended would stay empty until the session was reopened. X11 does say: the host's window is unmapped and mapped again.

Ardour also takes the first window put into its own as the plug-in's window for good. Its toolkit (a GTK socket, seen in 8.4 and read in the source of an unreleased snapshot, commit `886b88f`) destroys the window it gave the plug-in as soon as that first window is destroyed, and tells the view nothing. An in-process plug-in never loses its window while its view is attached, so no host expects it. A window program that ended would therefore take the host's window with it, and no later start would have anything to draw in until the session was reopened.

### The holder

Both need something of Convolver's in the host's window that lasts exactly as long as the view is attached, whatever the window program does. jrp's decision of 22 December 2026: **the plug-in owns it**. At each opening the plug-in makes an X11 connection of its own and on it the **holder**, a plain window that fills the host's. The window program is started with the holder as the window to fill and never deals with the host's. One owner, one lifetime:

- **What the plug-in does with X11, in whole.** It makes the holder and keeps it the size of the host's window. It asks to be told when the host's window, or a window above it, is hidden, shown, resized or destroyed. When the host shows its window again and the opening is Stopped, it starts the window program again. "Again" is exact: a window that the holder saw hidden has been shown, and every other window it saw hidden is shown too. A host that attaches the view and then shows its window for the first time has reopened nothing, and that starts nothing. While the opening is Stopped it draws the note below in the holder. It changes nothing of the host's windows and never uses the host's own connection.
- **XCB, on a connection private to the opening.** Not Xlib, whose error handler is one for the whole process and is the host's to set. A request of the plug-in's that fails is seen on its own connection and nowhere else.
- **Loaded when a window opens, never linked.** The plug-in's library does not name libxcb: it is loaded (`dlopen`) at the first opening and stays for the host's run. Scanning, loading a project and rendering never reach it, with or without an X server. Without libxcb there is no window, which the window program's toolkits could not show either, and that is evidence about the whole host process.
- **On the host's UI thread, from the host's run loop.** The connection's descriptor is given to the run loop as the program's socket is, under a handler of its own so that leaving the loop with one leaves the other in it. The opening's timer reads the connection too, because libxcb can take in events while it waits for an answer, which the descriptor then no longer shows. Nothing waits for the window program. The plug-in does wait for the X server's answers when it opens (the host's window's size, the windows above it), as the host's own toolkit does.
- **One connection for each open view**, which is one of the X server's places for clients (a few hundred for the whole desktop) beside the window program's own. It is given back when the host removes the view, and by the X server itself when the host ends or is killed. One connection for the whole host process would use fewer, but a fault on it would then reach every instance's window.
- **Windows above the host's can change.** A window manager puts the host's outer window into a frame of its own, and a host can move its plug-in window between windows. The holder then looks up what is above the host's window now. A window that stays above stays watched meanwhile, so that a showing in that moment is not missed. A window manager that takes a window already shown into a new frame hides and shows it in doing so, and that counts as a showing: a stopped window starts once then, without the user.
- **When the X server goes** while a view is open, the plug-in takes the connection out of the run loop, logs it once and shows nothing more in that opening; the view still answers the host and is removed as usual. Nothing of the plug-in's ends the host: libxcb reports the loss to its caller, where Xlib would end the process.
- **Its end.** When the host removes the view the program is stopped first and the connection closed after it, which destroys the holder. When the host destroys its window without removing the view the holder goes with it, as every child window does; the connection stays until the view is removed, and nothing is started in a window that has gone.

What this replaces: the first holder (commit `065a2e0`) was made by the window program and kept by the X server after it (X11's retain-permanent mode), with the program started a second time as a watcher for the host showing its window. The independent review of 22 December 2026 found that a holder kept that way used up one of the X server's places for clients until the user logged out whenever the host was killed. The watcher, the kept connection and the two messages they needed are gone.

In reserve, if a connection inside the host proves unreliable in some host: a second small program without a toolkit that lives as long as the opening and owns the holder, with the toolkit's program inside it. It costs a process more for each window and more states.

- The program is started again only when the X server says the host has shown its window, so each start of a window follows an action of the user's, and a program that keeps failing fails once for each time they reopen the window.
- Not when the host's window has gone, and not on evidence that no window can be shown in this host at all.
- A stopped window says so itself, so that it is not an empty one with its reason only in the log. The plug-in draws three lines in the holder: that Convolver's window has stopped and audio is not affected, that closing the window and opening it again brings it back, and that the log says why. Where no window can be shown in this host at all, the lines say that instead, and to use the host's own controls. A known limit: the plug-in has no toolkit, so the text is in the X server's own small font, black on white, not scaled with the desktop and not read by a screen reader.

What is tested, against an X server limited to 64 clients: opening and closing more often than the server has places; the window program crashing, with the note and the return on the host showing its window again, but not on its first showing; a window manager taking the host's window into a frame as it shows it, 60 times; a run loop that says nothing of the connection, so that the timer alone reads it; the X server going while a view is open, found on reading and on writing; the host destroying its window first; the host's process killed with a window open; several instances at once; and after each that every place has come back. And without an X server: the plug-in's library names no desktop library, the VST3 SDK's validator scans it and plays through it with no display while the dynamic linker loads nothing of the desktop, and an opening fails with its reason. The window manager in these tests and trials is Openbox, which puts windows in frames: the face tests hide and show a stopped window under it, and the Ardour trials ran under it. The face test's whole journey was also run by hand under Mutter and KWin on 24 December 2026 ([the record](../../archive/test-results/2026-12-24-linux-window-managers/README.md)), and the case of a window manager taking the window at the moment it is shown is played by the test from a second connection. A full X server makes libxcb write "Maximum number of clients reached" on the host's standard error, beside the plug-in's own log line; that is libxcb's and stays. No machine without libxcb was to hand: what the holder says of a library that is missing or is not libxcb is tested under other library names.

**Failures stay as small as their evidence.** A fault of one opening (the host's run loop refused the timer or the socket, the program crashed, hung or broke the protocol, the host's window had gone) is logged for that instance and holds nothing against other instances or the next opening. Only the evidence in the table above stops the window being offered in the host's run.

### What the window program is given

The plug-in starts the window program with the holder's window ID, its end of the socket as descriptor 3, none of the host's other open files, the host's signals put back to their defaults, and the host's environment without `LD_LIBRARY_PATH` and `LD_PRELOAD`.

- **Why those two are left out.** They tell the dynamic linker which libraries to load, and a host sets them for itself. Ardour's own packages start Ardour with `LD_LIBRARY_PATH` naming the folder of libraries they bring, and Ardour itself puts the earlier environment back for programs it starts (`tools/linux_packaging/ardour.sh.in` in its source). The window program is built for the system's libraries; given the host's copies of what Qt uses, it could fail to start or crash. Whatever was preloaded into the host (a profiler, a sound wrapper) is the host's too.
- **What that costs.** A system whose Qt is found only through `LD_LIBRARY_PATH` gets no window: the program ends before it shows one, the log says so and the host's own controls still work.
- **Who chose.** jrp, on 24 December 2026: the two are always left out, in every host, with no exception for one host. It had been settled on 23 December without him, as the simplest of three options from a review of pull request 777 (the others: passing the environment whole, or starting once more without the two after a program that ended before its first message, which adds a state to the lifecycle). A fourth was put to him: giving the program back the environment Ardour's packages save before they change it (`PREBUNDLE_ENV`), as Ardour does for the programs it starts. He turned it down. It would tie Convolver to a detail of Ardour's launcher that is no public contract and can differ between Ardour and Mixbus versions. One rule behaves the same in REAPER, Ardour, Qtractor and Carla, and is what Carla does for the plug-in bridges it starts. And it would help only someone who runs Ardour's package with a Qt that is found through `LD_LIBRARY_PATH` alone; the system's Qt 6 and GTK 4 are in the dynamic linker's own paths. If anyone meets that, the log already says what happened, and the rule can be looked at again then.
- **What is tested.** The program is given neither setting and the rest of the environment (`window.program`), and the Qt 6 face opens and works in a host whose `LD_LIBRARY_PATH` names a folder where Qt's libraries are not libraries at all (`window.face.qt6.*`). Both fail with the environment passed whole.
- **Not covered.** Other settings a host's package makes for its own toolkit still reach the program (`QT_PLUGIN_PATH` from a host that brings its own Qt, `FONTCONFIG_FILE`, `GTK_PATH`). None has been seen to break the window, and none has been tried: no host package that brings its own libraries was to hand.

### Stopping and collecting the program

When a window closes, the plug-in closes the socket, gives the program a tenth of a second to end by itself, ends it if it still runs, and collects it, so that no ended program stays in the system's process table. jrp's review of 24 December 2026 found two ways this could reach the wrong process or leave the right one, and the rules since are:

- **The program is known by a handle, not by its number.** The plug-in asks the kernel for a handle on the process (a pidfd) straight after starting it, and waiting and stopping go through it. A number can pass to another process once its first owner has been collected, and a host may collect its children itself.
- **Only "no such child" means that the host collected it.** A wait that is interrupted is asked again. Any other refusal is logged as it is, the program is still stopped through its handle, and it is not kept on the list of programs to collect later, since nothing could collect it: the log says that Convolver cannot collect it and that it is left to the host. Before, any failed wait was read as "the host collected it" and the program was left running.
- **A program the host had already collected when its handle was asked for is left alone.** Its number may be another process's by then, another child of the host's included, so it is neither waited for nor signalled. That leaves the moment between the start and the request for the handle: a program that ended, was collected by the host and whose number went to another process within it would be mistaken for that process. The C library's call that starts a process and gives its handle in one step (`pidfd_spawn`, glibc 2.39) would close that; Ubuntu 22.04 has glibc 2.35, so it is not used.
- **Where the kernel gives no handle** (before Linux 5.3, in some sandboxes, with no file descriptor to spare), the number is all there is and is used. The risk above stays there, in a host that also collects its children.
- **What is tested** (`window.program`): each of these, with the kernel's answers changed by the test (its own `waitid` and `syscall` stand before the C library's), and the host collecting the program for real; `vst3.editor` closes a window whose program's wait is refused and reads the log. Each case fails with its rule taken out. Linux does not interrupt a wait that does not wait, so the interrupted wait was not seen in a host; the rule costs nothing.

### The window's place and the keyboard

The window program's window is inside the host's, where the window manager does not look after it, so the program does two things a window manager does for an ordinary window.

- **It tells its toolkit where the window is on the screen**, so that tooltips, pop-ups and what a screen reader is told land in the right place: when a window above its own is moved, resized or put into another window. The windows above are read again whenever one of them is put into another (a window manager that frames the host's window late, a host that moves its plug-in area into another of its windows): the first prototype read them once, as it started.
- **It takes the keyboard on a click**, and a tenth of a second after its file dialog closes, because the window manager hands the keyboard to a window of the host's choosing then (Ardour's editor, where Space starts the transport). A key pressed before the window has it back is the host's: a limit the guide and `TODO.md` state, and what three Qt journeys met on 28 December 2026, when a step pressed Tab in that time. Not when the dialog is open again by then, and not when the keyboard is with another program's window: the user went there. When the keyboard is still with a window that the program's own process made on another connection to the X server, it looks again a tenth of a second after each look that settled nothing, for about two and a half seconds at most: the desktop's own file dialog is such a window (GTK's, which Qt shows on a GNOME desktop), and it is still there for a moment after it has answered, so the window manager has not yet had its turn. Each look is two, 20 ms apart, and counts only when both find the same: as a dialog goes, the keyboard is for one to three milliseconds with no window, with the window manager's own or with the dialog's, before the window manager gives it to the host (measured by the review of 24 December 2026 at 29 of 30 closes; in 240 closes no look of the earlier code fell into it, so this is a safeguard: the rule is tested as code, below, and no run has shown it to be needed). A known limit: a click in another window of the host's before the look that decides (a little over a tenth of a second after Qt's own dialog closes; with the desktop's dialog, until the look that finds it gone) cannot be told from the window manager's choice, and loses the keyboard to Convolver's window.
- **It takes the keyboard again from a host that took it back after a click.** In Carla 2.5.8, Space after a click on **Bypass** went to Carla: the keyboard was with a window of Carla's own after every click. A window manager that offers the host's window the keyboard at every click in it (Openbox does) is answered by the host, which gives the keyboard to a window of its own; the JUCE library, which Carla hosts VST3 plug-ins with, answers so as its source reads, and a test host that answers so takes the keyboard the same way, though the cause was not shown in Carla itself. That answer and the window program's own request carry the click's time, so whichever reaches the X server later wins ([27 December](../../archive/test-results/2026-12-27-linux-window-hosts/README.md#the-keyboard-after-a-click-in-carla)). So when the window loses the keyboard within a quarter of a second of a click in it, to a window of the host's, it takes it again: once for each click, and at the click's own time, so that a dialog the click opens still gets the keyboard. The rule (`ClickKeyboard`) has no X11 in it and is tested as it is in `keyboard-wait`; the journey has a step with a test host that answers as JUCE does, which fails for each program with the rule taken out. One case is not covered: a host that answers by giving the keyboard to its outer window, which Convolver's window is in, while the pointer stays in Convolver's window. The Qt 6 program takes the keyboard again; the GTK 4 program is not told of that loss by GTK until the pointer leaves, and then only takes it again within the quarter second. No host tried does this.
- **REAPER can move the keyboard again with a later time.** X then ignores a request carrying the click's time. Both programs look again 60 ms after the click and then every 30 ms, seven times in all. (They looked once until a run on one of GitHub's machines on 27 December 2026 found the test host slower than that look; a test host held back by 50 ms showed the same every time.) They take the keyboard back only from the host's 1 by 1 keyboard window directly inside the same FX window, checking the focus again before asking. This leaves other windows and ordinary controls alone. Opening the chooser cancels that check; a menu's open list does not, so that the keys after a menu opened with the pointer are the menu's. Known limits: a key pressed before the look that finds the keyboard gone can still go to the host, a host that moves the keyboard after the last check (scheduled at 240 ms) keeps it (REAPER's came 14 ms after the click or sooner), and Qt closes a menu's list when its window has been without the keyboard for 100 ms. The test host moves the keyboard twice after the click with later times. Both programs lost it in that test before the [Ubuntu fix](../../archive/test-results/2026-12-27-linux-window-keys/README.md). REAPER answers the take after the file dialog closes in the same way when another of its windows had the keyboard by then (under Openbox, its main window), so both programs look in the same way after that take. A click on a host control that uses the same proxy during that time can lose the keyboard to the plug-in.

  The first five checks ended at 180 ms. In a GTK test with the host's second move held back until about 195 ms, the keyboard stayed with the host after the second Cancel. Both programs now check at 210 and 240 ms too (VST3-57). Each check starts the timer for the next, so delays add up: in a test on 30 December the last ran at about 250 ms, and at 286 ms on a busy machine. A check may therefore act for up to 300 ms after the keyboard was taken; a later one is ignored.
- **What is tested** (`window.face.qt6.*`): the host moving its area into a new window that the window manager frames and the user moves, with the pointer elsewhere; the dialog closed and opened again in one breath; and a click in another program's window as the dialog closes. The first and last caught earlier keyboard faults. The second checks for a new dialog window. On 26 December it caught a click that Qt sent to the old dialog between closing it and deleting it. The Qt face now forgets that dialog as soon as it closes.
- **A restore during a keyboard wait.** `keyboard-restore` in `vst3.editor` drives the timer used by both faces by hand. The user closes one dialog, then the host closes the next before the first keyboard check or between the two checks. Neither may take the keyboard. The next ordinary close must wait for two fresh answers. The test needs no window manager and no race against the first 100 ms.
- **The desktop's own file dialog** is tested with Qt's GTK platform theme (`window.face.qt6.gtk-dialog`, the whole journey with GTK's file chooser in place of Qt's dialog): it opens, belongs to the host's window, has the keyboard, loads the chosen file, and the keyboard returns to Convolver's window. Tried by hand on 24 December 2026 it had seemed to; run as a test the same day, the keyboard stayed with the host's window, under Openbox, Mutter and KWin alike. GTK's dialog is on GTK's own connection in the same process and was still there a tenth of a second after it answered, so the program took it for another program's window and left the keyboard alone. The rule above for such a window is the fix. `keyboard-holder` in `vst3.editor` asks who has the keyboard directly, with windows of three connections, and fails with the rule taken out. `keyboard-wait` there gives the answers itself, with no X server, and checks when the window looks again and what it does: two answers that agree on a free keyboard or on another program's window decide, any others mean another look (20 ms for the second answer, 100 ms for the next look: the case holds the numbers), and a dialog that never goes is given up after 21 looks. Each fails with its part of the rule taken out, and the journey with Qt's own dialog fails when the window does not do as that rule says. The journey shows the whole of it and closes the dialog eight times, since the dialog had gone by a single look in about half of its closes under Openbox; against the code before the fix it failed in three runs of four when it closed the dialog once. It does not guard the rule by itself: with each look now two, 20 ms apart, the dialog had gone by the second in 24 closes of 24 here, and the journey passed with the rule taken out; with only the later looks taken out it passed four runs of seven in the review of `19c0260`, where the first look found the dialog still there at 14 closes of 115. One window of Qt's own dialog is made and never shown. One step of the journey is left out with GTK's dialog: closing the dialog and clicking **Choose Filter…** in one breath, since the X server orders a key for GTK's connection and a click for Qt's only within each. The [window manager trials on 24 December](../../archive/test-results/2026-12-24-linux-window-managers/README.md) used no portal. The [portal trial on 26 December](../../archive/test-results/2026-12-26-linux-window-desktops/README.md#the-portals-file-dialog) used a separate dialog process.
- **The order at the start.** The program listens for the host's window being resized or destroyed before it asks the X server to tell it and before it reads the size. Held just before it shows its window while the host resized or destroyed its own, the earlier code lost nothing either (Qt 6.4.2 hands on what the server told only once its event loop runs), so this is a safeguard and has no test that fails without it.

### What the window's texts may do to it

Nothing: the window is the host's size whatever it has to say. A second review of 24 December 2026 found that a file name of ninety letters made the Qt 6 window more than twice as wide as the host's, with Bypass out of sight, and that it stayed so.

- **The filter's name** is on one line and is shortened in its middle when it does not fit, since the end of a file name says what kind of file it is. The whole name is the tooltip and what a screen reader is told.
- **The description, a problem's headline and its explanation** are one text under the top line. It wraps to the window's width, breaking a long word or path where it must, scrolls when it is longer than the room, can be selected and copied, and is reached with Tab. A screen reader finds it as one text named "Details".
- **The opening size** is what the controls need at the desktop's scale and text size, and no longer what the texts would like.
- **Less room than the controls need.** A host can give the window less than it asked for: a single pixel during a resize, a window opened on a desktop at 125% or 200% (in the first second of REAPER 7.86 opening it on jrp's GNOME desktop, 27 December 2026; suspected, and not shown there: until the host had granted the size asked for), or a host that does not grant the size. The Qt 6 program draws its controls closer together (seen here in a picture of a window of 300 by 300 pixels; no test gives it less room). The GTK 4 program keeps their least size and shows what fits of them: its controls sit in a scrolling area that has no scroll bars. For controls laid out in less, GTK 4.22 wrote "Trying to measure GtkGrid … for width of 258, but it needs at least 286" at every pass (GTK 4.14 wrote nothing). `window.face.gtk4.*` gives the program a third of its least width and requires that GTK wrote nothing about sizes, which tells with GTK 4.22. What does not fit is out of sight until the host gives the room; by hand, Tab brought a setting's box into view, and the wheel moves what is shown (the independent review, in a stand-in with GTK 4.14: over a button it scrolled the top row out of sight, and all came back once there was room). No test covers either.
- **Text is shown as it is.** A file may be named `<b>room.wav`: the name, the texts and the tooltips are never read as HTML.
- **What is tested** (`window.face.qt6.*`): a filter with a ninety-letter name loaded, another refused, and the first short name back, each time with the window still filling the host's exactly, Bypass inside it and answering a click, and the host asked for no more room; and a name with angle brackets offered to a screen reader letter for letter. The first fails with the earlier window.
- **Known limits.** Copying a shortened name from the top line copies it shortened; the whole name can be copied from the explanation when a problem names it.

### Requests have a number

Each summary carries a request number. The plug-in changes the number when the opening starts, when the host hides the editor, when the project is restored and when the plug-in has dealt with a file choice. The window program notes the number as a file dialog opens and sends it back with the chosen path, and sends the latest number with a Bypass change.

- A file choice is loaded only while the host window is available and the number is current. The plug-in checks for pending X11 events before accepting the choice, even when the host services the socket first. It logs the name of a file it discards.
- A Bypass change is taken unless the project was restored after it was made. Either way the plug-in answers with what it then has, and the window shows that: its check box holds the user's own change until then, so an answer that repeats what the plug-in said before the change still puts the box back.
- When the number changes while a dialog is open, the window program cancels the choice and asks the dialog to close. [Qt cannot close the portal's dialog](../../archive/test-results/2026-12-26-linux-window-desktops/README.md#the-portals-file-dialog), but the choice still expires. While a new dialog is open, a pending keyboard check leaves it alone. When that dialog closes, both faces cancel any previous wait. Only a dialog closed by the user starts a fresh wait.
- Removing the view ends the program and its socket. A host that only hides the editor keeps both. Even a hide and show in the same turn invalidates the old dialog. Moving the view into a new parent while docking keeps the choice valid.

### The summary always fits

The plug-in sends what the window shows, not the report behind it: the filter's name and description, the status word and its explanation, the problem's headline, what still plays, the reason, the fix, the cause and a note, and Bypass. The shared window model works these out inside the plug-in, as it does for the macOS and Windows windows, so the window program needs no Convolver code beyond the messages.

Each text has a limit and is cut with an ellipsis beyond it, and the limits add up to less than one packet (112 KiB). What plays, what was refused, why and how to recover therefore always arrive, however long the filter list. The first prototype sent the whole report, and a valid list of 205 files followed by one refused file left the window with "Status unavailable".

A summary is the whole of what the window shows, so one that is lost or late is replaced by the next. Neither side acknowledges a message for that reason: the design review of 22 December 2026 proposed an acknowledgement, and with whole summaries and numbered requests there is nothing left for one to settle. If the program is not reading, the plug-in keeps only the newest and sends it when there is room; it never waits and never ends a program for being slow. Larger content for later steps (the file list, the response plot, the diagnostics text) is fetched on request, not pushed in the summary, and step 3 decides how.

### The small window's settings

Step 3 adds the playback settings of the macOS and Windows windows under
the top line, in their order and with their words: **Gain** (slider, box,
"dB"), **Gain mode** (menu) with the mode's note beside it, **Mix**
(slider, box, "% wet", Dry and Wet under its ends) with its note under
it, and **Latency** (menu) with what it adds beside it. Each has its name
in front of it, which is also what a screen reader calls it. The window
has no workspace, so its height is fixed by these rows: every note has a
slot as tall as its tallest text at the window's least width, and a change
of mode, of the dry signal or of Latency moves no control. The window
opens 560 by 620 at a desktop scale of 100% (560 by 420 before
the speakers' rows, 560 by 500 before the two filters' rows and 560 by 540
before the reverb settings, below), which keeps room under the
top line for three lines of a problem's explanation whether or not there
is one; a longer explanation scrolls. The status word is drawn as plain
text, which a tester took for a button in the prototype.

The same rules as for the top line hold, with one addition for an edit
that lasts:

- **The plug-in owns every setting.** The summary carries, for each, what
  the window shows and nothing it must work out: a slider's position
  between 0 and 1 (the Gain slider's taper already applied), the text in
  its box, what a screen reader reads for it, whether it takes changes,
  its note and its tooltip; a menu's entries and which is chosen. The
  shared model and the adapter's parameters produce these in the plug-in,
  as for the other windows. Each has a limit, and the limits still add up
  to less than one packet.
- **The program says what the user did,** under the request number of the
  summary it showed: a slider's edit began, moved to a position, or
  ended; a slider was put back to its default; a box's text was entered;
  a menu's entry was chosen. It sends no parameter value and no text of
  its own making.
- **One edit at a time, and never left open.** The plug-in passes these
  to the host as the other windows do (the shared `SettingEdits`: VST3's
  `beginEdit`, `performEdit`, `endEdit`, one gesture from a drag's start
  to its end). An edit that the program opened ends when the program
  says so, and also when the program ends or is stopped, when the view
  is removed, and when the request number changes (the host hid the
  window or restored a project): a host is never left holding a gesture
  for a window that has gone. A change made under a request number
  from before the last restore is discarded and logged, as a Bypass
  change is.
- **While the user holds a slider,** the program shows its own position
  for it and takes the box's text from the summaries that arrive; when
  the edit ends it shows what the plug-in has, whatever that is. A drag
  keeps the request number it began under, and each summary says from
  which number the plug-in takes changes (the last restore's): once
  that is past the drag's, the slider shows what the plug-in has under
  the user's hand, and what is left of the drag is discarded by the
  plug-in as any change made before the restore is. A held slider
  whose setting stops taking changes is let go by both sides at once.
- **Text that is not a number is refused** by the plug-in, which tells
  the program so: the box shows the value again and the program sounds
  the desktop's bell, as the other windows beep. The answer to entered
  text is always shown in the box, also when the value is the one it had
  ("-6.000" becomes "-6"). Return or leaving the box enters its text,
  and Escape drops text not yet entered.
- **The window keeps the keyboard** at every press in it, the second of
  a double click included (a window manager gives the host's window the
  keyboard at each press, and what is typed next must not reach the
  host).
- **Gain while a Gain mode sets it** takes no changes: the slider and box
  show the gain the mode plays, the box's tooltip says to choose Manual,
  and an edit of it that was open ends.

When a load asked for in the window finishes, the summary carries what
to say and a count that goes up with each: the program has the
desktop's screen reader say it once ("Loaded room.cfg.", or the
problem, again when the same file fails again), since a reader
otherwise learns of it only by going to look. A problem is said as the
window shows it: "Problem:" and the headline, then what still plays,
why, the fix and the cause, each as a sentence. (Until jrp's desktop
trial of 1.5.0 on 27 December 2026 only the headline was said: Orca
named the refused file and the listener had to go to Details for the
rest.) The summary gives what is said 1024 bytes, and a line that
does not fit is left out with those after it, so that nothing stops
in the middle of a path. What a load did to the speakers closes the
text when it is new ("Warning: Out 3 is no longer muted."): its room is
kept first, and it is said once, also where the window shows it under
a problem's own note. A problem that comes
while the window is open without being asked for there (the host
restores a project whose filter is missing) is said once too; what the
window opens with is not. The plug-in chooses the words
(`window::Said`), so both programs say the same.

Both programs send the accessibility bus's announcement, which Orca
says when it has finished what it is saying:

- **GTK 4** has a call for it from 4.14. Releases are built with 4.6,
  so the program looks the call up when it runs: with an older GTK it
  says nothing, as before.
- **Qt 6** has a call for it from 6.8. Releases are built with 6.2, so
  the program sends the signal itself, on the connection Qt keeps to
  the accessibility bus and from the object Qt gave the window there.
  With no screen reader Qt has no such connection and nothing is sent.
- A screen reader from before announcements (Orca 43 and older, as on
  Ubuntu 22.04) ignores it.

Tried on 27 December 2026 with Orca 46 (Qt 6.4, GTK 4.14) and with
Orca 50 (Qt 6.10, GTK 4.22): each said every one of twelve loads and
problems of the journey in both programs. A first try in Qt, a part
of the window with the notification role that appears, was heard for
one load in twelve: after a file dialog closes Orca has hundreds of
things to read, and with more than fifty waiting it drops what appears
or changes anywhere but where the keyboard is. It keeps announcements.
The journey runs with Orca as `window.face.qt6.orca` and
`window.face.gtk4.orca`, and waits as a listener does for Orca to
finish before it goes on.

### The speakers in the small window

Under the settings are what the project does with each speaker, in words, the
box **Never play unfiltered sound** and **Reset All Alignment…**
([why these three](../../archive/plans/2026-12-26-outputs-panel.md#linux), EDGE-20). The rows of
the macOS and Windows panel are step 5's.

- **A question is asked in the window,** not in a dialog. The Mac and Windows
  windows put up an alert; here a dialog would be a window of another process
  over the host's, with the keyboard and stacking faults that the file dialog
  had to be cured of. The question takes the place of the message under the
  top line, with its two buttons beside it, and moves no control.
- **The plug-in asks and answers.** The program sends which button was
  pressed, under the number of the question it showed (`window::Asking`). A
  press on a question that has gone, or a second press on one, changes
  nothing. If the speakers changed since the question was put, it is put
  again with what is true now, as in the other windows.
- **A load, a restored project or a hidden window withdraws a question,** and
  a press made before a restore is not applied to the restored project.
- **The speakers' words are at most two lines** in the narrowest window. The
  outputs that do not fit are counted, and the tooltip has them all.

### The two filters in the small window

Between the top line and the message are the two filters that EDGE-4
compares ([on Linux](2026-12-12-filter-banks-outputs-and-display.md#where-the-bank-lives-and-how-the-window-reaches-it)):
the question with **Match levels** and **Match timing**, then a row for each
filter. Their words are the other windows' (`portable/comparison_view.*`),
and so are the rules for the keyboard and for what is announced.

- **A row, not two columns.** A filter's name and what was done to its level
  both need width. Beside each other in one row they fit at 560; the name is
  shortened in its middle.
- **Their room is always kept,** so that a second filter moves nothing outside
  the window: the opening size became 560 by 540 for them.
- **The menu has a button of its own** beside **Choose Filter…**, which stays
  one click. The plug-in gives the menu's items. An item, a side and a box
  each carry their act: bytes that only the plug-in reads (an encoded
  `ComparisonEdit`) and that the program sends back as they came. They name
  the filters they were made for, so an act from an older summary is refused
  by the rule that every window follows, and the program needs no
  knowledge of what it asks for.
- **Rename and Clear Matching's question are asked in the window,** in the
  message's place, as the speakers' questions are. The name is typed in the
  program, which keeps the text; it is asked for no longer once the filters
  change, the project is restored, the host hides the window or the plug-in has
  a question of its own.

### The reverb settings in the small window

This window has no Show entries, so the three settings of 28 December 2026
([design](2026-12-28-loudness-width-and-delay.md)) stand beside the settings
they belong with.

- **Match loudness** is a box beside Gain mode, with a few words of what it
  does now (such as "adds 15.2 dB"); the box's tooltip has the whole sentence.
  Gain's note is on a row of its own under it, at the window's full width.
- **Width** is a row under Mix. When either has a note, the note takes the
  place of the words under its slider: a setting that does nothing needs no
  scale, and the window stays short.
- **Report filter delay** is a box beside the Latency menu, with what it adds
  or why it cannot under it.
- **The rows are always there,** in slots as tall as their tallest text, for a
  crossover as for a reverb. That is what the 80 points more are for.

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

Eight routes, the recommended one first. Line counts are estimates from the macOS and Windows windows, not measurements.

| Route | Where the controls run | Controls | Screen reader | Formats served | Main cost or risk |
| --- | --- | --- | --- | --- | --- |
| **1. Native window program, Qt 6 or GTK 4** | Own process, shown in the host's window | The desktop's own | Yes, in the trial | VST3, LV2, CLAP | A third native window to keep in step, about 3,500 to 4,500 lines. Keyboard focus needs testing host by host. |
| 2. Web page in the window program | Own process, shown in the host's window through WebKitGTK | HTML | Yes, in the trial | VST3, LV2, CLAP, and the page could serve `convolver-stream` | About a second to open and 290 MB. WebKitGTK is not on every desktop, and brings three processes, its own sandbox and its own graphics path. |
| 3. Web page in the user's browser | The browser, from a page served on 127.0.0.1 | HTML | The best supported on Linux | Anything, including boxes with no screen | Not in the host's window, so a VST3 host has nothing to open. A listening port for each instance. A browser cannot hand over a file's path, so the page needs its own file list. |
| 4. VSTGUI view | Inside the host | Drawn | None | VST3 only | Twenty desktop libraries named by the plug-in as built on 24 December 2026, a file dialog that needs Zenity or KDialog and holds the host's window thread, Linux still a preview. |
| 5. GTK or Qt loaded into the host | Inside the host | The desktop's own | Yes | VST3, LV2 | Clashes with the host's own toolkit copy, a known crash cause. Set aside in October and November. |
| 6. Keep the host's controls | The host | The host's | The host's | LV2 where the host shows a file chooser | No new code. VST3 on Linux still needs a prepared preset to load a filter. |
| 7. A desktop program in front of `convolver-preset` | Own process, outside the host | The desktop's own | Yes | Any host that loads a preset | A second import step, and no view of what this instance plays. Useful for preparing libraries, not for choosing a filter while listening. |
| 8. A small view drawn on X11 directly, or through a thin layer such as Pugl | Inside the host | Drawn | None | VST3, and LV2 with a common drawing layer | Text, scaling, keyboard focus, accessibility and events all become ours to maintain. X11 alone misses hosts that are native to Wayland. |

### Native controls or a web interface

Routes 1 and 2 share everything except the face: the same process, the same messages, the same way into the host's window. The trial ran both. Judged in the project's priority order:

- **Robustness** favours native controls. They are one process using the desktop's own toolkit. WebKitGTK adds two more processes, a sandbox of its own and a graphics path of its own. In the trial it needed its sandbox off and drew in software.
- **Intuitiveness** favours native controls. They follow the desktop's theme, text size and keyboard habits. A page looks like a page.
- **Performance** favours native controls: 31 to 100 ms and 24 to 71 MB across the three toolkits, against about a second and 290 MB.
- **Maintainability** favours the page. It would be smaller, perhaps 1,500 to 2,500 lines. One page could serve Linux plug-ins and the stream tool, so the project would keep three front ends, not four. And jrp could open the same page in Safari on his Mac. A native Linux window can be seen only in pictures from CI or in a Linux virtual machine.

The priorities put robustness first and maintainability last, so the recommendation is native controls for the plug-in window. That is a judgement jrp may weigh differently: if reviewing the Linux window from the Mac, or one page shared with the stream tool, matters more than native feel and speed, route 2 is sound and the trial supports it.

Route 3 is the right interface where there is no host window at all: `convolver-stream`, a PipeWire filter, a box with no screen. It is EDGE-21's work and already has a first page. It does not give someone in REAPER or Ardour a plug-in window, so it complements routes 1 and 2 and does not replace them.

Step 1 keeps both faces, so the choice between routes 1 and 2 can be made on evidence from real hosts.

## Steps

Each step is its own pull request. Step 1 touches no macOS or Windows code and ships nothing, so it need not wait for the window work in progress there.

| Step | Delivers | Checked by | When |
| --- | --- | --- | --- |
| 1. Prototype | The window program with the top line only: what plays, **Choose Filter…**, **Bypass** and the refusal text. VST3 glue that starts it, places it in the host's window and answers its requests, to the [ownership rules](#who-owns-what). The Qt 6 face first, through one whole journey in a real host; the GTK 4 face and the web page after it (jrp, 22 December 2026). The GTK 4 face was added on 25 December, before the Qt 6 face is merged (jrp, 24 December). An opt-in build. | CI under a virtual X display: open, click, type, close, reopen, two instances, the host closing first, the program killed. The accessibility list as Orca reads it. Pictures kept. Then REAPER, Ardour, Qtractor and Carla on a Linux desktop, each [check below](#what-step-1-checks-in-real-hosts) recorded with the host's version and the session type. | Merged 27 December 2026 (PLUG-112, pull request 777). REAPER, a Plasma session and a hand on a real pointer and keyboard were not reached: they are step 3's checks now. The web page was dropped |
| 2. Choose | jrp picks the face from step 1's record, or falls back to VSTGUI if neither sits reliably in REAPER and Ardour. On 24 December 2026 he chose the window program over a VSTGUI view, from [both tried side by side](../../archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md); with [the two faces side by side](#the-two-faces-side-by-side) and his [trial on an Ubuntu desktop](../../archive/test-results/2026-12-26-linux-window-ubuntu-vm/README.md), he chose both on 26 December: the Qt 6 program preferred, the GTK 4 one where Qt cannot run, and no web page. | The record of step 1 | Done 26 December 2026 |
| 3. The small VST3 window | The stable frame without its middle: the top line, and the playback bar with Gain, Gain mode, Mix and Latency. A spoken result for a screen reader when a load finishes. Both programs in the Linux package, built against the system's Qt 6 and GTK 4 and shipping neither: the plug-in starts the Qt 6 program, the GTK 4 one where Qt cannot run, and says plainly when neither can, staying usable through the host's controls. The install and window guides, the Status advice. | The VST3 adapter and audio comparisons with and without the window. Both programs built where releases are built (Ubuntu 22.04). A clean desktop, and a container with no display. The [journeys below](#what-counts-as-working-in-a-real-host) in REAPER and Ardour, which gate the release, with Qtractor and Carla recorded. jrp's Ubuntu desktop trial against the release candidate, REAPER included where it is installed. | Released in 1.5.0 on 27 December 2026 (VST3-13) |
| 4. LV2 | The same program from an LV2 window, for hosts that embed one. | First [which hosts need it](#what-step-4-checks-first). Then Jalv, Carla, Qtractor and Ardour. The plug-in with no window, PipeWire included, unchanged. | After step 3 |
| 5. The workspace | Response, Speakers and Details between the two bars, from the shared window model. | The window model's tests, pictures and the accessibility list in CI, the same host journeys as macOS and Windows. | Parked as [EDGE-28](../deferred.md#parked-platform-and-format-work) until people on Linux desktops ask |
| 6. CLAP | The same program from the CLAP adapter. | With that adapter's checks. | When CLAP resumes |

Step 3 alone closed the gap that mattered most: until 1.5.0, VST3 on Linux had no way of its own to choose a filter file from disk. Step 4 is LV2-6 in the open-work list.

### What step 1 checks in real hosts

The trial's stand-in host had one window of a fixed size, and the window it was given goes round the window manager, which is where resizing and dialogs can go wrong. So step 1 records, for each host and each face:

- **The window the host offers:** its type, and whether the host gives plug-ins a run loop.
- **Keyboard focus:** typing and Tab with the pointer inside and outside the window, and which keys the host keeps for itself (REAPER keeps Space, Return and Escape from the other windows, VST3-47).
- **Live resizing:** the host's window dragged larger and smaller while the plug-in window is open, where the host lets a plug-in window resize. The window program takes its size from the X11 window the host gave and from nothing else, so this is also the check that each host resizes that window, and not only a window around it.
- **Scaling:** the desktop at 200% and at a fractional scale such as 125% or 150%: the controls' size, the text and the size the host is asked for.
- **The file dialog:** that it opens in front of the host's window and belongs to it, that the host's window cannot be used behind it or copes if it can, where the focus goes when it closes, and the window closed while it is open.
- **XWayland:** all of the above again in a Wayland session, where the host's X11 window comes through XWayland.
- **Two instances,** the host closing its window first, and the project closed with the window open.
- **A project reopened or reverted** while the window is open, with and without its file dialog open.

The outside review of 22 December 2026 asked for the resizing, scaling and XWayland dialog checks by name.

Recorded so far: Ardour 8.4 and an unreleased Ardour 9 snapshot with the Qt 6 face (22 December 2026), and on 26 December both faces in Ardour 8.4, Carla 2.5.8 and Qtractor 1.7.1, the whole journey in GNOME's and KDE's Wayland sessions, the desktop portal's file dialog, and Orca ([the record](../../archive/test-results/2026-12-26-linux-window-desktops/README.md)). All of that was on a cloud machine with no screen, sound or input devices. The same day both faces were tried in a GNOME session on an Ubuntu 26.04 desktop (a virtual machine, 64-bit Arm) with Ardour 9 playing through the plug-in ([the record](../../archive/test-results/2026-12-26-linux-window-ubuntu-vm/README.md)): the filter was recorded playing, Bypass and the keyboard after the dialog worked in both, and with the Qt 6 face GNOME's own scaling at 125% and 200% was tried and a saved session reopened as it was. Two automated tests of the GTK 4 face failed there, which led to pixels that GTK 4.22's Cairo renderer leaves behind with Noto Sans at 10 points, the font the tests drew with; the face now draws its windows whole. On 27 December the fixed build's twelve automated tests passed there on a second run; in the first, `vst3.editor` was stopped at its time limit, for a cause not found (TEST-28). On 27 December the small window was gone through with both programs in Ardour 8.4, Carla 2.5.8 and Qtractor 1.7.1 on a cloud machine: the file dialog, Bypass by a click and by Space, the four settings, two instances and a saved session in Ardour, and the plug-in's own choice of program ([the record](../../archive/test-results/2026-12-27-linux-window-hosts/README.md)); it found the keyboard fault in Carla described above. A [source build in REAPER on Ubuntu](../../archive/test-results/2026-12-27-linux-window-keys/README.md) passed the keyboard checks with both programs. Still owed, as checks of step 3: REAPER with the release package, a Plasma session, a hand on a real pointer and keyboard, and a project reverted with the window open in a real host.

### What counts as working in a real host

For step 3, from the chooser proposal. A picture alone cannot show which filter played, so each journey ends in something heard, rendered or read from the log.

- Choose the [first-use examples](../../../examples/first-use/README.md) from disk: the mono impulse response on a mono track, then `stereo/filter.cfg` on a stereo track at 48 kHz, and compare a render with `stereo/expected.wav`.
- Cancel a second choice. Try a missing impulse response, then the six-output crossover during stereo playback: the working filter must still play and save. Also a failed first load, and a kept mismatch, against the [rules for a filter that does not fit](../../use/plugin-filters.md#when-a-filter-does-not-fit).
- Choose `formats/formats.txt`, save, move the example folder away and reopen: the saved list plays the matching entry at 48 and 96 kHz without the window, and the host notices the edit even while stopped.
- Record the host's version, the session type, the package, the display scale, keyboard access and any gap a screen reader finds in the [host matrix](../host-compatibility.md).

### What step 4 checks first

Before a second view is built, use the host's own Filter control in Qtractor, Jalv, Ardour and Carla, and record which hosts can pick a file, show the result after a refusal and save it. Only for a host that lacks a chooser but embeds an LV2 UI:

- declare the UI in the [bundle's metadata](../../../plugins/lv2/generate_ttl.py), and try `ui:requestValue` for the host's own dialog where the host supports it (`lv2/lv2` at `3c57dae`, `ui.lv2/ui.meta.ttl`);
- otherwise have the UI send a `patch:Set` with an `atom:Path` on `control`, ask for the current file with `patch:Get`, listen on `notify` and read `status`;
- test rapid choices, a missing worker and a refusal, and show the file the plug-in reports even when it differs from the last choice. The [existing worker](../../../plugins/lv2/plugin.cpp) still loads the file;
- keep the existing ports, URIs, state and operation without a UI, PipeWire included. A detailed reason in the UI needs the report on the notify port (LV2-6).

### A compact window as the stopping point

A proposal for jrp, from the outside review of 22 December 2026, not a decision: stop after steps 3 and 4. Linux would then have the compact window (the chooser, what plays, the status and its refusals, and the playback settings) and no Response, Speakers or Details, until people who use Convolver on a Linux desktop ask for them. Nobody on the project runs a Linux desktop daily, and step 5 is most of the estimated 3,500 to 4,500 lines, kept in step with two other windows without being seen. The plan's order already allows this: nothing in steps 1 to 4 depends on step 5.

The design review of 22 December 2026 adds a reason. Response, Speakers and Details need content of any size (a plot, a file list, the diagnostics text), which the [summary](#the-summary-always-fits) does not carry: step 5 would need a second way to fetch it, kept in step with the other windows too.

## Risks and the fallback

There are two fallbacks, in this order, if step 1 cannot make the window behave inside REAPER's and Ardour's own windows.

1. **The same program as a window of its own.** Almost every oddity step 1 met (telling the toolkit where its window is, taking the keyboard, the host's window going first, fractional sizes) comes from placing one program's window inside another's, not from running the window in a second process. The same Qt 6 program and messages can instead show an ordinary window that the desktop manages, kept in front of the host's and closed with the plug-in's. That also works where the host runs natively on Wayland. LV2 (`ui:showInterface`) and CLAP (floating windows) offer it outright. VST3 has no such offer, so its view in the host's window would hold only a line saying where the window is. From the design review of 22 December 2026.
2. **Route 4, a small VSTGUI view.** Step 1's VST3 glue carries over to it. The [trial of 24 December 2026](../../archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md#what-vstgui-would-have-needed) lists what it would need first: VSTGUI in a library of its own that is loaded only when a window opens, a file dialog that does not hold the host's window thread, a check on its X11 connection, and an answer for screen readers.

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
(PLUG-112). It ships nothing. Later that day, after his reviews of the
first prototype, he set the order: the lifecycle and messages are settled
first ([who owns what](#who-owns-what)), the Qt 6 face lands first, and
the GTK 4 face and the web page follow it. They are postponed, not
dropped. The GTK 4 face as it passed the face tests at 100%, 150% and 200%
is at commit `237b2dc` (`plugins/window/gtk4/main.cpp`), written for the
first prototype's messages. It passed on Ubuntu 24.04 (GTK 4.14). CI's
newer Ubuntu refused to compile it: its GTK marks the X11 calls the face
places its window with as deprecated (since 4.18), and the build treats
warnings as errors. The Qt 6 face compiled there unchanged.

On 24 December 2026 jrp asked for the Qt window program to be compared
with a small VSTGUI view before going further, and with
[both tried side by side](../../archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md)
chose to keep the window program. His answer was to that one question,
the route: it is the later choice where it differs from that of 25
October 2026, VSTGUI as a stop-gap, which the plan of 10 November kept.
The [order of fallbacks](#risks-and-the-fallback) he set on 22 December
was not asked about and stands. The same day he settled [what the window program is given](#what-the-window-program-is-given):
it always starts without the host's `LD_LIBRARY_PATH` and `LD_PRELOAD`.

Later on 24 December 2026, asked what should happen next to the
prototype's pull request (ready it to merge as it was, keep it a draft
until someone tries it on a real desktop, or add the GTK 4 face first),
jrp chose to add the GTK 4 face first. It was rewritten from `237b2dc` to
the messages and behaviour the Qt 6 face has since, and is in the
prototype from 25 December, [beside the Qt 6 face](#the-two-faces-side-by-side).
It compiles with GTK's deprecation warnings silenced for its file. At that point the
pull request stayed a draft. The web page was still to follow then.

On 26 December 2026, after his trial of both faces on an Ubuntu desktop,
jrp asked for the Linux window to be made ready for release, so that its
absence stops being a limitation, and settled what step 2 had left open:

- **Both faces, Qt 6 preferred,** the GTK 4 program where Qt cannot run.
  Qt 6 is not part of a stock Ubuntu desktop (it is in `universe`),
  GTK 4 is (in `main`).
- **The system's libraries.** Neither toolkit is shipped, and the plug-in
  stays usable without either.
- **No web page.** Route 2 is dropped, which reverses its place in the
  choice of 22 December.
- **One shared model and one set of behavioural tests** for both
  programs, to keep what is written twice small.
- **The first release's scope:** the small window of step 3, VST3 first
  and LV2 afterwards, with hosts in a sandbox deferred. His Ubuntu
  desktop trial stays as a check before a release, with REAPER where it
  is installed.

Still open: whether to stop at the compact window. The
[proposal above](#a-compact-window-as-the-stopping-point) is steps 3 and
4 only, until Linux desktop users ask for more; the first release's
scope is that, and step 5 has no date.

Decided on 22 December 2026: this is the one plan for VST3-13 and LV2-6. The filter chooser proposal of 21 December 2026 (pull request 770), which recommended a small VSTGUI view with a desktop-portal dialog, is closed, with its material carried here: [choosing a filter](#choosing-a-filter), the [plug-ins compared](#convolution-plug-ins-with-a-window), the checks for [real hosts](#what-counts-as-working-in-a-real-host) and for [LV2](#what-step-4-checks-first), and VSTGUI kept as the fallback. Both items stay open.

### Where this plan differs from the chooser proposal

The two agree on what to build first and how to test it: a small window with **Choose Filter**, what plays and a refusal that says what still plays, proven in REAPER and Ardour. They differ on where the controls run.

- The proposal set aside a separate program because it would have to find the right instance and carry choices back across a process boundary. Here the plug-in starts the program itself and hands it a socket, so there is nothing to find, and the plug-in sends [a bounded summary](#the-summary-always-fits) over that socket.
- Its preferred file dialog, the desktop portal, would have to be written by hand against D-Bus inside the plug-in. A toolkit's own file dialog can use the portal with no D-Bus code of ours.
- Its VSTGUI view serves VST3 only and has no screen-reader support. The window program serves every format.

### How this sits with earlier decisions

- **21 December 2026, native controls with the layout policy in shared C++.** Consistent: Qt or GTK is a third native toolkit, and the shared C++ model runs in the plug-in and supplies the text for both faces.
- **21 December 2026, a custom vector interface is too much accessibility work.** This is the case against VSTGUI on Linux, where it has no accessibility at all.
- **21 December 2026, a WebView is worth a prototype only if demand justifies it.** Route 2 was that prototype, planned for step 1 and never built: jrp dropped it on 26 December 2026.
- **24 October and 10 November 2026, no GTK or Qt inside a host.** Kept: the toolkit never enters the host's process.
- **10 November 2026, the Linux window waits until Linux VST3 users ask.** Step 1 ran ahead of that, as it shipped nothing and settled the route; jrp gave the word for steps 3 and 4 on 26 December 2026.

## Sources

Read on 22 December 2026.

- [steinbergmedia/vstgui](https://github.com/steinbergmedia/vstgui) at commit `1dceb34`, cloned: `README.md`, `vstgui/CMakeLists.txt`, `vstgui/lib/platform/linux/`, the tags and the commit history.
- [steinbergmedia/vst3_pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces) at commit `4f547e8` (VST 3.8.1), cloned: `gui/iplugview.h` and `gui/iwaylandframe.h`.
- [BruteFIR 1.0o source](http://archive.ubuntu.com/ubuntu/pool/universe/b/brutefir/brutefir_1.0o.orig.tar.gz) from Ubuntu's archive: `CHANGES`, `brutefir.html` and `bflogic_cli.c`. Its own site could not be reached from here.
- [VST 3.8.0 release notes](https://steinbergmedia.github.io/vst3_dev_portal/pages/Versions/Version+3.8.0.html), through a web search: Wayland support contributed with Studio One.
- GTK's plans, through a web search: [the X11 backend's deprecation in GTK 4.18](https://www.phoronix.com/news/GTK-X11-Now-Deprecated), and [GTK 4 keeping X11 until its end of life](https://discourse.gnome.org/t/deprecated-x11-backend/30510). GNOME's [X11 session removal](https://blogs.gnome.org/alatiera/2025/06/08/the-x11-session-removal/).
- For the chooser proposal, read on 21 December 2026: `x42/zconvo.lv2` at `05405cb`, `HiFi-LoFi/KlangFalter` at `a91da61`, `kronihias/mcfx` at `d7d7d4c`, `lsp-plugins/lsp-plugins-impulse-responses` at `048e3eb` and `lv2/lv2` at `3c57dae`.
- Qt 6.4.2 as Ubuntu 24.04 packages it: the SPDX line in `QtWidgets/qwidget.h`, `QtGui/qwindow.h` and `QtCore/qobject.h`, and the package's copyright file.
- Ubuntu's package lists for 22.04, 24.04 and 26.04 at `archive.ubuntu.com`: the GTK 3 and WebKitGTK versions and sections.
- Convolver at `a8846de`: [`plugins/au/view_properties.hpp`](../../../plugins/au/view_properties.hpp), the [windows plan of 10 November](2026-11-10-windows-linux-plugin-windows.md), [live PCM and local control](../../develop/build.md#live-pcm-and-local-control) and [pull request 770](https://github.com/jrp2014/convolver/pull/770), the chooser proposal.
