<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Compare two filters by ear

[Using Convolver](README.md) · [Convolver's window](plugin-window.md) · [Plug-in presets](presets.md)

For anyone choosing between two filters, such as a new room correction and
the one it would replace: how to switch between them in the plug-in's window
while music plays, equally loud and with no gap.

**In short:**

- With one filter loaded, open the **Choose Filter** menu and choose
  **Compare With Another Filter…**.
- The window then shows both, as **A** and **B**. Click the one you want to
  hear.
- **Match levels** turns the louder filter down to the quieter one, because
  the louder of two sounds usually seems better.
- To finish, choose **Remove** in the same menu for the filter you don't want.
  The other plays on, as loud as it was.
- The project keeps both filters until you remove one.

**Status:** the window has these controls on macOS (VST® 3 and Audio Unit),
Windows (VST3) and Linux (VST3). LV2 has no window: switch there with the
host's [Filter Slot](#switch-from-the-host-or-among-more-than-two), between the
filters of a [preset that holds them](presets.md#two-or-more-filters-in-one-preset).

## Before you start

1. Make both filters for the track's sample rate and channels. A
   [configuration list](configuration.md#paths-and-configuration-lists) for
   each works too.
2. Load the first filter and play music at the level you usually listen at.

## 1. Add the second filter

1. Open the **Choose Filter** menu (on Windows the arrow on the button, on
   Linux the arrow beside it) and
   choose **Compare With Another Filter…**.
2. Choose the file. The first filter plays on while the second gets ready.
   The line under the pair says what to do and how much quieter the first now
   plays, for example `Click A or B to hear it. A now plays 1.1 dB lower, to
   match B.`

If the second file cannot be loaded, or does not suit the track, the window
says why and nothing changes.

Both filters now run all the time, so a switch is immediate and neither loses
its echo. That takes the processor time of both.

## 2. Switch between them

Click **Play B**, listen, then click **Play A**. The one you hear shows
**✓ Playing**. With the keyboard, press Space to switch and Space again to
switch back.

The filters keep their letters and their places. The name at the top of the
window, **Response** and **Speakers** follow the filter that plays. Response
draws it at the level you hear, matching included.

Under each filter the window says what it does to make the comparison fair:

| Under the button | What it means |
| --- | --- |
| `matched −1.6 dB` | Match levels plays this filter that much quieter |
| `plays at −3.0 dB` | Match levels is off: the gain this filter plays at |
| `arrives 25.1 ms later` | Its sound comes later than the other's |
| `delayed 25.1 ms` | Match timing holds this one back to line it up |
| `silent: not matched` | It plays no sound, so there is no level to match |
| `Uncorrected reference` | You marked it ([below](#hear-what-a-correction-does)) |

**Match levels** is on at first. It makes both filters equally loud for pink
noise, a test sound with the balance of music, and only ever turns the louder
one down. One kind of music can still sound a little louder through one of
them. Untick it to hear each at its own level.

**Match timing** appears when the filters are 1 ms or more apart, as a
linear-phase and a minimum-phase correction usually are. Tick it to hold back
the earlier one, so that a switch skips and repeats nothing. Leave it off to
compare reverbs: a pause before the reverb is part of its sound.

## 3. Keep the one you prefer

Open the **Choose Filter** menu and choose **Remove** for the other, for
example `Remove A · old.cfg`. The filter you keep plays on, exactly as loud as
in the comparison: **Gain** takes over what Match levels took off, and says so
(`Gain is −1.6 dB, the level you compared at. It was 0.0 dB.`). Set Gain again
if you want the filter's own level. **Auto** and **Clip-safe** change to
**Manual** for this.

If Match timing held that filter back, its sound skips once as the delay ends.

If you keep **No filter**, Convolver is left with no filter loaded and passes
your sound on at the level of the comparison, with **Mix** at 100%.

Removed the wrong one? **Put Back** in the same menu restores it, with Gain and
Gain mode, until you next load or change a filter.

## Hear what a correction does

- **Against your sound without a filter:** choose **Compare With No Filter**.
  Bypass does the same without matching the levels, so it often seems better
  or worse only because it is louder or quieter. With a crossover, and with
  [Never play unfiltered sound](crossovers-and-bypass.md#never-play-unfiltered-sound)
  ticked, it is dimmed, because unfiltered sound could reach a tweeter.
- **With a crossover:** make a second `.cfg` with the crossover and the
  speakers' delays and gains but no room correction, and compare with that.
  While it plays, choose **Mark A as Uncorrected Reference** in the menu (or B).
  The window then says which one it is and asks `Which correction do you
  prefer?`. The mark is a label: it changes no sound, and Convolver cannot
  check that the filter has no correction in it.

## Switch from the host, or among more than two

The host has a control named **Filter Slot**, with a value for each letter
from A to H. It shows each filter's name where the host can. Use it to switch
from the host's own controls, from a remote control the host knows, or with
automation.

- **Where it is:** among the plug-in's parameters. In VST3 it is also a
  program list, **Filter Bank**, for hosts that offer programs. In LV2 it is
  the control `filter_slot`. LV2 starts with **As saved**, which plays the
  filter the project or preset was saved with. Going back to **As saved**
  after choosing a letter leaves that letter's filter playing, and a project
  saved then records it.
- **More than two filters:** a preset can hold up to eight, which
  [`convolver-preset --bank`](presets.md#two-or-more-filters-in-one-preset)
  makes. The window shows the one that plays and the one it is compared with.
  Filter Slot reaches them all.
- **Two filters run at a time:** the one you hear and the one you heard before
  it, so going back and forth is immediate. Any other first catches up with
  the music while the one before plays on: for about a fifteenth of its own
  length, so 0.1 seconds for a correction of 1.4 seconds and 2 seconds for a
  30-second reverb, and longer for a filter with more than eight impulse
  responses. An export waits for exactly as long.
- **A letter with no filter, or whose filter does not suit the track,**
  changes nothing. The window's message says which was chosen and which plays,
  such as `Filter Slot chose E, which is empty; A plays`.
- **Large filters:** the host can switch as long as all of them together need
  at most 256 MiB of memory once they are ready to play, which is about five
  stereo reverbs of 30 seconds at 48 kHz. Beyond that Filter Slot changes
  nothing, the message says so, and the window still switches.
  - The 256 MiB is for each instance of Convolver and counts only its filters
    made ready to play, with the music kept for them to catch up. It is not a
    ceiling on all the memory Convolver uses: the filters as they were loaded
    and saved, and the window, come on top.
  - The [64 MiB a project can hold](plugin-filters.md#when-a-filter-does-not-fit)
    is a separate limit: all the filters together must fit in that too, as they
    are saved.
- **Projects** record the filter you chose last. Opened again, they play that
  one, and Filter Slot follows it.

## Names, other filters and projects

- **Rename** in the menu gives the filter that plays a name of your own, such
  as `Night`. An empty name goes back to the file's name.
- **Replace This Filter…**, **Recent Filters** and a dropped file replace the
  filter that plays. **Compare With Another Filter…** replaces the one that
  does not.
- **Reload** and **Auto-Reload While Window Is Open** follow the file of the
  filter that plays. (The window on Linux has neither, nor Recent Filters.)
- **Gain**, **Mix** and the speakers' settings apply to both filters, but
  Gain and Mix do nothing while **No filter** plays. If the host automates
  Gain, removing a filter cannot keep the level: automation sets it again. In
  **Auto** and **Clip-safe**, each filter has its own gain, and Match levels
  takes that into account. If you choose **Manual** during a comparison, Gain
  starts at the level both play at.
- A preset you compare with brings its filter and its name. Gain, Gain mode, Mix
  and Latency stay as they are; settings it holds for the speakers apply, to both
  filters.
- The project saves both filters, the one that plays, their names, the mark and
  the two boxes. Convolver 1.5.0 and earlier cannot open such a project's
  filters, nor 1.6 and earlier those of more than two. All of them together
  must fit in the
  [64 MiB a project can hold](plugin-filters.md#when-a-filter-does-not-fit).
- To make such a preset without a window, use
  [`convolver-preset --bank`](presets.md#two-or-more-filters-in-one-preset).

## If something is not as you expect

| What you see | What to do |
| --- | --- |
| **Compare With No Filter** is dimmed | Hold the pointer over it on macOS, or read the item on Windows and Linux, for the reason. Compare with an uncorrected filter instead |
| A side is dimmed, with a reason under it | That filter does not suit the track's sample rate or channels. Choose one that does, or change the track |
| After a switch there is a short wait before the new filter is heard | It has not yet heard enough of the music to play without a gap, which happens just after it was added, or when it is one of [more than two](#switch-from-the-host-or-among-more-than-two). The window says when it plays |
| Moving **Filter Slot** changes nothing | The window's message or the Convolver log says why: the letter has no filter, its filter does not suit the track, or the filters are too large together |
| `The filters Convolver compares have changed` | Other filters were loaded, by the host for example, while the menu or a box was open. Look at the window and choose again |
| **Remove** is dimmed for a filter | The other could not play alone: the item says why. Remove that one instead, or choose another |
| The filter plays quieter than its Gain after you removed the other | The difference takes Gain below its lowest value. **Clear Matching** in the menu ends it, and asks first if the filter would then play louder |

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
