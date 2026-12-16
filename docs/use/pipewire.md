<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# System-wide filtering with PipeWire

[Using Convolver](README.md) · [Install](install.md) ·
[How the plug-ins behave](plugin-lv2.md#lv2-filter-files)

For anyone on Linux who wants a Convolver filter applied to everything the
computer plays. You will add a sound device called **Room correction** to
PipeWire that runs the Convolver LV2 plug-in.

**In short:**

- PipeWire's `filter-chain` module can run the Convolver LV2 plug-in as a
  virtual output device. Whatever plays to that device is filtered, then
  played on your real device.
- It needs **PipeWire 1.6.2 or later with its LV2 support**. Versions
  before 1.6 start the plug-in without a filter: audio passes unfiltered, or
  is silent for a layout with more outputs than inputs. Ubuntu 24.04's
  PipeWire (1.0) has no LV2 support at all.
- One command writes the small configuration file that names the plug-in's
  channel layout and your filter: an IR file, a `.cfg` or a configuration
  list.
- The filter is read for the rate PipeWire runs at, 48 kHz unless you allow
  others. When PipeWire changes rate, a configuration list chooses its entry
  for the new rate; nothing is resampled. A filter that does not fit plays
  silence, and PipeWire's log says why.

**Status:** this setup was tried with PipeWire 1.6.8 and 1.6.11 on virtual
devices only, not yet on a desktop with a real sound card
([status](../project/status.md)).

Contents: [check your PipeWire](#check-your-pipewire) ·
[add the device](#add-the-room-correction-device) ·
[choose a filter for each rate](#choose-a-filter-for-each-rate) ·
[compared with PipeWire's own convolver](#compared-with-pipewires-own-convolver) ·
[troubleshooting](#troubleshooting)

## Check your PipeWire

```sh
pipewire --version
```

The version must be 1.6.2 or later: versions before 1.6 ignore the filter
setting below, and 1.6.2 fixed how PipeWire sets an LV2 plug-in's controls.
PipeWire's LV2 support is often a separate package: on Ubuntu 26.04,
which has PipeWire 1.6, it is `libspa-0.2-modules-extra`. Then install the Convolver bundle in
`~/.lv2/` as described in [install](install.md). PipeWire runs as a service,
so it finds plug-ins only in the usual LV2 folders, not through an `LV2_PATH`
set in a terminal.

## Add the Room correction device

1. Write the configuration with Convolver's command-line tool, naming your
   filter (an IR file, `.cfg` or configuration list) and the name the device
   should have in the sound settings:

   ```sh
   mkdir -p ~/.config/pipewire/pipewire.conf.d
   convolver --pipewire-config ~/room/room.cfg --name "Room correction" > /tmp/convolver-room.conf && mv /tmp/convolver-room.conf ~/.config/pipewire/pipewire.conf.d/convolver-room.conf
   ```

   The file is moved into place only when the command succeeds, so
   running it again for a new filter never empties a working file.

   It checks that the filter plays at 48 kHz, PipeWire's usual rate (give
   `--sample-rate` for another), and chooses the plug-in whose channel
   counts play it ([LV2 layouts](plugin-lv2.md#lv2-channel-layouts)): a
   mono or stereo filter gives a stereo device, and a stereo crossover into
   six outputs gives a stereo device with six outputs. A configuration
   list is checked as the plug-in reads it: every entry must be readable,
   and the entry the plug-in plays at that rate labels the outputs. It
   writes nothing, and says why, for a filter that cannot be played or
   that no layout fits.
   The file names the filter by its full path, so keep the filter where it
   is. To send the result to one particular device rather than the default
   output, add `--target "<device name>"`: the name is the `node.name` that
   `pw-cli ls Node` or `wpctl inspect <id>` shows.

   The outputs are labelled with the `.cfg`'s speakers when it names them,
   otherwise in the WAVE order for their count, which sound cards' surround
   profiles also use (for six, `FL FR FC LFE RL RR`; PipeWire's own 5.1 has
   `SL SR` instead of `RL RR`); the file's first lines list which output gets
   which label. PipeWire connects them to the device's channels of the same
   name, so check that order against your wiring for a crossover. Counts
   with no usual order, such as 9, 12 or 16, are labelled `AUX0` onwards.
   The device always runs a discrete plug-in: PipeWire has no labels for
   Ambisonics channels.

2. If you prefer to write the file yourself, this is what the command
   writes for a stereo filter (the path must be absolute):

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
   plug-in cannot be loaded; without it, a mistake here stops all sound.

3. Restart PipeWire:

   ```sh
   systemctl --user restart pipewire
   ```

4. Choose **Room correction** as the output in your desktop's sound settings,
   or with `wpctl set-default <id>` (the id from `wpctl status`). To filter
   one program only, link it to Room correction in a PipeWire patchbay such
   as ZestBay ([notes on ZestBay](plugin-hosts.md#zestbay)).

**How to tell it worked:** play something. With a filter that changes the
sound clearly (a test configuration that silences one side, for example), the
change is heard at once. Turn the volume down first if the filter adds gain.

PipeWire reads the filter file each time it starts the device: when sound
begins after the device has been idle for a few seconds, and when PipeWire
changes rate. An edited file is therefore heard after the next pause, and
keep the file where the configuration says: if it is moved or broken, the
device is silent from the next start.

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
- **The device plays, but unfiltered.** PipeWire is older than 1.6 and did
  not pass the filter to the plug-in. Upgrade PipeWire.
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
