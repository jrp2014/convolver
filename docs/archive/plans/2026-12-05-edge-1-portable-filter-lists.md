<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# EDGE-1 plan for portable filter lists

> **Archived 10 December 2026 as done.** EDGE-1 shipped in 1.2.7: part 1
> (#580) and part 2 (#581), and jrp's REAPER check of a list passed in the
> 1.2.7 smoke test ([record](../reviews/2026-12-10-release-evidence-1.2.7.md#host-results)).
> The window naming only `filter.cfg` became PLUG-91.

5 December 2026. Planned after 1.0.

## Choose a list once

Suppose a list contains stereo filters for 48 and 96 kHz and a six-output
crossover for 48 kHz. Choose the list on a 48 kHz stereo track and hear
the stereo filter. Change to 96 kHz and hear the other stereo filter.
Return to 48 kHz and give the plug-in six outputs and two inputs, and hear
the crossover. This should work with the window closed and after moving
the saved project to a computer without the original files.

**Today** the plug-in already makes that choice when the list is opened.
It keeps and saves only the chosen entry. If the host later needs another
entry, choose the original list again. Returning to a format the saved filter
fits lets it play again. The [existing journey test](../../../tests/native/journey_tests.cpp)
illustrates the gap with distinct echoes at 44.1 and 48 kHz. After choosing
the list at 48 kHz, its fully wet output is silent at 44.1 kHz even though
the list contained the correct filter. The window can retry an initial
choice made before the host format was known. That retry reads the file.

**With EDGE-1** the project keeps every entry that could be chosen. When
the host changes format, Convolver makes the same choice from that saved
list. If nothing fits, keep the list, say what the listener hears and give
one format that would work. A missing required file or an oversized list
refuses the entire import. A working filter keeps playing. A failed first
load is silent. Choosing an individual filter remains available.

The recorded decisions on [plug-in behaviour](../../project/decisions.md#plug-in-behaviour)
and [file formats](../../project/decisions.md#identities-and-file-formats) cover this
behaviour, the existing versioned project state and its size limit. They add no
settings or modes. The exact saved representation still needs review.

## How a filter is chosen

Use the sample rate and input and output counts the host actually gives
the plug-in. The rate must match. An exact channel match wins. Next comes
an entry with the right output count that reads the most inputs the host
can supply. Then try the existing default routings in list order, including
mono on each channel and a direct four-channel IR as true stereo where
eligible. The first entry wins a tie, including inside nested lists.

A speaker change that changes channel counts can select another entry.
Changing from a 5.1 layout with side surrounds to one with rear
surrounds leaves the counts the same. It cannot select a different entry. Speaker labels are advisory today.
Keep the existing speaker notice, name the chosen entry and tell the user
that selection uses rate and channel counts. Do not infer speaker routing
from filenames or reorder channels. The user can choose a particular
configuration directly when the counts alone cannot express the choice.

Use the existing file chooser in VST3 on macOS and Windows, the Audio Unit
(AU), or an LV2 host that offers one. Linux VST3 and LV2 hosts without a
chooser can recall a compatible project or preset containing a saved list.
They have no direct route from a text list in this plan. Keep the existing
single-entry export from a text list in `convolver-preset`. If converting an
already saved list would require guessing an LV2 target plug-in, refuse
the export and explain that the target has fixed input and output counts.

## What the plug-in tells the user

Use the existing Status parameter for a short ASCII account of what is
audible. The window names the entry. Technical details, Copy Diagnostics
and the log can show the actual rate, channels, routing and list position
when names repeat. LV2 has a numeric status port and a textual host log.
Give advice that works for that adapter and show valid combinations of
rate and channels together.

| Situation | Example for the window or log |
| --- | --- |
| Matching crossover | “Playing crossover.cfg at 48 kHz. It reads inputs 1 and 2 and feeds six outputs.” |
| Host running at 96 kHz with two inputs and six outputs, fully wet | “Silent. No entry fits 96 kHz with two inputs and six outputs. Switch to 48 kHz to use the crossover.” |
| Bypass on, 44.1 kHz stereo, no entry fits | “Silent, bypass too. No entry fits 44.1 kHz stereo. Set the track to 48 kHz stereo to hear the stereo filter.” |
| Replacement list missing an IR | “Could not load room96.wav for stereo96.cfg. The previous filter is still playing. Restore the missing file and reload the list.” |
| List too large | “This list is too large to save with the project. Choose a smaller list or an individual filter.” |

For the crossover example, the short Status can say “Silent, bypass too,
waiting for …”. Show the reason and a matching rate and channel
setup in the window itself and in the textual log available without it.
Take the suggested format from the accepted list and the adapter.

If the host format is still unknown, say that Convolver is waiting for it.
On a refused replacement, report what actually remained active. Distinguish
the chosen list's name from the entry now playing after a switch or reopen.

When no entry matches, the list is kept unsuited (Mismatch) and plays
silence with no dry share, in bypass and at any Mix, whatever the entries'
counts (PLUG-84, jrp, 6 December 2026, which generalises the crossover rule
of 5 December 2026 to every kept filter, so no entry needs scanning). Once an
entry matches, that entry’s usual bypass and Mix rules apply.

## Work needed

Steps 1 to 4 are done in part 1 (with PLUG-84, 7 December 2026): what they
built is described in the
[adapter contract](../../develop/plugin-contract.md#configuration-lists) and
the [state format](../../develop/plugin-state-format.md#host-state). Part 2
(7 December 2026) found step 5 already done by part 1's import, which
watches every file the list reads and keeps the playing entry's figures,
and pins it in `native.journeys` `list_reload`; it checks the window's
entry in `native.journeys` and `vst3.adapter`, documents the
[route for an IR at another rate](../../use/configuration.md#a-filter-for-another-sample-rate)
and adds the first-use example `examples/first-use/formats/`. What remains
is the REAPER check under [how to verify](#how-to-verify-the-change-after-10).

1. **Import the list on the control thread.** Reuse the resolver and routing
   rules in [config.cpp](../../../portable/config.cpp) and
   [filter_file.cpp](../../../portable/filter_file.cpp), including the
   helpers shared with [inspection](../../../portable/inspection.cpp)
   (ROBUST-15). At each listed rate, retain each entry that wins for any of
   the 64 pairs from 1–8 inputs and 1–8 outputs. LV2's fixed layouts limit
   playback and advice in that instance. They do not limit what it saves.
   Validate the complete traversal, including nested lists and entries after
   the first match. Decode IRs for every potential winner. A fully shadowed
   configuration's IR need not resolve. Missing descriptions, unreadable
   direct IR headers, cycles, or a list with no usable entries cause refusal.
   Preserve CLI and explicit preset selection and the existing path rules.
2. **Save one ordered list.** Extend [HostState](../../../include/convolver/host.hpp)
   and the [CNVS codec](../../../portable/state.cpp). Keep native configurations,
   original positions, bounded display names and the information needed to
   distinguish a direct IR, including its B-format marking. Derive mono and
   true-stereo routings at playback. Keep versions 1–5 wherever they describe
   the complete behaviour. An old project can gain other entries only by
   importing the list again. Keep settings and preset name in the existing
   4,108-byte controller header read bound. Keep the size the encoder writes and its
   admission check in step, including list metadata. Count every list record against
   the 64 MiB limit, reserving 4 KiB once for settings and name. Check sizes
   before accepting the list, bound aggregate reads, decoding and temporary
   storage, and stream one immutable HostSnapshot after releasing the control
   lock. Preserve the preset wrappers and path-only LV2 project recall.
3. **Select at the existing host lifecycle points.** Use HostSettling and
   the existing rules for a chosen file, project restore, provisional host
   formats and failed replacements. VST3 and AU select on activation and
   actual format changes. LV2 selects for the fixed rate and layout on import
   or restore. Replace the initial window-dependent retry with selection from
   the accepted list. Keep file access, allocation, locks and engine preparation
   off the audio thread. Publish a prepared entry only while the request and
   host format still match. A live replacement on compatible buses keeps the
   existing crossfade. After a host reset or rate restart, start with the
   matching entry and fresh history from the first block, allowing for the
   reported latency. Reimporting a list with the same effective filter on a
   continuing timeline preserves its sounding tail.
4. **Use the selected entry's gain, tail and routing.** Keep the user's Gain
   mode. Each entry uses its own Clip-safe bound and Estimated figure. A live
   switch uses the cached estimate when available, otherwise the new entry's
   Clip-safe gain while the estimate is calculated. On activation select first,
   then finish the estimate before the first block, as the adapters do today.
   Preserve the existing [adapter contract](../../develop/plugin-contract.md)
   for a change during a render. VST3 waits on an offline restore, LV2 worker
   loads calculate in place, and AU and LV2 restores during rendering can use
   Clip-safe until the estimate arrives. Identify the gain actually in use.
5. **Reload local edits and save them.** While a locally chosen list's window
   is open and Auto-Reload is on, watch the list, the descriptions that
   determine selection and the IRs of every retained entry. An edit to an
   inactive entry updates the accepted list and uses the usual host
   change notification, including the VST3 dirty notification or its
   fallback and AU's present-preset notification. A failed reload keeps the
   last complete list. Key the chosen list's name to the list identity,
   separately from the playing entry. Restore and format switches read the
   embedded entries even when the original paths are gone.

## Saved representation

jrp approved state version 6 on 7 December 2026: written only for a list of
two or more entries, at most 256 entries, labels of at most 255 bytes from
the file name. The layout is in the
[state format](../../develop/plugin-state-format.md#host-state).

The proposed scope keeps today's count-based speaker selection, existing
chooser availability and clean restart at a host rate change. Selecting by
speaker labels at identical counts, adding a preset-authoring route, or
crossfading across different sample rates would be separate product choices.

## How to verify the change after 1.0

- Pin the current selector's winners and effective routing before extracting
  it. Cover exact and wider buses, nested ties, mono, true stereo, B-format,
  same-count speaker changes and fractional rates. Import on a fixed LV2
  layout and verify that a 2-in, 3-out entry survives for VST3 or AU.
- Use a literal wire fixture, old states, the exact reserved size boundary,
  one word over, malformed metadata, truncated later entries and trailing
  data. Check header-only, streaming and in-memory reads. A missing inactive
  winner, malformed suffix, or oversized import leaves the old audio,
  settings and saved list intact. A concurrent save gets one complete list.
  Verify zero original-file reads on restore and switching.
- In [native journeys](../../../tests/native/journey_tests.cpp) and
  [adapter comparisons](../../develop/plugin-testing.md#plug-in-comparisons),
  use distinct echoes and gains. Check every output, reported latency, tail
  and first rendered block at 48→96→48, on channel-only changes, on mismatch
  and on recovery. Check the gain with cold and warm caches at activation
  and on the adapter's supported live and offline paths. Exercise a reset,
  a live crossfade, stale preparation and preparation failure.
- With the example list on a 44.1 kHz stereo track, feed a nonzero signal.
  Check silence on every output with plug-in bypass on and again with
  bypass off and Mix fully dry. Check that the message names the crossover
  and offers a valid format. Apply that change with the same list loaded:
  at 48 kHz stereo verify normal stereo bypass, then the filtered audio
  with bypass off and Mix fully wet.
- In REAPER use one VST3 instance, choose a real list and close the window.
  Check the actual processing format during play and render. The REAPER
  7.86 baseline on macOS arm64 with Convolver 0.22.87 switched rates to
  six silent outputs. Change the track
  channels. Save at an unsupported format, remove the originals, reopen at
  a supported format and hear both entries. Check that the displayed entry,
  audible result and offered recovery agree. Separately, with Auto-Reload on,
  edit only an inactive IR, hear the current tail continue, save and reopen
  without the sources, then switch and hear the edit.
- Check VST3 component/controller arrival order, AU ClassInfo and parameters,
  and LV2 embedded state taking precedence over a path. Exercise preset-only
  recall, refusal of ambiguous LV2 export, the existing
  [upgrade suite](../../../tests/upgrade/README.md), validators, sanitizer
  CTests and pre-commit. Record host evidence and independent review.

With the implementation, update the [plug-in guide](../../use/plugins.md),
[window and Auto-Reload guide](../../use/plugin-window.md),
[configuration guide](../../use/configuration.md), [presets](../../use/presets.md),
[limits](../../use/limits.md) and [troubleshooting](../../use/troubleshooting.md).
Update the [state format](../../develop/plugin-state-format.md), adapter
contract, diagnostics, architecture and tests with the code. Update the
README, project status and changelog when the behaviour is verified.
