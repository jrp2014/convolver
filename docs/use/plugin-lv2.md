<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# The LV2 plug-in

[Using Convolver](README.md) · [How the plug-ins behave](plugins.md)

For anyone using Convolver's LV2 plug-in on Linux, in a host or in PipeWire:
its channel layouts, its ports and how it loads a filter file. What it
shares with the other formats is in
[how the plug-ins behave](plugins.md).

**In short:**

- Each channel layout is its own plug-in: 1→1, 2→2, 1→2, 2→4, 2→6, 2→8,
  4→4, 6→6, 8→8, 9→9, 12→12 and 16→16, and Ambisonic 4→4, 9→9 and
  16→16. Choose the one whose counts match the filter.
- Its **Filter** parameter takes an IR file, a `.cfg` or a configuration
  list, in hosts that show LV2 file parameters, such as Ardour and Jalv.
- It has no window or Status text: its `status` port and the host's log say
  what it is doing.
- Without a plug-in host, Jalv plays it through JACK or PipeWire; keep its
  Latency at 0 there.
- A saved session holds the whole filter, so it sounds the same after the
  file changes or disappears.

Contents: [LV2 channel layouts](#lv2-channel-layouts) ·
[LV2 ports](#lv2-ports) · [LV2 filter files](#lv2-filter-files)

## LV2 channel layouts

An LV2 plug-in's inputs and outputs are fixed, so each layout is its own
plug-in: 1→1, 2→2, 1→2, 2→4, 2→6, 2→8, 4→4, 6→6, 8→8, 9→9, 12→12 and
16→16. Choose the one whose counts match your filter; [`convolver-preset`](presets.md)
says which. One with the filter's outputs and more inputs also plays it,
reading the first inputs ([channels](plugins.md#channels)). Their URIs are
`https://github.com/jrp2014/convolver/lv2#discrete-N-M`.

Three more carry an Ambisonics stream of order 1, 2 or 3, in ACN channel
order: 4→4, 9→9 and 16→16, which hosts list with the LV2 names of their
groups, Ambisonic BH1P1, BH2P2 and BH3P3, with URIs
`https://github.com/jrp2014/convolver/lv2#ambisonic-N-N`. They play a
filter exactly as a discrete plug-in with the same counts would; only what
they tell the host differs. Use them for a filter that processes each
Ambisonics channel, such as an equaliser on a B-format recording;
Convolver does not decode Ambisonics for speakers, and a B-format reverb
IR is not for them
([play its W channel as a mono reverb](free-impulse-responses.md#play-a-b-format-file-as-a-mono-reverb)).
`convolver-preset` and [`--pipewire-config`](pipewire.md) choose the
discrete plug-in with the filter's counts; for an Ambisonic one, choose
it in the host.

Each plug-in groups its inputs and its outputs as the LV2
[port-groups](https://lv2plug.in/ns/ext/port-groups) extension describes,
so that a host can tell a stereo pair from separate channels. One channel
is a mono group and two channels a stereo group, left then right. Any other
count is a discrete group that names no speakers: four, six or eight
outputs can be crossover bands as well as speakers, and only your filter
knows which. An Ambisonic plug-in's groups name each channel's ACN
number.

## LV2 ports

| Index | Symbol | Kind | Meaning |
| --- | --- | --- | --- |
| 0 | `enabled` | Control input | 1 processes, 0 bypasses (a 1.3 ms fade); leave it at 1 with a filter that protects a speaker driver ([crossovers, Bypass and Mix](crossovers-and-bypass.md)) |
| 1 | `latency` | Control output | The latency that plays, in frames (the Latency setting, and the filter's own delay while Report filter delay is on); hosts show it as Reported latency |
| 2 | `status` | Control output | 0 Active, 1 No filter, 2 Load failed, 3 Loading, 4 Audio fault, 5 Mismatch |
| 3… | `in_1` … `in_N` | Audio input | Input channels in order |
| then | `out_1` … `out_M` | Audio output | Output channels in order |
| then | `control` | Atom input | The host sets or asks for the filter file |
| then | `notify` | Atom output | Names the file that plays |
| then | `gain` | Control input | Gain, −100 to +24 dB (default 0) |
| then | `mix` | Control input | Mix, 0 to 100% (default 100) |
| then | `latency_frames` | Control input | Latency, one of 0, 64, 128, 256, 512, 1024, 2048 and 4096 frames (default 0); another value counts as the nearest |
| then | `gain_mode` | Control input | Gain mode: 0 Manual, 1 Auto (Estimated), 2 Clip-safe (Static) (default 0) |
| then | `output_peak` | Control output | Output peak: the loudest output's level now, in dBFS, a peak meter that falls 20 dB a second, not the held Peak that Convolver's window shows; −100 for silence, at most +24 |
| then | `overs` | Control output | Samples over full scale on any output since the filter or the Latency changed or the host started the plug-in |
| then | `filter_slot` | Control input | Filter Slot: which filter plays where a preset or session holds [several to compare](compare-two-filters.md#switch-from-the-host-or-among-more-than-two). 0 As saved (default), 1 to 8 for A to H |
| then | `match_loudness` | Control input | [Match loudness](plugin-settings.md#match-loudness): 0 off, 1 on (default 0) |
| then | `width` | Control input | [Width](plugin-settings.md#width), 0 to 200% (default 100). For a [driver protection filter](crossovers-and-bypass.md#stay-safe), leave Width and Mix at 100% and enabled at 1. LV2 has no protection switch |
| last | `report_filter_delay` | Control input | [Report filter delay](plugin-settings.md#report-filter-delay): 0 off, 1 on (default 0) |

The LV2 plug-in has no window, so its two meter ports take the place of the
other formats' [Speakers levels](plugin-window.md#what-the-window-shows):
hosts such as Ardour and Carla show output ports as meters or numbers. Both
are optional: a host may leave them unconnected, and the audio is the same.
So are `filter_slot`, which then plays the filter as saved, and
`match_loudness`, `width` and `report_filter_delay`, which then stay at their
defaults.

Load failed stays shown until a filter loads successfully, also after the
host reactivates the plug-in. Mismatch means nothing failed: Convolver has
kept a filter that does not fit the session's rate or the plug-in's channels,
and plays silence. Choose a filter that fits, open the session at the kept
filter's rate, or use the Convolver plug-in with its channel counts
([when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)).
Loading is shown while the newest file choice
is being loaded. While a new Latency is applied, the filter plays on and
the port stays at Active; the host's log says so (`Latency 256 frames
chosen; the plug-in keeps 0 frames while a processor for it is built.`)
and then what happened.

The plug-in needs the host's `urid:map` feature, and the host's worker thread
to load files. It writes messages through the host's log, or to standard
error if the host has none. Hosts that cannot hand it a feature list (such as
lilv's `lv2apply`) cannot load it.

## LV2 filter files

The LV2 plug-in has one parameter, **Filter**
(`https://github.com/jrp2014/convolver/lv2#filter`, a path). Hosts that show
LV2 file parameters, such as Ardour and Jalv, give it a file chooser: choose
the IR file, `.cfg` or configuration list you would pass to the
[command-line tool](command-line.md). The file is read for the plug-in's
sample rate and channel counts, as a list's entry is chosen by the
command-line tool, except that a filter with fewer inputs than the plug-in
has also fits ([channels](plugins.md#channels)); nothing is resampled.

The file is loaded on the host's worker thread, so audio carries on
meanwhile: the status port shows Loading, then Active once the new filter
is ready. During playback the old filter may play on for up to 3 seconds
more ([replacing a filter](plugin-filters.md#replacing-a-filter)). If you
choose several files quickly, only the newest is loaded; one that was still
being loaded when you chose another is never heard, and if it fails, its
failure is not reported either. The plug-in tells the host which file plays,
so the chooser shows the right file after a failed load and when the session
is reopened.

A file that cannot be used (missing, unreadable, another sample rate, other
channel counts, or a path longer than 4096 bytes) is refused like a preset
that does not fit ([when a filter does not fit](plugin-filters.md#when-a-filter-does-not-fit)):
the status shows Load failed, the log explains what is wrong and what to
change, and a working filter keeps playing and is still the one saved. A host
without a worker thread cannot load files: the status shows Load failed at
once and the log says why; presets and saved sessions still work there. If no
filter was playing, the plug-in falls silent at once, as for any first filter
that cannot be used.

**Resetting.** A host that restores a saved session or preset holding none of
Convolver's settings (only control values, or nothing at all) resets the
plug-in, as LV2 requires: the filter and its file are dropped, any failure is
cleared, a file still loading is abandoned, and the plug-in plays as if no
filter had been loaded.

**Saved sessions.** The session saves the whole filter, as for a preset, and
also the path of the file it came from (made relative to the session folder
when the host supports that, so the folder can move). Reopening uses the saved
filter, so the session sounds the same after the file changes or disappears;
only if the saved filter cannot be used does it load the file again.

**PipeWire.** PipeWire's `filter-chain` (1.6.2 or later) starts the plug-in
with a file path alone, which is how to filter everything a Linux computer
plays ([system-wide filtering with PipeWire](pipewire.md)).

**Jalv.** To play a filter on Linux without a plug-in host or a session,
run Convolver in Jalv, which opens a window with every port and the Filter
chooser and connects through JACK, or through PipeWire's JACK layer
(`pw-jack`). The stereo layout, for example:

```sh
jalv.gtk3 -g 'https://github.com/jrp2014/convolver/lv2#discrete-2-2'
```

Connect its ports with a JACK patchbay, then choose the filter. Keep
Latency at 0 in Jalv: Jalv 1.6 and 1.8 tell JACK the plug-in's latency on
the wrong ports, so other programs do not allow for it. Jalv 1.8.0
(Ubuntu 26.04's package) and 1.10 play correctly but show no status, and
Jalv 1.8.2 crashes as it starts Convolver; Jalv 1.6 (Ubuntu 24.04's
package) works best. Jalv 1.8 and 1.10 can also crash when you choose a
filter file, a fault in Jalv: after opening a preset that changes a
setting, such as Gain, and, with Convolver 1.3.22 to 1.6.19, always for
Convolver (1 in, 2 out). Instead, make a [preset](presets.md) of the filter
and start Jalv with it, such as
`jalv.gtk3 ~/.lv2/room.preset.lv2`.
