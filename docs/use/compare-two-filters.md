<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Compare two filters by ear

[Using Convolver](README.md) · [Convolver's window](plugin-window.md) · [Plug-in presets](presets.md)

Load two filters on the same track and switch between them while the music
plays. **Match levels** turns the louder one down so you can judge the sound.
Your project keeps both until you remove one.

| I want to… | Where to start |
| --- | --- |
| Compare a pair in the window | [Add the second filter](#1-add-the-second-filter), [switch](#2-switch-between-them) and [keep one](#4-keep-the-one-you-prefer) |
| Hide the names while I listen | [Start a blind test](#3-choose-without-knowing-which-is-which) |
| Compare up to eight filters | [Choose the pair](#compare-more-than-two) or [switch from the host](#switch-from-the-host-or-among-more-than-two) |
| Hear what changed when I saved a file | [Compare Before and Now](#compare-a-file-before-and-after-an-edit) |
| Hear the sound without room correction | [Choose a safe reference](#hear-what-a-correction-does) |
| Find out why a switch did nothing | [Check the message](#if-something-is-not-as-you-expect) |

**Where to listen.** The VST® 3 and Audio Unit windows on macOS and the
VST3 window on Windows have all these controls. The Linux VST3 window
has no blind test or automatic reload. In LV2, or without a window, load
[a preset with several filters](presets.md#two-or-more-filters-in-one-preset)
and switch with the host's [Filter Slot](#switch-from-the-host-or-among-more-than-two).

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
window, **Response** and **Speakers** follow the filter that plays.
[Response shows both](#see-how-they-differ).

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

### See how they differ

On macOS and Windows, **Response** draws both filters while you compare: the
one that plays as a solid line, the other dashed, each at the level you hear
it, matching included. Under the Frequency plot a narrow strip draws the
difference between them.

The line in bold says how they differ at the selected speaker, for example
`Left: Now is 1.8 dB quieter than Before at 63 Hz, and within 0.3 dB of it above
200 Hz.` The line after it suggests music to listen for that with. The words
and the strip stay the same as you switch: only the solid line changes hands.
[What Response shows](plugin-window.md#two-filters-in-response) has the details.

## 3. Choose without knowing which is which

Knowing which filter plays changes what you hear. On macOS and Windows,
**Start Blind Test**, at the end of the line that asks which you prefer, calls
the two filters **1** and **2** at random and hides everything that would tell
you which is which: names, the levels in **Speakers**, the Response plot and what
**Match loudness** does.

1. Click **Start Blind Test**. If Match levels is off, choose **Match** in the
   question that comes first, because a level difference is the easiest tell.
   The sound stops briefly, then 1 plays.
2. Click **Play 2** and **Play 1** as often as you like.
3. While the one you like better plays, click **I Prefer This One**. If you hear
   no difference that matters, click **No Preference**.
4. Click **Again** for another round. After the pause, 1 and 2 may be the
   other way round or the same.
5. Click **Reveal** when you have had enough.

The pause usually lasts half a second. It lasts longer if Convolver needs
more time to prepare the comparison, let both filters catch up or clear
any speaker delays. If you stop and restart playback while Convolver is
preparing the round, you hear silence until the comparison is ready.
The length of the pause gives no clue about which filter plays first.

The line under the pair then says what you preferred, for example `You preferred
revised.cfg in 4 of 5 rounds and room.cfg in 1.`, and beside each filter which
number it had in the last round (`was 2`). Hold the pointer over the line for the
whole answer.

One round says little: with no difference to hear, you would still choose the
same filter half the time. Five or more that agree say much more.

- Match timing is on during the test, because a jump in time would tell the two
  apart. Reveal puts Match timing and Match levels back as they were, and a
  project saved meanwhile holds them as they were.
- The answers are not saved or logged. Choosing another filter, or opening a
  project, ends the test without them.
- A file you save again meanwhile is read after Reveal, not during the test.
- It helps you listen fairly and cannot stop you finding out: the host may show
  a different tail length for each filter, and the Convolver log names them.

## 4. Keep the one you prefer

Open the **Choose Filter** menu and choose **Remove** for the other, for
example `Remove A · old.cfg`. The filter you keep plays on, exactly as loud as
in the comparison: **Gain** takes over what Match levels took off, and says so
(`Gain is −1.6 dB, the level you compared at. It was 0.0 dB.`). Set Gain again
if you want the filter's own level. **Auto** and **Clip-safe** change to
**Manual** for this.

If Match timing held that filter back, its sound skips once as the delay ends.

If you keep **No filter**, Convolver is left with no filter loaded and passes
your sound on at the level of the comparison, with **Mix** at 100%.

Removed the wrong one? **Put Back** in the same menu restores it, with Gain,
Gain mode and Match loudness, until you next load or change a filter.

## Compare more than two

Once you compare two filters, **Add Filter to Compare…** in the **Choose
Filter** menu adds another, up to eight, with the letters **A** to **H**. The
one that plays stays on its side, and the new one takes the other. The rest are
held, ready to be compared.

<img src="images/window-compare.png" alt="Three filters in VST3 on macOS. A plays while C is ready on the other side. Compare with opens the list." width="560">

Here **A** keeps playing until you press **Play C**. Use **Compare with…**
to put B beside A without changing what you hear.

- **Choose what to compare with.** Press **Compare with…**, under the filter
  that does not play, and choose one: it takes that side. The filter you hear
  plays on, and the new one is heard when you click **Play**. On Linux the
  same choices are in the Choose Filter menu, such as
  `Compare With C · night.cfg`.
- **To hear a third against a fourth,** play the one you like better so far and
  choose the next to put beside it.
- **Match levels** turns every filter down to the quietest one held, so all are
  equally loud whichever two you compare. Adding a quieter one therefore turns
  the others down.
- **Watch the Play button.** A filter you have just chosen may need to
  [catch up with the music](#switch-from-the-host-or-among-more-than-two).
  The previous filter plays until then. If the wait exceeds a tenth of a
  second, the button shows how long it will take.
- **Remove** in the menu is for the two you see. When you remove the one that
  plays, the other plays, and one of those held takes the empty side. The rest
  keep their letters and stay as loud as they were, so none jumps in level.
- **A blind test** is between the two you see.
- A filter that does not suit the track is kept, and **Compare with…** says that
  it cannot play here.

With eight held, remove one to add another.

## Compare a file before and after an edit

On macOS and Windows, with **Auto-Reload While Window Is Open** ticked in the
**Choose Filter** menu:

1. Load your filter, and play music.
2. Change it in the program that makes it, and save it to the same file.
3. In a second or two the window shows **Before**, the version that was
   playing, and **Now**, the one you saved, each with the time its file was
   changed. Now plays. Switch between them as above.
4. Change it again if you like. Each save replaces Now, whichever of the two
   you are listening to, and Before stays.
5. Click **Keep Now** or **Keep Before**, under the one you want.

Keep Before changes nothing on disk: the file still holds the newer version,
and the window says so. **Reload** compares it again, and so does your next
save.

- With Auto-Reload off, **Reload** replaces the filter as it always did. While
  the window compares Before with Now, it replaces Now.
- A save that changes nothing in the filter starts no comparison.
- **While you compare several filters,** the two versions share the letter of the
  filter you saved, as `C · Before (19:42)` and `C · Now (19:47)`, and the others
  wait until you keep one. The version before is kept for one file at a time. It
  is not kept with eight filters held, nor where the host could then no longer
  [switch between them](#switch-from-the-host-or-among-more-than-two): the new version then takes the
  place of the old one, as **Reload** does.
- A save that cannot be loaded leaves both versions, and the window says why.
  The reason stays as you switch between them.
- The project saves the version that plays, as loud as you hear it, and not the
  comparison of the two. If the host has switched to another filter meanwhile, it
  saves the version that played last. Other filters you compare are saved as
  always. While that is the version **Match levels** turns down, Convolver
  1.5.0 and earlier cannot open the project's filter, as
  [below](#names-other-filters-and-projects).
- Keeping a version changes no level, so with Gain on **Auto** or **Clip-safe**
  it may set Gain to **Manual** at the level you heard, as removing a filter
  does.
- An undo in the host that goes back to before the save plays Before as loud as
  it was then. If that is not the level **Match levels** gives it, the comparison
  ends.
- To compare with another file, keep one of the versions first. **Choose File…**
  with another file ends the comparison of the two versions.
- A preset that your host saved brings its own Gain, Mix and Latency. Saved over
  the file you are comparing, it ends the comparison of the two versions and
  takes their place. With no other filter held, it plays alone.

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
- **Filter Slot** reaches every filter held, whichever pair the window shows.
  Choosing a letter here asks to play it straight away. **Compare with…**
  only changes which filter stands beside the one you hear.
- **Before and Now**
  ([above](#compare-a-file-before-and-after-an-edit)) share the letter the file
  had, so Filter Slot shows one filter, whichever of them plays. Coming back to
  it from another filter plays the one of the two that played last.
- **During a blind test** Filter Slot calls the two `Blind 1` and `Blind 2`, so
  that it does not tell which is which. It can switch between them, but to no
  other filter until you click **Reveal**. Of Before and Now it says
  `Blind comparison`, and it cannot switch them.
- **Two filters run at a time:** the one you hear and the one you heard before
  it, so going back and forth is immediate. Any other first catches up with
  the music while the one before plays on: for about a sixteenth of its own
  length, so 0.1 seconds for a correction of 1.4 seconds and 2 seconds for a
  30-second reverb. One with many channels or impulse responses takes longer:
  at 1.4 seconds and Latency 0, a 16-channel correction takes 0.3 seconds and
  an 8 × 8 matrix 1.4. An export waits for exactly as long.
- **If you choose two filters that were idle,** you hear the first after
  its usual wait. The second starts catching up as soon as the first has
  faded in. Switching to the second then keeps the progress it has made.
- **A letter with no filter, or whose filter does not suit the track,**
  changes nothing, and nor does **No filter** while **Never play unfiltered
  sound** is ticked. The window's message says which was chosen and which plays,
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
- **Replace This Filter…**, **Previous** and **Next**, **Recent Filters** and a
  dropped file replace the filter that plays. The others stay.
- **Reload** and **Auto-Reload While Window Is Open** follow the file of the
  filter that plays. The version before is
  kept to compare ([above](#compare-a-file-before-and-after-an-edit)). (The
  window on Linux has neither, nor Recent Filters.)
- **Gain**, **Mix** and the speakers' settings apply to every filter, but
  Gain and Mix do nothing while **No filter** plays. If the host automates
  Gain, removing a filter cannot keep the level: automation sets it again. In
  **Auto** and **Clip-safe**, each filter has its own gain, and Match levels
  takes that into account. If you choose **Manual** during a comparison, Gain
  starts at the level both play at.
- A preset you compare with brings its filter and its name. Gain, Gain mode, Mix
  and Latency stay as they are; settings it holds for the speakers apply, to every
  filter.
- The project saves every filter, the one that plays, their names, the mark and
  the two boxes. Convolver 1.5.0 and earlier cannot open such a project's
  filters, nor 1.6 and earlier those of more than two. 1.5.0 and earlier cannot
  open one saved after you removed A and kept B either, even if
  you have chosen another file since: update Convolver on every computer that
  opens it. All of them together must fit in the
  [64 MiB a project can hold](plugin-filters.md#when-a-filter-does-not-fit).
- To make such a preset without a window, use
  [`convolver-preset --bank`](presets.md#two-or-more-filters-in-one-preset).

## If something is not as you expect

| What you see | What to do |
| --- | --- |
| **Compare With No Filter** is dimmed | Hold the pointer over it on macOS, or read the item on Windows and Linux, for the reason. Compare with an uncorrected filter instead |
| A side is dimmed, with a reason under it | That filter does not suit the track's sample rate or channels. Choose one that does, or change the track |
| After a switch there is a short wait before the new filter is heard | It has not yet heard enough of the music to play without a gap, which happens just after it was added, or when it is one of [more than two](#compare-more-than-two). The window says when it plays |
| Moving **Filter Slot** changes nothing | The window's message or the Convolver log says why: the letter has no filter, its filter does not suit the track, it is **No filter** while **Never play unfiltered sound** is ticked, or the filters are too large together |
| `The filters Convolver compares have changed` | Other filters were loaded, by the host for example, while the menu or a box was open. Look at the window and choose again |
| **Remove** is dimmed for a filter | The other could not play alone: the item says why. Remove that one instead, or choose another |
| **Start Blind Test** is dimmed | Hold the pointer over it for the reason: one of the filters cannot play here, for example, or they are more than 2 seconds apart |
| `Click Reveal first` during a blind test | Match levels, names and the rest wait until the test ends. Click **Reveal** |
| `A file could not be loaded: click Reveal to see why` during a blind test | Both filters still play and you can go on. The reason would name a filter, so it waits for Reveal |
| `Keep one of the versions first`, or **Add Filter to Compare…** is dimmed with that reason | Before and Now are still being compared. Keep one, then choose the file |
| **Add Filter to Compare…** is dimmed: eight filters are held | Eight is the most. Remove one you have decided against |
| The filter plays quieter than its Gain after you removed the other | The difference takes Gain below its lowest value. **Clear Matching** in the menu ends it, and asks first if the filter would then play louder |

<!-- VST trademark notice: written by scripts/trademarks.py from packaging/trademarks/vst.json -->

<img src="images/VST_Compatible_Logo_Steinberg.png" alt="VST Compatible logo" width="120">

Convolver supports VST® 3. VST is a registered trademark of Steinberg Media Technologies GmbH.

<!-- End of the VST trademark notice -->
