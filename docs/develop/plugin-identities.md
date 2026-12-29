<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plug-in identities and channel layouts

[Documentation index](../README.md) · [plug-in guide](../use/plugins.md) ·
[Plug-in adapter contract](plugin-contract.md)

**In short:** every plug-in format identifies Convolver by fixed codes: VST3
class IDs, AU type, subtype and manufacturer codes, LV2 URIs, and macOS bundle
and installer identifiers. Hosts save these codes in projects and presets, so
once a build using them is released they **never change**. They are recorded
once, in [`plugins/identities.json`](../../plugins/identities.json), together with
the channel layouts the plug-ins support; the build and the release scripts
read them from there. **If you distribute a modified build, please change its
[product identities](#if-you-distribute-a-modified-build)** (vendor, class IDs,
AU manufacturer code, bundle and installer names, LV2 URIs, install folders) so
hosts do not confuse your plug-in with this one; format constants and layout
definitions stay.
Presets saved today (state version 1, 5 with the preset's own name, 6 with a
configuration list, or 7 with output settings or a filter bank) record no
channel layout and keep loading on any host arrangement with the same channel
counts.

Contents: [the identities](#the-identities) · [forks](#if-you-distribute-a-modified-build) ·
[channel layouts](#channel-layouts) · [old presets](#presets-without-a-layout) ·
[how the build uses the registry](#how-the-build-uses-the-registry) ·
[changing the registry](#changing-the-registry)

## The identities

| Format | Identity | Value | Notes |
| --- | --- | --- | --- |
| VST3 | Processor class ID | `73A81329E6484ADF9DA7D731A8C94201` | Hosts and `.vstpreset` files refer to the plug-in by this |
| VST3 | Controller class ID | `622AD87C23664CCFB157473FBCD4A6B9` | |
| VST3 | macOS bundle identifier | `io.github.jrp2014.convolver.vst3` | `CFBundleIdentifier` in `Convolver.vst3` |
| VST3 | Parameter IDs | Bypass `1000`, Status `1001` | Hosts keep automation and control mappings by ID. IDs 1 and 2 stay free: with 0 they were the 2006 VST2 plug-in's Attenuation dB, Partitions and Planning rigour, and a host replacing it with the VST3 maps VST2 parameter *n* to VST3 ID *n* (VST3-6). |
| VST3 | Parameter IDs | Gain `0`, Gain mode `1002`, Mix `1003`, Latency `1004` | The [settings](plugin-contract.md#settings) (VST3-4; Gain mode PLUG-10, 12 November 2026), the same IDs as the Audio Unit. Gain takes ID 0, the 2006 VST2 Attenuation's, with a new range (−100 to +24 dB). |
| VST3 | Parameter ID and program list | Filter Slot `1005`, a program change of list `1`, **Filter Bank**, in the root unit | Which of a [bank's filters](plugin-contract.md#the-hosts-filter-slot) plays: values 0 to 7 are A to H, always all eight (EDGE-4, VST3-2; names approved by jrp, 12 December 2026). |
| VST3 | Parameter IDs | Match loudness `1006`, Width `1007`, Report filter delay `1008` | [Match loudness, Width and Report filter delay](plugin-contract.md#match-loudness-width-and-report-filter-delay) (EDGE-14, EDGE-26, EDGE-13; jrp, 28 December 2026), the same IDs as the Audio Unit. |
| AU | Type, subtype, manufacturer | `aufx`, `Conv`, `CONV` | |
| AU | macOS bundle identifier | `io.github.jrp2014.convolver.au` | For `Convolver.component` (AU-1) |
| AU | Parameter ID | Status `1001` (global scope) | The read-only Status (DIAG-1), the same number as in VST3. Bypass is Apple's property, not a parameter. |
| AU | Parameter IDs | Gain `0`, Gain mode `1002`, Mix `1003`, Latency `1004` (global scope) | The [settings](plugin-contract.md#settings) (AU-7; Gain mode PLUG-10, its ID approved 25 October 2026). Gain takes ID 0, the 2006 VST2 Attenuation's, with a new range (−100 to +24 dB); the VST3 parameters have the same IDs. |
| AU | Parameter ID | Filter Slot `1005` (global scope) | The same number and values as in VST3 (EDGE-4). |
| AU | Parameter IDs | Match loudness `1006`, Width `1007`, Report filter delay `1008` (global scope) | As in VST3, with the same IDs (EDGE-14, EDGE-26, EDGE-13; jrp, 28 December 2026). |
| LV2 | Port | Symbol `filter_slot`, after `overs` | 0 As saved (the default), 1 to 8 for A to H (EDGE-4). Hosts store ports by symbol, or by index: later ports go after it. |
| LV2 | Ports | Symbols `match_loudness`, `width`, `report_filter_delay`, in that order after `filter_slot` | [Match loudness, Width and Report filter delay](plugin-contract.md#match-loudness-width-and-report-filter-delay): 0 or 1, 0 to 200%, and 0 or 1 (EDGE-14, EDGE-26, EDGE-13; jrp, 28 December 2026). |
| LV2 | URI base | `https://github.com/jrp2014/convolver/lv2#` | Plug-in URIs add a [fixed layout](#channel-layouts)'s id; state keys and the filter parameter use the same base |
| LV2 | Bundle | `convolver.lv2` | |
| macOS installer | Package identifiers | `io.github.jrp2014.convolver.pkg.vst3`, `….pkg.au`, `….pkg.tools`, `….pkg.examples` | Installer receipts (`pkgutil --pkgs`). `….pkg.examples` holds the shared Try an Example filters, installed with either plug-in or the tools (REL-46) |
| macOS installer | Script package identifier | `….pkg.tidy` (`macos_installer_scripts`) | The choice that moves older copies in the account's own Library (REL-30). It installs no files, so hosts and projects never see it; not frozen |
| Windows installer | Registry keys | `HKLM\Software\Convolver`, uninstall key `Convolver` | Used to find and remove a previous installation |
| All | Host state | magic `CNVS`, versions 1 to 8 | The encoded filter inside presets and saved projects. Version 2 only marks a failed first load, version 3 (VST3 only) adds the settings, which the VST3 plug-in's own state always records (PLUG-35), version 4 (VST3 only) adds a Gain mode other than Manual, version 5 (every format, PLUG-53) adds a preset's own name, with the settings behind it when there are any, version 6 (every format, EDGE-1) holds a configuration list of two or more entries ([state format](plugin-state-format.md)), version 7 (every format, EDGE-20, EDGE-4) adds output settings, **Never play unfiltered sound**, packed 16/24-bit samples and banks of up to eight filters to compare ([version 7](plugin-state-format.md#version-7)), and version 8 (every format, EDGE-14, EDGE-26, EDGE-13) adds Match loudness, Width and Report filter delay ([version 8](plugin-state-format.md#version-8)); everything else is still written as its older version |
| AU | Preset state key | `convolver-state` | Holds the host state in `.aupreset` files and `ClassInfo`, beside Apple's standard keys; defined in `portable/presets.hpp` ([presets](plugin-state-format.md#preset-files)). |
| LV2 | State property | URI base + `state` | The host state as an `atom:Chunk` in saved state and preset bundles; defined in `portable/presets.hpp`. |
| LV2 | Filter parameter and path state | URI base + `filter` | One URI for the **Filter** `lv2:Parameter` (`atom:Path`, set with `patch:Set`), the saved file path beside the state chunk (an `atom:Path` mapped with `state:mapPath`; a plain string or PipeWire's bare value is accepted on restore) and PipeWire `filter-chain` `config` keys; defined as `filter_suffix` in `plugins/lv2/plugin.hpp` (LV2-2). |
| Historical | VST2 unique ID | `Conv` | The 2005–2006 Windows plug-in; VST3-6 may map old projects to VST3 |

**Status:** published previews have shipped these identities since the
first, 0.12.12 (8 November 2026), so presets and projects saved with them
exist, and changing one breaks them. The AU codes, the LV2 URI scheme, the fixed layouts and the move of the macOS
identifiers from `org.convolver.*` (a domain the project does not control) to
`io.github.jrp2014.convolver.*` are jrp's decisions, listed in the
[decisions log](../project/decisions.md#identities-and-file-formats). The VST3 class IDs are the ones the
adapter has always used.

About the AU codes: hosts identify an Audio Unit by type, subtype and
manufacturer together. Apple no longer runs a registration service for the
manufacturer code; it must contain at least one uppercase letter (all-lowercase
codes are Apple's) and must not be `DEMO`. No other public use of `CONV` was
found, which cannot prove there is none. The subtype repeats the historical VST2
ID.

## If you distribute a modified build

Before you distribute a modified build, please give it its own **product
identities**. This is a request to avoid confusing hosts and users, not a
condition of the licence. Only the values that name *this* product change; the
format constants and the shared definitions stay as they are, because hosts and
the code rely on their meaning.

| Change (in `plugins/identities.json`) | How |
| --- | --- |
| `vendor.name`, `vendor.url` | Your project's name and address |
| `vst3.processor_class_id`, `vst3.controller_class_id` | Two new random 128-bit values, each written as 32 uppercase hex digits |
| `au.manufacturer` | Your own four-character code, with at least one uppercase letter, not `DEMO` (`au.subtype` may stay: hosts identify an AU by type, subtype and manufacturer together) |
| `vst3.macos_bundle_id`, `au.macos_bundle_id`, `macos_installer.*`, `macos_installer_scripts.*` | Reverse-DNS names under a domain or account you control |
| `lv2.base_uri`, `lv2.bundle` | A URI you control, and a bundle folder name that will not collide with `convolver.lv2` |
| `windows_installer.*` | Your own registry key and uninstall key names |

| Keep | Why |
| --- | --- |
| `au.type` (`aufx`) | Apple's code for an effect, not a product identity |
| `schema` | The registry's own format version |
| `channels`, `fixed_layouts`, `speakers` | Supported channel counts and layout meanings; layout ids only follow your LV2 URI base |
| `host_state` (`CNVS`, versions 1 to 7) | The state format; keep it as long as your state stays identical, so presets remain readable |
| `historical.vst2_unique_id` | A record of the 2005–2006 plug-in. If your build declares VST2 compatibility (VST3-6), declare your own ID or none instead of reusing it |

`packaging/macos/Distribution.xml` and `packaging/windows/installer.nsi` repeat
the installer identifiers, so edit them to match; the tests check that they
agree. Then update the frozen copy (`FROZEN`) in
[`tests/identities_tests.py`](../../tests/identities_tests.py).

Some names that hosts and installers see are not in the registry yet. Change
them too, because plug-ins install into shared system folders and the
uninstaller removes every path it owns:

- the VST3 bundle name `Convolver.vst3` (`PACKAGE_NAME` in
  `plugins/vst3/CMakeLists.txt`, repeated in `scripts/release/installers.py`
  and `scripts/release/verify_artifact.py`), and the Audio Unit's
  `Convolver.component`;
- the plug-in names hosts list (`plugins/vst3/factory.cpp`);
- the install folders `Convolver` below `$PROGRAMFILES64`, and below
  `$PROGRAMFILES32` for the 32-bit package (`packaging/windows/installer.nsi`,
  with the base folder and registry view from `WINDOWS_FOLDERS` in
  `scripts/release/installers.py`; both packages use the same registry key
  names, each in its own registry view), and
  `/Library/Application Support/Convolver`, and the package names
  `Convolver-vst3.pkg`, `Convolver-au.pkg`, `Convolver-tools.pkg`,
  `Convolver-examples.pkg` and `Convolver-tidy.pkg`
  (`scripts/release/candidate.py`, `scripts/release/installers.py`).

Otherwise a host that has both builds installed sees one plug-in, loads the
wrong one for a project, or lets one installer remove the other.

## Channel layouts

Each side of a filter, input and output independently, has one of three
meanings:

- **Discrete:** channels are numbered 1 to N in the host's bus order. What they
  carry is up to the filter's author: crossover bands, microphones, or speakers
  in an order the host does not know about. Any host arrangement with N channels
  is accepted.
- **Named:** channels are speaker positions, given as a WAV channel mask (the
  `WAVE_FORMAT_EXTENSIBLE` bits that the CLI's `--speaker-map` writes), in mask
  bit order: for example front left, front right, centre, LFE, back left, back
  right for mask `0x3F`. An adapter checks the host's arrangement against it, or
  maps it where the format defines a mapping.
- **Ambisonic:** an Ambisonics stream of order 1, 2 or 3 (4, 9 or 16
  channels) in ACN order, the same on both sides. Only LV2's fixed layouts
  use it (LV2-16): it tells the host what the ports carry, and the plug-in
  processes the channels exactly as discrete ones. Normalisation (SN3D,
  N3D) is the filter's business; LV2 does not name it.

The registry's `speakers` list names each mask bit for every format. Bits 0 to 17
of a WAV mask, a VST3 `SpeakerArrangement` and an AU `AudioChannelBitmap` have
the same meaning: bit 4 is WAV `BL`, VST3 `kSpeakerLs` and AU
`kAudioChannelBit_LeftSurround`. VST3 arrangements also order their channels by
bit, so VST3 needs no translation. AU hosts usually describe a layout by a
layout tag or by channel labels instead, and their channel order need not be bit
order (`kAudioChannelLayoutTag_MPEG_5_1_C` is L C R Ls Rs LFE); some labels have
no bit at all. Before the AU adapter accepts named layouts it must therefore
convert a tag or label list to a mask and a channel map (for example with `kAudioFormatProperty_BitmapForLayoutTag`)
before comparing. Note too that 5.1 has two masks: `0x3F` with back speakers
(VST3 `k51`) and `0x60F` with side speakers; a strict check must decide whether
to treat them as the same layout. LV2 names
speakers with [port-group](https://lv2plug.in/ns/ext/port-groups) designations;
it has none for the height speakers (bits 11 to 17), so a layout using them can
only be discrete in LV2. The `vst3.identities` test checks the VST3 column
against the SDK headers.

**Per format:**

- **VST3:** a discrete side accepts any `SpeakerArrangement` with N channels; a
  named layout is compared with the arrangement (VST3-1: a notice only, never a
  rejection, as described under [presets without a layout](#presets-without-a-layout)).
- **AU:** `kAudioUnitProperty_SupportedNumChannels` gives counts only, so it
  cannot carry layout checks on its own. Named layouts need
  `kAudioUnitProperty_AudioChannelLayout` and
  `kAudioUnitProperty_SupportedChannelLayoutTags`; discrete uses
  `kAudioChannelLayoutTag_DiscreteInOrder`.
- **LV2:** ports are fixed per plug-in URI: a port added later goes after
  the existing ones, is `lv2:connectionOptional`, and needs a higher
  `lv2:minorVersion`, so a `version:minor` step
  ([LV2 versions](versioning.md#lv2-versions); PLUG-10's meter ports, 1.3.0).
  Every fixed layout declares an input and an output port group, the
  plug-in's `pg:mainInput` and `pg:mainOutput`, the output's `pg:source`
  being the input (LV2-16). A side with one channel is a `pg:MonoGroup`
  (`pg:center`), with two a `pg:StereoGroup` (`pg:left`, `pg:right`), as the
  VST3 adapter's default buses are; any other count is a `pg:DiscreteGroup`
  whose ports have no designation. An Ambisonic side is the full-sphere
  group of its order (`pg:AmbisonicBH1P1Group`, `BH2P2`, `BH3P3`), its
  ports designated `pg:ACN0` onwards. The groups' URIs are the plug-in's with
  `_in` or `_out` added (`…#discrete-2-6_in`); no host saves them, but do
  not change them. Named layouts (LV2-3) would use a speaker group and
  `lv2:designation` (for example `pg:FivePointOneGroup`).

**Channel counts.** VST3 and the Audio Unit accept any input and output count
from 1 to 16, and the counts may differ (2 in, 6 out for a crossover). LV2
plug-ins have fixed ports, so LV2 publishes one plug-in for each **fixed
layout** in the registry: 1→1, 2→2, 1→2, 2→4, 2→6, 2→8, 4→4, 6→6, 8→8, 9→9,
12→12 and 16→16, all discrete, with ids such as `discrete-2-6`, so the 2→6
plug-in is `https://github.com/jrp2014/convolver/lv2#discrete-2-6`, and the
Ambisonic `ambisonic-4-4`, `ambisonic-9-9` and `ambisonic-16-16` (4, 9, 12 and
16 channels and Ambisonics added by jrp, 15 December 2026, LV2-16). An
Ambisonic plug-in's name ends with its group's label in the port-groups
extension, such as "Convolver (4 in, 4 out, Ambisonic BH1P1)". Where an Ambisonic and a
discrete layout have the same counts, `convolver-preset` and
`--pipewire-config` choose the discrete one. More are added only on request.
Layout names give counts and meaning ("2→6 discrete"), never a speaker format
such as "5.1", because six crossover outputs are not 5.1 speakers.

## Presets without a layout

The current host state (versions 1 to 7: version 1 for a single filter,
version 2 for a saved failed load, which records no filter, versions 3 and 4
for VST3 settings, version 5 for a preset's own name, version 6 for a
configuration list, and version 7 for output settings, packed samples and
filter banks) stores the input and output channel counts and an *output*
channel mask, and no input layout. Hence:

- A version-1 preset, or any filter with no recorded layout, is **unspecified**
  and treated as discrete on both sides. It loads on every host arrangement with
  matching counts, exactly as before, and channels are routed by bus index
  (since PLUG-23 also on an arrangement with more inputs, the first ones read).
  Stricter layout checks added later must never reject it.
- Its output mask is advisory: an adapter may warn when it disagrees with the
  host's arrangement, but does not reject the preset. `speaker_notice` in
  [`host.hpp`](../../include/convolver/host.hpp) makes that comparison for every
  format, and `HostFilter::notice()` keeps the result for the accepted filter
  and the current host (VST3-1, 22 October 2026). It compares only masks that
  give one speaker per channel on more than one channel, channel by channel in
  bus order. In a layout with SL SR and no BL BR, SL and SR count as BL and
  BR, because 5.1 is written both ways (`0x60F`, `0x3F`); 6.1 with side
  speakers (`0x70F`) still differs from 6.1 with back speakers (`0x13F`),
  whose back centre comes later in bus order. The VST3 adapter converts its
  arrangement directly (bits 0 to 17); an arrangement using any other VST3
  speaker, `kMono` included, names no speakers for the check.
- Recording an input layout, or making a layout binding, needs a new host-state
  version (8: version 2 is taken by the failed-load marker of VST3-7, 3 by
  the VST3 settings of VST3-4, 4 by the Gain mode of PLUG-10, 5 by the
  preset's own name of PLUG-53, 6 by configuration lists of EDGE-1, and 7 by
  output settings, packed samples and filter banks of EDGE-20 and EDGE-4). jrp
  decided against both for now: layouts
  are checked with a notice only. EDGE-8 raises the channel limit without
  changing the speaker check or saving a layout. Encoders still write version
  1 whenever nothing new is recorded. Older builds keep their own channel
  limits, even for a state version they understand.

The VST3 adapter test `version1_presets` loads a 2→6 version-1 preset with
output masks 0, `0x3F` (5.1) and `0x60F` (5.1 with side speakers) on four
different six-channel arrangements, and checks every output by bus index and
which of them get a speaker notice; `speaker_arrangements` checks the
conversion of arrangements to masks and a 7.1 filter on 7.1 Cine and 7.1 Music
buses.

## How the build uses the registry

- `cmake/ConvolverIdentities.cmake` reads the registry at configure time (a
  change re-runs CMake), rejects malformed codes, and writes
  `generated/convolver_identities.hpp` (namespace `convolver::identity`) from
  [`cmake/convolver_identities.hpp.in`](../../cmake/convolver_identities.hpp.in).
  It also sets `CONVOLVER_ID_*` CMake variables such as
  `CONVOLVER_ID_VST3_BUNDLE`.
- The VST3 adapter takes its class IDs, vendor and channel bounds from the
  header, and `Info.plist.in` its bundle identifier from the variable.
- `scripts/release/candidate.py` reads the macOS package identifiers from the
  registry; `packaging/macos/Distribution.xml` and
  `packaging/windows/installer.nsi` must match it.
- The Audio Unit adapter takes its channel bounds from the same header, and
  its build writes the AU codes and bundle identifier from the registry into
  the bundle. The LV2 build generates its `.ttl` files from the registry
  (`plugins/lv2/generate_ttl.py`): the URI base and the fixed layouts,
  discrete or Ambisonic, with their port groups; named layouts need speaker designations,
  which it does not write yet.

## Changing the registry

[`tests/identities_tests.py`](../../tests/identities_tests.py) runs in pre-commit,
lint CI and CTest (`identities`). It checks each format's rules, that the
registry still equals its frozen copy (every fixed layout included), that the
installer files agree with it, and that no other text file in the repository
keeps its own copy of a class ID, bundle identifier or LV2 URI base. AU codes
such as `Conv` are too common a word to search for, so reviews must catch
copies of those. So:

- **Adding** a fixed layout, a speaker or a new format's identity: edit the
  registry and the frozen copy in the test.
- **Changing or removing** a released identity or fixed layout: don't. A host
  would treat the result as a different plug-in, and saved projects would lose
  it. Before the first release, a change needs jrp's decision, recorded in the
  [decisions log](../project/decisions.md#identities-and-file-formats) and in the pull request.
