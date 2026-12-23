<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# jrp's review of 1.4.70, 23 December 2026

jrp reviewed 1.4.70 (`1e731b1`), including the three fixes from the
1.4.68 smoke test (AU-26, VST3-52, REL-54), against 1.4.53. He found the
fixes sensible but the window more complex than before, and recommended a
short stabilisation phase before the next substantial editor feature. Each
finding was checked by reading the code at `v1.4.71` (`c7f964e`), whose
code is the same as `1e731b1`: only the release notes and the folded
fragments differ. Nothing was run on macOS or Windows for this check. jrp
reproduced the evidence parser's gap with a synthetic smoke log. On
23 December 2026 he chose to do the phase before EDGE-4 and EDGE-20; the
[TODO items](../../../TODO.md#editor-stabilisation-of-23-december-2026)
follow his order.

| Finding | Verdict | Evidence | Item |
| --- | --- | --- | --- |
| A Windows upgrade can remove the working version | Holds | `installer.nsi` runs the old uninstaller first. An `Uninstall.exe` that can be neither deleted nor renamed stops setup with "The previous version is already removed"; a file in use while the new files are written would leave half an installation | REL-55 |
| Windows upgrades are tested only over the candidate itself | Holds | `clean_machine.py` installs over its own candidate, holding the uninstaller as a program image, which still allows a rename. No upgrade from the previous published Windows release, and no hold without delete sharing | REL-55; both architectures from the previous release in #789's side-by-side job |
| Smoke evidence can credit playback to an unconfirmed candidate | Holds | `evidence.py` drafts GarageBand when part G has no failed check and G2 is ok: its required checks are empty and G1 is not among its observations, so a failed "Audio Unit is X" in part C does not stop it. REAPER's tests do not require "VST3 is X" either | REL-57 |
| Smoke prompts ask several things for one answer | Holds | For example Q1/Q2: "Anything clipped or confusing? Refused file, still playing and remedy clear? Echo uninterrupted, frame, Show and Gain steady, focus still on Choose Filter?" | REL-58 |
| The Mac top line keeps an old fit | Holds, not reproduced | `fitTopLine:` runs only from `setFrameSize:`; `show:` changes the status word without it. Windows works it out again in `arrange()`, which runs on each change. It matters only below about 350 pt wide, since the window is 560 pt or wider unless a host forces it | PLUG-116 |
| The status changes width with its word | Holds | Both systems size it to the word shown, so the name's end and the status move when it changes; VST3-52 fixed the stale pixels, not the movement | PLUG-116 |
| Responsibilities interact in the window | Holds | Resizing, host sizes and scales, scrolling workspaces, problems, asynchronous analysis, keys and accessibility all reach the layout; `window_model` decides some of it | PLUG-117 |
| The new regression tests check size, not content | Holds | `remote_view.swift` checks only the outside size (at least 560 by 400) out of process; the VST3-52 test compares the painted extent with a forced repaint, so two equally clipped paintings pass | TEST-8, AU-27 |
| Buttons change their names to "Copied" | Holds | Copy Diagnostics, the fix's copy button and Plot options show `words::copied` for 2 s; only the Windows Plot options keeps its accessible name (`menu_button()`) | PLUG-118 |
| Escape on macOS | Holds | Already filed | PLUG-115 |
| Try an Example is hard to find with no filter | Holds | It is a submenu of Choose Filter, behind the split button's arrow on Windows, named in one sentence of the no-filter box | PLUG-119 |
| Response shows a lot at 560 by 640 | Holds | View, input, legend, Plot options, plot, cursor, caption, finding, suggestion, advisory, further analysis and speaker selection share the workspace | PLUG-119 |
| The newcomer's walkthrough can run | Holds | Response has been the default since #762; 1.4.71 is the first release with it | PLUG-102, after PLUG-119 |
