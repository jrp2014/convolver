<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-28

## Changed

- Plug-ins (DIAG-28): the Status parameter splits Waiting in two. **Waiting
  for host** means the host has not sent its audio settings yet; the new
  **Mismatch** means it has, and the kept filter does not suit them, so it
  plays silence (or Mix's dry share) until they change. A filter chosen
  while the host's only start was a placeholder (Audacity's 44.1 kHz) stays
  Waiting for host. **Fault** is now **Audio fault**, in LV2's `status` port
  and at the start of the Status text too, and the window no longer has
  a Silent badge of its own: a refusal that leaves nothing playing reads
  Load failed, as Status does. The Gain mode menu reads Manual, Auto
  (Estimated) and Clip-safe (Static) in every format and host; the
  window's and the log's advice to choose a Gain mode uses the same words
  (log lines that say which mode plays keep Estimated and Clip-safe); the VST3
  short titles are GainMode and Latency. See
  [status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log).
- Plug-in window (DIAG-28): a refused file's box gives the reason in bold,
  then what plays and the quickest fix, with the whole explanation under
  **Failed load details**. A project or preset saved after a failed load
  reads "No filter is playing. The project or preset was saved after a
  filter failed to load. Choose a filter to hear audio again." Renamed:
  Audio to **Host and signal**, Host to **Host audio settings** ("✓ matches
  the filter"), Ring-out to **Tail**, Worst-case peak to **Theoretical
  peak** ("won't clip input up to full scale at this Gain and Mix"), File,
  software and log to **Technical details** (Filter file to **Filter
  source**), Reload When the File Changes to **Auto-Reload While Window Is
  Open**, Recent to **Recent Filters**, Show Log to **Show Log in Finder**
  (**in Explorer** on Windows), None and Restored filter to **No filter
  loaded** and **Saved filter (no name)**. A refused preset the host chose
  is listed as **Refused preset**. Routing names bypass when it is on, and
  the Latency row says a choice is "pending" or "applies when the host next
  starts the plug-in", wrapping rather than cut short. The fact labels are
  wider, to fit "Host audio settings", and screen readers call the details
  "Technical details". See
  [Convolver's window](../docs/use/plugin-window.md).

## For contributors

- Plug-ins (DIAG-28): `HostStatus::mismatch` is appended as value 6, so the
  VST3 Status parameter has seven steps and the Audio Unit's runs to 6;
  `gain_mode_label()` gives the menus' words, while the log keeps
  `gain_mode_name()`. LV2's port maps Mismatch to Load failed. Tests:
  `native.host_report`, `native.window_model`, `vst3.adapter`, and the
  Mac and Windows editor and adapter tests (`au.editor`, `au.adapter`,
  `vst3.editor`, the Windows window's test) expect the new words;
  `native.host_report` also checks a refusal during a placeholder start,
  a restored failure and a refused preset. The log's note on faults held
  behind a kept filter (ROBUST-14) now reads "The status shows Mismatch
  instead of Audio fault", and `native.host_report` checks that the word is
  the Status parameter's own.

## Done

- [x] **DIAG-28 — The window's labels, the Status words and the Gain mode
  names from the diagnostics audit of 0.22.79.** 4 December 2026
  ([Convolver's window](../docs/use/plugin-window.md)).

## Decisions: Plug-in behaviour

- **4 December 2026.** jrp adopted the whole diagnostics audit of 0.22.79:
  Waiting split into Waiting for host and Mismatch, the Gain mode labels
  Auto (Estimated) and Clip-safe (Static), and every window rename, taking
  the clearer or more consistent of two offered wordings, otherwise the
  first. Status words stay without "(silent)": Status never names silence
  that is not happening. See
  [Convolver's window](../docs/use/plugin-window.md).
- **4 December 2026.** jrp kept silence after a failed load or restore with
  no filter (the 21 October decision stands): after a failed load the user
  expected a particular filter, and passing dry audio could make a broken
  session sound plausible; equal channel counts say nothing about whether
  the missing filter attenuated or corrected the room. A deliberately empty
  instance still passes audio. A refused replacement keeps "Load failed,
  previous filter kept". See
  [status and the Convolver log](../docs/use/plugins.md#status-and-the-convolver-log).
