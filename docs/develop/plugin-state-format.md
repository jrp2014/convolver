<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in state and preset files

[Documentation index](../README.md) · [Plug-in adapter contract](plugin-contract.md) · [Plug-in identities](plugin-identities.md)

What a plug-in saves in a project and what a Convolver preset file holds,
in every format. The rest of the adapter contract is in
[the plug-in adapter contract](plugin-contract.md).

**In short:**

- Every format saves one bounded, versioned encoding of the filter (or of
  a configuration list kept whole, version 6), its
  preset name and, in VST3, its bypass and settings (`HostState`, 64 MiB
  at most), decoded transactionally, and refuses a filter it could not
  save. The Audio Unit and LV2 save their settings their own way.
- `convolver-preset` writes that same encoding inside each format's
  container (`.vstpreset`, `.aupreset`, an LV2 preset bundle), whose
  names are permanent.

Contents: [host state](#host-state) ([version 7](#version-7),
[version 8](#version-8), [saving and restoring](#saving-and-restoring)) · [preset files](#preset-files)

## Host state

Host state uses a bounded, versioned little-endian format (64 MiB encoded
limit), validated transactionally: state that fails decoding or its own checks
leaves the previous state untouched. What is accepted can always be saved
(PLUG-12): `HostFilter::load` refuses a filter whose encoding would exceed the
limit (`encoded_host_state_size()`, counted without encoding) before
installing it, with `HostFailureKind::too_large` and the explanation from
`host_state_size_error()`, as a check on the state itself. The check keeps
`host_settings_room_bytes` (4096 bytes since PLUG-70; 256 before) free for
the settings and a preset name, counted in place of any the state holds, so
a filter accepted at default settings still saves after a VST3 setting
changes or a name is added, including settings added later (PLUG-13). The
room grew before 1.0 (jrp, 27 November 2026) so later metadata fits without
refusing filters 1.0 accepts; a state saved by an earlier version (up to 0.19) whose
filter is within 960 samples of the old limit decodes but is refused on
load like any filter too large to save, with the same explanation, never
cut short; every format and `convolver-preset` use the same limit, and
restored state is checked the same way. A `.cfg` may hold
64 Mi samples, four times what the state holds, so a filter file can be too
large; `convolver-preset` makes the same check. Checks against the host's configuration
follow [loading and failure](plugin-contract.md#loading-and-failure), including state restored
before the host is configured. Version 1 records the filter (or an empty
instance) and the bypass setting (used by VST3 only; see [bypass](plugin-contract.md#bypass)); version 2 is written only for a saved failed
initial load, with no filter. Version 4 (PLUG-10, VST3 only) is version 3
followed by the Gain mode as one little-endian word (1 Estimated, 2
Clip-safe; decoding refuses any other value), written only when the mode is
not Manual (jrp, 12 November 2026), so other states keep their version and
older builds refuse only a state they could not play as saved, with the
"newer" message. Version 3 (VST3-4, VST3 only) adds the
[settings](plugin-contract.md#settings) after the flags (Gain in dB and Mix from 0 to 1, each
an IEEE double as two little-endian words, then Latency in frames) and is
written whenever the state holds settings, with a filter or a failed-load
marker as before. The VST3 component state always holds them, defaults
included (PLUG-35; jrp, 12 November 2026), so a preset a host saved at the
defaults is told apart from a filter-only one and resets them when chosen
in the window; before PLUG-35 they were written only when one differed
from its default. The writer checks each setting before writing any bytes.
The reader applies the same limits. The Audio Unit and LV2 read a version 3 state's
filter and ignore its settings, which they save their own way: the Audio
Unit as parameter values under `data`, plus its Latency in frames under
`convolver-latency-frames` since PERF-2 (see [settings](plugin-contract.md#settings)).
Version 5 (PLUG-53, every format; jrp, 26 November 2026: one shared
field) adds a preset's own name (`HostState::preset_name`), which heads the
[window](../use/plugin-window.md) in place of the filter file's
name. After the flags come the name's length in bytes and its UTF-8 bytes
packed into little-endian words, zero-padded, then, when flag 8 is set, the
settings as in version 3 followed by the Gain mode word (0 for Manual), then
the filter. It is written only when the state holds a name, and only a
`storable_preset_name()`: at most `max_preset_name_bytes` (200) bytes of
valid UTF-8 without control characters, which `host_settings_room_bytes`
keeps room for beside the settings; decoding refuses an empty name, a bad
one, nonzero padding and flag 8 before version 5. `HostFilter::load` sets
`HostRequest::preset` from it, so a filter file chosen directly, whose
state has none, clears the name of the preset before it, and every adapter
saves it again with the filter. Older builds refuse a version-5 state with
the "newer" message: jrp accepted that previews up to 0.18.29 cannot open
projects and presets saved with a name, to be said plainly in the release
notes. Decoders read all of versions 1 to 8, but for a bank they cannot play ([version 7](#version-7)); encoders write version 1 whenever nothing
new is recorded (every state without settings or a name: the Audio Unit's
and LV2's states for a filter that came from no named preset), so older
builds still read those. Every published preview reads version 3, since VST3-4 came
before the first, except that 0.12.12, from before PERF-2 added Latency 0,
refuses a version-3 state with Latency 0 as damaged: since PLUG-35 that is
every VST3 project and preset saved at the defaults. Version 4 (a Gain mode
other than Manual) is read only by builds with the Gain mode. How each format stores it (the
`.vstpreset` chunk, the AU `convolver-state` key, the LV2 state property) is in
[preset files](#preset-files).

Version 6 (EDGE-1, every format; jrp, 7 December 2026) holds a
[configuration list kept whole](plugin-contract.md#configuration-lists) in
place of one filter: `HostState::list`, the entries its import kept, from
which each host start chooses the one to play. It is written only for a list
of two or more entries; a list whose import kept one entry is saved as that
filter, in versions 1 to 5, so 1.0.x opens every state it could play as
saved and refuses a version 6 state with the "newer" message. The layout is
version 5's with a list where the filter was:

| Field | Words | Notes |
| --- | --- | --- |
| Magic `CNVS`, version 6 | 2 | |
| Flags | 1 | 2 bypass and 8 settings as before; 16 a list follows, required in version 6 and refused before it and with 1 (a filter) or 4 (a failed load) |
| Preset name length | 1 | Always present; 0 for an unnamed list; otherwise as version 5 |
| Preset name bytes | ⌈n/4⌉ | As version 5 |
| Settings | 0 or 6 | When flag 8 is set, as version 5 |
| Entry count | 1 | 2 to `max_list_entries` (256) |
| For each entry, in list order: position | 1 | The entry's place in the list as written, from 1, counting into nested lists in reading order; strictly increasing |
| Kind | 1 | Bit 0: an IR file used directly, not a `.cfg`; bit 1: its header marks it as Ambisonics B-format (needs bit 0); other bits refused |
| Label length, label bytes | 1 + ⌈n/4⌉ | The entry's file name with its extension; when another entry's file has the same name, with as many of its folders as tell them apart (`stereo/filter.cfg`, PLUG-91), or the file name alone if that would pass the limit: 1 to `max_list_label_bytes` (255) bytes of UTF-8, zero-padded; the import shortens a longer name at a character boundary (`list_label()`) |
| Filter | as before | The entry's filter record, exactly as versions 1 to 5 store one filter |

An IR file used directly is stored as read, with its kind bits: its
mono-on-each-channel and four-channel true-stereo routings are worked out at
each start, as for a file chosen alone, and the B-format bit keeps a B-format
file from playing as true stereo. Which entry plays is never saved. The
header before the entry count is version 5's, so
`decode_host_state_header()` reads it unchanged. The size limit counts every
entry, label and position, with the 4 KiB room for the name and settings
kept once for the whole list; a list that would not fit is refused when
`HostFilter::load()` accepts it, before anything changes, with list wording
in `host_state_size_error()`. Decoding refuses a count outside 2 to 256,
positions out of order, unknown kind bits, an empty label, a damaged one or
nonzero padding, an entry marked as an IR file whose filter is not shaped as
one read as it is (`detail::read_as_is()`: N inputs, N outputs, path i from
input i to output i at unity, no delays), any entry's filter that fails the
checks a single filter meets, and trailing bytes, and checks each count
against the bytes left before allocating (`native.state`).

### Version 7

Version 7 (EDGE-4, EDGE-20 and EDGE-12; jrp, 26 December 2026) holds up to
eight filters to choose between, the output settings and **Never play
unfiltered sound**, with 16-bit and 24-bit samples stored at their own size.
Every plug-in and `convolver-preset` read and write the output settings and
the tick, beside one filter, one list or none
([what a plug-in does with them](plugin-contract.md#output-settings)).
They also play and write a bank of up to eight filters or lists, one of them
**No filter** perhaps, in any slots
([restoring and saving a pair](plugin-contract.md#restoring-and-saving-a-pair)).
The rest of the design is in the
[filter banks plan](../project/plans/2026-12-12-filter-banks-outputs-and-display.md#version-7-byte-by-byte).

`encode_host_state()` writes it only when the state has a `bank`, `outputs`
or `never_unfiltered`, or holds one filter or list that passes 64 MiB as
floats and fits packed. Any other state keeps its older version and its bytes.
The plug-ins and `convolver-preset` accept that last kind
(`host_state_size_error()`), so a filter kept when the settings or the second
filter beside it have gone can still be saved and opened. One filter or list
beside output settings is
written as slot A, and a single slot A that says nothing about itself is read
back as `HostState::configuration` or `list`.

Words are 32-bit and little-endian. A double is two words, the low
one first. Text is a length in bytes and then UTF-8, zero-padded to whole
words. All are as in versions 1 to 6. The names of presets, slots and
outputs hold no control characters. A source name can come from a file whose
name has one, so whoever sets it calls `slot_source_name()`, which puts a
space for each and cuts it to length. A list entry's label
keeps version 6's rule, any valid UTF-8, so no list that a project holds
today becomes impossible to save.

| Field | Words | Notes |
| --- | --- | --- |
| Magic `CNVS`, version 7 | 2 | |
| Flags | 1 | 2 bypass and 8 settings as before; 4 a failed first load, never with 32; 32 slots, 64 output settings; 128 **Never play unfiltered sound** is recorded, and 256, only with 128, that it is ticked; at least one of 32, 64 and 128; 1, 16 and any other refused |
| Preset name, settings | as version 6 | So `decode_host_state_header()` reads versions 5 to 7 alike. The name is the whole bank's, for a preset that holds one |
| **With flag 32: the bank** | | Without it the instance is empty, or has flag 4 |
| Slot count | 1 | 1 to 8 |
| Slot that plays | 1 | 0 to 7 for A to H; a slot listed below |
| Its partner | 1 | A listed slot other than the one that plays; 8, for none, exactly when there is one slot |
| Matching | 1 | Bit 0 **Match levels**, bit 1 **Match timing**, neither with one slot; bit 2, the delays below are worked out, without which all are zero; other bits refused |
| **For each slot, in letter order** | | |
| Letter | 1 | 0 to 7, strictly increasing |
| Kind | 1 | 1 a filter, 2 a list, 3 no filter; at most one slot of kind 3, and never alone |
| Marks | 1 | Bit 0 the uncorrected reference, on at most one slot and never on kind 3; bit 1 the slot's name is its preset's, only with a name and two or more slots; other bits refused |
| Entry | 1 | For a list with Matching's bit 2, which of its stored entries the delay was worked out for: its index, from 0 and below the entry count, not the position the entry itself stores; otherwise 0 |
| Offset | 2 | A double, −200 to 0 dB: the slot's own offset, a reduction [kept from a comparison](../project/plans/2026-12-12-filter-banks-outputs-and-display.md#level-matching-and-blind-mode), on top of which **Match levels** is worked out; 0 for most |
| Delay | 2 | A double: the timing delay it plays with or, with one slot, keeps, 0 to 2,000 ms, rounded to a whole sample at the host's rate |
| Slot name | text | 0 to 200 bytes: the user's name for it or, with bit 1 of its marks, the name of the preset it came from |
| Source name | text | 0 to 255 bytes: the file's name with its extension, cut as a list entry's label is; 0 where it is not known, and always for kind 3 |
| **With flag 64: the output settings, for the instance** | | Without it the state holds none, which differs from settings that are all neutral |
| Output count | 1 | 1 to 256. Outputs of the filter past it are neutral; settings past the filter's outputs are kept |
| For each output: name | text | 0 to 64 bytes |
| Trim, Delay | 4 | Two doubles: −24 to 0 dB, and 0 to 50 ms, so delays finer than a sample need no later version |
| Flags | 1 | Bit 0 polarity inverted, bit 1 mute; other bits refused |
| **With flag 32: the filters** | | One for each slot of kind 1 or 2, in letter order |
| A filter | | The version 7 filter record |
| Or a list | | As version 6 stores one, from its entry count on, with version 7 filter records |

The **version 7 filter record** is the earlier one with two changes:

- **Its loudness** comes first: one word (0 not measured, 1 measured, 2
  silent) and a double in dB, −100 to 200 and zero unless measured. It is
  the figure for the filter as stored: one below the range is written as
  silent and one above it as not measured, and a slot's own offset is
  limited to its own range, so no filter that plays is impossible to save.
  A saved figure serves beside other saved ones, so a project sounds as it was
  saved. Beside a filter measured now it is measured again
  (`HostFilter::compare()`), and so is one that comes with a preset chosen
  beside others: up to 1.6 the figure was summed another way. The two agree to
  about 0.001 dB for reverbs and correction filters, and differ by decibels for
  a filter whose sound is mostly within about 1 Hz of 20 Hz or 20 kHz, the edges
  of the band (`pink_level_db()`).
- **Each impulse** is its tap count, one word for its encoding, and its
  samples: 0 for 32-bit floats as today, 1 for 16-bit and 2 for 24-bit
  integers, which stand for their value over 2^15 and 2^23. The integers are
  two's complement, low byte first, one after another with no gaps, and
  zero-padded to a whole word at the end. The writer uses one only where
  decoding gives back every float of that impulse bit for bit (a negative
  zero or a subnormal, for example, stays float), so packing never changes the sound.

Everything before the output settings is at most `host_state_header_bytes`
(4,240, version 8's settings included), so `decode_host_state_header()` gives the slots and their names from
the start of a state, without its filters. Decoding refuses a letter out of
order, a slot that plays or a partner that is not listed, a value outside its
range or not finite, an unknown bit, kind or packing, nonzero padding, and
trailing bytes, and checks each count against the bytes left before
allocating. The writer refuses the same before it writes anything, except
that it brings a figure past its range within it, as above.

`largest_host_state_size()` is the most a state can grow to while it keeps
its filters: the 4 KiB room for the preset name and settings, every slot's
name and source at its longest, and settings for every output of its widest
filter. `host_state_size_error()` refuses a version 7 state by it, so that a
rename or a trim never makes an accepted state impossible to save
(`native.state`). The first output setting takes a state from an older version
to this one, so `HostFilter` asks again when one is added, and refuses it when
the project could no longer be saved.

Convolver 1.4.99 and earlier refuse a version 7 state. Convolver 1.5.0 reads
one with settings for the speakers, but refuses one with filters to compare. A
project that opens with a refused state plays silence there, and saving it there loses the filter and the
settings; a filter already playing goes on
([observed with the released VST3 and LV2 plug-ins](../archive/test-results/2026-12-27-state-7-in-1.4.99/README.md)).
An older LV2 plug-in would go on to load the file named beside the state,
without its mutes, so LV2 saves no path beside a version 7 state.

### Version 8

Version 8 (EDGE-14, EDGE-26 and EDGE-13; jrp, 28 December 2026) is written
only when **Match loudness**, **Width** or **Report filter delay** is not at
its default. It is the layout version 5, 6 or 7 would have for the same state,
with these differences:

| Field | Words | Notes |
| --- | --- | --- |
| Flags | 1 | 512, required in version 8 and refused before it, and 8, the settings, always. The others as before: 1, 4 and 16 with none of 32, 64 and 128, as version 5 or 6 has them, or version 7's |
| Preset name | text | Always present; 0 bytes for none |
| After the Gain mode: ticked settings | 1 | Bit 0 **Match loudness**, bit 1 **Report filter delay**; other bits refused |
| **Width** | 2 | A double, 0 to 2, 1 being 100% |

The filter, list or bank follows as before, so changing one of these settings
rewrites nothing else and never makes a state that no longer fits: the three
words are in the room kept for the settings. Decoding refuses the state when
all three are at their defaults, which the writer never writes. A state with
settings but in an earlier version has all three at their defaults, and one
without settings, such as a preset of a filter alone, leaves them as they are.

Only VST3 projects and presets, and `convolver-preset` when it converts one,
hold settings in this state. Convolver 1.6 and earlier refuse version 8 as
newer. The Audio Unit and LV2 save the three with their other parameters and
ports, which those versions ignore: a reverb that Match loudness turns down plays at its
full level there.

### Saving and restoring

A save (VST3 `getState`, the Audio Unit's `SaveState`, LV2 `save`) takes a
`HostSnapshot` under the control lock (PERF-26; jrp's review of `7bd024f`):
the accepted filter shared, not copied (`HostFilter::snapshot()`), with the
preset name, the failed-load marker, the output settings and **Never play
unfiltered sound** and, in VST3, the bypass and settings, in the Audio Unit
the filter file's name and in LV2 the path of the file it came from (none
beside a version 7 state), all from that one moment. It encodes and writes the state after
releasing the lock, through `encode_host_state(HostStateView)`, which
borrows the snapshot's parts, so a long filter's save neither copies the
filter nor holds up the controls, a restore or LV2's worker, and a restore
that lands meanwhile reaches only the next save (`vst3.adapter`,
`lv2.adapter` and `au.adapter` `save_overlapping_replacement`, through
`saving_for_tests` and LV2's `WorkerPoint::saving`). The Audio
Unit's settings are its parameters, which `AUBase::SaveState` writes
itself, outside the snapshot, as before.

The encoded state is not held a second time either (PERF-53). VST3 writes
it to the host's stream as it encodes it, an impulse's samples straight
from the filter, and decodes a restore from the stream as it reads it, so
only the state returned holds the filter; the Audio Unit encodes into the
`CFData` it hands the host, and reads a restore's `CFData` in place.
`native.state` checks that both ways give the same bytes and refuse the
same damaged states as encoding and decoding in memory, and measures what
each allocates; `vst3.adapter` `streamed_state` checks the stream's
length word and its refusals.

## Preset files

`convolver-preset` ([user guide](../use/presets.md)) writes the same **encoded
host state** into every format: the magic `CNVS`, state version 5 with the
preset's own name (PLUG-53: `--name`, or the first AU or LV2 output's file
name, or with only `.vstpreset` outputs the first one's), version 6 for a
configuration list (EDGE-1), version 7 for a two-filter comparison bank
(`--bank`, EDGE-4) or packed samples, or version 1 for a single unnamed
filter, then the sample rate, channel counts, output channel mask, delays, and every filter
path's coefficients, routes and gains, as the plug-ins save it in a host's
project. The containers around it are fixed, so presets made today keep
loading. These names are permanent, like the
[plug-in identities](plugin-identities.md):

- **VST3 (`.vstpreset`):** Steinberg's documented preset file: the header
  `VST3`, format version 1, the processor class ID, then one component-state
  chunk (`Comp`) holding a 32-bit little-endian length and the encoded state.
  After it, a controller-state chunk (`Cont`) names the filter for the window
  as a file chosen there does (PLUG-31): the controller state `CVCS` version
  1 ([PLUG-22](plugin-diagnostics.md#status-and-log), `portable/vst3_controller_state.hpp`) with the
  name of the file the preset was made from, with its extension and without
  its folder, and the filter's identity. Converting a `.vstpreset` keeps its
  name only while that identity still matches the filter; a name that is
  empty, not UTF-8 or longer than the plug-in reads is left out, never
  refused. The tool's writer needs no SDK; `vst3.preset_format` checks that
  its output, with and without the name, is byte-identical to the SDK's
  `PresetFile::savePreset`.
- **AU (`.aupreset`):** an XML property list, the dictionary that Audio Units
  save as `ClassInfo`. It has Apple's standard keys (`version` 0, `type`,
  `subtype` and `manufacturer` as the numbers of `aufx`, `Conv` and `CONV`,
  `name`) and an empty `data`, so the AudioUnitSDK's own checks accept it
  and the unit's [settings](plugin-contract.md#settings) keep their values when it is loaded.
  The encoded state is under the key `convolver-state`. The name of the file
  the filter came from, as the window's file details show it, is under
  `convolver-filter-name` (PLUG-53), which the unit's own `ClassInfo` also
  saves; it is left out when empty or not storable. Without it, a state
  with no preset name of its own (saved before PLUG-53) takes the filter's
  name from `name` unless that is AUBase's "Untitled"; a state with its own
  name has no filter file name (VST3-31: `name` is then a name the host
  gave the preset).
- **LV2 (`NAME.preset.lv2/`):** a preset bundle with `manifest.ttl` and
  `preset.ttl`. The preset is a `pset:Preset` that applies to the plug-in URI
  for the filter's channel counts, with one state property, the LV2 base URI
  followed by `state`, holding the encoded state as an `atom:Chunk` (base64 in
  Turtle). No file path is stored, so the preset does not depend on where the
  filter files were.

The AU key, the LV2 state property and the bare state inside them (without the
VST3 length prefix) were decided by jrp
([decisions log](../project/decisions.md#identities-and-file-formats)).

Compatibility rules for presets:

- Presets hold host state version 1, version 5 when they carry the preset's
  own name, version 6 for a configuration list, or version 7 for a
  two-filter comparison bank or packed samples; none records an input layout
  and each carries an advisory output channel mask only. Plug-ins must load
  every version-1 preset whose rate and counts fit; a stricter layout check
  never rejects one ([old presets](plugin-identities.md#presets-without-a-layout)).
- Host state version 2 only marks a plug-in saved after its first filter failed
  to load; it holds no filter. The tool never writes it and refuses to convert a
  `.vstpreset` that holds it. VST3 builds before VST3-7 reject version 2, so a
  fresh instance there plays as an empty instance.
- If a later version records more (for example an input layout), the tool must
  keep writing the oldest version that holds what a preset needs, so older
  plug-in builds can still read every preset they could play as made. The
  preset's own name is the exception jrp accepted (PLUG-53, 26 November
  2026): every named preset is version 5, so bundled and user-made presets
  head the window the same way, and previews up to 0.18.29 refuse them.
- Presets without a `Cont` chunk, as the older `convolver-vst3-preset` wrote
  them until IO-18 removed it, still load, without a filter name.
