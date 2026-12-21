<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Choosing a filter on Linux

Proposal for VST3-13 and LV2-6, 21 December 2026, based on `7e4245c`.
[Open work](../../../TODO.md) · [Earlier windows plan](2026-11-10-windows-linux-plugin-windows.md)

**Start with a small VST3 window.** Let someone insert Convolver on a
stereo track, choose a filter from disk, see which filter plays and reopen
the project without the source files. Keep the host's LV2 chooser wherever
it works. Try a separate LV2 window if a host people use cannot offer that
choice. This proposal leaves the shipped plug-ins and their dependencies
unchanged.

## What the host can do today

- **LV2.** A host can turn Convolver's [Filter path](../../use/plugin-lv2.md#lv2-filter-files)
  into a file chooser. In the [Linux host results](../host-compatibility.md#linux-hosts),
  Qtractor 1.5.11 played the stereo example this way and reopened it
  without its files. A headless render in another host tells us nothing
  about its chooser.
- **VST3.** On Linux the [editor stub](../../../plugins/vst3/editor_none.cpp)
  returns no view. A host can offer numeric controls and load a prepared
  preset. Neither supplies a file browser for an arbitrary impulse response
  (IR), configuration or list. A Filter Slot would switch between filters
  already in a bank. A configuration list picks its own entry to suit the
  host's rate and channels. Neither fills this gap.

## What other plug-ins put in the window

This comparison draws on source code inspected on 21 December 2026.
It covers the controls each plug-in offers. Linux host behaviour remains
to be tested.

| Plug-in and source | How someone chooses | What to take from it |
| --- | --- | --- |
| x42 ZConvolver, `x42/zconvo.lv2` at `05405cb`, README and `lv2ttl/` | One variant offers presets only. The configurable one exposes the IR as a writable LV2 path. | Keep presets for collections and a host file control for personal files. Convolver already has both routes in LV2. |
| KlangFalter, `HiFi-LoFi/KlangFalter` at `a91da61`, `Source/UI/IRComponent.cpp` | Click a button to browse. It then shows the file name, channels and duration beside a waveform and channel selector. | Put the result beside the action. Show the active filter and format even if the graph waits. |
| mcfx_convolver, `kronihias/mcfx` at `d7d7d4c`, `mcfx_convolver/Source/PluginEditor.cpp` | The preset menu has separate configuration and WAV choosers. A drop accepts one `.conf` or `.wav`. | Make a configuration as easy to pick as an IR. One picker can pass either, plus lists, to Convolver's existing reader. |
| LSP Impulse Responses, `lsp-plugins/lsp-plugins-impulse-responses` at `048e3eb`, `impulse_responses/stereo.xml` | The sample control has preview and load status. A folder list and previous and next buttons support auditioning. | Useful for comparing many IRs. Defer automatic audition. A neighbouring file may describe a different speaker layout. |

## Which window to build

Effort is relative to the existing adapters. Each route assumes that a user
can still load a saved project without a display.

| Route | What it buys | Cost and reason to choose it |
| --- | --- | --- |
| Keep host controls | No new code or dependencies. Works today where the LV2 host shows Filter. | Lowest cost. Stop here for an LV2-only audience with a working chooser. VST3 still needs presets. |
| Desktop front end to `convolver-preset` | Browse, validate and make a preset outside the host. Native GTK or Qt controls can expose labels to screen readers without loading the toolkit into the host. | Small to medium. Useful for preparing libraries or several hosts. Requires a second import step and a host that can load the preset. No live feedback from this instance. |
| **Small VSTGUI view for VST3** | One action inside the instance that lacks it. Use the SDK's view integration and Convolver's own controller. | Medium. Matches the [recorded toolkit choice](../decisions.md). Desktop libraries, focus and a separate dialog strategy need testing. Drawn controls lack native screen reader support. |
| Small custom X11 view, using XCB directly or a thin layer such as Pugl | A button, name and status with control over linked libraries. A common drawing layer could serve LV2. | Medium to high. Take this route if the dependency budget rules out VSTGUI. We would maintain text rendering, scaling, keyboard focus, accessibility, event handling and eventually drops. X11 alone misses native Wayland hosts. |
| Optional LV2 UI in its own library | Works where the host embeds a UI yet omits the path control. Keeps UI libraries out of the audio binary. | Medium. Needs host support for the UI type and message delivery. It cannot supply a missing LV2 worker or help VST3. |
| One full Linux editor shared across formats | Recent Filters, examples, settings, diagnostics, meters and graphs could use one layout. Helps when a host hides settings such as [Ardour's VST3 Gain mode and Latency](../../use/plugin-hosts.md#ardour). | High. Reuse the portable model. Each format still needs its own embedding, lifecycle and reporting code. LV2 would need richer messages. Worth revisiting for parity. |
| Adopt a framework such as JUCE for the plug-ins | A common widget library, choosers and format wrappers. | Highest if replacing the adapters. Recheck licences, permanent identities, automation, recall and every host workaround. Hard to justify for one button. See the [earlier comparison](2026-11-10-windows-linux-plugin-windows.md#routes). |

An external application for live control adds work beyond making presets. It has to find the right instance, carry the choice back across a
process boundary and notify the host of an edit. Consider it only if
controlling a running headless instance becomes a goal.

## How to open a file

The window and the file picker are separate choices. Start with **Choose
Filter**, the current filter's name and format, and a status line with the
reason and remedy for a refusal. For example, after choosing a crossover
on a working stereo track, the window could show both file names.

```text
[ Choose Filter ]   Playing room.cfg   48 kHz   2 in → 2 out
crossover.cfg needs 6 outputs. The track has 2. room.cfg is still playing.
```

Use the [window model](../../../portable/window_model.hpp) for wording.
Open one file, with an All files choice so a list with an unusual name is
reachable. Accept the [same inputs as the other windows](../../use/plugin-filters.md#loading-a-filter),
including a Convolver `.vstpreset` in VST3. Keep keyboard access, visible
focus, Escape to cancel and readable text at desktop scale. A drop or
recent entry is a useful shortcut once the picker works.

| Picker | Benefit | What could prevent a load |
| --- | --- | --- |
| VSTGUI's stock X11 selector | Least integration work for a first demonstration. | At `steinbergmedia/vstgui` commit `1dceb34`, `x11fileselector.cpp` looks for Zenity or KDialog under `/usr/bin` and reads the result synchronously. Neither installed means no dialog. Waiting on the UI thread may stall the host. |
| **Asynchronous desktop portal** (`org.freedesktop.portal.FileChooser`) | Desktop's own dialog, with keyboard and accessibility support. No GTK or Qt event loop inside the host. Works with sandbox permissions where available. | Needs a session bus, a portal backend, a parent window handle and URI handling. A grant for one file may exclude a configuration's relative IRs or a list's other entries. Test the whole folder of examples in a sandbox. |
| Launch a helper asynchronously | Zenity or KDialog can cover a desktop without a working portal. A bundled helper gives more control over parenting and messages. | Availability, focus, cancellation and child cleanup become our job. Launch with arguments, avoid shell parsing and reap the child on close. Bundling adds a release target. |
| Embedded browser or path field | No separate dialog service. A pasteable local path also gives a small fallback. | A browser needs directory navigation, mounts and keyboard support. Pasting a path is awkward and cannot grant access through a sandbox. |

Try the portal first for distribution, with a path field when the service
is unavailable. Treat user cancellation as final. For an inaccessible
relative file, identify the missing file and explain that the host needs
access to the containing folder. Apply the existing [list checks](../../use/plugin-filters.md#configuration-lists).

## Prototype and tests

1. **Prove the VST3 view can open and close.** In the [VST3 build](../../../plugins/vst3/CMakeLists.txt)
   keep the no-editor build and add an opt-in Linux implementation of
   `create_editor`. Try an X11 child (`kPlatformTypeX11EmbedWindowID`) with
   the host's `IRunLoop`. Unregister timers and file descriptors on detach.
   Try REAPER on Linux first, then Ardour. Record the actual parent type,
   focus and scaling on X11 and under XWayland. A native Wayland host
   needs a separate test with `kPlatformTypeWaylandSurfaceID` and
   `IWaylandHost` (`steinbergmedia/vst3_pluginterfaces` at `4f547e8`,
   `gui/iplugview.h`). Decline unsupported parents and check the host
   still offers its generic controls.
2. **Connect one file choice.** Return the local path to
   [`Controller::load_file`](../../../plugins/vst3/controller.cpp) on the
   controller's UI thread. It already reaches the [processor](../../../plugins/vst3/processor.cpp)
   and [chosen-file reader](../../../portable/chosen_file.cpp), reports
   preset edits and marks the project changed. Read back `Controller::report()`.
   Acceptance alone can mean a filter is kept but silent. Never open a
   dialog, read files or prepare filters in the audio callback. Measure
   how long the synchronous load holds the UI with a large list.
   Invalidate pending replies on close, replacement or project restore.
   Test two instances, closing with a dialog open and a late reply.
3. **Protect headless hosts.** Prefer loading a separate UI library only
   when a view is requested. Direct linking is simpler but a missing
   desktop library can then break even a scan. Verify the optional library
   survives a bundle move, stays loaded while views exist and can be
   absent without breaking preset load or render. Check the no-window
   Status advice too (`Processor::chooses_files` uses `has_editor()`).
   Before shipping, cover the SDK submodule, desktop libraries, licence
   notices, source archive and binary inventory in the [package checks](../../develop/releasing.md).
   Keep the Linux x86-64 glibc 2.35 floor.
4. **Check the LV2 gap before building a second view.** Exercise the
   generic Filter control in Qtractor, Jalv, Ardour and Carla. Record which
   hosts can pick a file, show the result after refusal and save it.
   If a target host lacks a chooser but embeds an LV2 UI, declare the UI
   in the [bundle metadata](../../../plugins/lv2/generate_ttl.py) and try
   `ui:requestValue` for a host dialog where supported
   (`lv2/lv2` at `3c57dae`, `ui.lv2/ui.meta.ttl`). Otherwise let the UI
   send a `patch:Set` with an `atom:Path` on `control`. Request the current
   file with `patch:Get`, listen on `notify` and read `status`.
   Test rapid choices, a missing worker and a refusal. Show the file
   the plug-in reports even when it differs from the last choice. The
   [existing worker](../../../plugins/lv2/plugin.cpp) still loads the file.
   Start with the reported file, status and host log. A detailed reason in
   the UI would need the proposed report. Preserve the existing ports,
   URIs, state and operation without a UI, including PipeWire.

### What would count as working

- Under a virtual X display, automate attach, keyboard selection, cancel,
  detach and reopen. Simulate a missing dialog service and a delayed
  result. Run the [adapter tests and audio comparisons](../../develop/plugin-testing.md)
  with and without the view. Check the packaged plug-in on a clean
  desktop and in a container without a display or UI libraries.
- In a real host, choose the [first-use examples](../../../examples/first-use/README.md)
  from disk. Try the mono IR on a mono track, then `stereo/filter.cfg`
  on a stereo track at 48 kHz. Compare a render with `stereo/expected.wav`.
  Cancel a second choice. Try a missing IR, then the six-output crossover
  during stereo playback. The working filter must still play and save.
  Also check a failed first load and a kept mismatch against the
  [format-specific rules](../../use/plugin-filters.md#when-a-filter-does-not-fit).
- Choose `formats/formats.txt`, save, move the example folder away and
  reopen. Verify the saved list plays the matching entry at 48 and 96 kHz
  without the window. Check the host notices the edit even while stopped.
  Record host version, session type, package, display scale, keyboard
  access and any screen reader gaps in the [host matrix](../host-compatibility.md).
  A screenshot alone cannot establish which filter played.

## Decisions for jrp before implementation

1. Is the first target direct selection in a Linux VST3 host, or is a
   particular LV2 host missing a usable chooser? The latter would move
   step 4 first.
2. Is a chooser with name and status enough for the first release? If a
   host hides its generic controls behind the view, decide whether to add
   the four settings before shipping. Leave graphs and browsing for later.
3. May the Linux package include an optional VSTGUI library and use a
   desktop portal? Confirm the dependency and accessibility trade-offs
   after the prototype, before making the view a release default.
