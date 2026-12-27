<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# System-wide filtering with PipeWire

[Using Convolver](README.md) · [Install](install.md) ·
[How the plug-ins behave](plugin-lv2.md#lv2-filter-files)

On Linux, you can filter the sound from one program or the whole desktop.
PipeWire runs Convolver for you. There is no separate Convolver window to open.

**Already saved the PipeWire .conf file?** [Restart PipeWire](#start-the-device),
then [choose which programs to filter](#choose-which-programs-to-filter).
Only sound sent to the new output goes through your filter.

Player → **Room correction** → sound card or USB audio interface

This guide names the virtual output **Room correction**. If you used a
different `--name`, look for that name. If you left out `--name`, look
for **Convolver** followed by your filter's file name.

**Status:** this setup was tried with PipeWire 1.6.8 and 1.6.11 on virtual
devices only, not yet on a desktop with a real sound card
([status](../project/status.md)).

Contents: [check your PipeWire](#check-your-pipewire) ·
[add the device](#add-the-room-correction-device) ·
[start the device](#start-the-device) ·
[desktop](#filter-the-whole-desktop) · [one program](#filter-one-program-with-zestbay) ·
[check that it plays](#check-that-the-filter-is-playing) ·
[crossovers](#check-the-crossover-outputs) ·
[choose a filter for each rate](#choose-a-filter-for-each-rate) ·
[compared with PipeWire's own convolver](#compared-with-pipewires-own-convolver) ·
[troubleshooting](#troubleshooting)

## Check your PipeWire

```sh
pipewire --version
```

You need **PipeWire 1.6.2 or later with LV2 support**. Versions before
1.6 ignore the filter setting. Version 1.6.2 fixed how PipeWire sets an
LV2 plug-in's controls. Ubuntu 24.04 ships PipeWire 1.0 without LV2
support. On Ubuntu 26.04, install `libspa-0.2-modules-extra` for LV2.

[Install the Convolver LV2 bundle](install.md) in `~/.lv2/`. PipeWire runs
as a service, so it searches the usual LV2 folders and ignores an
`LV2_PATH` set in a terminal.

## Add the Room correction device

Replace `~/room/room.cfg` below with your IR file, `.cfg` or configuration
list. From the unpacked Linux download, use `./bin/convolver` in place of
`convolver` if the command is not on your path. For a first test with
ordinary stereo speakers or headphones at 48 kHz, you can use the supplied
`examples/echo-48000-stereo/filter.cfg`.

```sh
mkdir -p ~/.config/pipewire/pipewire.conf.d
convolver --pipewire-config ~/room/room.cfg --name "Room correction" > /tmp/convolver-room.conf && mv /tmp/convolver-room.conf ~/.config/pipewire/pipewire.conf.d/convolver-room.conf
```

The command checks the filter at 48 kHz. For another rate, add
`--sample-rate` and the rate in Hz before the `>`. Only a successful
[check](#how-the-command-chooses-the-device) replaces the installed
`convolver-room.conf`. Keep the filter files in place.

## Start the device

**Using an active crossover?** Keep the amplifiers off until you have
[checked each output](#check-the-crossover-outputs). A direct link from
a player to the sound card can send full-range audio to a tweeter.

1. Pause playback and turn the volume down. Restarting PipeWire briefly
   interrupts all sound.

   ```sh
   systemctl --user restart pipewire
   ```

2. Open your desktop's sound settings and look for **Room correction**
   among the output devices. With WirePlumber, you can also run
   `wpctl status` and look under **Audio → Sinks**. If it is missing,
   see [troubleshooting](#troubleshooting).

## Choose which programs to filter

### Filter the whole desktop

Select **Room correction** as the output in your desktop's sound settings.
With WirePlumber you can instead run `wpctl set-default <id>`, replacing
`<id>` with the number beside **Room correction** in `wpctl status`.

Start playback. If a player still uses the sound card directly, select
**Room correction** in that player's output settings or set it to use the
system default and reopen it.

### Filter one program with ZestBay

Leave your usual output as the desktop default. If the program has an
output selector, you can simply choose **Room correction** there.
Otherwise, use ZestBay to connect it.

1. Open [ZestBay](plugin-hosts.md#zestbay) and start playback in the
   program so its audio ports appear.
2. Find the program and the existing **Room correction** device. PipeWire
   has already loaded Convolver with your filter. Adding another plug-in
   in ZestBay would leave that copy without a filter.
3. Disconnect the program's direct links to the sound card. Drag its left
   output to the left input of **Room correction** and its right output
   to the right input. Leave other programs' links alone.
4. Check that the filtered outputs go to your sound card or interface.
   PipeWire normally connects them for you. A second, direct path from
   the program to the card mixes unfiltered sound into what you hear.

With auto-learn on by default, ZestBay saves these links as a rule.
It reconnects the program to **Room correction** each time it plays.
**Exclusive mode** is also on by default and removes the direct link
to the sound card. If you turn it off, that link can return. To delete
the rule, disconnect all the wires from the program to **Room correction**
in ZestBay.

## Check that the filter is playing

**Using an active crossover?** Keep the amplifiers off and
[check each output](#check-the-crossover-outputs) before listening.

Turn the volume down and play a short sound. With the stereo echo example
you should hear three fading repeats. If you hear only the original sound,
[check the player's output and the PipeWire version](#troubleshooting).

To switch from the example to your own filter, repeat
[the setup](#add-the-room-correction-device) with your file, restart
PipeWire and check the routing again.

If you edit a filter in place, stop playback for a few seconds so the
device goes idle. PipeWire reads the file again when playback resumes
or the rate changes. A missing or unreadable file gives silence.

## Check the crossover outputs

Read the `Outputs in the filter's order` line near the top of the generated
`.conf`. Trace each band from the [crossover configuration](configuration.md#a-crossover-example)
through its PipeWire label to the physical socket wired to that driver.
Check the links in a patchbay and verify the signal on each output with
meters or a recording before switching on the amplifiers.

PipeWire connects channels by label. The command uses the speakers named
in the `.cfg` or, if unspecified, the WAVE order for the channel count.
For six outputs that order is `FL FR FC LFE RL RR`. PipeWire's own 5.1
layout uses `SL SR` in place of `RL RR`. Check the actual links even if
both devices show six channels. Counts with no usual order, such as
9, 12 or 16, use `AUX0` onwards.

## How the command chooses the device

`convolver --pipewire-config` selects the [LV2 layout](plugin-lv2.md#lv2-channel-layouts)
that fits the filter. A mono or stereo filter gives a stereo device.
A stereo three-way crossover gives two inputs and six outputs. The
plug-in always uses discrete channels because PipeWire has no labels for
Ambisonics channels.

Every entry in a configuration list must be readable. The entry for the
chosen rate supplies the output labels. If the filter cannot play or no
layout fits, the command explains why and writes nothing.

To send the filtered sound to a specific device, add
`--target "<device name>"` before the `>`. Use the `node.name` shown by
`pw-cli ls Node` or `wpctl inspect <id>`.

## Write the PipeWire file by hand

Skip this section if you used `--pipewire-config`. For a stereo filter,
save the following as `~/.config/pipewire/pipewire.conf.d/convolver-room.conf`.
Replace `/home/me/room/room.cfg` with the absolute path to your filter,
then [start the device](#start-the-device).

```text
context.modules = [
  { name = libpipewire-module-filter-chain
    flags = [ nofail ]
    args = {
      node.description = "Room correction"
      filter.graph = {
        nodes = [
          { type = lv2  name = convolver
            plugin = "https://github.com/jrp2014/convolver/lv2#discrete-2-2"
            config = {
              "https://github.com/jrp2014/convolver/lv2#filter" = "/home/me/room/room.cfg"
            }
          }
        ]
      }
      capture.props = { node.name = "convolver_room_correction" media.class = Audio/Sink audio.position = [ FL FR ] }
      playback.props = { node.name = "convolver_room_correction.output" node.passive = true audio.position = [ FL FR ] }
    }
  }
]
```

`flags = [ nofail ]` lets PipeWire start, without this device, if the
plug-in cannot be loaded. Without it, a mistake here can stop all sound.

## Choose a filter for each rate

By default PipeWire runs at 48 kHz and resamples everything played to that
rate, so a filter for 48 kHz is enough. If you let PipeWire follow what is
playing (several rates in `default.clock.allowed-rates`, in PipeWire's own
configuration), the filter must fit each of them. Name a
[configuration list](configuration.md#paths-and-configuration-lists) instead
of a single `.cfg`, with one entry per rate:

```text
room-44100.cfg
room-48000.cfg
```

The plug-in chooses the entry for PipeWire's rate and the layout's channels,
as in any host ([loading a filter](plugin-filters.md#loading-a-filter)). A rate no
entry has plays silence.

### Settings in the node

Set the [settings](plugin-settings.md#settings) in the node's `control`
section beside `config`, named by their port symbols:

| Port | Values |
| --- | --- |
| `gain` | −100 to 24, in dB |
| `gain_mode` | 0 Manual, 1 Auto (Estimated), 2 Clip-safe (Static) |
| `mix` | 0 to 100, in percent |
| `latency_frames` | 0, 64, 128, 256, 512, 1024, 2048 or 4096 frames |

For example, `control = { gain = -6.0 }`. For
system-wide playback through room correction, `control = { gain_mode = 2 }`
plays the filter at the gain at which no input within full scale can clip
([which Gain mode to choose](plugin-settings.md#settings)).

## Compared with PipeWire's own convolver

PipeWire has a built-in `convolver` filter. It reads one channel of one IR
file per filter, resamples the IR to PipeWire's rate, and, given several
files, uses the one with the closest rate. For a single IR per channel it is
the simpler choice. Convolver adds:

- **The filters you already have.** The `.cfg` files and configuration lists
  that Roon, JRiver, Audiolense and the old Windows Convolver use
  ([other programs](other-programs.md)), with the routes, gains and input
  and output delays they hold, used as they are.
- **Routing in one place.** Any input to any output with its own gain or
  inversion, which with the built-in filter means one filter per path and
  hand-written mixer links.
- **The filter made for each rate.** A list's entry for each rate plays as it
  was designed, never a resampled IR; a rate with no entry is silent, not
  played with another rate's filter.
- **Checks and explanations.** A filter that does not fit the channels or
  rate is refused with a message saying what differs and what to change.

## Troubleshooting

- **No Room correction device.** The configuration file has a syntax error,
  PipeWire has no LV2 support, or the plug-in is not in `~/.lv2/` (for
  either, the log says `can't load plugin type 'lv2'`). Read the log:
  `journalctl --user -u pipewire -b`.
- **The sound is unchanged.** Check that the player sends audio to
  **Room correction** and has no direct link to the sound card. PipeWire
  versions before 1.6 ignore the filter setting. Use 1.6.2 or later with
  LV2 support.
- **Silence.** The filter does not fit PipeWire's rate or the layout's
  channel counts, the file has moved, or, with a layout that has more
  outputs than inputs, PipeWire is older than 1.6. PipeWire writes Convolver's explanation to its log only
  at the *info* level. Raise the level, play again and read the log:

  ```sh
  pw-metadata -n settings 0 log.level 3
  journalctl --user -u pipewire -f | grep Convolver:
  ```

  Set the level back with `pw-metadata -n settings 0 log.level 2`.

For other symptoms, see [troubleshooting](troubleshooting.md), and
[report a problem](report-a-problem.md) if this setup misbehaves on your
system.
