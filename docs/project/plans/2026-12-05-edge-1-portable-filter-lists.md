<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# EDGE-1 implementation plan: portable filter lists

5 December 2026. Revised following jrp's review of [EDGE-1](../../../TODO.md#edges-over-other-convolvers).
Implementation remains scheduled after 1.0.

## What the user gets

**Choose a filter list once.** Convolver automatically uses the right filter
when the host changes its sample rate or channel counts. Save the project,
reopen it or move it to another computer: the same filters work even if the
original list and impulse response (IR) files are gone.

For example, a list has a 48 kHz and a 96 kHz filter. Play or render at either
rate, then change rates: the corresponding filter plays without choosing
the list again, even with the window closed.

There are no new settings, modes, file formats to learn or routine decisions
for the user. The existing file chooser and project save are enough.

| Situation | What Convolver does |
| --- | --- |
| Host changes to a supported format | Selects the appropriate filter automatically |
| Host changes to an unsupported format | Keeps the list; says what is audible and which formats work |
| A required file is missing, unreadable or invalid | Refuses the list; names the problem and keeps the previous accepted filter |
| The complete list is too large to save | Refuses the list; suggests a smaller list or an individual filter |
| Project is moved or reopened | Uses the saved list, without reading the original files |

A failed first load remains silent, as today. Selecting one configuration
directly remains an explicit recovery route, not an automatic fallback.

## Owner decisions

Extend the existing self-contained, versioned plug-in state to hold an
ordered list. Preserve the existing encodings whenever they represent the
complete behaviour. Keep the 64 MiB limit per instance, including the 4 KiB
reserved for settings and a preset name. Refuse incomplete or oversized
lists as a whole, leaving the previous filter undisturbed. Keep the
implementation simple and reuse the existing selection and host machinery.

The detailed implementation below is a proposed way to satisfy those
decisions, not a frozen wire layout or a new user-facing contract. Record
any further permanent or sound-changing decisions with jrp before shipping.

## 1. Preserve selection order

- [ ] Extract a shared host selector from
  [filter_file.cpp](../../../portable/filter_file.cpp) and
  [config.cpp](../../../portable/config.cpp). Use the actual processing rate,
  inputs and outputs: first exact match, then exact outputs with the largest
  smaller input count (first at that count), then the first eligible default
  routing (mono per channel or a direct non-B-format four-channel IR as true
  stereo). Preserve nested traversal order, ties, fractional-rate refusal and
  advisory speaker notices. Leave CLI and explicit preset export selection
  unchanged.
- [ ] Pin today's results before refactoring across every fixture rate and
  supported host pair. In [native.filter_file](../../../tests/native/filter_file_tests.cpp)
  compare original position, effective routing and independently expected
  audio. Include a later exact 6→6 after 2→6, 4→6 versus 2→6 on a wider bus,
  nested and reversed ties, both default routings in both orders, native
  4→4 versus true stereo, B-format and fractional rates.

## 2. Import once and save the complete usable list

- [ ] Traverse the complete list on the control side, validating descriptions
  and retaining every entry that can win for a supported format, not just the
  current layout. Establish reachability over the common supported plug-in
  channel pairs, independent of the importing adapter's current layout.
  Apply adapter restrictions to playback and reporting. Preserve original
  positions, bounded display basenames, native configurations and source kind,
  including the unconditional Ambisonic marking (not merely the old
  layout-dependent diagnostic flag). Do not expand mono or true-stereo
  variants into separate saved copies.
- [ ] Decode all potential winners in one transaction. An unreachable entry
  need not have its referenced IR decoded, but missing or malformed
  descriptions, unreadable direct IR headers, cycles and unknown reachability
  are not grounds for silently dropping entries. Reject a list with no
  selectable entry. A malformed suffix after an otherwise successful match
  is a refusal too. Explain the offending entry and how to fix it. This is a
  deliberate change from the old loader, which could stop at the first match
  and succeed with an unused IR missing.
- [ ] Extend [HostState](../../../include/convolver/host.hpp) and its
  [codec](../../../portable/state.cpp) with the next CNVS version (6 if still
  available). Reuse the configuration-body encoding; store settings and
  preset name once, then an ordered count and bounded entry records. Keep
  native rates, counts, masks, delays, routes, gains and float coefficients;
  derive active selection, routing and engines rather than saving them.
  Specify the exact flags, field order, lengths, padding and validation
  before implementation review. Keep the header-only reader bounded, and
  handle unnamed lists and optional settings. Keep versions 1–5 for
  ordinary single-filter states; do not collapse a one-entry list if
  alternative routing or list identity would be lost. No compression,
  external assets or new preset container is needed.
- [ ] Apply PLUG-12/13/70 to the entire instance: at most 67,108,864 encoded
  bytes, of which 4096 are reserved once for settings and name. Count every
  header, entry, route, delay and coefficient, replacing actual settings/name
  bytes with the reservation for admission. Preflight the same size the
  encoder writes, with checked arithmetic. Enforce the absolute read/write
  limit separately. Retain resolver depth, visit, text and decoding limits
  cumulatively; bound aggregate temporary memory and work, including
  metadata, and stop on a proven overflow. Report the required size or a
  lower bound if decoding stopped early. Do not prepare every engine.
- [ ] Share the immutable accepted list in HostSnapshot under the existing
  control lock and stream its encoding after releasing the lock. Separate
  list identity from effective playback identity: reimporting a changed
  alternate updates saved state even if the active filter is unchanged.
  Extend state equality and controller naming consistently. Save one whole
  accepted snapshot, even during mismatch or replacement. Source paths are
  not needed for portable recall; do not consult them on restore or switch.
  Retain legacy path-only LV2 sessions and existing preset wrappers.

## 3. Switch at the host's processing format

- [ ] Keep the accepted list separate from the playing entry. Select at
  activation, actual rate and bus changes in VST3 and AU; in LV2 select for
  the instance's fixed rate/layout on import or restore. Use the existing
  HostSettling and request-kind rules: a valid list can wait for an unknown
  or provisional format; an empty or already unsuited VST3/AU instance can
  keep a valid bank until the host fits. A deliberate unsuitable replacement
  of a working filter on a settled host is refused; do not queue it for a
  future switch. Retain VST3 project-restore handling and LV2 mismatch
  refusal. A later unsupported format must not discard an accepted list.
  Remove the obsolete editor-dependent list retry when no longer needed.
- [ ] Extend the lifecycle state table before coding. In particular, agree
  the dry/bypass rule when no entry matches a mixed crossover/stereo list:
  proposed conservative default is no dry signal if any selectable entry
  has unequal input/output counts, or if the host counts differ. Otherwise
  preserve the existing equal-channel rules. Failed initial load and
  activation/preparation failure keep the existing safety rules.
- [ ] Prepare off the audio thread, publish only if the host format and
  accepted/requested list generations still match, and preserve an unchanged
  processor's sounding tail. Keep existing crossfades on compatible
  timelines and buses; restart cleanly at incompatible host boundaries.
  No file I/O, allocation, locking or FFT planning in processing. Offline
  render must be ready for frame zero without a worker race or editor poll.

## 4. Keep messages simple

Use the existing Status, window, Technical details, Copy Diagnostics and
Convolver log; LV2 retains its status port and textual host log. Show what
is playing, and what the user can do if it cannot play. Do not expose state
versions, internal selection ranks or memory budgets in normal use.

For a list with a 48 kHz 2→6 crossover and 96 kHz 2→2 filter, for example:

| Situation | Example text |
| --- | --- |
| Active | Playing crossover.cfg at 48 kHz. Filter reads inputs 1–2. |
| Unsupported | Silent at 96 kHz with 6 outputs. Use 2 outputs or switch to 48 kHz. |
| Refused replacement | 96 kHz filter file missing. Previous filter kept. |
| Oversized list | This list is too large to save with the project. Choose a smaller list or an individual filter. |

- [ ] In [host reports](../../../portable/host_report.cpp) and the
  [log](../../../portable/host_log.cpp), derive accepted rate/layout tuples
  from the selector and adapter. Group only equivalent tuples, not independent
  lists of rates and counts. Include original entry position when needed to
  distinguish duplicate names, native format and routing in details. Distinguish
  waiting, active, mismatch and refused replacement. Say what is actually
  audible, including dry/bypass, rather than always saying silent.
- [ ] In [native.host_report](../../../tests/native/host_report_tests.cpp)
  expand reported groups and compare tuples with the selector. Check
  disjoint layouts at different rates, multiple layouts at one rate, mono
  default routing, duplicate names, long lists and no editor. All surfaces
  must agree and remain useful after handoff.

## 5. Acceptance gates

- [ ] In [native.state](../../../tests/native/state_tests.cpp) add an
  independent literal wire fixture, legacy versions 1–5 and empty/failed
  states, exact reserved boundary and one word over, maximum name and settings
  at the boundary, metadata-heavy banks, malformed counts/flags/positions,
  invalid UTF-8, truncated later records and trailing data. Check streamed,
  in-memory and header-only readers, deterministic encoding, bounded
  allocations, newer-version refusal and transactional decode.
- [ ] Test missing selectable IR (including an inactive rate), missing
  unreachable IR, missing description, malformed/cyclic suffix, direct
  four-channel IR not redundant with an earlier 4→4 configuration, and
  aggregate overflow although each entry fits. Failed replacement preserves
  old audio, settings, identity and saved bank; failed first load saves the
  failure. Verify zero source reads during restore and switching with
  instrumented file access. Inject allocation/preparation failure.
- [ ] Extend [native.journeys](../../../tests/native/journey_tests.cpp),
  lifecycle and [adapter comparisons](../../develop/plugin-testing.md#plug-in-comparisons):
  48→96→48, channel-only and combined changes, unsupported format and
  recovery, no unsafe dry signal, repeated setup with a sounding tail,
  reimport changing only an inactive entry, settings/automatic gain and
  latency. Use deterministic barriers for stale preparation and save during
  replacement (whole old or new bank). Compare signed/delayed impulses and
  continuous signals with independent references; assert every channel,
  latency, tail and first offline frame.
- [ ] In REAPER's unattended private profile, use one project and VST3
  instance, choose a real list once and close the window. Verify actual
  processor format separately from displayed project rate (REAPER 7.86,
  macOS arm64, 0.22.87 baseline switched rates to six silent outputs).
  Play and render at 48 and 96 kHz; change only track channels, including
  a later exact match; exercise stop/restart and FX offline/online. Save,
  copy the project and dry input, withhold all original lists/IRs, start a
  fresh host and repeat. Save at an unsupported format, reopen at a supported
  one, verify both entries, and compare diagnostics. Retain the project
  fixture and independent reference audio where feasible.
- [ ] Exercise VST3 component/controller arrival order and preset wrappers,
  AU layout probes and ClassInfo/parameter recall, LV2 fixed layout/rate
  instantiation and embedded-state precedence over paths. Keep explicit
  convolver-preset export behaviour; specify handling of list-state input
  without silent conversion. Run the
  [upgrade suite](../../../tests/upgrade/README.md) against unchanged legacy
  fixtures, sanitizer CTests, affected validators and comparisons, and
  pre-commit. Record host evidence and independent review before release.

## 6. Documentation to change with the implementation

Do not describe the feature as shipped in this planning PR. When it works,
update the owning pages rather than adding a separate user manual.

| Page | Change |
| --- | --- |
| [Plug-in guide](../../use/plugins.md) | Explain choose once, automatic selection and portable projects; replace obsolete reselect and first-play advice (including host notes). Explain refusal, size limit, mismatch and recovery. |
| [Configuration files](../../use/configuration.md) | Distinguish automatic plug-in selection from the unchanged CLI and explicit preset export; retain existing list syntax and order. |
| [Troubleshooting](../../use/troubleshooting.md) and [limits](../../use/limits.md) | Explain missing required files and the aggregate limit; replace obsolete rate-change advice. Link to the plug-in guide rather than repeating it. |
| [README](../../../README.md) | Update the summary and remove the reselect-after-rate-change limitation only when supported by host evidence. |
| [Preset guide](../../use/presets.md) | Explain old projects keep their one embedded filter; choose the original list again to gain its other formats. Clarify unchanged explicit exports and newer-state compatibility. |
| [State format](../../develop/plugin-state-format.md) and [identities](../../develop/plugin-identities.md) | Document the permanent wire format, limits, versions, wrapper compatibility and frozen-format checks. Keep existing plug-in identities and state keys. |
| [Adapter contract](../../develop/plugin-contract.md), [diagnostics](../../develop/plugin-diagnostics.md), [architecture](../../develop/architecture.md) and [testing](../../develop/plugin-testing.md) | Record lifecycle and safety rules, shared selector, snapshot ownership, reporting and reproducible acceptance tests. |
| [TODO](../../../TODO.md), [project status](../status.md) and change fragment | Keep EDGE-1 open until verified; then record completion, user-visible changelog and any further owner decisions, and archive this plan. |

Suggested user-guide wording once verified: "Choose a configuration list
with filters for the rates and channels you use. Convolver selects the
matching filter as the host changes format and saves the usable list with
your project. You do not need the original files to reopen the project.
If a required file is missing or the list cannot fit in the project,
Convolver refuses it and keeps the previous filter."

Older projects retain their original single-filter behaviour; they do not
gain a list by being opened in a newer build.
